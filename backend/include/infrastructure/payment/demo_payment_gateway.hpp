#pragma once
#include <cstdlib>
#include "application/ports/payment_gateway.hpp"

namespace infrastructure::payment {

class DemoPaymentGateway final : public application::ports::IPaymentGateway {
public:
    std::string provider() const override { return "demo"; }
    bool pay(const application::ports::GatewayPayment&) override {
        const char* value = std::getenv("CINEMA_DEMO_PAYMENT_RESULT");
        return !value || std::string(value) != "failed";
    }
    bool refund(const application::ports::GatewayRefund&) override {
        return true;
    }
};

}
