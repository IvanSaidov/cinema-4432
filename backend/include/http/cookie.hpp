#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "application/services/auth_service.hpp"

namespace http {

inline constexpr const char* SessionCookieName =
    "cinema_session";

inline std::string_view trimCookiePart(
    std::string_view value
) {
    while (
        !value.empty() &&
        (value.front() == ' ' || value.front() == '\t')
    ) {
        value.remove_prefix(1);
    }

    while (
        !value.empty() &&
        (value.back() == ' ' || value.back() == '\t')
    ) {
        value.remove_suffix(1);
    }

    return value;
}

inline std::optional<std::string> getSessionCookie(
    std::string_view header
) {
    std::optional<std::string> token;

    while (!header.empty()) {

        auto separator = header.find(';');

        auto part = trimCookiePart(
            header.substr(0, separator)
        );

        auto equals = part.find('=');

        if (equals != std::string_view::npos) {

            auto name =
                trimCookiePart(part.substr(0, equals));

            if (name == SessionCookieName) {

                if (token.has_value()) {
                    return std::nullopt;
                }

                token = std::string(
                    trimCookiePart(part.substr(equals + 1))
                );
            }
        }

        if (separator == std::string_view::npos) {
            break;
        }

        header.remove_prefix(separator + 1);
    }

    if (
        token.has_value() &&
        !application::services::AuthService::
            isValidToken(*token)
    ) {
        return std::nullopt;
    }

    return token;
}

inline std::string makeSessionCookie(
    const std::string& token,
    bool secure
) {
    if (
        !application::services::AuthService::
            isValidToken(token)
    ) {
        throw std::invalid_argument(
            "Invalid session token"
        );
    }

    return std::string(SessionCookieName) +
        "=" + token +
        "; Path=/cgi-bin/" +
        "; Max-Age=28800" +
        "; HttpOnly" +
        "; SameSite=Strict" +
        (secure ? "; Secure" : "");
}

inline std::string clearSessionCookie(
    bool secure
) {
    return std::string(SessionCookieName) +
        "=; Path=/cgi-bin/" +
        "; Max-Age=0" +
        "; HttpOnly" +
        "; SameSite=Strict" +
        (secure ? "; Secure" : "");
}

}
