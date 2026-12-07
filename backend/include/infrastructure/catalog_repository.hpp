#pragma once

#include <nlohmann/json.hpp>

#include "infrastructure/database.hpp"

namespace infrastructure {

class CatalogRepository {
public:
    explicit CatalogRepository(Database& database);

    nlohmann::json getMovies();

    nlohmann::json getSessions();

    nlohmann::json getSeats(int sessionId);

private:
    Database& database_;
};

}
