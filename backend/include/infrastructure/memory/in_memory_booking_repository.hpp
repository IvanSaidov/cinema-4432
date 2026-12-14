#pragma once

#include <functional>
#include <mutex>
#include <set>
#include <vector>

#include "application/ports/booking_repository.hpp"

namespace infrastructure::memory {

struct BookingSession {
    int id;
    domain::TimePoint startsAt;
    domain::Money seatPrice;

    std::set<int> seatIds;
    std::set<int> soldSeatIds;
};

class InMemoryBookingRepository final
    : public application::ports::IBookingRepository {

public:
    using Clock = std::function<domain::TimePoint()>;

    explicit InMemoryBookingRepository(
        std::vector<BookingSession> sessions,
        Clock clock = [] {
            return std::chrono::system_clock::now();
        }
    );

    domain::BookingResult reserve(
        const domain::BookingRequest& request,
        std::chrono::seconds reservationDuration
    ) override;

private:
    std::vector<BookingSession> sessions_;
    std::vector<domain::Order> orders_;

    Clock clock_;
    std::mutex mutex_;

    bool isSeatReserved(
        int sessionId,
        int seatId,
        domain::TimePoint now
    ) const;
};

}
