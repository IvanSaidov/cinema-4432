#include "infrastructure/catalog_repository.hpp"

#include <string>

namespace infrastructure {

using json = nlohmann::json;

CatalogRepository::CatalogRepository(Database& database)
    : database_(database) {}

json CatalogRepository::getMovies() {
    auto result = database_.query(R"(
        SELECT id, title, genre,
               duration_minutes, age_rating
        FROM cinema_dev.films
        ORDER BY id
    )");

    json movies = json::array();

    for (int i = 0; i < PQntuples(result.get()); ++i) {
        movies.push_back({
            {"id", std::stoi(
                PQgetvalue(result.get(), i, 0))},
            {"title",
                PQgetvalue(result.get(), i, 1)},
            {"genre",
                PQgetvalue(result.get(), i, 2)},
            {"duration_minutes", std::stoi(
                PQgetvalue(result.get(), i, 3))},
            {"age_rating", std::stoi(
                PQgetvalue(result.get(), i, 4))}
        });
    }

    return movies;
}

json CatalogRepository::getSessions() {
    auto result = database_.query(R"(
        SELECT
            s.id,
            f.id,
            f.title,
            h.id,
            h.name,
            to_char(
                s.starts_at AT TIME ZONE 'UTC',
                'YYYY-MM-DD"T"HH24:MI:SS"Z"'
            ),
            s.base_price,
            COUNT(ss.seat_id) FILTER (
                WHERE ss.status = 'available'
                OR (
                    ss.status = 'reserved'
                    AND ss.reserved_until <= CURRENT_TIMESTAMP
                )
            ),
            COUNT(ss.seat_id)
        FROM cinema_dev.sessions s
        JOIN cinema_dev.films f
            ON f.id = s.film_id
        JOIN cinema_dev.halls h
            ON h.id = s.hall_id
        LEFT JOIN cinema_dev.session_seats ss
            ON ss.session_id = s.id
        GROUP BY s.id, f.id, h.id
        ORDER BY s.starts_at, s.id
    )");

    json sessions = json::array();

    for (int i = 0; i < PQntuples(result.get()); ++i) {
        sessions.push_back({
            {"id", std::stoi(
                PQgetvalue(result.get(), i, 0))},
            {"film_id", std::stoi(
                PQgetvalue(result.get(), i, 1))},
            {"film_title",
                PQgetvalue(result.get(), i, 2)},
            {"hall_id", std::stoi(
                PQgetvalue(result.get(), i, 3))},
            {"hall_name",
                PQgetvalue(result.get(), i, 4)},
            {"starts_at",
                PQgetvalue(result.get(), i, 5)},
            {"base_price",
                PQgetvalue(result.get(), i, 6)},
            {"available_seats", std::stoi(
                PQgetvalue(result.get(), i, 7))},
            {"total_seats", std::stoi(
                PQgetvalue(result.get(), i, 8))}
        });
    }

    return sessions;
}

json CatalogRepository::getSeats(int sessionId) {
    auto result = database_.query(R"(
        SELECT
            p.id,
            p.row_number,
            p.seat_number,
            CASE
                WHEN ss.status = 'reserved'
                AND ss.reserved_until <= CURRENT_TIMESTAMP
                THEN 'available'
                ELSE ss.status
            END
        FROM cinema_dev.sessions s
        LEFT JOIN cinema_dev.session_seats ss
            ON ss.session_id = s.id
        LEFT JOIN cinema_dev.seats p
            ON p.id = ss.seat_id
            AND p.hall_id = s.hall_id
        WHERE s.id = $1::integer
        ORDER BY p.row_number, p.seat_number
    )", {std::to_string(sessionId)});

    if (PQntuples(result.get()) == 0) {
        return nullptr;
    }

    json seats = json::array();

    for (int i = 0; i < PQntuples(result.get()); ++i) {
        if (PQgetisnull(result.get(), i, 0)) {
            continue;
        }

        seats.push_back({
            {"id", std::stoi(
                PQgetvalue(result.get(), i, 0))},
            {"row_number", std::stoi(
                PQgetvalue(result.get(), i, 1))},
            {"seat_number", std::stoi(
                PQgetvalue(result.get(), i, 2))},
            {"status",
                PQgetvalue(result.get(), i, 3)}
        });
    }

    return seats;
}

}
