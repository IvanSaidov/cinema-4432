#include "infrastructure/database.hpp"

#include <stdexcept>

namespace infrastructure {

Database::Database()
    : connection_(
        PQconnectdb("service=cinema"),
        &PQfinish
    )
{
    if (!connection_) {
        throw std::runtime_error(
            "Cannot allocate PostgreSQL connection"
        );
    }

    if (PQstatus(connection_.get()) != CONNECTION_OK) {
        throw std::runtime_error(
            PQerrorMessage(connection_.get())
        );
    }

    if (PQsetClientEncoding(
            connection_.get(), "UTF8") != 0) {
        throw std::runtime_error(
            "Cannot set PostgreSQL client encoding"
        );
    }
}

QueryResult Database::validateResult(PGresult* raw) {
    QueryResult result(raw, &PQclear);

    if (!result) {
        throw std::runtime_error(
            PQerrorMessage(connection_.get())
        );
    }

    auto status = PQresultStatus(result.get());

    if (status != PGRES_TUPLES_OK &&
        status != PGRES_COMMAND_OK) {
        throw std::runtime_error(
            PQresultErrorMessage(result.get())
        );
    }

    return result;
}

QueryResult Database::query(const std::string& sql) {
    return validateResult(
        PQexec(connection_.get(), sql.c_str())
    );
}

QueryResult Database::query(
    const std::string& sql,
    const std::vector<std::string>& params
) {
    std::vector<const char*> values;

    values.reserve(params.size());

    for (const auto& param : params) {
        values.push_back(param.c_str());
    }

    return validateResult(
        PQexecParams(
            connection_.get(),
            sql.c_str(),
            static_cast<int>(values.size()),
            nullptr,
            values.data(),
            nullptr,
            nullptr,
            0
        )
    );
}

}
