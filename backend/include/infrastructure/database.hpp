#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <libpq-fe.h>

namespace infrastructure {

class DatabaseError : public std::runtime_error {
public:
    DatabaseError(
        const std::string& message,
        const std::string& sqlState
    )
        : std::runtime_error(message),
          sqlState_(sqlState)
    {
    }

    const std::string& sqlState() const noexcept {
        return sqlState_;
    }

private:
    std::string sqlState_;
};

using QueryResult =
    std::unique_ptr<PGresult, decltype(&PQclear)>;

class Database {
public:
    Database();

    QueryResult query(
        const std::string& sql
    );

    QueryResult query(
        const std::string& sql,
        const std::vector<std::string>& params
    );

private:
    std::unique_ptr<PGconn, decltype(&PQfinish)>
        connection_;

    QueryResult validateResult(
        PGresult* result
    );
};

}
