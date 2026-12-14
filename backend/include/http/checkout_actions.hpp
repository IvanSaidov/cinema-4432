#pragma once

#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

#include "http/request.hpp"
#include "domain/user.hpp"
#include "infrastructure/database.hpp"

namespace http {

class CheckoutActionError : public std::runtime_error {
public:
    int status;
    std::string code;

    CheckoutActionError(
        int status,
        const std::string& code,
        const std::string& message
    )
        : std::runtime_error(message),
          status(status),
          code(code)
    {
    }
};

bool isCheckoutAction(const std::string& action);

nlohmann::json executeCheckoutAction(
    const Request& request,
    const std::string& action,
    const domain::User& user,
    infrastructure::Database& database
);

}
