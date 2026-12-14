#pragma once

#include <string>

namespace application::ports {

class IAuthSecurity {
public:
    virtual ~IAuthSecurity() = default;

    virtual bool verifyPassword(
        const std::string& password,
        const std::string& hash
    ) = 0;

    virtual std::string generateToken() = 0;

    virtual std::string hashToken(
        const std::string& token
    ) = 0;
};

}
