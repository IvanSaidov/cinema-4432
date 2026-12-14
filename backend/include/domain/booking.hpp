#pragma once

#include <cstddef>
#include <variant>
#include <vector>

#include "domain/order.hpp"

namespace domain {

inline constexpr std::size_t MaxSeatsPerOrder = 10;

struct BookingRequest {
    int sessionId;
    std::vector<int> seatIds;
};

enum class BookingError {
    InvalidSessionId,
    EmptySeatSelection,
    TooManySeats,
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
