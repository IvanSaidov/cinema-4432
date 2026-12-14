#pragma once

#include "application/ports/payment_repository.hpp"

namespace application::services {

class PaymentService {
public:
    explicit PaymentService(
        ports::IPaymentRepository& repository
    )
        : repository_(repository)
    {
    }

    domain::CheckoutResult confirmPayment(
        const domain::PaymentConfirmation& confirmation
    ) {
        using domain::CheckoutError;

        if (confirmation.orderId.empty()) {
            return CheckoutError::InvalidOrderId;
        }

        if (confirmation.providerPaymentId.empty()) {
            return CheckoutError::InvalidPaymentId;
        }

        if (confirmation.amount <= 0) {
            return CheckoutError::InvalidAmount;
        }

        return repository_.confirmPayment(
            confirmation
        );
    }

private:
    ports::IPaymentRepository& repository_;
};

}
