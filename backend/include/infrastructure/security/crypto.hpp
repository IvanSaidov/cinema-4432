#pragma once

#include <string>

namespace infrastructure::security {

class Crypto {
public:
    static void initialize();

    static std::string hashPassword(
        const std::string& password
    );

    static bool verifyPassword(
        const std::string& password,
        const std::string& hash
    );

    static std::string generateToken();

    static std::string hashToken(
        const std::string& token
    );
};

}
