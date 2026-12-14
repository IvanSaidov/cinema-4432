\set ON_ERROR_STOP on
\prompt 'Хеш для buyer@example.test: ' buyer_hash
\prompt 'Хеш для other@example.test: ' other_hash
\prompt 'Хеш для cashier@example.test: ' cashier_hash
\prompt 'Хеш для controller@example.test: ' controller_hash
\prompt 'Хеш для admin@example.test: ' admin_hash

BEGIN;
CREATE TEMP TABLE demo_credentials (
    email text PRIMARY KEY,
    password_hash text NOT NULL CHECK (
        password_hash ~ $pattern$^\$argon2id\$v=19\$m=[1-9][0-9]*,t=[1-9][0-9]*,p=[1-9][0-9]*\$[A-Za-z0-9+/]{8,}\$[A-Za-z0-9+/]{16,}$$pattern$
    )
) ON COMMIT DROP;

INSERT INTO demo_credentials (email, password_hash) VALUES
    ('buyer@example.test', :'buyer_hash'),
    ('other@example.test', :'other_hash'),
    ('cashier@example.test', :'cashier_hash'),
    ('controller@example.test', :'controller_hash'),
    ('admin@example.test', :'admin_hash');

DO $$
DECLARE
    v_count integer;
BEGIN
    UPDATE cinema.users u SET password_hash = d.password_hash
    FROM pg_temp.demo_credentials d WHERE u.email = d.email;
    GET DIAGNOSTICS v_count = ROW_COUNT;
    IF v_count <> 5 THEN
        RAISE EXCEPTION 'Сначала загрузите демонстрационные данные из seeds/demo.sql';
    END IF;
END;
$$;
COMMIT;
