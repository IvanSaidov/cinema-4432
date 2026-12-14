#pragma once

#include <string>

namespace domain {

struct Session {
    int id;

    int filmId;
    std::string filmTitle;

    int hallId;
    std::string hallName;

    std::string startsAt;
    std::string basePrice;

    int availableSeats;
    int totalSeats;
};

}
