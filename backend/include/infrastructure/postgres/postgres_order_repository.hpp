#pragma once

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "infrastructure/database.hpp"

namespace infrastructure::postgres {

class PostgresOrderRepository {
public:
    PostgresOrderRepository(
        Database& database,
        int actorId
    );

    std::optional<nlohmann::json> getOrder(
        const std::string& orderId
    );

    std::string cancelOrder(
        const std::string& orderId
    );

private:
    Database& database_;
    int actorId_;
};

}
