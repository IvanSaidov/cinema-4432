#pragma once
#include <cstdint>
#include <string>

namespace application::ports {

struct GatewayPayment {
    std::string orderId;
    std::string attemptId;
    std::int64_t amountMinor;
    std::string currency;
};

struct GatewayRefund {
    std::string requestId;
    std::string paymentExternalId;
    std::int64_t amountMinor;
    std::string currency;
};

// A synchronous educational port. A real provider also needs durable
// unknown/pending outcomes, authenticated callbacks and reconciliation.
class IPaymentGateway {
public:
    virtual ~IPaymentGateway() = default;
    virtual std::string provider() const = 0;
    virtual bool pay(const GatewayPayment& request) = 0;
    virtual bool refund(const GatewayRefund& request) = 0;
};

}
