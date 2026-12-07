#pragma once

#include <map>
#include <string>
#include <stdexcept>

namespace http {

using Params = std::map<std::string, std::string>;

class RequestError : public std::runtime_error {
public:
    int status;

    RequestError(int status, const std::string& message)
        : std::runtime_error(message), status(status) {}
};

struct Request {
    std::string method;
    Params params;

    static Request read();

    int requirePositiveInt(const std::string& name) const;
};

}
