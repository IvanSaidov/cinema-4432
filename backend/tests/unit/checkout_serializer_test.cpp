#include <chrono>
#include <iostream>
#include <stdexcept>

#include "http/checkout_serializer.hpp"

using namespace domain;
using namespace std::chrono_literals;

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] " << message << '\n';
}

int main() {
    try {
        auto now = TimePoint{};

        Order order{
            "order-1",
            1,
            {{4, 55000}, {5, 55000}},
            OrderStatus::Reserved,
            110000,
            now,
            now + 15min
        };

        auto json = http::toJson(order);

        check(
            json.at("id") == "order-1",
            "Order identifier"
        );

        check(
            json.at("status") == "reserved",
            "Reserved status"
        );

        check(
            json.at("total_amount") == 110000,
            "Amount in kopecks"
        );

        check(
            json.at("items").size() == 2,
            "Multiple order items"
        );

        check(
            json.at("items").at(0).at("price") == 55000,
            "Item price"
        );

        check(
            json.at("expires_at") ==
                "1970-01-01T00:15:00Z",
            "UTC expiration timestamp"
        );

        order.status = OrderStatus::Paid;

        Payment payment{
            "payment-1",
            order.id,
            "attempt-1",
            order.totalAmount,
            PaymentStatus::Succeeded,
            now
        };

        Ticket ticket{
            "ticket-1",
            order.id,
            1,
            4,
            55000,
            TicketStatus::Issued,
            now,
            std::nullopt
        };

        Ticket secondTicket = ticket;
        secondTicket.id = "ticket-2";
        secondTicket.seatId = 5;

        CheckoutReceipt receipt{
            order,
            payment,
            {ticket, secondTicket}
        };

        auto checkout = http::toJson(receipt);

        check(
            checkout.at("order_status") == "paid",
            "Paid order status"
        );

        check(
            checkout.at("payment").at("status") ==
                "succeeded",
            "Payment status"
        );

        check(
            checkout.at("tickets").size() == 2,
            "Ticket serialization"
        );

        check(
            checkout.at("tickets").at(0)
                .at("used_at").is_null(),
            "Unused ticket timestamp"
        );

        check(
            http::toString(
                OrderStatus::PartiallyRefunded
            ) == std::string("partially_refunded"),
            "Partial refund status"
        );

        ticket.status = TicketStatus::Used;
        ticket.usedAt = now + 1h;

        check(
            http::toJson(ticket).at("used_at") ==
                "1970-01-01T01:00:00Z",
            "Used ticket timestamp"
        );

        std::cout << "\nAll serializer tests passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
