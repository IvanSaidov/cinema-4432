#include <iostream>
#include <nlohmann/json.hpp>

#include "http/request.hpp"

using json = nlohmann::json;

void sendJson(int status, const json& body) {
    const char* reason;

    switch (status) {
        case 200: reason = "OK"; break;
        case 400: reason = "Bad Request"; break;
        case 405: reason = "Method Not Allowed"; break;
        case 413: reason = "Content Too Large"; break;
        case 414: reason = "URI Too Long"; break;
        case 415: reason = "Unsupported Media Type"; break;
        default: reason = "Internal Server Error"; break;
    }

    std::cout << "Status: " << status << " " << reason << "\r\n";
    std::cout << "Content-Type: application/json; charset=UTF-8\r\n";
    std::cout << "Cache-Control: no-store\r\n";

    if (status == 405) {
        std::cout << "Allow: GET, POST\r\n";
    }

    std::cout << "\r\n";
    std::cout << body.dump(4) << "\n";
}

int main() {
    try {
        auto request = http::Request::read();

        int sessionId = request.requirePositiveInt("session_id");
        int seatId = request.requirePositiveInt("seat_id");

        sendJson(200, {
            {"success", true},
            {"method", request.method},
            {"message", "Параметры успешно проверены"},
            {"data", {
                {"session_id", sessionId},
                {"seat_id", seatId}
            }}
        });

    } catch (const http::RequestError& error) {
        sendJson(error.status, {
            {"success", false},
            {"error", error.what()}
        });

    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";

        sendJson(500, {
            {"success", false},
            {"error", "Internal server error"}
        });
    }

    return 0;
}
