#pragma once

#include "domain/user.hpp"

namespace application::services {

class Authorization {
public:
    static bool canBook(
        const domain::User& user
    ) {
        return
            user.role == domain::UserRole::Customer ||
            user.role == domain::UserRole::Cashier;
    }

    static bool canValidateTicket(
        const domain::User& user
    ) {
        return
            user.role == domain::UserRole::Controller;
    }

    static bool canManageCatalog(
        const domain::User& user
    ) {
        return
            user.role == domain::UserRole::Admin;
    }

    static bool canViewReports(
        const domain::User& user
    ) {
        return
            user.role == domain::UserRole::Admin;
    }
};

}
