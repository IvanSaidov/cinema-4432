#include "infrastructure/memory/in_memory_booking_repository.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace infrastructure::memory {

domain::CheckoutResult
InMemoryBookingRepository::confirmPayment(
    const domain::PaymentConfirmation& confirmation
) {
    using namespace domain;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto now = clock_();

    // Check whether this payment was already processed.

    for (const auto& receipt : receipts_) {

        const auto& payment = receipt.payment;

        if (
            payment.providerPaymentId !=
            confirmation.providerPaymentId
        ) {
            continue;
        }

        bool samePayment =
            payment.orderId == confirmation.orderId &&
            payment.amount == confirmation.amount &&
            payment.status == confirmation.status;

        if (!samePayment) {
            return CheckoutError::PaymentConflict;
        }

        return receipt;
    }

    // Find the requested order.

    auto order = std::find_if(
        orders_.begin(),
        orders_.end(),
        [&confirmation](const Order& item) {
            return item.id == confirmation.orderId;
        }
    );

    if (order == orders_.end()) {
        return CheckoutError::OrderNotFound;
    }

    // Check the order status.

    switch (order->status) {

        case OrderStatus::Paid:
        case OrderStatus::PartiallyRefunded:
        case OrderStatus::Refunded:
            return CheckoutError::OrderAlreadyPaid;

        case OrderStatus::Cancelled:
            return CheckoutError::OrderCancelled;

        case OrderStatus::Expired:
            return CheckoutError::ReservationExpired;

        case OrderStatus::Reserved:
            break;
    }

    // Check the reservation expiration.

    if (order->expiresAt <= now) {
        return CheckoutError::ReservationExpired;
    }

    // Check the session.

    auto session = std::find_if(
        sessions_.begin(),
        sessions_.end(),
        [&order](const BookingSession& item) {
            return item.id == order->sessionId;
        }
    );

    if (
        session == sessions_.end() ||
        session->startsAt <= now
    ) {
        return CheckoutError::SessionAlreadyStarted;
    }

    // Check the payment amount.

    if (confirmation.amount != order->totalAmount) {
        return CheckoutError::AmountMismatch;
    }

    // Prepare payment information.

    Payment payment{};

    payment.id =
        "test-payment-" +
        std::to_string(receipts_.size() + 1);

    payment.orderId = order->id;

    payment.providerPaymentId =
        confirmation.providerPaymentId;

    payment.amount = confirmation.amount;

    payment.status = confirmation.status;

    payment.createdAt = now;

    // Prepare the result without modifying stored data.

    CheckoutReceipt receipt{
        *order,
        payment,
        {}
    };

    // Successful payment issues one ticket per seat.

    if (
        confirmation.status ==
        PaymentStatus::Succeeded
    ) {

        receipt.order.status = OrderStatus::Paid;

        for (const auto& item : order->items) {

            Ticket ticket{};

            ticket.id =
                "test-ticket-" +
                order->id +
                "-" +
                std::to_string(item.seatId);

            ticket.orderId = order->id;

            ticket.sessionId = order->sessionId;

            ticket.seatId = item.seatId;

            ticket.price = item.price;

            ticket.status = TicketStatus::Issued;

            ticket.issuedAt = now;

            ticket.usedAt = std::nullopt;

            receipt.tickets.push_back(
                std::move(ticket)
            );
        }
    }

    auto updatedTickets = tickets_;

    updatedTickets.insert(
        updatedTickets.end(),
        receipt.tickets.begin(),
        receipt.tickets.end()
    );

    receipts_.push_back(receipt);

    tickets_.swap(updatedTickets);

    order->status = receipt.order.status;

    return CheckoutResult{
        std::move(receipt)
    };
}

}
