#pragma once

#include <algorithm>
#include <chrono>

#include "application/ports/booking_repository.hpp"

namespace application::services {

class BookingService {
public:
    explicit BookingService(
        ports::IBookingRepository& repository
    )
        : repository_(repository)
    {
    }

    domain::BookingResult reserve(
        domain::BookingRequest request
    ) {
        using domain::BookingError;

        if (request.sessionId <= 0) {
            return BookingError::InvalidSessionId;
        }

        if (request.seatIds.empty()) {
            return BookingError::EmptySeatSelection;
        }

        if (request.seatIds.size() > domain::MaxSeatsPerOrder) {
            return BookingError::TooManySeats;
        }

        for (int seatId : request.seatIds) {
            if (seatId <= 0) {
                return BookingError::InvalidSeatId;
            }
        }

        std::sort(
            request.seatIds.begin(),
            request.seatIds.end()
        );

        auto duplicate = std::adjacent_find(
            request.seatIds.begin(),
            request.seatIds.end()
        );

        if (duplicate != request.seatIds.end()) {
            return BookingError::DuplicateSeat;
        }

        return repository_.reserve(
            request,
            reservationDuration_
        );
    }

private:
    ports::IBookingRepository& repository_;

    static constexpr std::chrono::seconds
        reservationDuration_{900};
};

}
