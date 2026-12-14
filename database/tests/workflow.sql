-- Run as cinema_db_admin after seeds/demo.sql against an isolated demonstration database.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
DO $$
DECLARE
    buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    other integer := (SELECT id FROM users WHERE email = 'other@example.test');
    cashier integer := (SELECT id FROM users WHERE email = 'cashier@example.test');
    gate integer := (SELECT id FROM users WHERE email = 'controller@example.test');
    admin_user integer := (SELECT id FROM users WHERE email = 'admin@example.test');
    s integer := (SELECT min(id) FROM sessions);
    s_other integer := (SELECT max(id) FROM sessions);
    existing_session sessions%ROWTYPE := (SELECT t FROM sessions t WHERE id = s);
    free_seats integer[] := (SELECT array_agg(seat_id ORDER BY seat_id) FROM session_seats WHERE session_id = s);
    foreign_seat integer := (SELECT max(id) FROM seats);
    o uuid;
    alternate uuid;
    expired uuid;
    another uuid;
    pid bigint;
    late_pid bigint;
    t1 uuid;
    t2 uuid;
    r bigint;
    result text;
BEGIN
    BEGIN
        PERFORM create_session(admin_user, existing_session.film_id, existing_session.hall_id,
                               existing_session.starts_at + interval '1 minute', 550);
        RAISE EXCEPTION 'Overlapping session expected';
    EXCEPTION WHEN exclusion_violation THEN NULL;
    END;
    ASSERT (SELECT count(*) FROM cinema_dev.session_seats WHERE session_id = s) = 12;
    o := reserve_order(buyer, s, free_seats[1:2]);
    ASSERT (SELECT count(*) FROM order_items WHERE order_id = o) = 2;
    ASSERT (SELECT total_amount FROM orders WHERE id = o) = 1100;
    ASSERT (SELECT status FROM cinema_dev.session_seats WHERE session_id = s AND seat_id = free_seats[1]) = 'reserved';
    ASSERT get_order(other, o) IS NULL;

    BEGIN
        PERFORM reserve_order(other, s, ARRAY[free_seats[2], free_seats[3]]);
        RAISE EXCEPTION 'Conflict expected';
    EXCEPTION WHEN SQLSTATE 'CB008' THEN NULL;
    END;
    ASSERT (SELECT status FROM cinema_dev.session_seats WHERE session_id = s AND seat_id = free_seats[3]) = 'available';
    BEGIN
        PERFORM reserve_order(other, s, ARRAY[foreign_seat]);
        RAISE EXCEPTION 'Wrong hall expected';
    EXCEPTION WHEN SQLSTATE 'CB007' THEN NULL;
    END;

    alternate := reserve_order(other, s_other, ARRAY[free_seats[1]]);
    ASSERT cancel_order(other, alternate) = 'cancelled';
    ASSERT (SELECT status FROM cinema_dev.session_seats
            WHERE session_id = s_other AND seat_id = free_seats[1]) = 'available';

    SELECT payment_status INTO result FROM record_payment(o, 'test', 'decline', 1100, false);
    ASSERT result = 'failed';
    ASSERT (SELECT status FROM orders WHERE id = o) = 'reserved';
    ASSERT (SELECT count(*) FROM tickets WHERE order_id = o) = 0;
    SELECT payment_id, payment_status INTO pid, result FROM record_payment(o, 'test', 'accepted', 1100, true);
    ASSERT result = 'succeeded';
    ASSERT (SELECT payment_id FROM record_payment(o, 'test', 'accepted', 1100, true)) = pid;
    ASSERT (SELECT count(*) FROM tickets WHERE order_id = o) = 2;
    ASSERT (SELECT sold FROM session_sales(admin_user, s)) = 2;

    SELECT t.id INTO t1 FROM tickets t JOIN order_items i ON i.id = t.order_item_id
     WHERE t.order_id = o AND i.seat_id = free_seats[1];
    SELECT t.id INTO t2 FROM tickets t JOIN order_items i ON i.id = t.order_item_id
     WHERE t.order_id = o AND i.seat_id = free_seats[2];

    r := begin_refund(buyer, pid, t1, 'refund-try');
    ASSERT (SELECT amount FROM get_refund_request(buyer, r)) = 550;
    ASSERT NOT redeem_ticket(gate, t1, s);
    ASSERT settle_refund(r, false) = 'failed';
    ASSERT (SELECT status FROM cinema_dev.session_seats WHERE session_id = s AND seat_id = free_seats[1]) = 'sold';

    r := begin_refund(buyer, pid, t1, 'refund-ok');
    ASSERT settle_refund(r, true) = 'succeeded';
    ASSERT settle_refund(r, true) = 'succeeded';
    ASSERT NOT redeem_ticket(gate, t1, s);
    ASSERT (SELECT status FROM orders WHERE id = o) = 'partially_refunded';
    ASSERT (SELECT status FROM cinema_dev.session_seats WHERE session_id = s AND seat_id = free_seats[1]) = 'available';
    ASSERT (SELECT refunded FROM session_sales(admin_user, s)) = 550;
    ASSERT NOT redeem_ticket(gate, t2, s_other);
    ASSERT redeem_ticket(gate, t2, s);
    ASSERT NOT redeem_ticket(gate, t2, s);
    BEGIN
        PERFORM begin_refund(buyer, pid, t2, 'used-ticket');
        RAISE EXCEPTION 'Refund of a used ticket expected to fail' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;

    expired := reserve_order(other, s, ARRAY[free_seats[3]]);
    UPDATE orders SET created_at = clock_timestamp() - interval '20 minutes',
                      expires_at = clock_timestamp() - interval '5 minutes'
    WHERE id = expired;
    ASSERT (SELECT status FROM cinema_dev.session_seats WHERE session_id = s AND seat_id = free_seats[3]) = 'available';
    SELECT payment_id, payment_status INTO late_pid, result
    FROM record_payment(expired, 'test', 'late', 550, true);
    ASSERT result = 'unapplied';
    ASSERT (SELECT status FROM orders WHERE id = expired) = 'expired';
    ASSERT (SELECT count(*) FROM tickets WHERE order_id = expired) = 0;
    r := begin_refund(cashier, late_pid, NULL, 'late-refund');
    ASSERT settle_refund(r, true) = 'succeeded';
    another := reserve_order(buyer, s, ARRAY[free_seats[1], free_seats[3]]);
    ASSERT cancel_order(buyer, another) = 'cancelled';
END;
$$;
ROLLBACK;
