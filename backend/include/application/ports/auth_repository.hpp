#pragma once

#include <optional>
#include <string>

#include "domain/user.hpp"

namespace application::ports {

class IAuthRepository {
public:
    virtual ~IAuthRepository() = default;

    virtual std::optional<domain::AuthRecord>
    findByEmail(
        const std::string& email
    ) = 0;

    virtual void createSession(
        int userId,
        const std::string& tokenHash
    ) = 0;

    virtual std::optional<domain::User>
    findSession(
        const std::string& tokenHash
    ) = 0;

    virtual void revokeSession(
        const std::string& tokenHash
    ) = 0;
};

}
