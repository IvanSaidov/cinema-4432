#pragma once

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
};

}
