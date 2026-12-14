#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

#include "application/services/auth_service.hpp"
#include "application/services/authorization.hpp"
#include "infrastructure/security/sodium_auth_security.hpp"
#include "http/cookie.hpp"

using namespace domain;
using namespace application::services;
using namespace infrastructure::security;

void check(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] " << message << '\n';
}

class FakeAuthRepository final
    : public application::ports::IAuthRepository {

public:
    User user{
        1,
        "Test customer",
        UserRole::Customer
    };

    std::string passwordHash =
        Crypto::hashPassword("test-password");

    std::string storedTokenHash;

    bool active = true;

    std::optional<AuthRecord> findByEmail(
        const std::string& email
    ) override {
        if (
            !active ||
            email != "customer@test.local"
        ) {
            return std::nullopt;
        }

        return AuthRecord{
            user,
            passwordHash
        };
    }

    void createSession(
        int userId,
        const std::string& tokenHash
    ) override {
        if (userId != user.id || !active) {
            throw std::runtime_error("Invalid user");
        }

        storedTokenHash = tokenHash;
    }

    std::optional<User> findSession(
        const std::string& tokenHash
    ) override {
        if (
            active &&
            !storedTokenHash.empty() &&
            tokenHash == storedTokenHash
        ) {
            return user;
        }

        return std::nullopt;
    }

    void revokeSession(
        const std::string& tokenHash
    ) override {
        if (tokenHash == storedTokenHash) {
            storedTokenHash.clear();
        }
    }
};

int main() {
    try {
        FakeAuthRepository repository;
        SodiumAuthSecurity security;

        AuthService auth(repository, security);

        check(
            !auth.login(
                "unknown@test.local",
                "test-password"
            ),
            "Unknown user rejected"
        );

        check(
            !auth.login(
                "customer@test.local",
                "wrong-password"
            ),
            "Incorrect password rejected"
        );

        auto session = auth.login(
            "customer@test.local",
            "test-password"
        );

        check(
            session.has_value(),
            "Successful login"
        );

        check(
            session->token.size() == 64,
            "Session token generated"
        );

        check(
            repository.storedTokenHash != session->token,
            "Only token hash stored"
        );

        check(
            auth.authenticate(session->token).has_value(),
            "Session authentication"
        );

        check(
            !auth.authenticate("invalid"),
            "Invalid session rejected"
        );

        auto cookie = http::makeSessionCookie(
            session->token,
            true
        );

        check(
            cookie.find("HttpOnly") != std::string::npos,
            "HttpOnly cookie"
        );

        check(
            cookie.find("SameSite=Strict") != std::string::npos,
            "SameSite cookie"
        );

        check(
            cookie.find("; Secure") != std::string::npos,
            "Secure cookie"
        );

        auto parsed = http::getSessionCookie(
            "other=value; cinema_session=" + session->token
        );

        check(
            parsed.has_value() &&
                *parsed == session->token,
            "Session cookie parsed"
        );

        check(
            !http::getSessionCookie(
                "cinema_session=" + session->token +
                "; cinema_session=" + session->token
            ),
            "Duplicate session cookies rejected"
        );

        check(
            Authorization::canBook(repository.user),
            "Customer can book"
        );

        check(
            !Authorization::canManageCatalog(
                repository.user
            ),
            "Customer cannot manage catalog"
        );

        repository.user.role = UserRole::Admin;

        auto updatedUser =
            auth.authenticate(session->token);

        check(
            updatedUser.has_value() &&
                Authorization::canManageCatalog(*updatedUser),
            "Current user role is loaded"
        );

        repository.active = false;

        check(
            !auth.authenticate(session->token),
            "Inactive user session rejected"
        );

        repository.active = true;

        auth.logout(session->token);

        check(
            !auth.authenticate(session->token),
            "Session revoked after logout"
        );

        check(
            http::clearSessionCookie(true).find(
                "Max-Age=0"
            ) != std::string::npos,
            "Logout cookie expires"
        );

        std::cout << "\nAll auth tests passed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr << "[FAIL] "
                  << error.what()
                  << '\n';

        return 1;
    }
}
