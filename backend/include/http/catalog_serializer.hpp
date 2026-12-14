#pragma once

#include <stdexcept>
#include <nlohmann/json.hpp>
#include <vector>
#include "domain/film.hpp"
#include "domain/session.hpp"
#include "domain/seat.hpp"

namespace http {

inline nlohmann::json toJson(
    const domain::Film& film
) {
    return {
        {"id", film.id},
        {"title", film.title},
        {"genre", film.genre},
        {"duration_minutes", film.durationMinutes},
        {"age_rating", film.ageRating}
    };
}

inline nlohmann::json toJson(
    const domain::Session& session
) {
    return {
        {"id", session.id},
        {"film_id", session.filmId},
        {"film_title", session.filmTitle},
        {"hall_id", session.hallId},
        {"hall_name", session.hallName},
        {"starts_at", session.startsAt},
        {"base_price", session.basePrice},
        {"available_seats", session.availableSeats},
        {"total_seats", session.totalSeats}
    };
}

inline const char* toString(
    domain::SeatStatus status
) {
    switch (status) {
        case domain::SeatStatus::Available:
            return "available";

        case domain::SeatStatus::Reserved:
            return "reserved";

        case domain::SeatStatus::Sold:
            return "sold";
    }

    throw std::runtime_error(
        "Invalid SeatStatus"
    );
}

inline nlohmann::json toJson(
    const domain::Seat& seat
) {
    return {
        {"id", seat.id},
        {"row_number", seat.rowNumber},
        {"seat_number", seat.seatNumber},
        {"status", toString(seat.status)},
        {"seat_type", seat.seatType}
    };
}

template<typename T>
nlohmann::json toJsonArray(
    const std::vector<T>& items
) {
    auto result = nlohmann::json::array();

    for (const auto& item : items) {
        result.push_back(toJson(item));
    }

    return result;
}

}
