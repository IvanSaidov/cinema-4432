-- Run after seeds/demo.sql as cinema_db_admin.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
DO $$
DECLARE
    v_actor integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    v_admin integer := (SELECT id FROM users WHERE email = 'admin@example.test');
    v_film integer := (SELECT min(id) FROM cinema_dev.films);
    v_hall integer := save_hall(v_admin, NULL, 'Тест бронирования ' || gen_random_uuid());
    v_foreign_hall integer := save_hall(v_admin, NULL, 'Тест чужого места ' || gen_random_uuid());
    v_session integer;
    v_past_session integer;
    v_limit_session integer;
    v_seats integer[];
    v_foreign_seat integer;
    v_result jsonb;
    v_order uuid;
    v_code text;
    v_case record;
BEGIN
    SELECT array_agg(add_seat(v_admin, v_hall, 1, n) ORDER BY n) INTO STRICT v_seats
    FROM generate_series(1, 11) AS g(n);
    v_foreign_seat := add_seat(v_admin, v_foreign_hall, 1, 1);
    v_session := create_session(v_admin, v_film, v_hall, clock_timestamp() + interval '1 day', 550);
    v_past_session := create_session(v_admin, v_film, v_hall, clock_timestamp() - interval '2 days', 550);
    v_limit_session := create_session(v_admin, v_film, v_hall, clock_timestamp() + interval '2 days', 550);

    v_result := reserve_booking(v_actor, v_session, ARRAY[v_seats[2], v_seats[1]], 120);
    v_order := (v_result->>'id')::uuid;
    ASSERT v_result->>'status' = 'reserved';
    ASSERT (v_result->>'total_amount_minor')::bigint = 110000;
    ASSERT (v_result #>> '{items,0,seat_id}')::integer = v_seats[1];
    ASSERT (v_result #>> '{items,0,price_minor}')::bigint = 55000;
    ASSERT (v_result #>> '{items,1,seat_id}')::integer = v_seats[2];
    ASSERT (v_result->>'expires_at')::timestamptz - (v_result->>'created_at')::timestamptz
           = interval '120 seconds';

    FOR v_case IN SELECT *
        FROM (VALUES
            (0, ARRAY[v_seats[1]], 'CB001'),
            (v_session, ARRAY[]::integer[], 'CB002'),
            (v_session, ARRAY[0], 'CB003'),
            (v_session, ARRAY[v_seats[1],v_seats[1]], 'CB004'),
            (2147483647, ARRAY[v_seats[1]], 'CB005'),
            (v_past_session, ARRAY[v_seats[1]], 'CB006'),
            (v_session, ARRAY[v_foreign_seat], 'CB007'),
            (v_session, ARRAY[v_seats[1],v_seats[3]], 'CB008')
        ) AS cases(session_id, seat_ids, expected)
    LOOP
        BEGIN
            PERFORM reserve_booking(v_actor, v_case.session_id, v_case.seat_ids, 120);
            RAISE EXCEPTION 'Ошибка % не возникла', v_case.expected;
        EXCEPTION WHEN OTHERS THEN
            GET STACKED DIAGNOSTICS v_code = RETURNED_SQLSTATE;
            IF v_code <> v_case.expected THEN
                RAISE;
            END IF;
        END;
    END LOOP;

    BEGIN
        PERFORM reserve_order(v_actor, v_limit_session, v_seats);
        RAISE EXCEPTION 'Заказ на 11 мест должен быть отклонён';
    EXCEPTION WHEN invalid_parameter_value THEN NULL;
    END;
    BEGIN
        PERFORM reserve_booking(v_actor, v_limit_session, v_seats, 120);
        RAISE EXCEPTION 'Заказ на 11 мест через reserve_booking должен быть отклонён';
    EXCEPTION WHEN invalid_parameter_value THEN NULL;
    END;
    ASSERT NOT EXISTS (SELECT FROM orders WHERE session_id = v_limit_session);
    v_result := reserve_booking(v_actor, v_limit_session, v_seats[1:10], 120);
    ASSERT jsonb_array_length(v_result->'items') = 10;

    BEGIN
        UPDATE orders SET total_amount = total_amount + 1 WHERE id = v_order;
        SET CONSTRAINTS orders_total_matches_items IMMEDIATE;
        RAISE EXCEPTION 'Расхождение итоговой суммы с позициями не обнаружено';
    EXCEPTION WHEN check_violation THEN NULL;
    END;
END;
$$;

SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
