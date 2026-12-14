#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>

#include "application/services/booking_service.hpp"
#include "application/services/payment_service.hpp"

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
    const CheckoutResult& result,
    CheckoutError expected
) {
    const auto* error =
        std::get_if<CheckoutError>(&result);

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
                    },
                    {
                        2,
                        now + 10min,
                        60000,
                        {1, 2},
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

        // Create an order.

        auto order = std::get<Order>(
            booking.reserve({1, {1, 2}})
        );

        check(
            order.totalAmount == 110000,
            "Order amount is correct"
        );

        // Input validation.

        check(
            hasError(
                payment.confirmPayment({
                    "",
                    "payment-1",
                    110000,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::InvalidOrderId
            ),
            "Empty order identifier rejected"
        );

        check(
            hasError(
                payment.confirmPayment({
                    order.id,
                    "",
                    110000,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::InvalidPaymentId
            ),
            "Empty payment identifier rejected"
        );

        check(
            hasError(
                payment.confirmPayment({
                    order.id,
                    "payment-1",
                    0,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::InvalidAmount
            ),
            "Invalid payment amount rejected"
        );

        check(
            hasError(
                payment.confirmPayment({
                    "unknown-order",
                    "payment-1",
                    110000,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::OrderNotFound
            ),
            "Unknown order rejected"
        );

        // Incorrect amount.

        check(
            hasError(
                payment.confirmPayment({
                    order.id,
                    "payment-wrong-amount",
                    100,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::AmountMismatch
            ),
            "Incorrect amount rejected"
        );

        // Failed payment.

        auto failed = std::get<CheckoutReceipt>(
            payment.confirmPayment({
                order.id,
                "payment-failed",
                110000,
                PaymentStatus::Failed
            })
        );

        check(
            failed.payment.status ==
                PaymentStatus::Failed,
            "Failed payment recorded"
        );

        check(
            failed.order.status ==
                OrderStatus::Reserved,
            "Failed payment preserves reservation"
        );

        check(
            failed.tickets.empty(),
            "Failed payment does not issue tickets"
        );

        // Reservation must remain active.

        auto blocked = booking.reserve({1, {1}});

        check(
            std::get<BookingError>(blocked) ==
                BookingError::SeatUnavailable,
            "Reserved seat remains unavailable"
        );

        // Successful payment.

        PaymentConfirmation confirmation{
            order.id,
            "payment-success",
            110000,
            PaymentStatus::Succeeded
        };

        auto paid = std::get<CheckoutReceipt>(
            payment.confirmPayment(confirmation)
        );

        check(
            paid.order.status == OrderStatus::Paid,
            "Order marked as paid"
        );

        check(
            paid.payment.status ==
                PaymentStatus::Succeeded,
            "Successful payment recorded"
        );

        check(
            paid.tickets.size() == 2,
            "One ticket issued per seat"
        );

        check(
            paid.tickets.at(0).id !=
            paid.tickets.at(1).id,
            "Ticket identifiers are unique"
        );

        check(
            paid.tickets.at(0).status ==
                TicketStatus::Issued,
            "Ticket status is issued"
        );

        check(
            paid.tickets.at(0).seatId == 1 &&
            paid.tickets.at(1).seatId == 2,
            "Tickets contain correct seat identifiers"
        );

        // Idempotency.

        auto repeated = std::get<CheckoutReceipt>(
            payment.confirmPayment(confirmation)
        );

        check(
            repeated.payment.id == paid.payment.id,
            "Repeated confirmation returns same payment"
        );

        check(
            repeated.tickets.at(0).id ==
                paid.tickets.at(0).id &&
            repeated.tickets.at(1).id ==
                paid.tickets.at(1).id,
            "Repeated confirmation returns same tickets"
        );

        check(
            hasError(
                payment.confirmPayment({
                    order.id,
                    "payment-success",
                    100,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::PaymentConflict
            ),
            "Conflicting payment identifier rejected"
        );

        check(
            hasError(
                payment.confirmPayment({
                    order.id,
                    "another-payment",
                    110000,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::OrderAlreadyPaid
            ),
            "Duplicate payment rejected"
        );

        // Prepare expiring reservations.

        auto expiringOrder = std::get<Order>(
            booking.reserve({1, {3}})
        );

        auto startingOrder = std::get<Order>(
            booking.reserve({2, {1}})
        );

	check(
    	    startingOrder.expiresAt ==
        	startingOrder.createdAt + 10min,
    	    "Reservation limited by session start"
	);

        now += 10min;

        check(
            hasError(
                payment.confirmPayment({
                    startingOrder.id,
                    "payment-started-session",
                    60000,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::ReservationExpired
            ),
            "Payment after session start rejected"
        );

        now += 5min;

        check(
            hasError(
                payment.confirmPayment({
                    expiringOrder.id,
                    "payment-expired",
                    55000,
                    PaymentStatus::Succeeded
                }),
                CheckoutError::ReservationExpired
            ),
            "Expired reservation cannot be paid"
        );

        // Paid seats must not become available.

        auto soldSeat = booking.reserve({1, {1}});

        check(
            std::get<BookingError>(soldSeat) ==
                BookingError::SeatUnavailable,
            "Paid seat remains unavailable after expiration"
        );

        check(
            std::holds_alternative<Order>(
                booking.reserve({1, {3}})
            ),
            "Unpaid expired seat becomes available"
        );

        // Concurrent payment confirmations.

        auto concurrentOrder = std::get<Order>(
            booking.reserve({1, {4}})
        );

        auto first = std::async(
            std::launch::async,
            [&payment, &concurrentOrder] {
                return payment.confirmPayment({
                    concurrentOrder.id,
                    "concurrent-payment-1",
                    55000,
                    PaymentStatus::Succeeded
                });
            }
        );

        auto second = std::async(
            std::launch::async,
            [&payment, &concurrentOrder] {
                return payment.confirmPayment({
                    concurrentOrder.id,
                    "concurrent-payment-2",
                    55000,
                    PaymentStatus::Succeeded
                });
            }
        );

        auto firstResult = first.get();
        auto secondResult = second.get();

        int successfulPayments =
            static_cast<int>(
                std::holds_alternative<CheckoutReceipt>(
                    firstResult
                )
            ) +
            static_cast<int>(
                std::holds_alternative<CheckoutReceipt>(
                    secondResult
                )
            );

        check(
            successfulPayments == 1,
            "Only one concurrent payment is accepted"
        );

        check(
            hasError(
                firstResult,
                CheckoutError::OrderAlreadyPaid
            ) ||
            hasError(
                secondResult,
                CheckoutError::OrderAlreadyPaid
            ),
            "Concurrent duplicate payment rejected"
        );

        std::cout
            << "\nAll payment tests passed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr
            << "[FAIL] "
            << error.what()
            << '\n';

        return 1;
    }
}
