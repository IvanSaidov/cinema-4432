#pragma once

#include <string>

#include "domain/refund.hpp"
#include "domain/ticket_validation.hpp"

namespace application::ports {

class ITicketRepository {
public:
    virtual ~ITicketRepository() = default;

    virtual domain::RefundResult refundTicket(
        const std::string& ticketId
    ) = 0;

    virtual domain::TicketValidationResult validateTicket(
        const std::string& ticketId
    ) = 0;
};

}
