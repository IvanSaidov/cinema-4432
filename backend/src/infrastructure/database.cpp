#include "infrastructure/database.hpp"

namespace infrastructure {

Database::Database()
    : connection_(
        PQconnectdb("service=cinema"),
        &PQfinish
    )
{
    if (!connection_) {
        throw DatabaseError(
            "Cannot allocate PostgreSQL connection",
            ""
        );
    }

    if (
        PQstatus(connection_.get()) != CONNECTION_OK
    ) {
        throw DatabaseError(
            PQerrorMessage(connection_.get()),
            ""
        );
    }

    if (
        PQsetClientEncoding(
            connection_.get(),
            "UTF8"
        ) != 0
    ) {
        throw DatabaseError(
            "Cannot set PostgreSQL client encoding",
            ""
        );
    }
}

QueryResult Database::validateResult(
    PGresult* raw
) {
    QueryResult result(raw, &PQclear);

    if (!result) {
        throw DatabaseError(
            PQerrorMessage(connection_.get()),
            ""
        );
    }

    auto status = PQresultStatus(result.get());

    if (
        status != PGRES_TUPLES_OK &&
        status != PGRES_COMMAND_OK
    ) {
        const char* sqlState =
            PQresultErrorField(
                result.get(),
                PG_DIAG_SQLSTATE
            );

        throw DatabaseError(
            PQresultErrorMessage(result.get()),
            sqlState ? sqlState : ""
        );
    }

    return result;
}

QueryResult Database::query(
    const std::string& sql
) {
    return validateResult(
        PQexec(
            connection_.get(),
            sql.c_str()
        )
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
