BEGIN;
SET LOCAL search_path = cinema, pg_catalog;

CREATE TABLE auth_sessions (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id integer NOT NULL REFERENCES users(id),
    token_hash text COLLATE "C" NOT NULL UNIQUE
        CHECK (length(token_hash) = 64 AND token_hash ~ '^[0-9a-f]{64}$'),
    created_at timestamptz NOT NULL,
    expires_at timestamptz NOT NULL CHECK (expires_at > created_at),
    revoked_at timestamptz CHECK (revoked_at >= created_at)
);
CREATE INDEX auth_sessions_user_idx ON auth_sessions (user_id);

-- Called by the trusted backend after verifying the password.
CREATE FUNCTION create_auth_session(p_user_id integer, p_token_hash text)
RETURNS TABLE (session_id uuid, expires_at timestamptz)
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_now timestamptz;
BEGIN
    IF p_token_hash IS NULL OR length(p_token_hash) <> 64
       OR p_token_hash !~ '^[0-9a-f]{64}$' THEN
        RAISE EXCEPTION 'Некорректный SHA-256-хеш токена' USING ERRCODE = '22023';
    END IF;

    PERFORM FROM users WHERE id = p_user_id AND active FOR SHARE;
    IF NOT FOUND THEN
        RAISE EXCEPTION 'Пользователь не найден или отключён' USING ERRCODE = '42501';
    END IF;

    v_now := clock_timestamp();
    RETURN QUERY
        INSERT INTO auth_sessions AS s (user_id, token_hash, created_at, expires_at)
        VALUES (p_user_id, p_token_hash, v_now, v_now + interval '8 hours')
        RETURNING s.id, s.expires_at;
END;
$$;

CREATE FUNCTION get_auth_user(p_token_hash text)
RETURNS TABLE (user_id integer, role text, display_name text, session_id uuid, expires_at timestamptz)
LANGUAGE sql STABLE SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $$
    SELECT u.id, u.role, u.display_name, s.id, s.expires_at
    FROM auth_sessions s JOIN users u ON u.id = s.user_id
    WHERE s.token_hash = p_token_hash
      AND s.revoked_at IS NULL
      AND s.expires_at > statement_timestamp()
      AND u.active;
$$;

CREATE FUNCTION revoke_auth_session(p_token_hash text) RETURNS boolean
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $$
BEGIN
    UPDATE auth_sessions SET revoked_at = clock_timestamp()
    WHERE token_hash = p_token_hash AND revoked_at IS NULL;
    RETURN FOUND;
END;
$$;

REVOKE ALL ON TABLE auth_sessions FROM PUBLIC, cinema_app;
REVOKE ALL ON FUNCTION create_auth_session(integer, text), get_auth_user(text),
                       revoke_auth_session(text) FROM PUBLIC;
GRANT EXECUTE ON FUNCTION create_auth_session(integer, text), get_auth_user(text),
                          revoke_auth_session(text) TO cinema_app;

COMMIT;
