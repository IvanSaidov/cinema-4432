#include <iostream>
#include <stdexcept>
#include <string>

#include "infrastructure/security/crypto.hpp"

using infrastructure::security::Crypto;

void check(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] "
              << message
              << '\n';
}

int main() {
    try {
        const std::string password =
            "test-password-123";

        auto firstHash =
            Crypto::hashPassword(password);

        auto secondHash =
            Crypto::hashPassword(password);

        check(
            firstHash.rfind("$argon2id$", 0) == 0,
            "Argon2id algorithm used"
        );

        check(
            firstHash != password,
            "Password is not stored as plaintext"
        );

        check(
            firstHash != secondHash,
            "Random password salt"
        );

        check(
            Crypto::verifyPassword(
                password,
                firstHash
            ),
            "Correct password accepted"
        );

        check(
            Crypto::verifyPassword(
                password,
                secondHash
            ),
            "Second password hash verified"
        );

        check(
            !Crypto::verifyPassword(
                "wrong-password",
                firstHash
            ),
            "Incorrect password rejected"
        );

        check(
            !Crypto::verifyPassword(
                password,
                "invalid-hash"
            ),
            "Invalid password hash rejected"
        );

        auto token1 = Crypto::generateToken();
        auto token2 = Crypto::generateToken();

        check(
            token1.size() == 64,
            "256-bit token generated"
        );

        check(
            token1 != token2,
            "Random tokens are different"
        );

        auto tokenHash1 =
            Crypto::hashToken(token1);

        auto tokenHash2 =
            Crypto::hashToken(token2);

        check(
            tokenHash1.size() == 64,
            "SHA-256 token hash"
        );

        check(
            tokenHash1 != token1,
            "Raw token is not stored"
        );

        check(
            Crypto::hashToken(token1) ==
                tokenHash1,
            "Token hashing is deterministic"
        );

        check(
            tokenHash1 != tokenHash2,
            "Different tokens have different hashes"
        );

        std::cout
            << "\nAll crypto tests passed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr
            << "[FAIL] "
            << error.what()
            << '\n';

        return 1;
    }
}
