#pragma once

#include "application/ports/auth_security.hpp"
#include "infrastructure/security/crypto.hpp"

namespace infrastructure::security {

class SodiumAuthSecurity final
    : public application::ports::IAuthSecurity {

public:
    bool verifyPassword(
        const std::string& password,
        const std::string& hash
    ) override {
        return Crypto::verifyPassword(
            password,
            hash
        );
    }

    std::string generateToken() override {
        return Crypto::generateToken();
    }

    std::string hashToken(
        const std::string& token
    ) override {
        return Crypto::hashToken(token);
    }
};

}
