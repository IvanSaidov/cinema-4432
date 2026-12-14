#pragma once

#include "application/ports/auth_repository.hpp"
#include "infrastructure/database.hpp"

namespace infrastructure::postgres {

class PostgresAuthRepository final
    : public application::ports::IAuthRepository {

public:
    explicit PostgresAuthRepository(Database& database);

    std::optional<domain::AuthRecord>
    findByEmail(const std::string& email) override;

    void createSession(
        int userId,
        const std::string& tokenHash
    ) override;

    std::optional<domain::User>
    findSession(
        const std::string& tokenHash
    ) override;

    void revokeSession(
        const std::string& tokenHash
    ) override;

    int registerCustomer(
        const std::string& email,
        const std::string& passwordHash,
        const std::string& name
    );

private:
    Database& database_;
};

}
