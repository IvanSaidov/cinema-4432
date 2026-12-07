BEGIN;

CREATE SCHEMA cinema_dev;

CREATE TABLE cinema_dev.films (
    id INTEGER GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title VARCHAR(255) NOT NULL,
    genre VARCHAR(100) NOT NULL,
    duration_minutes INTEGER NOT NULL
        CHECK (duration_minutes > 0),
    age_rating INTEGER NOT NULL
        CHECK (age_rating IN (0, 6, 12, 16, 18))
);

CREATE TABLE cinema_dev.halls (
    id INTEGER GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name VARCHAR(100) NOT NULL UNIQUE
);

CREATE TABLE cinema_dev.seats (
    id INTEGER GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    hall_id INTEGER NOT NULL
        REFERENCES cinema_dev.halls(id),
    row_number INTEGER NOT NULL CHECK (row_number > 0),
    seat_number INTEGER NOT NULL CHECK (seat_number > 0),

    UNIQUE (hall_id, row_number, seat_number),
    UNIQUE (id, hall_id)
);

CREATE TABLE cinema_dev.sessions (
    id INTEGER GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    film_id INTEGER NOT NULL
        REFERENCES cinema_dev.films(id),
    hall_id INTEGER NOT NULL
        REFERENCES cinema_dev.halls(id),
    starts_at TIMESTAMPTZ NOT NULL,
    base_price NUMERIC(10, 2) NOT NULL
        CHECK (base_price > 0),

    UNIQUE (id, hall_id)
);

CREATE TABLE cinema_dev.session_seats (
    session_id INTEGER NOT NULL,
    seat_id INTEGER NOT NULL,
    hall_id INTEGER NOT NULL,

    status VARCHAR(20) NOT NULL DEFAULT 'available'
        CHECK (status IN ('available', 'reserved', 'sold')),

    reserved_until TIMESTAMPTZ,

    PRIMARY KEY (session_id, seat_id),

    FOREIGN KEY (session_id, hall_id)
        REFERENCES cinema_dev.sessions(id, hall_id),

    FOREIGN KEY (seat_id, hall_id)
        REFERENCES cinema_dev.seats(id, hall_id),

    CHECK (
        (status = 'reserved' AND reserved_until IS NOT NULL)
        OR
        (status <> 'reserved' AND reserved_until IS NULL)
    )
);

-- Test data

INSERT INTO cinema_dev.films
    (title, genre, duration_minutes, age_rating)
VALUES
    ('Интерстеллар', 'Фантастика', 169, 12),
    ('Начало', 'Фантастика', 148, 12),
    ('Дюна', 'Фантастика', 155, 16);

INSERT INTO cinema_dev.halls (name)
VALUES ('Зал №1');

INSERT INTO cinema_dev.seats
    (hall_id, row_number, seat_number)
SELECT h.id, r, s
FROM cinema_dev.halls h
CROSS JOIN generate_series(1, 3) AS r
CROSS JOIN generate_series(1, 4) AS s;

INSERT INTO cinema_dev.sessions
    (film_id, hall_id, starts_at, base_price)
SELECT
    f.id,
    h.id,
    NOW() + (f.id * INTERVAL '4 hours'),
    550.00
FROM cinema_dev.films f
CROSS JOIN cinema_dev.halls h;

INSERT INTO cinema_dev.session_seats
    (session_id, seat_id, hall_id)
SELECT
    s.id,
    p.id,
    s.hall_id
FROM cinema_dev.sessions s
JOIN cinema_dev.seats p
    ON p.hall_id = s.hall_id;

UPDATE cinema_dev.session_seats
SET status = 'sold'
WHERE session_id = 1 AND seat_id = 1;

UPDATE cinema_dev.session_seats
SET status = 'reserved',
    reserved_until = NOW() + INTERVAL '15 minutes'
WHERE session_id = 1 AND seat_id = 2;

-- Backend permissions

GRANT USAGE ON SCHEMA cinema_dev
TO cinema_backend_test;

GRANT SELECT ON ALL TABLES IN SCHEMA cinema_dev
TO cinema_backend_test;

COMMIT;
