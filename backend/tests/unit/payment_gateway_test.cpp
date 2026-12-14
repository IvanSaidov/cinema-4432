#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include "infrastructure/payment/demo_payment_gateway.hpp"

int main() {
    try {
        infrastructure::payment::DemoPaymentGateway demo;
        application::ports::IPaymentGateway& gateway = demo;
        const application::ports::GatewayPayment payment{"order", "attempt", 55000, "RUB"};
        const application::ports::GatewayRefund refund{"refund", "attempt", 55000, "RUB"};
        unsetenv("CINEMA_DEMO_PAYMENT_RESULT");
        if (gateway.provider() != "demo" || !gateway.pay(payment))
            throw std::runtime_error("Default demo approval failed");
        setenv("CINEMA_DEMO_PAYMENT_RESULT", "failed", 1);
        if (gateway.pay(payment) || !gateway.refund(refund))
            throw std::runtime_error("Demo decline/refund failed");
        unsetenv("CINEMA_DEMO_PAYMENT_RESULT");
        std::cout << "[PASS] payment gateway port and demo outcomes\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
