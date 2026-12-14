#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>

#include "application/services/booking_service.hpp"
#include "application/services/payment_service.hpp"
#include "application/services/ticket_service.hpp"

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

template<typename Result, typename Error>
bool hasError(
    const Result& result,
    Error expected
) {
    const auto* error =
        std::get_if<Error>(&result);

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
                        {1, 2, 3, 4, 5, 6, 7, 8},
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
            TicketService tickets(repository);

        // Create and pay for a multi-seat order.

        auto order = std::get<Order>(
            booking.reserve({1, {1, 2, 3}})
        );

        auto paid = std::get<CheckoutReceipt>(
            payment.confirmPayment({
                order.id,
                "payment-1",
                165000,
                PaymentStatus::Succeeded
            })
        );

        check(
            paid.tickets.size() == 3,
            "Three tickets issued"
        );

        auto firstTicket = paid.tickets.at(0);
        auto secondTicket = paid.tickets.at(1);
        auto thirdTicket = paid.tickets.at(2);

        // Invalid ticket identifiers.

        check(
            hasError(
                tickets.validateTicket(""),
                TicketValidationError::InvalidTicketId
            ),
            "Empty ticket identifier rejected"
        );

        check(
            hasError(
                tickets.validateTicket("unknown"),
                TicketValidationError::TicketNotFound
            ),
            "Unknown ticket rejected"
        );

        check(
            hasError(
                tickets.refundTicket(""),
                RefundError::InvalidTicketId
            ),
            "Empty refund ticket identifier rejected"
        );

        check(
            hasError(
                tickets.refundTicket("unknown"),
                RefundError::TicketNotFound
            ),
            "Unknown refund ticket rejected"
        );

        // Validate first ticket.

        auto used = std::get<Ticket>(
            tickets.validateTicket(firstTicket.id)
        );

        check(
            used.status == TicketStatus::Used,
            "Ticket successfully used"
        );

        check(
            used.usedAt.has_value(),
            "Ticket usage time recorded"
        );

        check(
            hasError(
                tickets.validateTicket(firstTicket.id),
                TicketValidationError::TicketAlreadyUsed
            ),
            "Repeated admission rejected"
        );

        check(
            hasError(
                tickets.refundTicket(firstTicket.id),
                RefundError::TicketAlreadyUsed
            ),
            "Used ticket cannot be refunded"
        );

        // Partial refund.

        auto refund = std::get<RefundReceipt>(
            tickets.refundTicket(secondTicket.id)
        );

        check(
            refund.refund.amount == 55000,
            "Refund amount is correct"
        );

        check(
            refund.ticket.status ==
                TicketStatus::Cancelled,
            "Refunded ticket cancelled"
        );

        check(
            refund.orderStatus ==
                OrderStatus::PartiallyRefunded,
            "Partially refunded order status"
        );

        check(
            hasError(
                tickets.validateTicket(secondTicket.id),
                TicketValidationError::TicketCancelled
            ),
            "Cancelled ticket rejected"
        );

        auto repeatedRefund = std::get<RefundReceipt>(
            tickets.refundTicket(secondTicket.id)
        );

        check(
            repeatedRefund.refund.id ==
                refund.refund.id,
            "Repeated refund is idempotent"
        );

        // Only the refunded seat becomes available.

        check(
            std::holds_alternative<Order>(
                booking.reserve({1, {2}})
            ),
            "Refunded seat released"
        );

        check(
            hasError(
                booking.reserve({1, {1}}),
                BookingError::SeatUnavailable
            ),
            "Used seat remains sold"
        );

        check(
            hasError(
                booking.reserve({1, {3}}),
                BookingError::SeatUnavailable
            ),
            "Other paid seat remains sold"
        );

        // Full refund of a different order.

        auto fullOrder = std::get<Order>(
            booking.reserve({1, {4, 5}})
        );

        auto fullPayment = std::get<CheckoutReceipt>(
            payment.confirmPayment({
                fullOrder.id,
                "payment-2",
                110000,
                PaymentStatus::Succeeded
            })
        );

        auto firstRefund = std::get<RefundReceipt>(
            tickets.refundTicket(
                fullPayment.tickets.at(0).id
            )
        );

        check(
            firstRefund.orderStatus ==
                OrderStatus::PartiallyRefunded,
            "Order remains refunded  after first refund"
        );

        auto lastRefund = std::get<RefundReceipt>(
            tickets.refundTicket(
                fullPayment.tickets.at(1).id
            )
        );

        check(
            lastRefund.orderStatus ==
                OrderStatus::Refunded,
            "Fully refunded order status"
        );

        check(
            std::holds_alternative<Order>(
                booking.reserve({1, {4, 5}})
            ),
            "All fully refunded seats released"
        );

        // Concurrent admission and refund.

        auto validationFuture = std::async(
            std::launch::async,
            [&tickets, &thirdTicket] {
                return tickets.validateTicket(
                    thirdTicket.id
                );
            }
        );

        auto refundFuture = std::async(
            std::launch::async,
            [&tickets, &thirdTicket] {
                return tickets.refundTicket(
                    thirdTicket.id
                );
            }
        );

        auto validationResult =
            validationFuture.get();

        auto refundResult =
            refundFuture.get();

        bool validated =
            std::holds_alternative<Ticket>(
                validationResult
            );

        bool refunded =
            std::holds_alternative<RefundReceipt>(
                refundResult
            );

        check(
            validated != refunded,
            "Only admission or refund can succeed"
        );

        if (validated) {
            check(
                hasError(
                    refundResult,
                    RefundError::TicketAlreadyUsed
                ),
                "Refund rejected after admission"
            );
        } else {
            check(
                hasError(
                    validationResult,
                    TicketValidationError::TicketCancelled
                ),
                "Admission rejected after refund"
            );
        }

        // Refund after session start.

        auto lateOrder = std::get<Order>(
            booking.reserve({1, {6}})
        );

        auto latePayment = std::get<CheckoutReceipt>(
            payment.confirmPayment({
                lateOrder.id,
                "payment-3",
                55000,
                PaymentStatus::Succeeded
            })
        );

        now += 2h;

        check(
            hasError(
                tickets.refundTicket(
                    latePayment.tickets.at(0).id
                ),
                RefundError::SessionAlreadyStarted
            ),
            "Refund after session start rejected"
        );

        std::cout
            << "\nAll ticket tests passed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr
            << "[FAIL] "
            << error.what()
            << '\n';

        return 1;
    }
}
