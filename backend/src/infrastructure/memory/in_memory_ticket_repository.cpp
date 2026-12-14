#include "infrastructure/memory/in_memory_booking_repository.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace infrastructure::memory {

domain::RefundResult
InMemoryBookingRepository::refundTicket(
    const std::string& ticketId
) {
    using namespace domain;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto now = clock_();

    if (ticketId.empty()) {
        return RefundError::InvalidTicketId;
    }

    // Idempotency.

    for (const auto& receipt : refunds_) {

        if (receipt.refund.ticketId == ticketId) {
            return receipt;
        }
    }

    // Find ticket.

    auto ticket = std::find_if(
        tickets_.begin(),
        tickets_.end(),
        [&ticketId](const Ticket& item) {
            return item.id == ticketId;
        }
    );

    if (ticket == tickets_.end()) {
        return RefundError::TicketNotFound;
    }

    if (ticket->status == TicketStatus::Used) {
        return RefundError::TicketAlreadyUsed;
    }

    if (ticket->status == TicketStatus::Cancelled) {
        return RefundError::TicketCancelled;
    }

    // Find session.

    auto session = std::find_if(
        sessions_.begin(),
        sessions_.end(),
        [&ticket](const BookingSession& item) {
            return item.id == ticket->sessionId;
        }
    );

    if (
        session == sessions_.end() ||
        session->startsAt <= now
    ) {
        return RefundError::SessionAlreadyStarted;
    }

    // Find order.

    auto order = std::find_if(
        orders_.begin(),
        orders_.end(),
        [&ticket](const Order& item) {
            return item.id == ticket->orderId;
        }
    );

    if (order == orders_.end()) {
        throw std::logic_error(
            "Ticket references unknown order"
        );
    }

    // Check whether all other tickets
    // have already been refunded.

    bool allRefunded = std::all_of(
        tickets_.begin(),
        tickets_.end(),
        [&ticket](const Ticket& item) {

            if (item.orderId != ticket->orderId) {
                return true;
            }

            if (item.id == ticket->id) {
                return true;
            }

            return item.status ==
                TicketStatus::Cancelled;
        }
    );

    auto newOrderStatus =
        allRefunded
            ? OrderStatus::Refunded
            : OrderStatus::PartiallyRefunded;

    Refund refund{
        "test-refund-" +
            std::to_string(refunds_.size() + 1),

        ticket->id,
        order->id,
        ticket->price,
        now
    };

    Ticket cancelledTicket = *ticket;

    cancelledTicket.status =
        TicketStatus::Cancelled;

    RefundReceipt receipt{
        refund,
        cancelledTicket,
        newOrderStatus
    };

    // Save result before changing state.

    refunds_.push_back(receipt);

    ticket->status =
        TicketStatus::Cancelled;

    order->status = newOrderStatus;

    return RefundResult{
        std::move(receipt)
    };
}

domain::TicketValidationResult
InMemoryBookingRepository::validateTicket(
    const std::string& ticketId
) {
    using namespace domain;

    std::lock_guard<std::mutex> lock(mutex_);

    if (ticketId.empty()) {
        return TicketValidationError::
            InvalidTicketId;
    }

    auto ticket = std::find_if(
        tickets_.begin(),
        tickets_.end(),
        [&ticketId](const Ticket& item) {
            return item.id == ticketId;
        }
    );

    if (ticket == tickets_.end()) {
        return TicketValidationError::
            TicketNotFound;
    }

    switch (ticket->status) {

        case TicketStatus::Used:
            return TicketValidationError::
                TicketAlreadyUsed;

        case TicketStatus::Cancelled:
            return TicketValidationError::
                TicketCancelled;

        case TicketStatus::Issued:
            break;
    }

    Ticket validated = *ticket;

    validated.status =
        TicketStatus::Used;

    validated.usedAt = clock_();

    ticket->status =
        TicketStatus::Used;

    ticket->usedAt = validated.usedAt;

    return TicketValidationResult{
        std::move(validated)
    };
}

}
