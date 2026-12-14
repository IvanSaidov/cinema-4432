#pragma once

#include <variant>

#include "domain/order.hpp"

namespace domain {

enum class CancellationError {
    InvalidOrderId,
    OrderNotFound,
    OrderAlreadyPaid,
    ReservationExpired
};

using CancellationResult =
    std::variant<Order, CancellationError>;

}
