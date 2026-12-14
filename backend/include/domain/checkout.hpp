#pragma once

#include <variant>
#include <vector>

#include "domain/order.hpp"
#include "domain/payment.hpp"
#include "domain/ticket.hpp"

namespace domain {

enum class CheckoutError {
    InvalidOrderId,
    InvalidPaymentId,
    InvalidAmount,
    OrderNotFound,
    OrderAlreadyPaid,
    OrderCancelled,
    ReservationExpired,
    SessionAlreadyStarted,
    AmountMismatch,
    PaymentConflict
};

struct CheckoutReceipt {
    Order order;
    Payment payment;

    std::vector<Ticket> tickets;
};

using CheckoutResult =
    std::variant<CheckoutReceipt, CheckoutError>;

}

