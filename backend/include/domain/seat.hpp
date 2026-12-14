#pragma once

#include <string>

namespace domain {

enum class SeatStatus {
    Available,
    Reserved,
    Sold
};

struct Seat {
    int id;
    int rowNumber;
    int seatNumber;
    SeatStatus status;
    std::string seatType = "standard";
};

}
