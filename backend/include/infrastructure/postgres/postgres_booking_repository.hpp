#pragma once

#include <optional>

#include "application/ports/booking_repository.hpp"
#include "infrastructure/database.hpp"

namespace infrastructure::postgres {

class PostgresBookingRepository final
    : public application::ports::IBookingRepository {

public:
    PostgresBookingRepository(
        Database& database,
        int actorId,
        std::optional<int> customerId = std::nullopt
    );

    domain::BookingResult reserve(
        const domain::BookingRequest& request,
        std::chrono::seconds reservationDuration
    ) override;

private:
    Database& database_;
    int actorId_;
    std::optional<int> customerId_;
};

}
