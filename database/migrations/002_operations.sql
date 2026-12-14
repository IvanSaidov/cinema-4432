BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
ALTER DEFAULT PRIVILEGES REVOKE EXECUTE ON FUNCTIONS FROM PUBLIC;
REVOKE EXECUTE ON FUNCTION populate_session_seats() FROM PUBLIC;

CREATE FUNCTION require_role(p_actor integer, VARIADIC p_roles text[]) RETURNS text
LANGUAGE plpgsql SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
BEGIN
    SELECT role INTO v_role FROM users WHERE id = p_actor AND active;
    IF v_role IS NULL OR NOT (v_role = ANY(p_roles)) THEN
        RAISE EXCEPTION 'Доступ к операции запрещён' USING ERRCODE = '42501';
    END IF;
    RETURN v_role;
END;
$$;

CREATE FUNCTION lock_order_session(p_order uuid) RETURNS integer
LANGUAGE plpgsql SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_session integer;
BEGIN
    SELECT s.id INTO v_session
    FROM sessions s JOIN orders o ON o.session_id = s.id
    WHERE o.id = p_order FOR UPDATE OF s;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Заказ не найден' USING ERRCODE = 'P0002';
    END IF;
    RETURN v_session;
END;
$$;

-- Call only after taking the session row lock.
CREATE FUNCTION expire_locked(p_session integer, p_at timestamptz) RETURNS integer
LANGUAGE plpgsql SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_count integer;
BEGIN
    WITH expired AS (
        UPDATE orders SET status = 'expired'
        WHERE session_id = p_session AND status = 'reserved' AND expires_at <= p_at
        RETURNING id
    )
    UPDATE order_items i SET status = 'released' FROM expired e
    WHERE i.order_id = e.id AND i.status = 'held';
    GET DIAGNOSTICS v_count = ROW_COUNT;
    RETURN v_count;
END;
$$;

CREATE FUNCTION auth_record(p_email text)
RETURNS TABLE (id integer, password_hash text, role text, display_name text)
LANGUAGE sql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
    SELECT u.id, u.password_hash, u.role, u.display_name
    FROM users u WHERE u.email = lower(btrim(p_email)) AND u.active;
$$;

CREATE FUNCTION register_customer(p_email text, p_hash text, p_name text) RETURNS integer
LANGUAGE sql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
    INSERT INTO users (email, password_hash, display_name, role)
    VALUES (lower(btrim(p_email)), p_hash, p_name, 'customer')
    RETURNING id;
$$;

CREATE FUNCTION reserve_order(p_actor integer, p_session integer, p_seats integer[],
                              p_customer integer DEFAULT NULL, p_duration_seconds integer DEFAULT 900)
RETURNS uuid
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
    v_customer integer := coalesce(p_customer, p_actor);
    v_session sessions%ROWTYPE;
    v_now timestamptz;
    v_order uuid;
    v_count integer;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier');
    IF v_role = 'customer' AND v_customer <> p_actor THEN
        RAISE EXCEPTION 'Чужой заказ' USING ERRCODE = '42501';
    END IF;
    PERFORM require_role(v_customer, 'customer');

    IF p_session IS NULL OR p_session <= 0 THEN
        RAISE EXCEPTION 'Некорректный ID сеанса' USING ERRCODE = 'CB001';
    END IF;
    IF p_seats IS NULL OR cardinality(p_seats) = 0 THEN
        RAISE EXCEPTION 'Выберите хотя бы одно место' USING ERRCODE = 'CB002';
    END IF;
    IF EXISTS (SELECT FROM unnest(p_seats) AS seat WHERE seat IS NULL OR seat <= 0) THEN
        RAISE EXCEPTION 'Некорректный ID места' USING ERRCODE = 'CB003';
    END IF;
    IF (SELECT count(DISTINCT seat) FROM unnest(p_seats) AS seat) <> cardinality(p_seats) THEN
        RAISE EXCEPTION 'Список содержит одинаковые места' USING ERRCODE = 'CB004';
    END IF;
    IF p_duration_seconds IS NULL OR p_duration_seconds <= 0 THEN
        RAISE EXCEPTION 'Длительность резерва должна быть положительной' USING ERRCODE = '22023';
    END IF;

    SELECT * INTO v_session FROM sessions WHERE id = p_session FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Сеанс не найден' USING ERRCODE = 'CB005';
    END IF;
    v_now := clock_timestamp();
    IF v_session.starts_at <= v_now THEN
        RAISE EXCEPTION 'Сеанс уже начался' USING ERRCODE = 'CB006';
    END IF;
    PERFORM expire_locked(p_session, v_now);

    SELECT count(*) INTO v_count FROM session_seats
    WHERE session_id = p_session AND seat_id = ANY(p_seats);
    IF v_count <> cardinality(p_seats) THEN
        RAISE EXCEPTION 'Место отсутствует на сеансе' USING ERRCODE = 'CB007';
    END IF;
    IF EXISTS (
        SELECT FROM order_items WHERE session_id = p_session AND seat_id = ANY(p_seats)
            AND status IN ('held', 'sold')
    ) THEN
        RAISE EXCEPTION 'Одно или несколько мест заняты' USING ERRCODE = 'CB008';
    END IF;

    INSERT INTO orders (customer_id, session_id, total_amount, created_at, expires_at)
    VALUES (v_customer, p_session, v_session.base_price * v_count, v_now,
            least(v_now + make_interval(secs => p_duration_seconds), v_session.starts_at))
    RETURNING id INTO v_order;

    INSERT INTO order_items (order_id, session_id, seat_id, price)
    SELECT v_order, p_session, seat, v_session.base_price
    FROM unnest(p_seats) AS seat ORDER BY seat;
    RETURN v_order;
END;
$$;

-- Atomically reserve and return the C++ Order fields in one round trip.
CREATE FUNCTION reserve_booking(p_actor integer, p_session integer, p_seats integer[],
                                p_duration_seconds integer, p_customer integer DEFAULT NULL)
RETURNS jsonb
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_order uuid;
    v_result jsonb;
BEGIN
    v_order := reserve_order(p_actor, p_session, p_seats, p_customer, p_duration_seconds);
    SELECT jsonb_build_object(
        'id', o.id,
        'session_id', o.session_id,
        'status', o.status,
        'total_amount_minor', (o.total_amount * 100)::bigint,
        'created_at', to_char(o.created_at AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS.US"Z"'),
        'expires_at', to_char(o.expires_at AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS.US"Z"'),
        'items', (
            SELECT jsonb_agg(jsonb_build_object('seat_id', i.seat_id, 'price_minor', (i.price * 100)::bigint)
                             ORDER BY i.seat_id)
            FROM order_items i WHERE i.order_id = o.id
        )
    ) INTO STRICT v_result FROM orders o WHERE o.id = v_order;
    RETURN v_result;
END;
$$;

CREATE FUNCTION expire_reservations(p_actor integer, p_session integer) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
BEGIN
    PERFORM require_role(p_actor, 'admin', 'cashier');
    PERFORM FROM sessions WHERE id = p_session FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Сеанс не найден' USING ERRCODE = 'P0002';
    END IF;
    RETURN expire_locked(p_session, clock_timestamp());
END;
$$;

CREATE FUNCTION cancel_order(p_actor integer, p_order uuid) RETURNS text
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
    v_order orders%ROWTYPE;
    v_session integer;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier');
    v_session := lock_order_session(p_order);
    SELECT * INTO v_order FROM orders WHERE id = p_order;
    IF v_role = 'customer' AND v_order.customer_id <> p_actor THEN
        RAISE EXCEPTION 'Чужой заказ' USING ERRCODE = '42501';
    END IF;

    PERFORM expire_locked(v_session, clock_timestamp());
    SELECT status INTO v_order.status FROM orders WHERE id = p_order;
    IF v_order.status IN ('cancelled', 'expired') THEN
        RETURN v_order.status;
    END IF;
    IF v_order.status <> 'reserved' THEN
        RAISE EXCEPTION 'Оплаченный заказ обрабатывается через возврат' USING ERRCODE = 'P0001';
    END IF;

    UPDATE orders SET status = 'cancelled' WHERE id = p_order;
    UPDATE order_items SET status = 'released' WHERE order_id = p_order AND status = 'held';
    RETURN 'cancelled';
END;
$$;

-- Only the trusted backend calls this with an authenticated provider result.
CREATE FUNCTION record_payment(p_order uuid, p_provider text, p_external_id text, p_amount numeric, p_ok boolean)
RETURNS TABLE (payment_id bigint, payment_status text)
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_session integer;
    v_order orders%ROWTYPE;
    v_payment payments%ROWTYPE;
    v_status text;
BEGIN
    IF p_ok IS NULL OR p_amount IS NULL OR p_amount <= 0
       OR p_amount = 'NaN'::numeric OR p_amount <> round(p_amount, 2) THEN
        RAISE EXCEPTION 'Некорректный результат оплаты' USING ERRCODE = '22023';
    END IF;
    v_session := lock_order_session(p_order);

    SELECT * INTO v_payment FROM payments
    WHERE provider = p_provider AND external_id = p_external_id;
    IF FOUND THEN
        IF v_payment.order_id <> p_order OR v_payment.amount <> p_amount
           OR (v_payment.status <> 'failed') <> p_ok THEN
            RAISE EXCEPTION 'Ключ платежа уже связан с другими данными' USING ERRCODE = '22023';
        END IF;
        RETURN QUERY SELECT v_payment.id, v_payment.status;
        RETURN;
    END IF;

    PERFORM expire_locked(v_session, clock_timestamp());
    SELECT * INTO v_order FROM orders WHERE id = p_order;
    v_status := CASE WHEN NOT p_ok THEN 'failed'
                     WHEN v_order.status = 'reserved' AND v_order.total_amount = p_amount THEN 'succeeded'
                     ELSE 'unapplied' END;

    INSERT INTO payments (order_id, provider, external_id, amount, status)
    VALUES (p_order, p_provider, p_external_id, p_amount, v_status)
    RETURNING * INTO v_payment;

    IF v_status = 'succeeded' THEN
        UPDATE orders SET status = 'paid' WHERE id = p_order;
        UPDATE order_items SET status = 'sold' WHERE order_id = p_order AND status = 'held';
        INSERT INTO tickets (order_id, order_item_id, payment_id)
        SELECT p_order, i.id, v_payment.id FROM order_items i
        WHERE i.order_id = p_order AND i.status = 'sold';
    END IF;

    RETURN QUERY SELECT v_payment.id, v_payment.status;
END;
$$;

-- Create and commit this request before asking the payment adapter for a refund.
CREATE FUNCTION begin_refund(p_actor integer, p_payment bigint, p_ticket uuid, p_request_id text)
RETURNS bigint
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
    v_payment payments%ROWTYPE;
    v_refund refunds%ROWTYPE;
    v_ticket tickets%ROWTYPE;
    v_customer integer;
    v_amount numeric;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier');
    SELECT * INTO STRICT v_payment FROM payments WHERE id = p_payment;
    PERFORM lock_order_session(v_payment.order_id);
    SELECT customer_id INTO v_customer FROM orders WHERE id = v_payment.order_id;
    IF v_role = 'customer' AND v_customer <> p_actor THEN
        RAISE EXCEPTION 'Чужой заказ' USING ERRCODE = '42501';
    END IF;

    SELECT * INTO v_refund FROM refunds
    WHERE provider = v_payment.provider AND external_id = p_request_id;
    IF FOUND THEN
        IF v_refund.payment_id <> p_payment OR v_refund.ticket_id IS DISTINCT FROM p_ticket THEN
            RAISE EXCEPTION 'Ключ возврата уже связан с другими данными' USING ERRCODE = '22023';
        END IF;
        RETURN v_refund.id;
    END IF;

    IF p_ticket IS NULL AND v_payment.status = 'unapplied' THEN
        IF v_role <> 'cashier' THEN
            RAISE EXCEPTION 'Компенсацию нераспределённого платежа подтверждает кассир' USING ERRCODE = '42501';
        END IF;
        v_amount := v_payment.amount;
    ELSIF p_ticket IS NOT NULL AND v_payment.status = 'succeeded' THEN
        SELECT * INTO v_ticket FROM tickets WHERE id = p_ticket AND payment_id = p_payment;
        IF NOT FOUND OR v_ticket.used_at IS NOT NULL OR v_ticket.voided_at IS NOT NULL THEN
            RAISE EXCEPTION 'Билет недоступен для возврата' USING ERRCODE = 'P0001';
        END IF;
        SELECT price INTO v_amount FROM order_items WHERE id = v_ticket.order_item_id;
    ELSE
        RAISE EXCEPTION 'Неподходящий платёж для возврата' USING ERRCODE = '22023';
    END IF;

    INSERT INTO refunds (payment_id, ticket_id, provider, external_id, amount)
    VALUES (p_payment, p_ticket, v_payment.provider, p_request_id, v_amount)
    RETURNING id INTO v_refund.id;
    RETURN v_refund.id;
END;
$$;

CREATE FUNCTION settle_refund(p_refund bigint, p_ok boolean) RETURNS text
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_refund refunds%ROWTYPE;
    v_order uuid;
    v_status text := CASE WHEN p_ok THEN 'succeeded' ELSE 'failed' END;
    v_item bigint;
BEGIN
    IF p_ok IS NULL THEN
        RAISE EXCEPTION 'Некорректный результат возврата' USING ERRCODE = '22023';
    END IF;
    SELECT p.order_id INTO STRICT v_order
    FROM refunds r JOIN payments p ON p.id = r.payment_id WHERE r.id = p_refund;
    PERFORM lock_order_session(v_order);
    SELECT * INTO STRICT v_refund FROM refunds WHERE id = p_refund;

    IF v_refund.status = v_status THEN
        RETURN v_status;
    END IF;
    IF v_refund.status <> 'pending' THEN
        RAISE EXCEPTION 'Результат возврата уже зафиксирован' USING ERRCODE = '22023';
    END IF;

    UPDATE refunds SET status = v_status, settled_at = clock_timestamp() WHERE id = p_refund;
    IF p_ok AND v_refund.ticket_id IS NOT NULL THEN
        UPDATE tickets SET voided_at = clock_timestamp()
        WHERE id = v_refund.ticket_id AND used_at IS NULL AND voided_at IS NULL
        RETURNING order_item_id INTO v_item;
        IF NOT FOUND THEN
            RAISE EXCEPTION 'Состояние билета изменилось' USING ERRCODE = 'P0001';
        END IF;
        UPDATE order_items SET status = 'released' WHERE id = v_item;
        UPDATE orders SET status = CASE WHEN EXISTS (
            SELECT FROM order_items WHERE order_id = v_order AND status = 'sold'
        ) THEN 'partially_refunded' ELSE 'refunded' END
        WHERE id = v_order;
    END IF;
    RETURN v_status;
END;
$$;

CREATE FUNCTION redeem_ticket(p_actor integer, p_ticket uuid, p_session integer) RETURNS boolean
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_order uuid;
BEGIN
    PERFORM require_role(p_actor, 'controller');
    SELECT order_id INTO v_order FROM tickets WHERE id = p_ticket;
    IF NOT FOUND OR p_session IS NULL THEN
        RETURN false;
    END IF;
    IF lock_order_session(v_order) <> p_session THEN
        RETURN false;
    END IF;

    UPDATE tickets t SET used_at = clock_timestamp(), used_by = p_actor
    WHERE t.id = p_ticket AND t.used_at IS NULL AND t.voided_at IS NULL
       AND NOT EXISTS (SELECT FROM refunds r WHERE r.ticket_id = t.id AND r.status = 'pending');
    RETURN FOUND;
END;
$$;

CREATE FUNCTION get_order(p_actor integer, p_order uuid) RETURNS jsonb
LANGUAGE plpgsql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
    v_result jsonb;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier', 'admin');
    SELECT to_jsonb(o) || jsonb_build_object(
        'status', CASE WHEN o.status = 'reserved' AND o.expires_at <= statement_timestamp()
                       THEN 'expired' ELSE o.status END,
        'paid_payment_id', (SELECT p.id FROM payments p WHERE p.order_id = o.id AND p.status = 'succeeded'),
        'items', coalesce((
            SELECT jsonb_agg(to_jsonb(i) || jsonb_build_object(
                'ticket_id', t.id, 'used_at', t.used_at, 'voided_at', t.voided_at,
                'refund_pending', EXISTS (SELECT FROM refunds r WHERE r.ticket_id = t.id AND r.status = 'pending')
            ) ORDER BY i.seat_id)
            FROM order_items i LEFT JOIN tickets t ON t.order_item_id = i.id WHERE i.order_id = o.id
        ), '[]'::jsonb)
    ) INTO v_result
    FROM orders o WHERE o.id = p_order
       AND (v_role <> 'customer' OR o.customer_id = p_actor);
    RETURN v_result;
END;
$$;

CREATE FUNCTION get_refund_request(p_actor integer, p_refund bigint)
RETURNS TABLE (id bigint, provider text, request_id text, payment_external_id text,
               amount numeric, currency text, status text)
LANGUAGE plpgsql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier');
    RETURN QUERY
        SELECT r.id, r.provider, r.external_id, p.external_id, r.amount, o.currency, r.status
        FROM refunds r JOIN payments p ON p.id = r.payment_id JOIN orders o ON o.id = p.order_id
        WHERE r.id = p_refund AND (v_role = 'cashier' OR o.customer_id = p_actor);
END;
$$;

CREATE FUNCTION create_session(p_actor integer, p_film integer, p_hall integer,
                               p_starts timestamptz, p_price numeric) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_session integer;
    v_ends timestamptz;
BEGIN
    PERFORM require_role(p_actor, 'admin');
    PERFORM FROM halls WHERE id = p_hall FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Зал не найден' USING ERRCODE = 'P0002';
    END IF;
    SELECT p_starts + make_interval(mins => duration_minutes) INTO v_ends FROM films WHERE id = p_film;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Фильм не найден' USING ERRCODE = 'P0002';
    END IF;
    IF NOT EXISTS (SELECT FROM seats WHERE hall_id = p_hall) THEN
        RAISE EXCEPTION 'В зале отсутствуют места' USING ERRCODE = 'P0001';
    END IF;
    INSERT INTO sessions (film_id, hall_id, starts_at, ends_at, base_price)
    VALUES (p_film, p_hall, p_starts, v_ends, p_price) RETURNING id INTO v_session;
    RETURN v_session;
END;
$$;

CREATE FUNCTION move_session(p_actor integer, p_session integer, p_starts timestamptz, p_price numeric)
RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_session sessions%ROWTYPE;
BEGIN
    PERFORM require_role(p_actor, 'admin');
    SELECT * INTO v_session FROM sessions WHERE id = p_session FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Сеанс не найден' USING ERRCODE = 'P0002';
    END IF;
    IF v_session.starts_at <= clock_timestamp()
       OR EXISTS (SELECT FROM orders WHERE session_id = p_session) THEN
        RAISE EXCEPTION 'Сеанс с заказами или начавшийся сеанс менять нельзя' USING ERRCODE = 'P0001';
    END IF;
    UPDATE sessions SET starts_at = p_starts, ends_at = p_starts + (v_session.ends_at - v_session.starts_at),
                        base_price = p_price WHERE id = p_session;
    RETURN p_session;
END;
$$;

CREATE FUNCTION save_film(p_actor integer, p_id integer, p_title text, p_genre text,
                          p_minutes integer, p_rating integer) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
BEGIN
    PERFORM require_role(p_actor, 'admin');
    IF p_id IS NULL THEN
        INSERT INTO films (title, genre, duration_minutes, age_rating)
        VALUES (p_title, p_genre, p_minutes, p_rating) RETURNING id INTO p_id;
    ELSE
        UPDATE films SET title = p_title, genre = p_genre, duration_minutes = p_minutes,
                         age_rating = p_rating WHERE id = p_id;
        IF NOT FOUND THEN
            RAISE EXCEPTION 'Фильм не найден' USING ERRCODE = 'P0002';
        END IF;
    END IF;
    RETURN p_id;
END;
$$;

CREATE FUNCTION save_hall(p_actor integer, p_id integer, p_name text) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
BEGIN
    PERFORM require_role(p_actor, 'admin');
    IF p_id IS NULL THEN
        INSERT INTO halls (name) VALUES (p_name) RETURNING id INTO p_id;
    ELSE
        UPDATE halls SET name = p_name WHERE id = p_id;
        IF NOT FOUND THEN
            RAISE EXCEPTION 'Зал не найден' USING ERRCODE = 'P0002';
        END IF;
    END IF;
    RETURN p_id;
END;
$$;

CREATE FUNCTION add_seat(p_actor integer, p_hall integer, p_row integer, p_number integer) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_seat integer;
BEGIN
    PERFORM require_role(p_actor, 'admin');
    PERFORM FROM halls WHERE id = p_hall FOR UPDATE;
    INSERT INTO seats (hall_id, row_number, seat_number) VALUES (p_hall, p_row, p_number)
    RETURNING id INTO v_seat;
    RETURN v_seat;
END;
$$;

CREATE FUNCTION session_sales(p_actor integer, p_session integer)
RETURNS TABLE (capacity bigint, reserved bigint, sold bigint, collected numeric, refunded numeric)
LANGUAGE plpgsql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
BEGIN
    PERFORM require_role(p_actor, 'admin');
    RETURN QUERY
        SELECT count(*), count(*) FILTER (WHERE ss.status = 'reserved'), count(*) FILTER (WHERE ss.status = 'sold'),
         (SELECT coalesce(sum(p.amount), 0) FROM payments p JOIN orders o ON o.id = p.order_id
          WHERE o.session_id = p_session AND p.status = 'succeeded'),
         (SELECT coalesce(sum(r.amount), 0) FROM refunds r JOIN payments p ON p.id = r.payment_id
          JOIN orders o ON o.id = p.order_id
          WHERE o.session_id = p_session AND r.status = 'succeeded' AND r.ticket_id IS NOT NULL)
        FROM cinema_dev.session_seats ss WHERE ss.session_id = p_session;
END;
$$;

COMMIT;
