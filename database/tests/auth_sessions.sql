-- Run as cinema_db_admin after seeds/demo.sql on a test database.
BEGIN;
SET LOCAL search_path = cinema, pg_catalog;
DO $$
DECLARE
    buyer integer := (SELECT id FROM users WHERE email = 'buyer@example.test');
    first_hash text := repeat('a', 64);
    second_hash text := repeat('b', 64);
    v_session uuid;
    found_user record;
BEGIN
    ASSERT (SELECT count(*) FROM get_auth_session(first_hash)) = 0;
    SELECT session_id INTO STRICT v_session FROM create_auth_session(buyer, first_hash);
    SELECT * INTO STRICT found_user FROM get_auth_session(first_hash);
    ASSERT found_user.user_id = buyer;
    ASSERT found_user.session_id = v_session;
    ASSERT found_user.role = 'customer';
    ASSERT (SELECT expires_at - created_at FROM auth_sessions WHERE id = v_session) = interval '8 hours';

    BEGIN
        PERFORM create_auth_session(buyer, first_hash);
        RAISE EXCEPTION 'Повторный хеш должен отклоняться';
    EXCEPTION WHEN unique_violation THEN NULL;
    END;
    BEGIN
        PERFORM create_auth_session(buyer, repeat('z', 64));
        RAISE EXCEPTION 'Хеш с не-hex символами должен отклоняться';
    EXCEPTION WHEN invalid_parameter_value THEN NULL;
    END;

    UPDATE users SET role = 'cashier' WHERE id = buyer;
    ASSERT (SELECT role FROM get_auth_session(first_hash)) = 'cashier';
    UPDATE users SET active = false WHERE id = buyer;
    ASSERT (SELECT count(*) FROM get_auth_session(first_hash)) = 0;
    BEGIN
        PERFORM create_auth_session(buyer, second_hash);
        RAISE EXCEPTION 'Отключённому пользователю нельзя открыть сессию';
    EXCEPTION WHEN insufficient_privilege THEN NULL;
    END;

    UPDATE users SET active = true WHERE id = buyer;
    PERFORM create_auth_session(buyer, second_hash);
    ASSERT revoke_auth_session(first_hash);
    ASSERT NOT revoke_auth_session(first_hash);
    ASSERT (SELECT count(*) FROM get_auth_session(first_hash)) = 0;
    ASSERT (SELECT count(*) FROM get_auth_session(second_hash)) = 1;

    UPDATE auth_sessions
    SET created_at = statement_timestamp() - interval '8 hours',
        expires_at = statement_timestamp()
    WHERE token_hash = second_hash;
    ASSERT (SELECT count(*) FROM get_auth_session(second_hash)) = 0;

    ASSERT purge_expired_auth_sessions() = 1;
    ASSERT NOT EXISTS (SELECT FROM auth_sessions WHERE token_hash = second_hash);
    ASSERT NOT has_function_privilege('cinema_app', 'cinema.purge_expired_auth_sessions()', 'EXECUTE');

    ASSERT NOT has_table_privilege('cinema_app', 'cinema.auth_sessions', 'SELECT');
    ASSERT NOT has_table_privilege('cinema_app', 'cinema.auth_sessions', 'INSERT');
    ASSERT NOT has_table_privilege('cinema_app', 'cinema.auth_sessions', 'UPDATE');
    ASSERT has_function_privilege('cinema_app', 'cinema.get_auth_session(text)', 'EXECUTE');
END;
$$;
ROLLBACK;
