#include "infrastructure/postgres/postgres_auth_repository.hpp"

#include <stdexcept>

namespace infrastructure::postgres {

namespace {

domain::UserRole parseRole(const std::string& value) {
    using domain::UserRole;

    if (value == "customer") return UserRole::Customer;
    if (value == "cashier") return UserRole::Cashier;
    if (value == "controller") return UserRole::Controller;
    if (value == "admin") return UserRole::Admin;

    throw std::runtime_error("Unknown user role");
}

std::string value(PGresult* result, int column) {
    if (PQgetisnull(result, 0, column)) {
        throw std::runtime_error("Unexpected NULL");
    }

    return PQgetvalue(result, 0, column);
}

}

PostgresAuthRepository::PostgresAuthRepository(
    Database& database
)
    : database_(database)
{
}

std::optional<domain::AuthRecord>
PostgresAuthRepository::findByEmail(
    const std::string& email
) {
    auto result = database_.query(
        R"SQL(
            SELECT id, password_hash, role, display_name
            FROM cinema.auth_record($1::text)
        )SQL",
        {email}
    );

    if (PQntuples(result.get()) == 0) {
        return std::nullopt;
    }

    return domain::AuthRecord{
        {
            std::stoi(value(result.get(), 0)),
            value(result.get(), 3),
            parseRole(value(result.get(), 2))
        },
        value(result.get(), 1)
    };
}

void PostgresAuthRepository::createSession(
    int userId,
    const std::string& tokenHash
) {
    database_.query(
        R"SQL(
            SELECT cinema.create_auth_session(
                $1::integer,
                $2::text
            )
        )SQL",
        {
            std::to_string(userId),
            tokenHash
        }
    );
}

std::optional<domain::User>
PostgresAuthRepository::findSession(
    const std::string& tokenHash
) {
    auto result = database_.query(
        R"SQL(
            SELECT user_id, display_name, role
            FROM cinema.get_auth_session($1::text)
        )SQL",
        {tokenHash}
    );

    if (PQntuples(result.get()) == 0) {
        return std::nullopt;
    }

    return domain::User{
        std::stoi(value(result.get(), 0)),
        value(result.get(), 1),
        parseRole(value(result.get(), 2))
    };
}

void PostgresAuthRepository::revokeSession(
    const std::string& tokenHash
) {
    database_.query(
        "SELECT cinema.revoke_auth_session($1::text)",
        {tokenHash}
    );
}

int PostgresAuthRepository::registerCustomer(
    const std::string& email,
    const std::string& passwordHash,
    const std::string& name
) {
    auto result = database_.query(
        R"SQL(
            SELECT cinema.register_customer(
                $1::text,
                $2::text,
                $3::text
            )
        )SQL",
        {email, passwordHash, name}
    );

    if (PQntuples(result.get()) != 1) {
        throw std::runtime_error(
            "Unexpected registration result"
        );
    }

    return std::stoi(value(result.get(), 0));
}

}
