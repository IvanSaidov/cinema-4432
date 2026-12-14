#include <iostream>
#include <stdexcept>

#include "http/order_serializer.hpp"

using nlohmann::json;

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
    std::cout << "[PASS] " << message << '\n';
}

int main() {
    try {
        auto source = json::parse(R"JSON({
          "id":"41d9deae-1261-42b0-872a-7f9622799df4",
          "customer_id":1,"session_id":2,"status":"reserved",
          "total_amount_minor":110000,"created_at":"2026-12-14T18:00:00+00:00",
          "expires_at":"2026-12-14T18:15:00+00:00","paid_payment_id":null,
          "items":[
            {"seat_id":4,"price_minor":55000,"status":"held","ticket_id":null},
            {"seat_id":5,"price_minor":55000,"status":"held","ticket_id":null}
          ]
        })JSON");
        auto order = http::serializeStoredOrder(source);
        check(order.at("total_amount") == 110000, "Order total in kopecks");
        check(order.at("items").at(0).at("price") == 55000, "Item price in kopecks");
        check(order.at("tickets").is_array() && order.at("tickets").empty(), "Reserved order has no tickets");
        check(order.at("customer_id") == 1, "Customer identity preserved");
        source["status"] = "expired";
        source["items"][0]["status"] = "released";
        source["items"][1]["status"] = "released";
        check(http::serializeStoredOrder(source).at("status") == "expired", "Expired reservation restored");

        source["status"] = "paid";
        source["paid_payment_id"] = 8;
        for (auto& item : source["items"]) {
            item["status"] = "sold";
            item["issued_at"] = "2026-12-14T18:01:00+00:00";
            item["used_at"] = nullptr;
            item["voided_at"] = nullptr;
            item["refund_pending"] = false;
        }
        source["items"][0]["ticket_id"] = "ticket-a";
        source["items"][1]["ticket_id"] = "ticket-b";
        order = http::serializeStoredOrder(source);
        check(order.at("tickets").size() == 2, "One ticket for each paid item");
        check(order.at("tickets").at(0).at("status") == "issued", "Issued ticket status");
        source["status"] = "partially_refunded";
        source["items"][0]["voided_at"] = "2026-12-14T18:02:00+00:00";
        source["items"][0]["status"] = "released";
        source["items"][1]["used_at"] = "2026-12-14T18:03:00+00:00";
        order = http::serializeStoredOrder(source);
        check(order.at("status") == "partially_refunded", "Partial refund status");
        check(order.at("tickets").at(0).at("status") == "cancelled", "Returned ticket restored as cancelled");
        check(order.at("tickets").at(1).at("status") == "used", "Used ticket restored");
        check(order.at("tickets").at(1).at("order_id") == source.at("id"), "Ticket references order");
        check(order.at("tickets").at(1).at("seat_id") == 5, "Seat reference preserved");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] " << e.what() << '\n';
        return 1;
    }
}
