-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
DO $$
DECLARE
    buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    controller integer := (SELECT id FROM users WHERE email = 'controller@example.test');
    s integer := (SELECT min(id) FROM sessions);
    other_session integer := (SELECT max(id) FROM sessions);
    seat_ids integer[] := (SELECT array_agg(seat_id ORDER BY seat_id) FROM session_seats WHERE session_id = s);
    v_order uuid;
    paid_id bigint;
    first_ticket uuid;
    second_ticket uuid;
    pending_id bigint;
    admission jsonb;
    snapshot jsonb;
BEGIN
    v_order := reserve_order(buyer, s, seat_ids[1:2]);
    SELECT payment_id INTO paid_id FROM record_payment(v_order, 'test', 'admission-payment', 1100, true);
    SELECT t.id INTO first_ticket FROM tickets t JOIN order_items i ON i.id = t.order_item_id
    WHERE t.order_id = v_order AND i.seat_id = seat_ids[1];
    SELECT t.id INTO second_ticket FROM tickets t JOIN order_items i ON i.id = t.order_item_id
    WHERE t.order_id = v_order AND i.seat_id = seat_ids[2];

    snapshot := get_order(buyer, v_order);
    ASSERT snapshot #>> '{items,0,ticket_status}' = 'issued';
    ASSERT (snapshot #>> '{items,0,issued_at}')::timestamptz =
           (SELECT issued_at FROM tickets WHERE id = first_ticket);

    BEGIN
        PERFORM redeem_ticket_details(buyer, first_ticket, s);
        RAISE EXCEPTION 'Покупатель не должен погашать билет';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
    BEGIN
        PERFORM redeem_ticket_details(controller, first_ticket, other_session);
        RAISE EXCEPTION 'Билет другого сеанса не должен проходить проверку';
    EXCEPTION WHEN SQLSTATE 'CT006' THEN NULL;
    END;

    pending_id := begin_refund(buyer, paid_id, first_ticket, 'before-start');
    BEGIN
        PERFORM redeem_ticket_details(controller, first_ticket, s);
        RAISE EXCEPTION 'Билет с ожидающим возвратом не должен погашаться';
    EXCEPTION WHEN SQLSTATE 'CT005' THEN NULL;
    END;

    -- Simulate time passing without sleeping or changing the server clock.
    UPDATE sessions SET starts_at = clock_timestamp() - interval '1 day',
                        ends_at = clock_timestamp() - interval '22 hours'
    WHERE id = s;

    BEGIN
        PERFORM begin_refund(buyer, paid_id, second_ticket, 'after-start');
        RAISE EXCEPTION 'Новая заявка после начала сеанса должна отклоняться';
    EXCEPTION WHEN SQLSTATE 'CR001' THEN NULL;
    END;
    ASSERT begin_refund(buyer, paid_id, first_ticket, 'before-start') = pending_id;
    ASSERT settle_refund(pending_id, true) = 'succeeded';

    BEGIN
        PERFORM redeem_ticket_details(controller, first_ticket, s);
        RAISE EXCEPTION 'Аннулированный билет не должен погашаться';
    EXCEPTION WHEN SQLSTATE 'CT004' THEN NULL;
    END;

    admission := redeem_ticket_details(controller, second_ticket, s);
    ASSERT (admission->>'id')::uuid = second_ticket;
    ASSERT (admission->>'order_id')::uuid = v_order;
    ASSERT (admission->>'session_id')::integer = s;
    ASSERT (admission->>'seat_id')::integer = seat_ids[2];
    ASSERT (admission->>'price_minor')::bigint = 55000;
    ASSERT admission->>'status' = 'used';
    ASSERT (admission->>'used_at')::timestamptz IS NOT NULL;
    ASSERT (admission->>'issued_at')::timestamptz IS NOT NULL;

    snapshot := get_order(buyer, v_order);
    ASSERT snapshot->>'status' = 'partially_refunded';
    ASSERT snapshot #>> '{items,0,ticket_status}' = 'cancelled';
    ASSERT snapshot #>> '{items,1,ticket_status}' = 'used';

    BEGIN
        PERFORM redeem_ticket_details(controller, second_ticket, s);
        RAISE EXCEPTION 'Повторное погашение должно отклоняться';
    EXCEPTION WHEN SQLSTATE 'CT003' THEN NULL;
    END;
END;
$$;
SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
