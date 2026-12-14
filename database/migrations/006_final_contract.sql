BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;

CREATE OR REPLACE FUNCTION reserve_order(p_actor integer, p_session integer, p_seats integer[],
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
            least(v_now + make_interval(secs => least(p_duration_seconds, 900)), v_session.starts_at))
    RETURNING id INTO v_order;

    INSERT INTO order_items (order_id, session_id, seat_id, price)
    SELECT v_order, p_session, seat, v_session.base_price
    FROM unnest(p_seats) AS seat ORDER BY seat;
    RETURN v_order;
END;
$$;

-- Atomically reserve and return the C++ Order fields in one round trip.
CREATE OR REPLACE FUNCTION record_payment(p_order uuid, p_provider text, p_external_id text, p_amount numeric, p_ok boolean)
RETURNS TABLE (payment_id bigint, payment_status text)
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_session integer;
    v_order orders%ROWTYPE;
    v_payment payments%ROWTYPE;
    v_status text;
BEGIN
    IF p_ok IS NULL OR p_amount IS NULL OR p_amount <= 0
       OR p_amount = 'NaN'::numeric OR p_amount <> round(p_amount, 2)
       OR coalesce(btrim(p_provider), '') = '' OR coalesce(btrim(p_external_id), '') = '' THEN
        RAISE EXCEPTION 'Некорректный результат оплаты' USING ERRCODE = '22023';
    END IF;
    v_session := lock_order_session(p_order);

    SELECT * INTO v_payment FROM payments
    WHERE provider = p_provider AND external_id = p_external_id;
    IF NOT FOUND THEN
        PERFORM expire_locked(v_session, clock_timestamp());
        SELECT * INTO STRICT v_order FROM orders WHERE id = p_order;
        v_status := CASE WHEN NOT p_ok THEN 'failed'
                         WHEN v_order.status = 'reserved' AND v_order.total_amount = p_amount THEN 'succeeded'
                         ELSE 'unapplied' END;

        INSERT INTO payments (order_id, provider, external_id, amount, status)
        VALUES (p_order, p_provider, p_external_id, p_amount, v_status)
        ON CONFLICT (provider, external_id) DO NOTHING
        RETURNING * INTO v_payment;

        IF FOUND THEN
            IF v_status = 'succeeded' THEN
                UPDATE orders SET status = 'paid' WHERE id = p_order;
                UPDATE order_items SET status = 'sold' WHERE order_id = p_order AND status = 'held';
                INSERT INTO tickets (order_id, order_item_id, payment_id)
                SELECT p_order, i.id, v_payment.id FROM order_items i
                WHERE i.order_id = p_order AND i.status = 'sold';
            END IF;
        ELSE
            -- A concurrent request on another session committed the same provider key.
            SELECT * INTO STRICT v_payment FROM payments
            WHERE provider = p_provider AND external_id = p_external_id;
        END IF;
    END IF;

    IF v_payment.order_id <> p_order OR v_payment.amount <> p_amount
       OR (v_payment.status <> 'failed') <> p_ok THEN
        RAISE EXCEPTION 'Ключ платежа уже связан с другими данными' USING ERRCODE = 'CP001';
    END IF;
    RETURN QUERY SELECT v_payment.id, v_payment.status;
END;
$$;

CREATE OR REPLACE FUNCTION redeem_ticket_details(p_actor integer, p_ticket uuid, p_session integer)
RETURNS jsonb
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_order uuid;
    v_session integer;
    v_item order_items%ROWTYPE;
    v_ticket tickets%ROWTYPE;
BEGIN
    PERFORM require_role(p_actor, 'controller');
    IF p_ticket IS NULL THEN
        RAISE EXCEPTION 'Некорректный ID билета' USING ERRCODE = 'CT001';
    END IF;

    SELECT t.order_id, o.session_id INTO v_order, v_session
    FROM tickets t JOIN orders o ON o.id = t.order_id WHERE t.id = p_ticket;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Билет не найден' USING ERRCODE = 'CT002';
    END IF;
    IF v_session IS DISTINCT FROM p_session THEN
        RAISE EXCEPTION 'Билет относится к другому сеансу' USING ERRCODE = 'CT006';
    END IF;
    PERFORM lock_order_session(v_order);
    SELECT * INTO STRICT v_ticket FROM tickets WHERE id = p_ticket;

    IF v_ticket.voided_at IS NOT NULL THEN
        RAISE EXCEPTION 'Билет аннулирован' USING ERRCODE = 'CT004';
    END IF;
    IF v_ticket.used_at IS NOT NULL THEN
        RAISE EXCEPTION 'Билет уже использован' USING ERRCODE = 'CT003';
    END IF;
    IF EXISTS (SELECT FROM refunds WHERE ticket_id = p_ticket AND status = 'pending') THEN
        RAISE EXCEPTION 'Билет ожидает результата возврата' USING ERRCODE = 'CT005';
    END IF;

    UPDATE tickets SET used_at = clock_timestamp(), used_by = p_actor
    WHERE id = p_ticket RETURNING * INTO STRICT v_ticket;
    SELECT * INTO STRICT v_item FROM order_items WHERE id = v_ticket.order_item_id;

    RETURN jsonb_build_object(
        'id', v_ticket.id,
        'order_id', v_ticket.order_id,
        'session_id', v_item.session_id,
        'seat_id', v_item.seat_id,
        'price_minor', (v_item.price * 100)::bigint,
        'status', 'used',
        'issued_at', to_char(v_ticket.issued_at AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS.US"Z"'),
        'used_at', to_char(v_ticket.used_at AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS.US"Z"')
    );
END;
$$;

CREATE OR REPLACE FUNCTION redeem_ticket(p_actor integer, p_ticket uuid, p_session integer) RETURNS boolean
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
BEGIN
    PERFORM redeem_ticket_details(p_actor, p_ticket, p_session);
    RETURN true;
EXCEPTION
    WHEN SQLSTATE 'CT001' OR SQLSTATE 'CT002' OR SQLSTATE 'CT003'
         OR SQLSTATE 'CT004' OR SQLSTATE 'CT005' OR SQLSTATE 'CT006' THEN
        RETURN false;
END;
$$;

CREATE OR REPLACE FUNCTION get_order(p_actor integer, p_order uuid) RETURNS jsonb
LANGUAGE plpgsql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
    v_result jsonb;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier', 'admin');
    SELECT to_jsonb(o) || jsonb_build_object(
        'status', CASE WHEN o.status = 'reserved' AND o.expires_at <= statement_timestamp()
                       THEN 'expired' ELSE o.status END,
        'total_amount_minor', (o.total_amount * 100)::bigint,
        'paid_payment_id', (SELECT p.id FROM payments p WHERE p.order_id = o.id AND p.status = 'succeeded'),
        'items', coalesce((
            SELECT jsonb_agg(to_jsonb(i) || jsonb_build_object(
                'price_minor', (i.price * 100)::bigint,
                'status', CASE WHEN i.status = 'held' AND o.expires_at <= statement_timestamp()
                               THEN 'released' ELSE i.status END,
                'ticket_id', t.id,
                'ticket_status', CASE WHEN t.id IS NULL THEN NULL
                                      WHEN t.voided_at IS NOT NULL THEN 'cancelled'
                                      WHEN t.used_at IS NOT NULL THEN 'used'
                                      ELSE 'issued' END,
                'issued_at', t.issued_at, 'used_at', t.used_at, 'voided_at', t.voided_at,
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

CREATE FUNCTION get_auth_session(p_token_hash text)
RETURNS TABLE (user_id integer, role text, display_name text, session_id uuid, expires_at timestamptz)
LANGUAGE sql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $$
    SELECT * FROM get_auth_user(p_token_hash);
$$;

CREATE INDEX auth_sessions_expiration_idx ON auth_sessions (expires_at);

CREATE FUNCTION purge_expired_auth_sessions() RETURNS bigint
LANGUAGE plpgsql SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_deleted bigint;
BEGIN
    DELETE FROM auth_sessions WHERE expires_at <= statement_timestamp();
    GET DIAGNOSTICS v_deleted = ROW_COUNT;
    RETURN v_deleted;
END;
$$;

CREATE OR REPLACE FUNCTION register_customer(p_email text, p_hash text, p_name text) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $registration$
DECLARE
    v_id integer;
BEGIN
    IF p_hash IS NULL OR p_hash !~ $phc$^\$argon2id\$v=19\$m=[1-9][0-9]*,t=[1-9][0-9]*,p=[1-9][0-9]*\$[A-Za-z0-9+/]{8,}\$[A-Za-z0-9+/]{16,}$$phc$ THEN
        RAISE EXCEPTION 'Требуется полная строка хеша Argon2id' USING ERRCODE = '22023';
    END IF;

    INSERT INTO users (email, password_hash, display_name, role)
    VALUES (lower(btrim(p_email)), p_hash, p_name, 'customer')
    RETURNING id INTO v_id;
    RETURN v_id;
END;
$registration$;

CREATE FUNCTION get_payment(p_actor integer, p_provider text, p_external_id text)
RETURNS TABLE (payment_id bigint, order_id uuid, provider text, external_id text, amount_minor bigint,
               currency text, payment_status text, recorded_at timestamptz, compensation_status text)
LANGUAGE plpgsql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_role text;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier', 'admin');
    RETURN QUERY
        SELECT p.id, p.order_id, p.provider, p.external_id, (p.amount * 100)::bigint, o.currency,
               p.status, p.recorded_at,
               (SELECT r.status FROM refunds r WHERE r.payment_id = p.id AND r.ticket_id IS NULL
                ORDER BY r.id DESC LIMIT 1)
        FROM payments p JOIN orders o ON o.id = p.order_id
        WHERE p.provider = p_provider AND p.external_id = p_external_id
          AND (v_role <> 'customer' OR o.customer_id = p_actor);
END;
$$;

CREATE FUNCTION get_ticket_refund_context(p_actor integer, p_ticket uuid)
RETURNS TABLE (ticket_id uuid, order_id uuid, payment_id bigint, session_id integer,
               amount_minor bigint, currency text, eligibility text)
LANGUAGE plpgsql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier');
    RETURN QUERY
        SELECT t.id, o.id, t.payment_id, o.session_id, (i.price * 100)::bigint, o.currency,
               CASE WHEN t.voided_at IS NOT NULL THEN 'cancelled'
                    WHEN t.used_at IS NOT NULL THEN 'used'
                    WHEN EXISTS (SELECT FROM refunds r WHERE r.ticket_id = t.id AND r.status = 'pending') THEN 'pending'
                    WHEN s.starts_at <= statement_timestamp() THEN 'session_started'
                    ELSE 'eligible' END
        FROM tickets t
        JOIN order_items i ON i.id = t.order_item_id
        JOIN orders o ON o.id = t.order_id
        JOIN sessions s ON s.id = o.session_id
        WHERE t.id = p_ticket AND (v_role <> 'customer' OR o.customer_id = p_actor);
END;
$$;

CREATE FUNCTION get_refund_result(p_actor integer, p_refund bigint)
RETURNS TABLE (refund_id bigint, ticket_id uuid, order_id uuid, payment_id bigint,
               amount_minor bigint, currency text, refund_status text, order_status text,
               ticket_status text, recorded_at timestamptz, settled_at timestamptz)
LANGUAGE plpgsql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_role text;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier', 'admin');
    RETURN QUERY
        SELECT r.id, r.ticket_id, o.id, p.id, (r.amount * 100)::bigint, o.currency, r.status, o.status,
               CASE WHEN t.id IS NULL THEN NULL WHEN t.voided_at IS NOT NULL THEN 'cancelled'
                    WHEN t.used_at IS NOT NULL THEN 'used' ELSE 'issued' END,
               r.recorded_at, r.settled_at
        FROM refunds r JOIN payments p ON p.id = r.payment_id
        JOIN orders o ON o.id = p.order_id LEFT JOIN tickets t ON t.id = r.ticket_id
        WHERE r.id = p_refund AND (v_role <> 'customer' OR o.customer_id = p_actor);
END;
$$;

REVOKE EXECUTE ON FUNCTION get_auth_session(text), purge_expired_auth_sessions(),
    get_payment(integer, text, text), get_ticket_refund_context(integer, uuid), get_refund_result(integer, bigint)
FROM PUBLIC;
GRANT EXECUTE ON FUNCTION get_auth_session(text), get_payment(integer, text, text),
    get_ticket_refund_context(integer, uuid), get_refund_result(integer, bigint)
TO cinema_app;

COMMIT;
