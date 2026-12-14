#pragma once

#include "domain/checkout.hpp"

namespace application::ports {

class IPaymentRepository {
public:
    virtual ~IPaymentRepository() = default;

    virtual domain::CheckoutResult confirmPayment(
        const domain::PaymentConfirmation& confirmation
    ) = 0;
};

}
