BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;

CREATE OR REPLACE FUNCTION begin_refund(p_actor integer, p_payment bigint, p_ticket uuid, p_request_id text)
RETURNS bigint
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_role text;
    v_payment payments%ROWTYPE;
    v_refund refunds%ROWTYPE;
    v_ticket tickets%ROWTYPE;
    v_customer integer;
    v_session integer;
    v_amount numeric;
BEGIN
    v_role := require_role(p_actor, 'customer', 'cashier');
    SELECT * INTO STRICT v_payment FROM payments WHERE id = p_payment;
    v_session := lock_order_session(v_payment.order_id);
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
        IF (SELECT starts_at FROM sessions WHERE id = v_session) <= clock_timestamp() THEN
            RAISE EXCEPTION 'Сеанс уже начался, новый возврат недоступен' USING ERRCODE = 'CR001';
        END IF;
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

CREATE FUNCTION redeem_ticket_details(p_actor integer, p_ticket uuid, p_session integer)
RETURNS jsonb
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
DECLARE
    v_order uuid;
    v_item order_items%ROWTYPE;
    v_ticket tickets%ROWTYPE;
BEGIN
    PERFORM require_role(p_actor, 'controller');
    IF p_ticket IS NULL THEN
        RAISE EXCEPTION 'Некорректный ID билета' USING ERRCODE = 'CT001';
    END IF;

    SELECT t.order_id INTO v_order
    FROM tickets t JOIN orders o ON o.id = t.order_id
    WHERE t.id = p_ticket AND o.session_id = p_session;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Билет не найден на этом сеансе' USING ERRCODE = 'CT002';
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

REVOKE ALL ON FUNCTION redeem_ticket_details(integer, uuid, integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION redeem_ticket_details(integer, uuid, integer) TO cinema_app;

-- Keep the existing boolean contract for consumers that only need the decision.
CREATE OR REPLACE FUNCTION redeem_ticket(p_actor integer, p_ticket uuid, p_session integer) RETURNS boolean
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
BEGIN
    PERFORM redeem_ticket_details(p_actor, p_ticket, p_session);
    RETURN true;
EXCEPTION
    WHEN SQLSTATE 'CT001' OR SQLSTATE 'CT002' OR SQLSTATE 'CT003'
         OR SQLSTATE 'CT004' OR SQLSTATE 'CT005' THEN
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
        'paid_payment_id', (SELECT p.id FROM payments p WHERE p.order_id = o.id AND p.status = 'succeeded'),
        'items', coalesce((
            SELECT jsonb_agg(to_jsonb(i) || jsonb_build_object(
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

COMMIT;
