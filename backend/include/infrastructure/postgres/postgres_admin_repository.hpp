#pragma once

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "infrastructure/database.hpp"

namespace infrastructure::postgres {

class PostgresAdminRepository {
public:
    PostgresAdminRepository(
        Database& database,
        int actorId
    );

    nlohmann::json getHalls();

    nlohmann::json getHallSeats(int hallId);

    int saveFilm(
        std::optional<int> id,
        const std::string& title,
        const std::string& genre,
        int duration,
        int ageRating
    );

    int saveHall(
        std::optional<int> id,
        const std::string& name
    );

    int addSeat(
        int hallId,
        int row,
        int number,
        std::optional<std::string> seatType = std::nullopt
    );

    int updateSeat(int seatId, int row, int number,
                   const std::string& seatType);
    int deleteSeat(int seatId);
    int deleteHall(int hallId);

    int createSession(
        int filmId,
        int hallId,
        const std::string& startsAt,
        const std::string& price
    );

    int moveSession(
        int sessionId,
        const std::string& startsAt,
        const std::string& price
    );

    int deleteFilm(int filmId);

    int deleteSession(int sessionId);

    nlohmann::json getReports(
        const std::string& dateFrom,
        const std::string& dateTo,
        std::optional<int> hallId
    );

private:
    Database& database_;
    int actorId_;

    int readId(QueryResult result);
    nlohmann::json readJson(QueryResult result);
};

}
