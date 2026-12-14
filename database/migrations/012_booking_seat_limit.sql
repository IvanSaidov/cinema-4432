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
    IF cardinality(p_seats) > 10 THEN
        RAISE EXCEPTION 'В одном заказе допускается не более 10 мест' USING ERRCODE = '22023';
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

COMMIT;
