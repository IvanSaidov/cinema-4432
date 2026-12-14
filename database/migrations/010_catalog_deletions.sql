BEGIN;
SET LOCAL search_path = cinema, pg_catalog;

CREATE FUNCTION delete_film(actor_id integer, film_id integer) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
BEGIN
    PERFORM require_role(actor_id, 'admin');

    PERFORM FROM cinema_dev.films f WHERE f.id = film_id FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Фильм не найден' USING ERRCODE = 'P0002';
    END IF;
    IF EXISTS (SELECT FROM cinema_dev.sessions s WHERE s.film_id = $2) THEN
        RAISE EXCEPTION 'Фильм с сеансами удалить нельзя' USING ERRCODE = 'P0001';
    END IF;

    DELETE FROM cinema_dev.films f WHERE f.id = film_id;
    RETURN film_id;
END;
$$;

CREATE FUNCTION delete_session(actor_id integer, session_id integer) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_starts_at timestamptz;
BEGIN
    PERFORM require_role(actor_id, 'admin');

    SELECT s.starts_at INTO v_starts_at
    FROM cinema_dev.sessions s WHERE s.id = session_id FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Сеанс не найден' USING ERRCODE = 'P0002';
    END IF;
    IF v_starts_at <= clock_timestamp()
       OR EXISTS (SELECT FROM orders o WHERE o.session_id = $2) THEN
        RAISE EXCEPTION 'Сеанс с заказами или начавшийся сеанс удалить нельзя' USING ERRCODE = 'P0001';
    END IF;

    DELETE FROM session_seats ss WHERE ss.session_id = $2;
    DELETE FROM cinema_dev.sessions s WHERE s.id = session_id;
    RETURN session_id;
END;
$$;

REVOKE ALL ON FUNCTION delete_film(integer, integer) FROM PUBLIC;
REVOKE ALL ON FUNCTION delete_session(integer, integer) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION delete_film(integer, integer), delete_session(integer, integer) TO cinema_app;

COMMIT;
