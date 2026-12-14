#pragma once

#include <charconv>
#include <string>
#include <vector>

#include "http/request.hpp"
#include "domain/booking.hpp"

namespace http {

inline domain::BookingRequest parseBookingRequest(
    const Request& request
) {
    if (request.method != "POST") {
        throw RequestError(
            405,
            "Method not allowed"
        );
    }

    int sessionId =
        request.requirePositiveInt("session_id");

    auto it = request.params.find("seat_ids");

    if (
        it == request.params.end() ||
        it->second.empty()
    ) {
        throw RequestError(
            400,
            "Missing parameter: seat_ids"
        );
    }

    const std::string& value = it->second;

    std::vector<int> seatIds;

    std::size_t start = 0;

    while (true) {

        auto separator = value.find(',', start);

        auto end =
            separator == std::string::npos
                ? value.size()
                : separator;

        if (start == end) {
            throw RequestError(
                400,
                "Invalid parameter: seat_ids"
            );
        }

        int seatId = 0;

        const char* first =
            value.data() + start;

        const char* last =
            value.data() + end;

        auto result = std::from_chars(
            first,
            last,
            seatId
        );

        if (
            result.ec != std::errc{} ||
            result.ptr != last ||
            seatId <= 0
        ) {
            throw RequestError(
                400,
                "Invalid parameter: seat_ids"
            );
        }

        seatIds.push_back(seatId);
        if (seatIds.size() > domain::MaxSeatsPerOrder) {
            throw RequestError(400, "Maximum 10 seats per order");
        }

        if (separator == std::string::npos) {
            break;
        }

        start = separator + 1;
    }

    return domain::BookingRequest{
        sessionId,
        seatIds
    };
}

}
