#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>

#include "application/services/booking_service.hpp"

#include "infrastructure/memory/in_memory_booking_repository.hpp"

using namespace domain;
using namespace std::chrono_literals;

void check(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] " << message << '\n';
}

bool hasError(
    const BookingResult& result,
    BookingError expected
) {
    const auto* error =
        std::get_if<BookingError>(&result);

    return error != nullptr && *error == expected;
}

int main() {

    try {

        auto now = TimePoint{};

        infrastructure::memory::
            InMemoryBookingRepository repository(
                {
                    {
                        1,
                        now + 2h,
                        55000,
                        {1, 2, 3, 4, 5, 6},
                        {3}
                    },
                    {
                        2,
                        now - 1h,
                        60000,
                        {1, 2, 3},
                        {}
                    }
                },
                [&now] {
                    return now;
                }
            );

        application::services::
            BookingService booking(repository);

        // Input validation.

        check(
            hasError(
                booking.reserve({0, {1}}),
                BookingError::InvalidSessionId
            ),
            "Invalid session identifier"
        );

        check(
            hasError(
                booking.reserve({1, {}}),
                BookingError::EmptySeatSelection
            ),
            "Empty seat selection"
        );

        check(
            hasError(
                booking.reserve({1, {-1}}),
                BookingError::InvalidSeatId
            ),
            "Invalid seat identifier"
        );

        check(
            hasError(
                booking.reserve({1, {1, 1}}),
                BookingError::DuplicateSeat
            ),
            "Duplicate seats"
        );

        check(hasError(booking.reserve({1, {1,2,3,4,5,6,7,8,9,10,11}}),
                       BookingError::TooManySeats), "Order limit enforced in service");

        // Session validation.

        check(
            hasError(
                booking.reserve({999, {1}}),
                BookingError::SessionNotFound
            ),
            "Unknown session"
        );

        check(
            hasError(
                booking.reserve({2, {1}}),
                BookingError::SessionAlreadyStarted
            ),
            "Session already started"
        );

        // Successful multi-seat booking.

        auto result =
            booking.reserve({1, {4, 2}});

        check(
            std::holds_alternative<Order>(result),
            "Successful multi-seat booking"
        );

        auto order = std::get<Order>(result);

        check(
            order.items.size() == 2,
            "Order contains two seats"
        );

        check(
            order.totalAmount == 110000,
            "Correct order amount"
        );

        check(
            order.status == OrderStatus::Reserved,
            "Order status is reserved"
        );

        check(
            order.expiresAt - order.createdAt == 15min,
            "Reservation duration is 15 minutes"
        );

        check(
            order.items.at(0).seatId == 2 &&
            order.items.at(1).seatId == 4,
            "Seat identifiers are sorted"
        );

        // Double booking prevention.

        check(
            hasError(
                booking.reserve({1, {2}}),
                BookingError::SeatUnavailable
            ),
            "Double booking prevented"
        );

        // Atomic booking.

        check(
            hasError(
                booking.reserve({1, {1, 4}}),
                BookingError::SeatUnavailable
            ),
            "Booking rejected when one seat is reserved"
        );

        check(
            std::holds_alternative<Order>(
                booking.reserve({1, {1}})
            ),
            "Failed booking did not reserve other seats"
        );

        // Sold and missing seats.

        check(
            hasError(
                booking.reserve({1, {3}}),
                BookingError::SeatUnavailable
            ),
            "Sold seat cannot be reserved"
        );

        check(
            hasError(
                booking.reserve({1, {99}}),
                BookingError::SeatNotFound
            ),
            "Unknown seat"
        );

        // Reservation expiration.

        now += 14min;

        check(
            hasError(
                booking.reserve({1, {2}}),
                BookingError::SeatUnavailable
            ),
            "Reservation is active before expiration"
        );

        now += 1min;

        check(
            std::holds_alternative<Order>(
                booking.reserve({1, {2, 4}})
            ),
            "Expired seats can be reserved again"
        );

        // Concurrent requests for the same seat.

        auto first = std::async(
            std::launch::async,
            [&booking] {
                return booking.reserve({1, {5}});
            }
        );

        auto second = std::async(
            std::launch::async,
            [&booking] {
                return booking.reserve({1, {5}});
            }
        );

        auto firstResult = first.get();
        auto secondResult = second.get();

        int successfulBookings =
            static_cast<int>(
                std::holds_alternative<Order>(firstResult)
            ) +
            static_cast<int>(
                std::holds_alternative<Order>(secondResult)
            );

        check(
            successfulBookings == 1,
            "Only one concurrent booking succeeds"
        );

        check(
            hasError(
                firstResult,
                BookingError::SeatUnavailable
            ) ||
            hasError(
                secondResult,
                BookingError::SeatUnavailable
            ),
            "Concurrent booking conflict detected"
        );

        std::cout
            << "\nAll booking tests passed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr
            << "[FAIL] "
            << error.what()
            << '\n';

        return 1;
    }
}
