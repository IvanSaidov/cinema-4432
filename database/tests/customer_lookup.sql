-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, pg_catalog;
DO $$
DECLARE
    v_cashier integer := (SELECT id FROM users WHERE email = 'cashier@example.test');
    v_buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    v_actor integer;
    v_expected jsonb;
BEGIN
    SELECT jsonb_build_object('id', id, 'name', display_name, 'email', email)
    INTO STRICT v_expected
    FROM users WHERE id = v_buyer;

    ASSERT find_customer(v_cashier, '   BUYER@Example.Test   ') = v_expected;
    ASSERT find_customer(v_cashier, 'buyer@example') IS NULL;
    ASSERT find_customer(v_cashier, 'cashier@example.test') IS NULL;
    ASSERT find_customer(v_cashier, NULL) IS NULL;

    FOR v_actor IN SELECT id FROM users WHERE role IN ('customer', 'controller', 'admin') LOOP
        BEGIN
            PERFORM find_customer(v_actor, 'buyer@example.test');
            RAISE EXCEPTION 'Поиск покупателя должен быть доступен только кассиру';
        EXCEPTION WHEN insufficient_privilege THEN NULL;
        END;
    END LOOP;

    UPDATE users SET active = false WHERE id = v_buyer;
    ASSERT find_customer(v_cashier, 'buyer@example.test') IS NULL;

    UPDATE users SET active = false WHERE id = v_cashier;
    BEGIN
        PERFORM find_customer(v_cashier, 'other@example.test');
        RAISE EXCEPTION 'Неактивный кассир не должен иметь доступа к поиску покупателей';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;
END;
$$;
ROLLBACK;
