#pragma once

#include <nlohmann/json.hpp>

namespace http {

inline nlohmann::json serializeStoredOrder(
    const nlohmann::json& source
) {
    using json = nlohmann::json;

    auto items = json::array();
    auto tickets = json::array();

    for (const auto& item : source.at("items")) {

        items.push_back({
            {"seat_id", item.at("seat_id")},
            {"price", item.at("price_minor")},
            {"status", item.at("status")}
        });

        if (
            !item.contains("ticket_id") ||
            item.at("ticket_id").is_null()
        ) {
            continue;
        }

        std::string status = "issued";

        if (!item.at("voided_at").is_null()) {
            status = "cancelled";

        } else if (!item.at("used_at").is_null()) {
            status = "used";
        }

        tickets.push_back({
            {"id", item.at("ticket_id")},
            {"order_id", source.at("id")},
            {"session_id", source.at("session_id")},
            {"seat_id", item.at("seat_id")},
            {"price", item.at("price_minor")},
            {"status", status},
            {"issued_at", item.value("issued_at", json(nullptr))},
            {"used_at", item.at("used_at")},
            {"refund_pending", item.value("refund_pending", false)}
        });
    }

    return {
        {"id", source.at("id")},
        {"customer_id", source.at("customer_id")},
        {"session_id", source.at("session_id")},
        {"status", source.at("status")},
        {"total_amount", source.at("total_amount_minor")},
        {"created_at", source.at("created_at")},
        {"expires_at", source.at("expires_at")},
        {"paid_payment_id", source.at("paid_payment_id")},
        {"items", items},
        {"tickets", tickets}
    };
}

}
