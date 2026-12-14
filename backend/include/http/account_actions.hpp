#pragma once

#include <string>

#include "http/request.hpp"

namespace http {

bool handleAccountAction(
    const Request& request,
    const std::string& action
);

}
