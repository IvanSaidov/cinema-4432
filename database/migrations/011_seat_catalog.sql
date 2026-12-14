BEGIN;
SET LOCAL search_path = cinema, pg_catalog;

ALTER TABLE cinema_dev.seats
    ADD COLUMN seat_type text NOT NULL DEFAULT 'standard',
    ADD CONSTRAINT seats_type_check CHECK (seat_type IN ('standard', 'vip'));

CREATE FUNCTION add_seat(p_actor integer, p_hall integer, p_row integer, p_number integer, p_type text)
RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_seat integer;
BEGIN
    PERFORM require_role(p_actor, 'admin');
    PERFORM FROM cinema_dev.halls WHERE id = p_hall FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Зал не найден' USING ERRCODE = 'P0002';
    END IF;

    INSERT INTO cinema_dev.seats (hall_id, row_number, seat_number, seat_type)
    VALUES (p_hall, p_row, p_number, p_type)
    RETURNING id INTO v_seat;
    RETURN v_seat;
END;
$$;

CREATE OR REPLACE FUNCTION add_seat(p_actor integer, p_hall integer, p_row integer, p_number integer)
RETURNS integer
LANGUAGE sql SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
    SELECT add_seat(p_actor, p_hall, p_row, p_number, 'standard');
$$;

CREATE FUNCTION lock_editable_seat(p_seat integer) RETURNS void
LANGUAGE plpgsql
SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_hall integer;
BEGIN
    SELECT s.hall_id INTO v_hall FROM cinema_dev.seats s WHERE s.id = p_seat;
    -- Session creation locks the hall before copying its seats.
    PERFORM FROM cinema_dev.halls WHERE id = v_hall FOR UPDATE;
    PERFORM FROM cinema_dev.seats s WHERE s.id = p_seat FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Место не найдено' USING ERRCODE = 'P0002';
    END IF;
    IF EXISTS (SELECT FROM session_seats ss WHERE ss.seat_id = p_seat) THEN
        RAISE EXCEPTION 'Место уже включено в сеанс' USING ERRCODE = 'P0001';
    END IF;
END;
$$;

CREATE FUNCTION update_seat(p_actor integer, p_seat integer, p_row integer, p_number integer, p_type text)
RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
BEGIN
    PERFORM require_role(p_actor, 'admin');
    PERFORM lock_editable_seat(p_seat);

    UPDATE cinema_dev.seats
    SET row_number = p_row, seat_number = p_number, seat_type = p_type
    WHERE id = p_seat;
    RETURN p_seat;
END;
$$;

CREATE FUNCTION delete_seat(p_actor integer, p_seat integer) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
BEGIN
    PERFORM require_role(p_actor, 'admin');
    PERFORM lock_editable_seat(p_seat);

    DELETE FROM cinema_dev.seats WHERE id = p_seat;
    RETURN p_seat;
END;
$$;

CREATE FUNCTION delete_hall(p_actor integer, p_hall integer) RETURNS integer
LANGUAGE plpgsql SECURITY DEFINER
SET search_path = pg_catalog, cinema, pg_temp AS $$
BEGIN
    PERFORM require_role(p_actor, 'admin');
    PERFORM FROM cinema_dev.halls WHERE id = p_hall FOR UPDATE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Зал не найден' USING ERRCODE = 'P0002';
    END IF;
    IF EXISTS (SELECT FROM cinema_dev.seats WHERE hall_id = p_hall)
       OR EXISTS (SELECT FROM cinema_dev.sessions WHERE hall_id = p_hall) THEN
        RAISE EXCEPTION 'Зал с местами или сеансами удалить нельзя' USING ERRCODE = 'P0001';
    END IF;

    DELETE FROM cinema_dev.halls WHERE id = p_hall;
    RETURN p_hall;
END;
$$;

REVOKE ALL ON FUNCTION
    add_seat(integer, integer, integer, integer, text),
    lock_editable_seat(integer),
    update_seat(integer, integer, integer, integer, text),
    delete_seat(integer, integer),
    delete_hall(integer, integer)
FROM PUBLIC;

GRANT EXECUTE ON FUNCTION
    add_seat(integer, integer, integer, integer, text),
    update_seat(integer, integer, integer, integer, text),
    delete_seat(integer, integer),
    delete_hall(integer, integer)
TO cinema_app;

COMMIT;
