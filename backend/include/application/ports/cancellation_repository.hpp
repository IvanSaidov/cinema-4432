#pragma once

#include <string>

#include "domain/cancellation.hpp"

namespace application::ports {

class ICancellationRepository {
public:
    virtual ~ICancellationRepository() = default;

    virtual domain::CancellationResult cancelOrder(
        const std::string& orderId
    ) = 0;
};

}
