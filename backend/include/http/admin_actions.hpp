#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include "http/request.hpp"
#include "domain/user.hpp"
#include "infrastructure/database.hpp"

namespace http {

bool isAdminAction(const std::string& action);

bool isAdminReadAction(const std::string& action);

nlohmann::json executeAdminAction(
    const Request& request,
    const std::string& action,
    const domain::User& user,
    infrastructure::Database& database
);

}
