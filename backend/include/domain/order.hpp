#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace domain {

using Money = std::int64_t;

using TimePoint =
    std::chrono::system_clock::time_point;

enum class OrderStatus {
    Reserved,
    Paid,
    Cancelled,
    Expired,
    PartiallyRefunded,
    Refunded
};

struct OrderItem {
    int seatId;
    Money price;
};

struct Order {
    std::string id;

    int sessionId;

    std::vector<OrderItem> items;

    OrderStatus status;

    Money totalAmount;

    TimePoint createdAt;
    TimePoint expiresAt;
};

}
