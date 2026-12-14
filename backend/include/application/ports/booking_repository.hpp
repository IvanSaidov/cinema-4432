#pragma once

#include <chrono>

#include "domain/booking.hpp"

namespace application::ports {

class IBookingRepository {
public:
    virtual ~IBookingRepository() = default;

    // Atomically reserves all requested seats
    // and creates an order.
    //
    // On failure, no seats must be reserved
    // and no order must be created.

    virtual domain::BookingResult reserve(
        const domain::BookingRequest& request,
        std::chrono::seconds reservationDuration
    ) = 0;
};

}
