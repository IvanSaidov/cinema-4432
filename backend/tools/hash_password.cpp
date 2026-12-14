#include <iostream>
#include <string>
#include <exception>

#include "infrastructure/security/crypto.hpp"

int main() {
    try {
        std::string password;

        if (!std::getline(std::cin, password) ||
            password.size() < 8 ||
            password.size() > 1024) {

            std::cerr << "Invalid password length\n";
            return 1;
        }

        std::cout
            << infrastructure::security::Crypto::
                hashPassword(password)
            << '\n';

        return 0;

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
