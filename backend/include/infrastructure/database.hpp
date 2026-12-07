#pragma once

#include <memory>
#include <string>
#include <vector>
#include <libpq-fe.h>

namespace infrastructure {

using QueryResult =
    std::unique_ptr<PGresult, decltype(&PQclear)>;

class Database {
public:
    Database();

    QueryResult query(const std::string& sql);

    QueryResult query(
        const std::string& sql,
        const std::vector<std::string>& params
    );

private:
    std::unique_ptr<PGconn, decltype(&PQfinish)>
        connection_;

    QueryResult validateResult(PGresult* result);
};

}
