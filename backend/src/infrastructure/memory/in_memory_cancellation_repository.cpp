#include "infrastructure/memory/in_memory_booking_repository.hpp"

#include <algorithm>
#include <utility>

namespace infrastructure::memory {

domain::CancellationResult
InMemoryBookingRepository::cancelOrder(
    const std::string& orderId
) {
    using namespace domain;

    std::lock_guard<std::mutex> lock(mutex_);

    const auto now = clock_();

    if (orderId.empty()) {
        return CancellationError::InvalidOrderId;
    }

    auto order = std::find_if(
        orders_.begin(),
        orders_.end(),
        [&orderId](const Order& item) {
            return item.id == orderId;
        }
    );

    if (order == orders_.end()) {
        return CancellationError::OrderNotFound;
    }

    switch (order->status) {

        case OrderStatus::Cancelled:
            return *order;

        case OrderStatus::Paid:
        case OrderStatus::PartiallyRefunded:
        case OrderStatus::Refunded:
            return CancellationError::OrderAlreadyPaid;

        case OrderStatus::Expired:
            return CancellationError::ReservationExpired;

        case OrderStatus::Reserved:
            break;
    }

    if (order->expiresAt <= now) {
        return CancellationError::ReservationExpired;
    }

    Order cancelledOrder = *order;

    cancelledOrder.status =
        OrderStatus::Cancelled;

    order->status =
        OrderStatus::Cancelled;

    return CancellationResult{
        std::move(cancelledOrder)
    };
}

}
