#pragma once

#include <string_view>

namespace http {

inline bool isValidUuid(std::string_view value) {
    if (value.size() != 36) {
        return false;
    }

    for (std::size_t i = 0; i < value.size(); ++i) {
        char c = value[i];

        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != '-') {
                return false;
            }

            continue;
        }

        bool hex =
            (c >= '0' && c <= '9') ||
            (c >= 'a' && c <= 'f') ||
            (c >= 'A' && c <= 'F');

        if (!hex) {
            return false;
        }
    }

    return true;
}

}
