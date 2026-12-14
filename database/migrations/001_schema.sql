BEGIN;
CREATE SCHEMA cinema;
CREATE SCHEMA cinema_dev;
CREATE EXTENSION btree_gist WITH SCHEMA cinema;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;

CREATE TABLE users (
    id integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    email text NOT NULL UNIQUE CHECK (email = lower(btrim(email)) AND position('@' IN email) > 1),
    password_hash text NOT NULL CHECK (length(password_hash) > 0),
    display_name text NOT NULL CHECK (btrim(display_name) <> ''),
    role text NOT NULL CHECK (role IN ('customer', 'cashier', 'controller', 'admin')),
    active boolean NOT NULL DEFAULT true
);

CREATE TABLE cinema_dev.films (
    id integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title varchar(255) NOT NULL CHECK (btrim(title) <> ''),
    genre varchar(100) NOT NULL CHECK (btrim(genre) <> ''),
    duration_minutes integer NOT NULL CHECK (duration_minutes > 0),
    age_rating integer NOT NULL CHECK (age_rating IN (0, 6, 12, 16, 18))
);

CREATE TABLE cinema_dev.halls (
    id integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name varchar(100) NOT NULL UNIQUE CHECK (btrim(name) <> '')
);

CREATE TABLE cinema_dev.seats (
    id integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    hall_id integer NOT NULL REFERENCES halls,
    row_number integer NOT NULL CHECK (row_number > 0),
    seat_number integer NOT NULL CHECK (seat_number > 0),
    UNIQUE (hall_id, row_number, seat_number),
    UNIQUE (id, hall_id)
);

CREATE TABLE cinema_dev.sessions (
    id integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    film_id integer NOT NULL REFERENCES films,
    hall_id integer NOT NULL REFERENCES halls,
    starts_at timestamptz NOT NULL,
    ends_at timestamptz NOT NULL CHECK (ends_at > starts_at),
    base_price numeric(10,2) NOT NULL CHECK (base_price > 0 AND base_price <> 'NaN'),
    UNIQUE (id, hall_id),
    EXCLUDE USING gist (hall_id WITH =, tstzrange(starts_at, ends_at, '[)') WITH &&)
);
CREATE INDEX sessions_starts_at_idx ON cinema_dev.sessions (starts_at);

CREATE TABLE session_seats (
    session_id integer NOT NULL,
    seat_id integer NOT NULL,
    hall_id integer NOT NULL,
    PRIMARY KEY (session_id, seat_id),
    FOREIGN KEY (session_id, hall_id) REFERENCES sessions (id, hall_id),
    FOREIGN KEY (seat_id, hall_id) REFERENCES seats (id, hall_id)
);

CREATE TABLE orders (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    customer_id integer NOT NULL REFERENCES users,
    session_id integer NOT NULL REFERENCES sessions,
    status text NOT NULL DEFAULT 'reserved'
        CHECK (status IN ('reserved', 'expired', 'cancelled', 'paid', 'partially_refunded', 'refunded')),
    total_amount numeric(12,2) NOT NULL CHECK (total_amount > 0 AND total_amount <> 'NaN'),
    currency text NOT NULL DEFAULT 'RUB' CHECK (currency = 'RUB'),
    created_at timestamptz NOT NULL,
    expires_at timestamptz NOT NULL CHECK (expires_at > created_at),
    UNIQUE (id, session_id)
);
CREATE INDEX orders_customer_idx ON orders (customer_id, created_at DESC);
CREATE INDEX orders_expiration_idx ON orders (session_id, expires_at) WHERE status = 'reserved';

CREATE TABLE order_items (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    order_id uuid NOT NULL,
    session_id integer NOT NULL,
    seat_id integer NOT NULL,
    price numeric(10,2) NOT NULL CHECK (price > 0 AND price <> 'NaN'),
    status text NOT NULL DEFAULT 'held' CHECK (status IN ('held', 'sold', 'released')),
    FOREIGN KEY (order_id, session_id) REFERENCES orders (id, session_id),
    FOREIGN KEY (session_id, seat_id) REFERENCES session_seats (session_id, seat_id),
    UNIQUE (order_id, seat_id),
    UNIQUE (id, order_id)
);
CREATE UNIQUE INDEX order_items_occupied_seat_idx
    ON order_items (session_id, seat_id) WHERE status IN ('held', 'sold');

-- Check the order aggregate at transaction end, after all items have been inserted.
CREATE FUNCTION check_order_total() RETURNS trigger
LANGUAGE plpgsql SECURITY DEFINER SET search_path = pg_catalog, cinema, pg_temp AS $$
DECLARE
    v_order_ids uuid[];
    v_order uuid;
    v_total numeric;
    v_items_total numeric;
BEGIN
    IF TG_TABLE_NAME = 'orders' THEN
        v_order_ids := ARRAY[NEW.id];
    ELSIF TG_OP = 'INSERT' THEN
        v_order_ids := ARRAY[NEW.order_id];
    ELSIF TG_OP = 'DELETE' THEN
        v_order_ids := ARRAY[OLD.order_id];
    ELSE
        v_order_ids := ARRAY[OLD.order_id, NEW.order_id];
    END IF;

    FOREACH v_order IN ARRAY v_order_ids LOOP
        SELECT o.total_amount, coalesce(sum(i.price), 0) INTO v_total, v_items_total
        FROM orders o LEFT JOIN order_items i ON i.order_id = o.id
        WHERE o.id = v_order GROUP BY o.id;
        IF FOUND AND v_total <> v_items_total THEN
            RAISE EXCEPTION 'Сумма заказа должна совпадать с суммой его позиций'
                USING ERRCODE = '23514';
        END IF;
    END LOOP;
    RETURN NULL;
END;
$$;
REVOKE EXECUTE ON FUNCTION check_order_total() FROM PUBLIC;

CREATE CONSTRAINT TRIGGER orders_total_matches_items
    AFTER INSERT OR UPDATE OF total_amount ON orders
    DEFERRABLE INITIALLY DEFERRED FOR EACH ROW EXECUTE FUNCTION check_order_total();
CREATE CONSTRAINT TRIGGER order_items_total_matches_order
    AFTER INSERT OR UPDATE OF order_id, price OR DELETE ON order_items
    DEFERRABLE INITIALLY DEFERRED FOR EACH ROW EXECUTE FUNCTION check_order_total();

CREATE TABLE payments (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    order_id uuid NOT NULL REFERENCES orders,
    provider text NOT NULL CHECK (btrim(provider) <> ''),
    external_id text NOT NULL CHECK (btrim(external_id) <> ''),
    amount numeric(12,2) NOT NULL CHECK (amount > 0 AND amount <> 'NaN'),
    status text NOT NULL CHECK (status IN ('failed', 'succeeded', 'unapplied')),
    recorded_at timestamptz NOT NULL DEFAULT clock_timestamp(),
    UNIQUE (provider, external_id),
    UNIQUE (id, order_id, status)
);
CREATE UNIQUE INDEX payments_succeeded_order_idx ON payments (order_id) WHERE status = 'succeeded';

CREATE TABLE tickets (
    id uuid PRIMARY KEY DEFAULT gen_random_uuid(),
    order_id uuid NOT NULL,
    order_item_id bigint NOT NULL UNIQUE,
    payment_id bigint NOT NULL,
    payment_status text GENERATED ALWAYS AS ('succeeded'::text) STORED,
    issued_at timestamptz NOT NULL DEFAULT clock_timestamp(),
    used_at timestamptz,
    used_by integer REFERENCES users,
    voided_at timestamptz,
    FOREIGN KEY (order_item_id, order_id) REFERENCES order_items (id, order_id),
    FOREIGN KEY (payment_id, order_id, payment_status) REFERENCES payments (id, order_id, status),
    UNIQUE (id, payment_id),
    CHECK ((used_at IS NULL) = (used_by IS NULL)),
    CHECK (used_at IS NULL OR voided_at IS NULL)
);

CREATE TABLE refunds (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    payment_id bigint NOT NULL REFERENCES payments,
    ticket_id uuid,
    provider text NOT NULL CHECK (btrim(provider) <> ''),
    external_id text NOT NULL CHECK (btrim(external_id) <> ''),
    amount numeric(12,2) NOT NULL CHECK (amount > 0 AND amount <> 'NaN'),
    status text NOT NULL DEFAULT 'pending' CHECK (status IN ('pending', 'failed', 'succeeded')),
    settled_at timestamptz,
    CHECK ((status = 'pending') = (settled_at IS NULL)),
    recorded_at timestamptz NOT NULL DEFAULT clock_timestamp(),
    FOREIGN KEY (ticket_id, payment_id) REFERENCES tickets (id, payment_id),
    UNIQUE (provider, external_id)
);
CREATE UNIQUE INDEX refunds_active_ticket_idx ON refunds (ticket_id)
    WHERE status IN ('pending', 'succeeded') AND ticket_id IS NOT NULL;
CREATE UNIQUE INDEX refunds_active_unapplied_idx ON refunds (payment_id)
    WHERE status IN ('pending', 'succeeded') AND ticket_id IS NULL;

CREATE FUNCTION populate_session_seats() RETURNS trigger
LANGUAGE plpgsql SET search_path = pg_catalog, cinema, cinema_dev, pg_temp AS $$
BEGIN
    INSERT INTO session_seats (session_id, seat_id, hall_id)
    SELECT NEW.id, s.id, s.hall_id FROM seats s WHERE s.hall_id = NEW.hall_id;
    RETURN NEW;
END;
$$;
CREATE TRIGGER populate_session_seats_after_insert
    AFTER INSERT ON cinema_dev.sessions FOR EACH ROW EXECUTE FUNCTION populate_session_seats();

-- Keep the shape and types expected by the current C++ catalog SELECTs.
CREATE VIEW cinema_dev.session_seats AS
    SELECT ss.session_id, ss.seat_id, ss.hall_id,
           CASE WHEN i.status = 'sold' THEN 'sold'
                WHEN i.status = 'held' AND o.expires_at > statement_timestamp() THEN 'reserved'
                ELSE 'available'
           END::varchar(20) AS status,
           CASE WHEN i.status = 'held' AND o.expires_at > statement_timestamp()
                THEN o.expires_at END AS reserved_until
    FROM session_seats ss
    LEFT JOIN order_items i ON i.session_id = ss.session_id AND i.seat_id = ss.seat_id
        AND i.status IN ('held', 'sold')
    LEFT JOIN orders o ON o.id = i.order_id;

COMMIT;
