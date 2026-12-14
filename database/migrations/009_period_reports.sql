BEGIN;
SET LOCAL search_path = cinema, pg_catalog;

CREATE FUNCTION get_reports(actor_id integer, date_from date, date_to date, hall_id integer) RETURNS jsonb
LANGUAGE plpgsql STABLE SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_hall_id ALIAS FOR $4;
    v_start timestamptz;
    v_end timestamptz;
BEGIN
    PERFORM require_role(actor_id, 'admin');
    IF date_from IS NULL OR date_to IS NULL OR NOT isfinite(date_from)
       OR NOT isfinite(date_to) OR date_from > date_to THEN
        RAISE EXCEPTION 'Некорректный период отчёта' USING ERRCODE = '22023';
    END IF;

    v_start := date_from::timestamp AT TIME ZONE 'Europe/Moscow';
    v_end := (date_to + 1)::timestamp AT TIME ZONE 'Europe/Moscow';

    RETURN (
        WITH occupancy AS (
            SELECT count(DISTINCT s.id) AS session_count,
                   count(ss.seat_id) AS capacity,
                   count(*) FILTER (WHERE ss.status = 'sold') AS sold_seats,
                   count(*) FILTER (WHERE ss.status = 'reserved') AS reserved_seats
            FROM cinema_dev.sessions s
            LEFT JOIN cinema_dev.session_seats ss ON ss.session_id = s.id
            WHERE s.starts_at >= v_start AND s.starts_at < v_end
              AND (v_hall_id IS NULL OR s.hall_id = v_hall_id)
        ), sales AS (
            SELECT (coalesce(sum(p.amount), 0) * 100)::bigint AS sales_amount
            FROM payments p
            JOIN orders o ON o.id = p.order_id
            JOIN cinema_dev.sessions s ON s.id = o.session_id
            WHERE p.status = 'succeeded' AND p.recorded_at >= v_start AND p.recorded_at < v_end
              AND (v_hall_id IS NULL OR s.hall_id = v_hall_id)
        ), refund_totals AS (
            SELECT (coalesce(sum(r.amount), 0) * 100)::bigint AS refund_amount
            FROM refunds r
            JOIN payments p ON p.id = r.payment_id
            JOIN orders o ON o.id = p.order_id
            JOIN cinema_dev.sessions s ON s.id = o.session_id
            WHERE r.status = 'succeeded' AND r.ticket_id IS NOT NULL AND p.status = 'succeeded'
              AND r.settled_at >= v_start AND r.settled_at < v_end
              AND (v_hall_id IS NULL OR s.hall_id = v_hall_id)
        )
        SELECT jsonb_build_object('summary', jsonb_build_object(
            'session_count', occupancy.session_count,
            'capacity', occupancy.capacity,
            'sold_seats', occupancy.sold_seats,
            'reserved_seats', occupancy.reserved_seats,
            'sales_amount', sales.sales_amount,
            'refund_amount', refund_totals.refund_amount,
            'net_revenue', sales.sales_amount - refund_totals.refund_amount,
            'occupancy_percent', coalesce(round(
                100.0 * occupancy.sold_seats / nullif(occupancy.capacity, 0), 2
            ), 0)
        ))
        FROM occupancy CROSS JOIN sales CROSS JOIN refund_totals
    );
END;
$$;

REVOKE ALL ON FUNCTION get_reports(integer, date, date, integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION get_reports(integer, date, date, integer) TO cinema_app;

COMMIT;
