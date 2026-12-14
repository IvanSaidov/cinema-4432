#pragma once

#include "application/ports/ticket_repository.hpp"

namespace application::services {

class TicketService {
public:
    explicit TicketService(
        ports::ITicketRepository& repository
    )
        : repository_(repository)
    {
    }

    domain::RefundResult refundTicket(
        const std::string& ticketId
    ) {
        if (ticketId.empty()) {
            return domain::RefundError::InvalidTicketId;
        }

        return repository_.refundTicket(ticketId);
    }

    domain::TicketValidationResult validateTicket(
        const std::string& ticketId
    ) {
        if (ticketId.empty()) {
            return domain::TicketValidationError::
                InvalidTicketId;
        }

        return repository_.validateTicket(ticketId);
    }

private:
    ports::ITicketRepository& repository_;
};

}
