#pragma once

#include <algorithm>
#include <optional>

#include "application/ports/auth_repository.hpp"
#include "application/ports/auth_security.hpp"

namespace application::services {

class AuthService {
public:
    AuthService(
        ports::IAuthRepository& repository,
        ports::IAuthSecurity& security
    )
        : repository_(repository),
          security_(security)
    {
    }

    std::optional<domain::AuthSession> login(
        const std::string& email,
        const std::string& password
    ) {
        if (
            email.empty() ||
            email.size() > 254 ||
            password.empty() ||
            password.size() > 1024
        ) {
            return std::nullopt;
        }

        auto record =
            repository_.findByEmail(email);

        if (!record.has_value()) {
            return std::nullopt;
        }

        if (!security_.verifyPassword(
                password,
                record->passwordHash
            )) {
            return std::nullopt;
        }

        auto token = security_.generateToken();

        repository_.createSession(
            record->user.id,
            security_.hashToken(token)
        );

        return domain::AuthSession{
            record->user,
            token
        };
    }

    std::optional<domain::User> authenticate(
        const std::string& token
    ) {
        if (!isValidToken(token)) {
            return std::nullopt;
        }

        return repository_.findSession(
            security_.hashToken(token)
        );
    }

    void logout(
        const std::string& token
    ) {
        if (!isValidToken(token)) {
            return;
        }

        repository_.revokeSession(
            security_.hashToken(token)
        );
    }

    static bool isValidToken(
        const std::string& token
    ) {
        if (token.size() != 64) {
            return false;
        }

        return std::all_of(
            token.begin(),
            token.end(),
            [](char c) {
                return
                    (c >= '0' && c <= '9') ||
                    (c >= 'a' && c <= 'f');
            }
        );
    }

private:
    ports::IAuthRepository& repository_;
    ports::IAuthSecurity& security_;
};

}
