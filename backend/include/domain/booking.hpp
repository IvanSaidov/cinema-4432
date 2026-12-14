#pragma once

#include <variant>
#include <vector>

#include "domain/order.hpp"

namespace domain {

struct BookingRequest {
    int sessionId;
    std::vector<int> seatIds;
};

enum class BookingError {
    InvalidSessionId,
    EmptySeatSelection,
    InvalidSeatId,
    DuplicateSeat,
    SessionNotFound,
    SessionAlreadyStarted,
    SeatNotFound,
    SeatUnavailable
};

using BookingResult =
    std::variant<Order, BookingError>;

}
