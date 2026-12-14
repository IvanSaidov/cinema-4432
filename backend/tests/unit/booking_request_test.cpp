#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "http/booking_request.hpp"

void check(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] " << message << '\n';
}

bool rejects(
    const http::Request& request,
    int expectedStatus
) {
    try {
        http::parseBookingRequest(request);
        return false;

    } catch (const http::RequestError& error) {
        return error.status == expectedStatus;
    }
}

int main() {
    try {
        http::Request validRequest{
            "POST",
            {
                {"session_id", "1"},
                {"seat_ids", "4,5,6"}
            }
        };

        auto booking =
            http::parseBookingRequest(validRequest);

        check(
            booking.sessionId == 1,
            "Session identifier parsed"
        );

        check(
            booking.seatIds ==
                std::vector<int>{4, 5, 6},
            "Multiple seat identifiers parsed"
        );

        check(
            rejects(
                {"GET", validRequest.params},
                405
            ),
            "GET booking rejected"
        );

        check(
            rejects(
                {"POST", {{"session_id", "1"}}},
                400
            ),
            "Missing seats rejected"
        );

        check(
            rejects(
                {"POST", {{"seat_ids", "1,2"}}},
                400
            ),
            "Missing session rejected"
        );

        for (const std::string value : {
            "",
            "-1",
            "0",
            "abc",
            "1,abc",
            "1,,2",
            "1,",
            ",1",
            "1.5",
            "1, 2",
            "999999999999999999999"
        }) {
            check(
                rejects(
                    {
                        "POST",
                        {
                            {"session_id", "1"},
                            {"seat_ids", value}
                        }
                    },
                    400
                ),
                "Invalid seat list rejected: " + value
            );
        }

        validRequest.params["seat_ids"] = "1,2,3,4,5,6,7,8,9,10";
        check(http::parseBookingRequest(validRequest).seatIds.size() == 10,
              "10 seats accepted");
        validRequest.params["seat_ids"] += ",11";
        check(rejects(validRequest, 400), "11 seats rejected");

        std::cout
            << "\nAll booking request tests passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr
            << "[FAIL] "
            << error.what()
            << '\n';

        return 1;
    }
}
