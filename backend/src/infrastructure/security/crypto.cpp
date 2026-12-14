#include "infrastructure/security/crypto.hpp"

#include <sodium.h>

#include <stdexcept>

namespace infrastructure::security {

void Crypto::initialize() {
    if (sodium_init() < 0) {
        throw std::runtime_error(
            "Cannot initialize libsodium"
        );
    }
}

std::string Crypto::hashPassword(
    const std::string& password
) {
    initialize();

    if (password.empty() || password.size() > 1024) {
        throw std::invalid_argument(
            "Invalid password length"
        );
    }

    char hash[crypto_pwhash_STRBYTES];

    int result = crypto_pwhash_str_alg(
        hash,
        password.data(),
        password.size(),
        crypto_pwhash_OPSLIMIT_INTERACTIVE,
        crypto_pwhash_MEMLIMIT_INTERACTIVE,
        crypto_pwhash_ALG_ARGON2ID13
    );

    if (result != 0) {
        throw std::runtime_error(
            "Password hashing failed"
        );
    }

    return std::string(hash);
}

bool Crypto::verifyPassword(
    const std::string& password,
    const std::string& hash
) {
    initialize();

    if (
        password.empty() ||
        password.size() > 1024 ||
        hash.empty() ||
        hash.size() >= crypto_pwhash_STRBYTES ||
        hash.find('\0') != std::string::npos
    ) {
        return false;
    }

    return crypto_pwhash_str_verify(
        hash.c_str(),
        password.data(),
        password.size()
    ) == 0;
}

std::string Crypto::generateToken() {
    initialize();

    unsigned char bytes[32];

    randombytes_buf(
        bytes,
        sizeof(bytes)
    );

    char encoded[65];

    sodium_bin2hex(
        encoded,
        sizeof(encoded),
        bytes,
        sizeof(bytes)
    );

    return std::string(encoded);
}

std::string Crypto::hashToken(
    const std::string& token
) {
    initialize();

    unsigned char hash[crypto_hash_sha256_BYTES];

    crypto_hash_sha256(
        hash,
        reinterpret_cast<const unsigned char*>(
            token.data()
        ),
        token.size()
    );

    char encoded[
        crypto_hash_sha256_BYTES * 2 + 1
    ];

    sodium_bin2hex(
        encoded,
        sizeof(encoded),
        hash,
        sizeof(hash)
    );

    return std::string(encoded);
}

}
