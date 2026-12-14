#include "infrastructure/postgres/postgres_catalog_repository.hpp"

#include <stdexcept>
#include <string>

namespace infrastructure::postgres {

namespace {

std::string getString(
    PGresult* result,
    int row,
    int column
) {
    return PQgetvalue(result, row, column);
}

int getInt(
    PGresult* result,
    int row,
    int column
) {
    return std::stoi(
        getString(result, row, column)
    );
}

domain::SeatStatus parseSeatStatus(
    const std::string& value
) {
    if (value == "available") {
        return domain::SeatStatus::Available;
    }

    if (value == "reserved") {
        return domain::SeatStatus::Reserved;
    }

    if (value == "sold") {
        return domain::SeatStatus::Sold;
    }

    throw std::runtime_error(
        "Unknown seat status: " + value
    );
}

}

PostgresCatalogRepository::PostgresCatalogRepository(
    Database& database
)
    : database_(database)
{
}

std::vector<domain::Film>
PostgresCatalogRepository::getMovies() {

    auto result = database_.query(R"SQL(
        SELECT
            id,
            title,
            genre,
            duration_minutes,
            age_rating
        FROM cinema_dev.films
        ORDER BY id
    )SQL");

    std::vector<domain::Film> movies;

    for (int row = 0;
         row < PQntuples(result.get());
         ++row) {

        movies.push_back(domain::Film{
            getInt(result.get(), row, 0),
            getString(result.get(), row, 1),
            getString(result.get(), row, 2),
            getInt(result.get(), row, 3),
            getInt(result.get(), row, 4)
        });
    }

    return movies;
}

std::vector<domain::Session>
PostgresCatalogRepository::getSessions() {

    auto result = database_.query(R"SQL(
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
                    AND ss.reserved_until
                        <= CURRENT_TIMESTAMP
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

        GROUP BY
            s.id,
            f.id,
            h.id

        ORDER BY
            s.starts_at,
            s.id
    )SQL");

    std::vector<domain::Session> sessions;

    for (int row = 0;
         row < PQntuples(result.get());
         ++row) {

        sessions.push_back(domain::Session{
            getInt(result.get(), row, 0),
            getInt(result.get(), row, 1),
            getString(result.get(), row, 2),
            getInt(result.get(), row, 3),
            getString(result.get(), row, 4),
            getString(result.get(), row, 5),
            getString(result.get(), row, 6),
            getInt(result.get(), row, 7),
            getInt(result.get(), row, 8)
        });
    }

    return sessions;
}

std::optional<std::vector<domain::Seat>>
PostgresCatalogRepository::getSeats(
    int sessionId
) {

    auto result = database_.query(
        R"SQL(
            SELECT
                p.id,
                p.row_number,
                p.seat_number,

                CASE
                    WHEN ss.status = 'reserved'
                        AND ss.reserved_until
                            <= CURRENT_TIMESTAMP
                    THEN 'available'

                    ELSE ss.status
                END,
                COALESCE(to_jsonb(p)->>'seat_type', 'standard')

            FROM cinema_dev.sessions s

            LEFT JOIN cinema_dev.session_seats ss
                ON ss.session_id = s.id

            LEFT JOIN cinema_dev.seats p
                ON p.id = ss.seat_id

            WHERE s.id = $1::integer

            ORDER BY
                p.row_number,
                p.seat_number
        )SQL",
        {std::to_string(sessionId)}
    );

    if (PQntuples(result.get()) == 0) {
        return std::nullopt;
    }

    std::vector<domain::Seat> seats;

    for (int row = 0;
         row < PQntuples(result.get());
         ++row) {

        if (PQgetisnull(result.get(), row, 0)) {
            continue;
        }

        seats.push_back(domain::Seat{
            getInt(result.get(), row, 0),
            getInt(result.get(), row, 1),
            getInt(result.get(), row, 2),

            parseSeatStatus(
                getString(result.get(), row, 3)
            ),
            getString(result.get(), row, 4)
        });
    }

    return seats;
}

}
