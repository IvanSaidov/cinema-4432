#include "infrastructure/memory/in_memory_booking_repository.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace infrastructure::memory {

InMemoryBookingRepository::InMemoryBookingRepository(
    std::vector<BookingSession> sessions,
    Clock clock
)
    : sessions_(std::move(sessions)),
      clock_(std::move(clock))
{
}

bool InMemoryBookingRepository::isSeatReserved(
    int sessionId,
    int seatId,
    domain::TimePoint now
) const {
    using namespace domain;

    for (const auto& order : orders_) {

        if (order.sessionId != sessionId) {
            continue;
        }

        for (const auto& item : order.items) {

            if (item.seatId != seatId) {
                continue;
            }

            if (
                order.status == OrderStatus::Reserved &&
                order.expiresAt > now
            ) {
                return true;
            }

            if (
                order.status == OrderStatus::Paid ||
                order.status == OrderStatus::PartiallyRefunded
            ) {
                auto ticket = std::find_if(
                    tickets_.begin(),
                    tickets_.end(),
                    [&order, seatId](const Ticket& t) {
                        return t.orderId == order.id &&
                               t.seatId == seatId;
                    }
                );

                if (
                    ticket == tickets_.end() ||
                    ticket->status != TicketStatus::Cancelled
                ) {
                    return true;
                }
            }
        }
    }

    return false;
}

domain::BookingResult
InMemoryBookingRepository::reserve(
    const domain::BookingRequest& request,
    std::chrono::seconds reservationDuration
) {
    using namespace domain;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto now = clock_();

    // Search for the requested session.

    auto session = std::find_if(
        sessions_.begin(),
        sessions_.end(),
        [&request](const BookingSession& item) {
            return item.id == request.sessionId;
        }
    );

    if (session == sessions_.end()) {
        return BookingError::SessionNotFound;
    }

    if (session->startsAt <= now) {
        return BookingError::SessionAlreadyStarted;
    }

    if (request.seatIds.empty()) {
        return BookingError::EmptySeatSelection;
    }

    std::set<int> uniqueSeats;

    // Validate all selected seats before creating an order.

    for (int seatId : request.seatIds) {

        if (seatId <= 0) {
            return BookingError::InvalidSeatId;
        }

        if (!uniqueSeats.insert(seatId).second) {
            return BookingError::DuplicateSeat;
        }

        if (session->seatIds.count(seatId) == 0) {
            return BookingError::SeatNotFound;
        }

        if (session->soldSeatIds.count(seatId) != 0) {
            return BookingError::SeatUnavailable;
        }

        if (isSeatReserved(
                request.sessionId,
                seatId,
                now
            )) {

            return BookingError::SeatUnavailable;
        }
    }

    // Create an order only after all checks succeed.

    if (
        session->seatPrice <= 0 ||
        reservationDuration.count() <= 0
    ) {
        throw std::logic_error(
            "Invalid booking configuration"
        );
    }

    Order order{};

    order.id =
        "test-order-" +
        std::to_string(orders_.size() + 1);

    order.sessionId = request.sessionId;
    order.status = OrderStatus::Reserved;

    order.createdAt = now;
    order.expiresAt = std::min(
        now + reservationDuration,
        session->startsAt
    );

    order.totalAmount = 0;

    for (int seatId : request.seatIds) {

        if (
            order.totalAmount >
            std::numeric_limits<Money>::max() -
                session->seatPrice
        ) {
            throw std::overflow_error(
                "Order amount overflow"
            );
        }

        order.items.push_back(
            OrderItem{
                seatId,
                session->seatPrice
            }
        );

        order.totalAmount += session->seatPrice;
    }

    orders_.push_back(order);

    return order;
}

}
