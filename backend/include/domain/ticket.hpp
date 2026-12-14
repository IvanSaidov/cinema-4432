#pragma once

#include <optional>
#include <string>

#include "domain/order.hpp"

namespace domain {

enum class TicketStatus {
    Issued,
    Used,
    Cancelled
};

struct Ticket {
    std::string id;
    std::string orderId;

    int sessionId;
    int seatId;

    Money price;

    TicketStatus status;

    TimePoint issuedAt;
    std::optional<TimePoint> usedAt;
};

}
