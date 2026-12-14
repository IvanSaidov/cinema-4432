BEGIN;
SET LOCAL search_path = cinema, pg_catalog;

CREATE FUNCTION find_customer(actor_id integer, email text) RETURNS jsonb
LANGUAGE plpgsql STABLE SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
BEGIN
    PERFORM require_role(actor_id, 'cashier');

    RETURN (
        SELECT jsonb_build_object('id', u.id, 'name', u.display_name, 'email', u.email)
        FROM users u
        WHERE u.email = lower(btrim($2)) AND u.role = 'customer' AND u.active
    );
END;
$$;

REVOKE ALL ON FUNCTION find_customer(integer, text) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION find_customer(integer, text) TO cinema_app;

COMMIT;
