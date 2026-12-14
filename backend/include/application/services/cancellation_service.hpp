#pragma once

#include "application/ports/cancellation_repository.hpp"

namespace application::services {

class CancellationService {
public:
    explicit CancellationService(
        ports::ICancellationRepository& repository
    )
        : repository_(repository)
    {
    }

    domain::CancellationResult cancelOrder(
        const std::string& orderId
    ) {
        if (orderId.empty()) {
            return domain::CancellationError::InvalidOrderId;
        }

        return repository_.cancelOrder(orderId);
    }

private:
    ports::ICancellationRepository& repository_;
};

}
