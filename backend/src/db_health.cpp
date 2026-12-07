#include <iostream>
#include <stdexcept>
#include <nlohmann/json.hpp>

#include "infrastructure/database.hpp"

using json = nlohmann::json;

int main() {
    try {
        infrastructure::Database database;

        auto result = database.query(
            "SELECT current_database(), "
            "current_user, version()"
        );

        if (PQntuples(result.get()) != 1) {
            throw std::runtime_error(
                "Unexpected query result"
            );
        }

        json response = {
            {"success", true},
            {"status", "connected"},
            {"database",
                PQgetvalue(result.get(), 0, 0)},
            {"user",
                PQgetvalue(result.get(), 0, 1)},
            {"version",
                PQgetvalue(result.get(), 0, 2)},
            {"message",
                "Подключение к PostgreSQL успешно"}
        };

        std::cout
            << "Status: 200 OK\r\n"
            << "Content-Type: application/json; "
               "charset=UTF-8\r\n"
            << "Cache-Control: no-store\r\n"
            << "\r\n"
            << response.dump(4)
            << "\n";

    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";

        json response = {
            {"success", false},
            {"status", "disconnected"},
            {"error", "Database connection failed"}
        };

        std::cout
            << "Status: 503 Service Unavailable\r\n"
            << "Content-Type: application/json; "
               "charset=UTF-8\r\n"
            << "Cache-Control: no-store\r\n"
            << "\r\n"
            << response.dump(4)
            << "\n";
    }

    return 0;
}
