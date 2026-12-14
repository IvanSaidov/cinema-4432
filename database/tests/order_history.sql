-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
DO $$
DECLARE
    v_cashier integer := (SELECT id FROM users WHERE email = 'cashier@example.test');
    v_admin integer := (SELECT id FROM users WHERE email = 'admin@example.test');
    v_controller integer := (SELECT id FROM users WHERE email = 'controller@example.test');
    v_film integer := (SELECT min(id) FROM films);
    v_buyer integer;
    v_other integer;
    v_hall integer;
    v_session integer;
    v_seats integer[];
    v_older uuid;
    v_newer uuid;
    v_foreign uuid;
    v_denied integer;
    v_list jsonb;
BEGIN
    INSERT INTO users (email, password_hash, display_name, role)
    VALUES ('history-a-' || gen_random_uuid() || '@example.test', 'disabled-demo-login', 'Покупатель A', 'customer')
    RETURNING id INTO v_buyer;
    INSERT INTO users (email, password_hash, display_name, role)
    VALUES ('history-b-' || gen_random_uuid() || '@example.test', 'disabled-demo-login', 'Покупатель B', 'customer')
    RETURNING id INTO v_other;
    ASSERT list_orders(v_buyer) = '[]'::jsonb;

    v_hall := save_hall(v_admin, NULL, 'Тест истории ' || gen_random_uuid());
    SELECT array_agg(add_seat(v_admin, v_hall, 1, n) ORDER BY n) INTO STRICT v_seats
    FROM generate_series(1, 4) AS g(n);
    v_session := create_session(v_admin, v_film, v_hall, clock_timestamp() + interval '2 hours', 550);

    v_older := reserve_order(v_buyer, v_session, v_seats[1:2]);
    PERFORM record_payment(v_older, 'test', 'history-' || v_older, 1100, true);
    UPDATE orders SET created_at = statement_timestamp() - interval '30 minutes'
    WHERE id = v_older;

    v_newer := reserve_order(v_buyer, v_session, ARRAY[v_seats[3]]);
    UPDATE orders
    SET created_at = statement_timestamp() - interval '20 minutes',
        expires_at = statement_timestamp() - interval '5 minutes'
    WHERE id = v_newer;

    v_foreign := reserve_order(v_other, v_session, ARRAY[v_seats[4]]);

    v_list := list_orders(v_buyer);
    ASSERT v_list = jsonb_build_array(get_order(v_buyer, v_newer), get_order(v_buyer, v_older));
    ASSERT v_list #>> '{0,status}' = 'expired';
    ASSERT v_list #>> '{0,items,0,status}' = 'released';
    ASSERT v_list #>> '{1,status}' = 'paid';
    ASSERT jsonb_array_length(v_list #> '{1,items}') = 2;
    ASSERT v_list #>> '{1,items,0,ticket_id}' IS NOT NULL;
    ASSERT v_list #>> '{1,items,0,issued_at}' IS NOT NULL;
    ASSERT list_orders(v_other) = jsonb_build_array(get_order(v_other, v_foreign));

    v_list := list_orders(v_cashier);
    ASSERT jsonb_array_length(v_list) = (SELECT count(*) FROM orders);
    ASSERT v_list @> jsonb_build_array(get_order(v_cashier, v_foreign),
                                      get_order(v_cashier, v_newer), get_order(v_cashier, v_older));
    ASSERT NOT EXISTS (
        SELECT FROM (
            SELECT (entry->>'created_at')::timestamptz AS created,
                   lag((entry->>'created_at')::timestamptz) OVER (ORDER BY n) AS preceding
            FROM jsonb_array_elements(v_list) WITH ORDINALITY AS history(entry, n)
        ) sorted WHERE created > preceding
    );

    UPDATE users SET active = false WHERE id = v_other;
    FOREACH v_denied IN ARRAY ARRAY[v_admin, v_controller, v_other] LOOP
        BEGIN
            PERFORM list_orders(v_denied);
            RAISE EXCEPTION 'Доступ к истории заказов должен быть отклонён';
        EXCEPTION WHEN insufficient_privilege THEN NULL;
        END;
    END LOOP;
END;
$$;
SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
