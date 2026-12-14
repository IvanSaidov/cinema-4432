#include "infrastructure/postgres/postgres_admin_repository.hpp"

#include <stdexcept>

namespace infrastructure::postgres {

namespace {

std::string optionalId(std::optional<int> id) {
    return id ? std::to_string(*id) : "";
}

}

PostgresAdminRepository::PostgresAdminRepository(
    Database& database,
    int actorId
)
    : database_(database),
      actorId_(actorId)
{
    if (actorId_ <= 0) {
        throw std::invalid_argument("Invalid actor");
    }
}

int PostgresAdminRepository::readId(
    QueryResult result
) {
    if (
        PQntuples(result.get()) != 1 ||
        PQgetisnull(result.get(), 0, 0)
    ) {
        throw std::runtime_error(
            "Unexpected database result"
        );
    }

    return std::stoi(
        PQgetvalue(result.get(), 0, 0)
    );
}

nlohmann::json PostgresAdminRepository::readJson(
    QueryResult result
) {
    if (
        PQntuples(result.get()) != 1 ||
        PQgetisnull(result.get(), 0, 0)
    ) {
        throw std::runtime_error(
            "Unexpected database result"
        );
    }

    return nlohmann::json::parse(
        PQgetvalue(result.get(), 0, 0)
    );
}

nlohmann::json PostgresAdminRepository::getHalls() {
    return readJson(database_.query(R"SQL(
        SELECT COALESCE(
            jsonb_agg(
                jsonb_build_object(
                    'id', id,
                    'name', name
                )
                ORDER BY id
            ),
            '[]'::jsonb
        )
        FROM cinema_dev.halls
    )SQL"));
}

nlohmann::json PostgresAdminRepository::getHallSeats(
    int hallId
) {
    return readJson(database_.query(
        R"SQL(
            SELECT COALESCE(
                jsonb_agg(
                    jsonb_build_object(
                        'id', id,
                        'hall_id', hall_id,
                        'row_number', row_number,
                        'seat_number', seat_number,
                        'seat_type', COALESCE(to_jsonb(seats)->>'seat_type', 'standard')
                    )
                    ORDER BY row_number, seat_number
                ),
                '[]'::jsonb
            )
            FROM cinema_dev.seats
            WHERE hall_id = $1::integer
        )SQL",
        {std::to_string(hallId)}
    ));
}

int PostgresAdminRepository::saveFilm(
    std::optional<int> id,
    const std::string& title,
    const std::string& genre,
    int duration,
    int ageRating
) {
    return readId(database_.query(
        R"SQL(
            SELECT cinema.save_film(
                $1::integer,
                NULLIF($2, '')::integer,
                $3::text,
                $4::text,
                $5::integer,
                $6::integer
            )
        )SQL",
        {
            std::to_string(actorId_),
            optionalId(id),
            title,
            genre,
            std::to_string(duration),
            std::to_string(ageRating)
        }
    ));
}

int PostgresAdminRepository::saveHall(
    std::optional<int> id,
    const std::string& name
) {
    return readId(database_.query(
        R"SQL(
            SELECT cinema.save_hall(
                $1::integer,
                NULLIF($2, '')::integer,
                $3::text
            )
        )SQL",
        {
            std::to_string(actorId_),
            optionalId(id),
            name
        }
    ));
}

int PostgresAdminRepository::addSeat(
    int hallId,
    int row,
    int number,
    std::optional<std::string> seatType
) {
    if (seatType) {
        return readId(database_.query(
            "SELECT cinema.add_seat($1::integer,$2::integer,$3::integer,$4::integer,$5::text)",
            {std::to_string(actorId_), std::to_string(hallId),
             std::to_string(row), std::to_string(number), *seatType}
        ));
    }
    return readId(database_.query(
        R"SQL(
            SELECT cinema.add_seat(
                $1::integer,
                $2::integer,
                $3::integer,
                $4::integer
            )
        )SQL",
        {
            std::to_string(actorId_),
            std::to_string(hallId),
            std::to_string(row),
            std::to_string(number)
        }
    ));
}

int PostgresAdminRepository::createSession(
    int filmId,
    int hallId,
    const std::string& startsAt,
    const std::string& price
) {
    return readId(database_.query(
        R"SQL(
            SELECT cinema.create_session(
                $1::integer,
                $2::integer,
                $3::integer,
                $4::timestamptz,
                $5::numeric
            )
        )SQL",
        {
            std::to_string(actorId_),
            std::to_string(filmId),
            std::to_string(hallId),
            startsAt,
            price
        }
    ));
}

int PostgresAdminRepository::moveSession(
    int sessionId,
    const std::string& startsAt,
    const std::string& price
) {
    return readId(database_.query(
        R"SQL(
            SELECT cinema.move_session(
                $1::integer,
                $2::integer,
                $3::timestamptz,
                $4::numeric
            )
        )SQL",
        {
            std::to_string(actorId_),
            std::to_string(sessionId),
            startsAt,
            price
        }
    ));
}

int PostgresAdminRepository::updateSeat(int seatId, int row, int number,
                                       const std::string& seatType) {
    return readId(database_.query(
        "SELECT cinema.update_seat($1::integer,$2::integer,$3::integer,$4::integer,$5::text)",
        {std::to_string(actorId_), std::to_string(seatId),
         std::to_string(row), std::to_string(number), seatType}
    ));
}

int PostgresAdminRepository::deleteSeat(int seatId) {
    return readId(database_.query(
        "SELECT cinema.delete_seat($1::integer,$2::integer)",
        {std::to_string(actorId_), std::to_string(seatId)}
    ));
}

int PostgresAdminRepository::deleteHall(int hallId) {
    return readId(database_.query(
        "SELECT cinema.delete_hall($1::integer,$2::integer)",
        {std::to_string(actorId_), std::to_string(hallId)}
    ));
}

int PostgresAdminRepository::deleteFilm(int filmId) {
    return readId(database_.query(
        "SELECT cinema.delete_film($1::integer, $2::integer)",
        {
            std::to_string(actorId_),
            std::to_string(filmId)
        }
    ));
}

int PostgresAdminRepository::deleteSession(int sessionId) {
    return readId(database_.query(
        "SELECT cinema.delete_session($1::integer, $2::integer)",
        {
            std::to_string(actorId_),
            std::to_string(sessionId)
        }
    ));
}

nlohmann::json PostgresAdminRepository::getReports(
    const std::string& dateFrom,
    const std::string& dateTo,
    std::optional<int> hallId
) {
    return readJson(database_.query(
        R"SQL(
            SELECT cinema.get_reports(
                $1::integer,
                $2::date,
                $3::date,
                NULLIF($4, '')::integer
            )::text
        )SQL",
        {
            std::to_string(actorId_),
            dateFrom,
            dateTo,
            optionalId(hallId)
        }
    ));
}

}
