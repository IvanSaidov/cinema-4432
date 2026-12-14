#pragma once

#include <ctime>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "domain/order.hpp"
#include "domain/payment.hpp"
#include "domain/ticket.hpp"
#include "domain/checkout.hpp"
#include "domain/refund.hpp"

namespace http {

inline std::string formatTime(
    domain::TimePoint time
) {
    const auto seconds =
        std::chrono::floor<std::chrono::seconds>(time);

    auto timestamp =
        std::chrono::system_clock::to_time_t(seconds);

    std::tm utc{};

    if (!gmtime_r(&timestamp, &utc)) {
        throw std::runtime_error(
            "Cannot format timestamp"
        );
    }

    char buffer[32];

    if (std::strftime(
            buffer,
            sizeof(buffer),
            "%Y-%m-%dT%H:%M:%SZ",
            &utc
        ) == 0) {
        throw std::runtime_error(
            "Cannot format timestamp"
        );
    }

    return buffer;
}

inline const char* toString(
    domain::OrderStatus status
) {
    using domain::OrderStatus;

    switch (status) {
        case OrderStatus::Reserved:
            return "reserved";

        case OrderStatus::Paid:
            return "paid";

        case OrderStatus::Cancelled:
            return "cancelled";

        case OrderStatus::Expired:
            return "expired";

        case OrderStatus::PartiallyRefunded:
            return "partially_refunded";

        case OrderStatus::Refunded:
            return "refunded";
    }

    throw std::runtime_error("Unknown order status");
}

inline const char* toString(
    domain::PaymentStatus status
) {
    switch (status) {
        case domain::PaymentStatus::Succeeded:
            return "succeeded";

        case domain::PaymentStatus::Failed:
            return "failed";
    }

    throw std::runtime_error("Unknown payment status");
}

inline const char* toString(
    domain::TicketStatus status
) {
    switch (status) {
        case domain::TicketStatus::Issued:
            return "issued";

        case domain::TicketStatus::Used:
            return "used";

        case domain::TicketStatus::Cancelled:
            return "cancelled";
    }

    throw std::runtime_error("Unknown ticket status");
}

inline nlohmann::json toJson(
    const domain::OrderItem& item
) {
    return {
        {"seat_id", item.seatId},
        {"price", item.price}
    };
}

inline nlohmann::json toJson(
    const domain::Order& order
) {
    auto items = nlohmann::json::array();

    for (const auto& item : order.items) {
        items.push_back(toJson(item));
    }

    return {
        {"id", order.id},
        {"session_id", order.sessionId},
        {"status", toString(order.status)},
        {"total_amount", order.totalAmount},
        {"created_at", formatTime(order.createdAt)},
        {"expires_at", formatTime(order.expiresAt)},
        {"items", items}
    };
}

inline nlohmann::json toJson(
    const domain::Payment& payment
) {
    return {
        {"id", payment.id},
        {"amount", payment.amount},
        {"status", toString(payment.status)}
    };
}

inline nlohmann::json toJson(
    const domain::Ticket& ticket
) {
    return {
        {"id", ticket.id},
        {"order_id", ticket.orderId},
        {"session_id", ticket.sessionId},
        {"seat_id", ticket.seatId},
        {"price", ticket.price},
        {"status", toString(ticket.status)},
        {"issued_at", formatTime(ticket.issuedAt)},
        {
            "used_at",
            ticket.usedAt
                ? nlohmann::json(formatTime(*ticket.usedAt))
                : nlohmann::json(nullptr)
        }
    };
}

inline nlohmann::json toJson(
    const domain::CheckoutReceipt& receipt
) {
    auto tickets = nlohmann::json::array();

    for (const auto& ticket : receipt.tickets) {
        tickets.push_back(toJson(ticket));
    }

    return {
        {"order_id", receipt.order.id},
        {"order_status", toString(receipt.order.status)},
        {"payment", toJson(receipt.payment)},
        {"tickets", tickets}
    };
}

inline nlohmann::json toJson(
    const domain::RefundReceipt& receipt
) {
    return {
        {"refund_id", receipt.refund.id},
        {"ticket_id", receipt.ticket.id},
        {"order_id", receipt.refund.orderId},
        {"amount", receipt.refund.amount},
        {"ticket_status", toString(receipt.ticket.status)},
        {"order_status", toString(receipt.orderStatus)}
    };
}

}
