#pragma once

#include <string>

namespace domain {

enum class UserRole {
    Customer,
    Cashier,
    Controller,
    Admin
};

struct User {
    int id;
    std::string name;
    UserRole role;
};

struct AuthRecord {
    User user;
    std::string passwordHash;
};

struct AuthSession {
    User user;
    std::string token;
};

}
