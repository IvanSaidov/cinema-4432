BEGIN;
SET LOCAL search_path = cinema, pg_catalog;

CREATE FUNCTION list_orders(actor_id integer) RETURNS jsonb
LANGUAGE plpgsql STABLE SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_role text;
    v_orders jsonb;
BEGIN
    v_role := require_role(actor_id, 'customer', 'cashier');

    SELECT coalesce(
        jsonb_agg(get_order(actor_id, o.id) ORDER BY o.created_at DESC, o.id DESC),
        '[]'::jsonb
    ) INTO v_orders
    FROM orders o
    WHERE v_role = 'cashier' OR o.customer_id = actor_id;

    RETURN v_orders;
END;
$$;

REVOKE ALL ON FUNCTION list_orders(integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION list_orders(integer) TO cinema_app;

COMMIT;
