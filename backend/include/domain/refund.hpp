#pragma once

#include <string>
#include <variant>

#include "domain/order.hpp"
#include "domain/ticket.hpp"

namespace domain {

struct Refund {
    std::string id;
    std::string ticketId;
    std::string orderId;

    Money amount;
    TimePoint createdAt;
};

struct RefundReceipt {
    Refund refund;
    Ticket ticket;
    OrderStatus orderStatus;
};

enum class RefundError {
    InvalidTicketId,
    TicketNotFound,
    TicketAlreadyUsed,
    TicketCancelled,
    SessionAlreadyStarted
};

using RefundResult =
    std::variant<RefundReceipt, RefundError>;

}
