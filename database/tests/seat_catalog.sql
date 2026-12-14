-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;
DO $$
DECLARE
    v_admin integer := (SELECT id FROM users WHERE email = 'admin@example.test');
    v_buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    v_film integer := (SELECT min(id) FROM cinema_dev.films);
    v_hall integer := save_hall(v_admin, NULL, 'Тест схемы зала ' || gen_random_uuid());
    v_standard integer;
    v_vip integer;
    v_session integer;
BEGIN
    v_standard := add_seat(v_admin, v_hall, 1, 1);
    v_vip := add_seat(v_admin, v_hall, 1, 2, 'vip');
    ASSERT (SELECT seat_type FROM cinema_dev.seats WHERE id = v_standard) = 'standard';
    ASSERT (SELECT seat_type FROM cinema_dev.seats WHERE id = v_vip) = 'vip';
    ASSERT update_seat(v_admin, v_vip, 2, 3, 'standard') = v_vip;
    ASSERT EXISTS (SELECT FROM cinema_dev.seats
                   WHERE id = v_vip AND row_number = 2 AND seat_number = 3 AND seat_type = 'standard');
    BEGIN
        PERFORM update_seat(v_buyer, v_vip, 2, 3, 'vip');
        RAISE EXCEPTION 'Покупатель не должен редактировать место';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
    BEGIN
        PERFORM add_seat(v_admin, v_hall, 3, 1, 'other');
        RAISE EXCEPTION 'Неизвестная категория должна быть отклонена';
    EXCEPTION WHEN check_violation THEN NULL;
    END;
    BEGIN
        PERFORM update_seat(v_admin, v_vip, 1, 1, 'vip');
        RAISE EXCEPTION 'Занятая пара ряда и номера должна быть отклонена';
    EXCEPTION WHEN unique_violation THEN NULL;
    END;
    BEGIN
        PERFORM delete_hall(v_admin, v_hall);
        RAISE EXCEPTION 'Зал с местами должен сохраниться' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;

    ASSERT update_seat(v_admin, v_vip, 2, 3, 'vip') = v_vip;
    v_session := create_session(v_admin, v_film, v_hall, clock_timestamp() + interval '1 day', 550);
    ASSERT EXISTS (
        SELECT FROM cinema_dev.session_seats ss JOIN cinema_dev.seats s ON s.id = ss.seat_id
        WHERE ss.session_id = v_session AND s.id = v_vip AND s.seat_type = 'vip'
    );
    BEGIN
        PERFORM update_seat(v_admin, v_vip, 2, 4, 'standard');
        RAISE EXCEPTION 'Место в сеансе должно сохранить характеристики' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;
    BEGIN
        PERFORM delete_seat(v_admin, v_vip);
        RAISE EXCEPTION 'Место в сеансе должно сохраниться' USING ERRCODE = 'XX000';
    EXCEPTION WHEN raise_exception THEN NULL;
    END;
    ASSERT delete_session(v_admin, v_session) = v_session;
    ASSERT delete_seat(v_admin, v_vip) = v_vip;
    ASSERT delete_seat(v_admin, v_standard) = v_standard;
    ASSERT delete_hall(v_admin, v_hall) = v_hall;
    BEGIN
        PERFORM add_seat(v_admin, v_hall, 1, 1, 'standard');
        RAISE EXCEPTION 'Удалённый зал должен возвращать P0002';
    EXCEPTION WHEN no_data_found THEN NULL;
    END;
    BEGIN
        PERFORM delete_seat(v_admin, v_vip);
        RAISE EXCEPTION 'Удалённое место должно возвращать P0002';
    EXCEPTION WHEN no_data_found THEN NULL;
    END;
END;
$$;
SET CONSTRAINTS ALL IMMEDIATE;
ROLLBACK;
