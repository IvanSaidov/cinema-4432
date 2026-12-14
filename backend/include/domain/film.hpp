#pragma once

#include <string>

namespace domain {

struct Film {
    int id;
    std::string title;
    std::string genre;
    int durationMinutes;
    int ageRating;
};

}
