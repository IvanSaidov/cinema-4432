BEGIN;
SET LOCAL search_path = cinema, cinema_dev, pg_catalog;

-- Demo users cannot log in: these strings are deliberately invalid password hashes.
INSERT INTO users (email, password_hash, display_name, role)
VALUES ('buyer@example.test', 'disabled-demo-login', 'Покупатель', 'customer'),
       ('other@example.test', 'disabled-demo-login', 'Второй покупатель', 'customer'),
       ('cashier@example.test', 'disabled-demo-login', 'Кассир', 'cashier'),
       ('controller@example.test', 'disabled-demo-login', 'Контролёр', 'controller'),
       ('admin@example.test', 'disabled-demo-login', 'Администратор', 'admin');

INSERT INTO films (title, genre, duration_minutes, age_rating)
VALUES ('Интерстеллар', 'Фантастика', 169, 12),
       ('Начало', 'Фантастика', 148, 12),
       ('Дюна', 'Фантастика', 155, 16);

INSERT INTO halls (name) VALUES ('Зал №1'), ('Зал №2');
INSERT INTO seats (hall_id, row_number, seat_number)
SELECT h.id, r.row_number, s.seat_number FROM halls h
CROSS JOIN generate_series(1, 3) AS r(row_number)
CROSS JOIN generate_series(1, 4) AS s(seat_number)
ORDER BY h.id, r.row_number, s.seat_number;

SELECT create_session(u.id, f.id, h.id, date_trunc('hour', clock_timestamp()) + f.id * interval '4 hours', 550)
FROM users u CROSS JOIN films f CROSS JOIN halls h
WHERE u.email = 'admin@example.test' AND h.name = 'Зал №1'
ORDER BY f.id;

COMMIT;
