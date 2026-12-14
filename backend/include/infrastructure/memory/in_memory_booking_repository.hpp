#pragma once

#include <functional>
#include <mutex>
#include <set>
#include <vector>

#include "application/ports/booking_repository.hpp"
#include "application/ports/payment_repository.hpp"
#include "application/ports/cancellation_repository.hpp"
#include "application/ports/ticket_repository.hpp"

namespace infrastructure::memory {

struct BookingSession {
    int id;
    domain::TimePoint startsAt;
    domain::Money seatPrice;

    std::set<int> seatIds;
    std::set<int> soldSeatIds;
};

class InMemoryBookingRepository final
    : public application::ports::IBookingRepository,
      public application::ports::IPaymentRepository,
      public application::ports::ICancellationRepository,
      public application::ports::ITicketRepository {

public:
    using Clock =
        std::function<domain::TimePoint()>;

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

    domain::CheckoutResult confirmPayment(
        const domain::PaymentConfirmation& confirmation
    ) override;

    domain::CancellationResult cancelOrder(
        const std::string& orderId
    ) override;

    domain::RefundResult refundTicket(
        const std::string& ticketId
    ) override;

    domain::TicketValidationResult validateTicket(
        const std::string& ticketId
    ) override;

private:
    std::vector<BookingSession> sessions_;

    std::vector<domain::Order> orders_;

    std::vector<domain::CheckoutReceipt> receipts_;

    std::vector<domain::Ticket> tickets_;

    std::vector<domain::RefundReceipt> refunds_;

    Clock clock_;

    std::mutex mutex_;

    bool isSeatReserved(
        int sessionId,
        int seatId,
        domain::TimePoint now
    ) const;
};

}
