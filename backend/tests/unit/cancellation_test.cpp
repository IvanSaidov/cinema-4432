#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>

#include "application/services/booking_service.hpp"
#include "application/services/payment_service.hpp"
#include "application/services/cancellation_service.hpp"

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

    std::cout << "[PASS] "
              << message
              << '\n';
}

bool hasError(
    const CancellationResult& result,
    CancellationError expected
) {
    const auto* error =
        std::get_if<CancellationError>(&result);

    return error != nullptr &&
           *error == expected;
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
                        {}
                    }
                },
                [&now] {
                    return now;
                }
            );

        application::services::
            BookingService booking(repository);

        application::services::
            PaymentService payment(repository);

        application::services::
            CancellationService cancellation(repository);

        // Input validation.

        check(
            hasError(
                cancellation.cancelOrder(""),
                CancellationError::InvalidOrderId
            ),
            "Empty order identifier rejected"
        );

        check(
            hasError(
                cancellation.cancelOrder("unknown"),
                CancellationError::OrderNotFound
            ),
            "Unknown order rejected"
        );

        // Create a multi-seat order.

        auto order = std::get<Order>(
            booking.reserve({1, {1, 2}})
        );

        check(
            order.status == OrderStatus::Reserved,
            "Order successfully reserved"
        );

        // Cancel the order.

        auto cancelled = std::get<Order>(
            cancellation.cancelOrder(order.id)
        );

        check(
            cancelled.status ==
                OrderStatus::Cancelled,
            "Order successfully cancelled"
        );

        check(
            cancelled.id == order.id,
            "Order identifier preserved"
        );

        // Repeated cancellation.

        auto repeated = std::get<Order>(
            cancellation.cancelOrder(order.id)
        );

        check(
            repeated.status ==
                OrderStatus::Cancelled,
            "Repeated cancellation is idempotent"
        );

        // Cancelled orders cannot be paid.

        auto cancelledPayment =
            payment.confirmPayment({
                order.id,
                "cancelled-payment",
                110000,
                PaymentStatus::Succeeded
            });

        check(
            std::get<CheckoutError>(
                cancelledPayment
            ) == CheckoutError::OrderCancelled,
            "Cancelled order cannot be paid"
        );

        // Released seats can be reserved again.

        auto newBooking =
            booking.reserve({1, {1, 2}});

        check(
            std::holds_alternative<Order>(
                newBooking
            ),
            "All cancelled seats released"
        );

        auto newOrder =
            std::get<Order>(newBooking);

        check(
            newOrder.id != order.id,
            "New order has a different identifier"
        );

        // Paid orders cannot be cancelled.

        auto paid = std::get<CheckoutReceipt>(
            payment.confirmPayment({
                newOrder.id,
                "successful-payment",
                110000,
                PaymentStatus::Succeeded
            })
        );

        check(
            paid.order.status ==
                OrderStatus::Paid,
            "Order successfully paid"
        );

        check(
            hasError(
                cancellation.cancelOrder(newOrder.id),
                CancellationError::OrderAlreadyPaid
            ),
            "Paid order cancellation rejected"
        );

        check(
            std::get<BookingError>(
                booking.reserve({1, {1}})
            ) == BookingError::SeatUnavailable,
            "Paid seats remain unavailable"
        );

        // Expired reservation.

        auto expiringOrder = std::get<Order>(
            booking.reserve({1, {3}})
        );

        now += 15min;

        check(
            hasError(
                cancellation.cancelOrder(
                    expiringOrder.id
                ),
                CancellationError::ReservationExpired
            ),
            "Expired reservation cancellation rejected"
        );

        check(
            std::holds_alternative<Order>(
                booking.reserve({1, {3}})
            ),
            "Expired seat remains available for booking"
        );

        // Concurrent payment and cancellation.

        auto concurrentOrder = std::get<Order>(
            booking.reserve({1, {4, 5}})
        );

        auto cancellationFuture = std::async(
            std::launch::async,
            [&cancellation, &concurrentOrder] {

                return cancellation.cancelOrder(
                    concurrentOrder.id
                );
            }
        );

        auto paymentFuture = std::async(
            std::launch::async,
            [&payment, &concurrentOrder] {

                return payment.confirmPayment({
                    concurrentOrder.id,
                    "concurrent-payment",
                    110000,
                    PaymentStatus::Succeeded
                });
            }
        );

        auto cancellationResult =
            cancellationFuture.get();

        auto paymentResult =
            paymentFuture.get();

        bool cancellationSucceeded =
            std::holds_alternative<Order>(
                cancellationResult
            );

        bool paymentSucceeded =
            std::holds_alternative<CheckoutReceipt>(
                paymentResult
            );

        check(
            cancellationSucceeded != paymentSucceeded,
            "Only payment or cancellation can succeed"
        );

        if (cancellationSucceeded) {

            check(
                std::get<CheckoutError>(
                    paymentResult
                ) == CheckoutError::OrderCancelled,
                "Payment rejected after cancellation"
            );

            check(
                std::holds_alternative<Order>(
                    booking.reserve({1, {4, 5}})
                ),
                "Cancelled seats are available"
            );

        } else {

            check(
                hasError(
                    cancellationResult,
                    CancellationError::OrderAlreadyPaid
                ),
                "Cancellation rejected after payment"
            );

            check(
                std::get<BookingError>(
                    booking.reserve({1, {4, 5}})
                ) == BookingError::SeatUnavailable,
                "Paid seats remain unavailable"
            );
        }

        std::cout
            << "\nAll cancellation tests passed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr
            << "[FAIL] "
            << error.what()
            << '\n';

        return 1;
    }
}
