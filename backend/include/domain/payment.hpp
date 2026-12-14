#pragma once

#include <string>

#include "domain/order.hpp"

namespace domain {

enum class PaymentStatus {
    Succeeded,
    Failed
};

struct Payment {
    std::string id;
    std::string orderId;

    std::string providerPaymentId;

    Money amount;

    PaymentStatus status;
    TimePoint createdAt;
};

struct PaymentConfirmation {
    std::string orderId;
    std::string providerPaymentId;

    Money amount;
    PaymentStatus status;
};

}
