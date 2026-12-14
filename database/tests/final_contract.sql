-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
DO $$
DECLARE
    buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    other integer := (SELECT id FROM users WHERE email = 'other@example.test');
    cashier integer := (SELECT id FROM users WHERE email = 'cashier@example.test');
    controller integer := (SELECT id FROM users WHERE email = 'controller@example.test');
    admin_user integer := (SELECT id FROM users WHERE email = 'admin@example.test');
    s integer := (SELECT min(id) FROM sessions);
    film integer := (SELECT min(id) FROM films);
    hall integer := (SELECT min(id) FROM halls);
    other_hall integer := (SELECT max(id) FROM halls);
    seat_ids integer[] := (SELECT array_agg(seat_id ORDER BY seat_id) FROM session_seats WHERE session_id = s);
    other_seats integer[] := (SELECT array_agg(id ORDER BY id) FROM seats WHERE hall_id = other_hall);
    v_near integer;
    v_start timestamptz;
    v_order uuid;
    v_second_order uuid;
    v_late_order uuid;
    v_payment bigint;
    v_late_payment bigint;
    v_ticket1 uuid;
    v_ticket2 uuid;
    v_refund1 bigint;
    v_refund2 bigint;
    v_compensation bigint;
    v_eligible record;
    v_status record;
BEGIN
    BEGIN
        PERFORM register_customer('new@example.test', 'plain-text', 'Новый покупатель');
        RAISE EXCEPTION 'Открытый пароль не должен сохраняться';
    EXCEPTION WHEN invalid_parameter_value THEN NULL;
    END;
    BEGIN
        PERFORM add_seat(admin_user, hall, 1, 1);
        RAISE EXCEPTION 'Дубликат посадочного места должен отклоняться';
    EXCEPTION WHEN unique_violation THEN NULL;
    END;
    BEGIN
        PERFORM save_film(buyer, NULL, 'Фильм', 'Жанр', 90, 12);
        RAISE EXCEPTION 'Требуется роль администратора';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
    BEGIN
        PERFORM add_seat(cashier, hall, 9, 9);
        RAISE EXCEPTION 'Кассир не может менять схему зала';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;

    v_start := clock_timestamp() + interval '3 minutes';
    v_near := create_session(admin_user, film, other_hall, v_start, 550);
    ASSERT (SELECT count(*) FROM session_seats WHERE session_id = v_near) = cardinality(other_seats);
    v_second_order := reserve_order(cashier, v_near, ARRAY[other_seats[1]], buyer, 2400);
    ASSERT (SELECT customer_id FROM orders WHERE id = v_second_order) = buyer;
    ASSERT (SELECT expires_at FROM orders WHERE id = v_second_order) = v_start;
    BEGIN
        PERFORM move_session(admin_user, v_near, v_start + interval '1 day', 600);
        RAISE EXCEPTION 'Сеанс с заказами должен остаться без изменений' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;
    BEGIN
        PERFORM reserve_order(buyer, v_near, ARRAY[other_seats[2]], other);
        RAISE EXCEPTION 'Покупатель не может оформить чужой заказ';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;

    v_order := reserve_order(buyer, s, seat_ids[1:2], NULL, 3600);
    ASSERT (SELECT expires_at - created_at FROM orders WHERE id = v_order) = interval '15 minutes';
    ASSERT (get_order(buyer, v_order)->>'total_amount_minor')::bigint = 110000;
    ASSERT (get_order(buyer, v_order) #>> '{items,0,price_minor}')::bigint = 55000;
    ASSERT get_order(other, v_order) IS NULL;

    SELECT payment_id INTO v_payment FROM record_payment(v_order, 'mock', 'final-payment', 1100, true);
    ASSERT (SELECT payment_id FROM record_payment(v_order, 'mock', 'final-payment', 1100, true)) = v_payment;
    ASSERT (SELECT payment_status FROM get_payment(buyer, 'mock', 'final-payment')) = 'succeeded';
    ASSERT NOT EXISTS (SELECT FROM get_payment(other, 'mock', 'final-payment'));
    BEGIN
        PERFORM record_payment(v_second_order, 'mock', 'final-payment', 550, true);
        RAISE EXCEPTION 'Нельзя перенести внешний платёж на другой заказ';
    EXCEPTION WHEN SQLSTATE 'CP001' THEN NULL;
    END;
    ASSERT (SELECT status FROM orders WHERE id = v_second_order) = 'reserved';
    ASSERT (SELECT count(*) FROM tickets WHERE order_id = v_order) = 2;

    SELECT t.id INTO v_ticket1 FROM tickets t JOIN order_items i ON i.id = t.order_item_id
    WHERE t.order_id = v_order AND i.seat_id = seat_ids[1];
    SELECT t.id INTO v_ticket2 FROM tickets t JOIN order_items i ON i.id = t.order_item_id
    WHERE t.order_id = v_order AND i.seat_id = seat_ids[2];
    SELECT * INTO STRICT v_eligible FROM get_ticket_refund_context(buyer, v_ticket1);
    ASSERT v_eligible.payment_id = v_payment AND v_eligible.eligibility = 'eligible';
    ASSERT NOT EXISTS (SELECT FROM get_ticket_refund_context(other, v_ticket1));
    BEGIN
        PERFORM redeem_ticket_details(controller, gen_random_uuid(), s);
        RAISE EXCEPTION 'Неизвестный билет должен отклоняться';
    EXCEPTION WHEN SQLSTATE 'CT002' THEN NULL;
    END;

    v_refund1 := begin_refund(buyer, v_payment, v_ticket1, 'full-refund-1');
    ASSERT (SELECT eligibility FROM get_ticket_refund_context(buyer, v_ticket1)) = 'pending';
    ASSERT settle_refund(v_refund1, true) = 'succeeded';
    SELECT * INTO STRICT v_status FROM get_refund_result(buyer, v_refund1);
    ASSERT v_status.ticket_id = v_ticket1 AND v_status.amount_minor = 55000;
    ASSERT v_status.order_status = 'partially_refunded' AND v_status.ticket_status = 'cancelled';
    ASSERT NOT EXISTS (SELECT FROM get_refund_result(other, v_refund1));

    v_refund2 := begin_refund(buyer, v_payment, v_ticket2, 'full-refund-2');
    ASSERT settle_refund(v_refund2, true) = 'succeeded';
    ASSERT settle_refund(v_refund2, true) = 'succeeded';
    ASSERT (SELECT order_status FROM get_refund_result(buyer, v_refund1)) = 'refunded';
    ASSERT (SELECT count(*) FROM cinema_dev.session_seats
            WHERE session_id = s AND seat_id = ANY(seat_ids[1:2]) AND status = 'available') = 2;
    ASSERT (SELECT collected - refunded FROM session_sales(admin_user, s)) = 0;

    v_late_order := v_second_order;
    UPDATE orders SET created_at = clock_timestamp() - interval '20 minutes',
                      expires_at = clock_timestamp() - interval '5 minutes'
    WHERE id = v_late_order;
    UPDATE sessions SET starts_at = clock_timestamp() - interval '1 day',
                        ends_at = clock_timestamp() - interval '20 hours' WHERE id = v_near;
    SELECT payment_id INTO v_late_payment FROM record_payment(v_late_order, 'mock', 'after-start', 550, true);
    ASSERT (SELECT payment_status FROM get_payment(buyer, 'mock', 'after-start')) = 'unapplied';
    v_compensation := begin_refund(cashier, v_late_payment, NULL, 'after-start-refund');
    ASSERT settle_refund(v_compensation, true) = 'succeeded';
    ASSERT (SELECT compensation_status FROM get_payment(buyer, 'mock', 'after-start')) = 'succeeded';
END;
$$;
SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
