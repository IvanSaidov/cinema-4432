#pragma once

#include <variant>

#include "domain/ticket.hpp"

namespace domain {

enum class TicketValidationError {
    InvalidTicketId,
    TicketNotFound,
    TicketAlreadyUsed,
    TicketCancelled
};

using TicketValidationResult =
    std::variant<Ticket, TicketValidationError>;

}
