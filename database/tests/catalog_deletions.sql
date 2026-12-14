-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
DO $$
DECLARE
    v_admin integer := (SELECT id FROM users WHERE email = 'admin@example.test');
    v_buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    v_title text := 'Тест удаления ' || gen_random_uuid();
    v_film integer;
    v_other_film integer;
    v_hall integer;
    v_seat integer;
    v_disposable integer;
    v_started integer;
    v_booked integer;
    v_order uuid;
BEGIN
    v_film := save_film(v_admin, NULL, v_title, 'Тест', 90, 12);
    v_other_film := save_film(v_admin, NULL, v_title || ' другой', 'Тест', 90, 12);
    v_hall := save_hall(v_admin, NULL, v_title);
    v_seat := add_seat(v_admin, v_hall, 1, 1);
    v_disposable := create_session(v_admin, v_film, v_hall, clock_timestamp() + interval '1 day', 550);
    v_started := create_session(v_admin, v_other_film, v_hall, clock_timestamp() - interval '1 hour', 550);
    v_booked := create_session(v_admin, v_other_film, v_hall, clock_timestamp() + interval '2 days', 550);
    v_order := reserve_order(v_buyer, v_booked, ARRAY[v_seat]);
    PERFORM cancel_order(v_buyer, v_order);

    BEGIN
        PERFORM delete_session(v_buyer, v_disposable);
        RAISE EXCEPTION 'Покупатель не должен удалять сеанс';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
    BEGIN
        PERFORM delete_film(v_buyer, v_film);
        RAISE EXCEPTION 'Покупатель не должен удалять фильм';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
    BEGIN
        PERFORM delete_film(v_admin, v_film);
        RAISE EXCEPTION 'Фильм с сеансом должен сохраниться' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;
    BEGIN
        PERFORM delete_session(v_admin, v_started);
        RAISE EXCEPTION 'Начавшийся сеанс должен сохраниться' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;
    BEGIN
        PERFORM delete_session(v_admin, v_booked);
        RAISE EXCEPTION 'Сеанс с отменённым заказом должен сохраниться' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;

    ASSERT delete_session(v_admin, v_disposable) = v_disposable;
    ASSERT NOT EXISTS (SELECT FROM cinema.session_seats WHERE session_id = v_disposable);
    ASSERT NOT EXISTS (SELECT FROM cinema_dev.sessions WHERE id = v_disposable);
    ASSERT EXISTS (SELECT FROM cinema_dev.seats WHERE id = v_seat);
    ASSERT EXISTS (SELECT FROM orders WHERE id = v_order AND status = 'cancelled');
    ASSERT delete_film(v_admin, v_film) = v_film;
    ASSERT NOT EXISTS (SELECT FROM cinema_dev.films WHERE id = v_film);
    BEGIN
        PERFORM delete_session(v_admin, v_disposable);
        RAISE EXCEPTION 'Удалённый сеанс должен возвращать P0002';
    EXCEPTION WHEN no_data_found THEN NULL;
    END;
    BEGIN
        PERFORM delete_film(v_admin, v_film);
        RAISE EXCEPTION 'Удалённый фильм должен возвращать P0002';
    EXCEPTION WHEN no_data_found THEN NULL;
    END;
END;
$$;
SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
