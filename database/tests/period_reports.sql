-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
SET LOCAL TIME ZONE 'America/New_York';
DO $$
DECLARE
    v_admin integer := (SELECT id FROM users WHERE email = 'admin@example.test');
    v_buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    v_cashier integer := (SELECT id FROM users WHERE email = 'cashier@example.test');
    v_film integer := (SELECT min(id) FROM cinema_dev.films);
    v_day date := (statement_timestamp() AT TIME ZONE 'Europe/Moscow')::date + 10;
    v_paid_at timestamptz := v_day::timestamp AT TIME ZONE 'Europe/Moscow';
    v_refunded_at timestamptz := (v_day + 1)::timestamp AT TIME ZONE 'Europe/Moscow';
    v_starts_at timestamptz := (v_day + 2)::timestamp AT TIME ZONE 'Europe/Moscow';
    v_key text := 'report-' || gen_random_uuid();
    v_hall integer;
    v_other_hall integer;
    v_session integer;
    v_other_session integer;
    v_seats integer[];
    v_seat integer;
    v_order uuid;
    v_other_order uuid;
    v_held_order uuid;
    v_expired_order uuid;
    v_payment bigint;
    v_other_payment bigint;
    v_unapplied bigint;
    v_refund bigint;
    v_compensation bigint;
    v_pending_refund bigint;
    v_tickets uuid[];
    v_summary jsonb;
BEGIN
    v_hall := save_hall(v_admin, NULL, 'Зал отчёта ' || v_key);
    v_other_hall := save_hall(v_admin, NULL, 'Другой зал отчёта ' || v_key);
    SELECT array_agg(add_seat(v_admin, v_hall, 1, n) ORDER BY n) INTO STRICT v_seats
    FROM generate_series(1, 4) AS g(n);
    v_seat := add_seat(v_admin, v_other_hall, 1, 1);
    v_session := create_session(v_admin, v_film, v_hall, v_starts_at, 500.51);
    v_other_session := create_session(v_admin, v_film, v_other_hall, v_starts_at, 100);

    v_order := reserve_order(v_buyer, v_session, v_seats[1:2]);
    SELECT payment_id INTO STRICT v_payment
    FROM record_payment(v_order, 'test', v_key || '-paid', 1001.02, true);
    SELECT array_agg(t.id ORDER BY t.id) INTO STRICT v_tickets FROM tickets t WHERE t.order_id = v_order;
    v_refund := begin_refund(v_buyer, v_payment, v_tickets[1], v_key || '-refund');
    PERFORM settle_refund(v_refund, true);
    v_pending_refund := begin_refund(v_buyer, v_payment, v_tickets[2], v_key || '-pending');

    v_held_order := reserve_order(v_buyer, v_session, ARRAY[v_seats[3]]);
    PERFORM record_payment(v_held_order, 'test', v_key || '-failed', 500.51, false);
    SELECT payment_id INTO STRICT v_unapplied
    FROM record_payment(v_held_order, 'test', v_key || '-unapplied', 600, true);
    v_compensation := begin_refund(v_cashier, v_unapplied, NULL, v_key || '-compensation');
    PERFORM settle_refund(v_compensation, true);

    v_expired_order := reserve_order(v_buyer, v_session, ARRAY[v_seats[4]]);
    UPDATE orders
    SET created_at = statement_timestamp() - interval '20 minutes',
        expires_at = statement_timestamp() - interval '5 minutes'
    WHERE id = v_expired_order;

    v_other_order := reserve_order(v_buyer, v_other_session, ARRAY[v_seat]);
    SELECT payment_id INTO STRICT v_other_payment
    FROM record_payment(v_other_order, 'test', v_key || '-other-hall', 100, true);

    UPDATE payments SET recorded_at = v_paid_at WHERE order_id IN (v_order, v_held_order);
    UPDATE payments SET recorded_at = v_paid_at - interval '1 microsecond' WHERE id = v_other_payment;
    UPDATE refunds SET recorded_at = v_paid_at WHERE id IN (v_refund, v_pending_refund, v_compensation);
    UPDATE refunds SET settled_at = v_refunded_at WHERE id IN (v_refund, v_compensation);

    v_summary := get_reports(v_admin, v_day, v_day, v_hall)->'summary';
    ASSERT v_summary = '{
        "session_count":0,"capacity":0,"sold_seats":0,"reserved_seats":0,
        "sales_amount":100102,"refund_amount":0,"net_revenue":100102,"occupancy_percent":0
    }'::jsonb;

    v_summary := get_reports(v_admin, v_day + 1, v_day + 1, v_hall)->'summary';
    ASSERT v_summary = '{
        "session_count":0,"capacity":0,"sold_seats":0,"reserved_seats":0,
        "sales_amount":0,"refund_amount":50051,"net_revenue":-50051,"occupancy_percent":0
    }'::jsonb;

    v_summary := get_reports(v_admin, v_day, v_day + 2, v_hall)->'summary';
    ASSERT v_summary = '{
        "session_count":1,"capacity":4,"sold_seats":1,"reserved_seats":1,
        "sales_amount":100102,"refund_amount":50051,"net_revenue":50051,"occupancy_percent":25
    }'::jsonb;

    v_summary := get_reports(v_admin, v_day - 1, v_day + 2, v_other_hall)->'summary';
    ASSERT v_summary = '{
        "session_count":1,"capacity":1,"sold_seats":1,"reserved_seats":0,
        "sales_amount":10000,"refund_amount":0,"net_revenue":10000,"occupancy_percent":100
    }'::jsonb;
    ASSERT get_reports(v_admin, v_day, v_day + 2, v_other_hall)#>>'{summary,sales_amount}' = '0';
    ASSERT (get_reports(v_admin, v_day, v_day + 2, NULL)#>>'{summary,capacity}')::integer >= 5;

    BEGIN
        PERFORM get_reports(v_buyer, v_day, v_day, v_hall);
        RAISE EXCEPTION 'Доступ к отчёту должен быть отклонён';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
    BEGIN
        PERFORM get_reports(v_admin, v_day + 1, v_day, v_hall);
        RAISE EXCEPTION 'Обратный диапазон дат должен быть отклонён';
    EXCEPTION WHEN invalid_parameter_value THEN NULL;
    END;
END;
$$;
SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
