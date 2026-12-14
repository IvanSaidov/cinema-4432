#include "infrastructure/postgres/postgres_booking_repository.hpp"

#include <nlohmann/json.hpp>

#include <limits>
#include <stdexcept>
#include <string>

namespace infrastructure::postgres {

namespace {

std::string toPostgresArray(
    const std::vector<int>& values
) {
    std::string result = "{";

    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0) {
            result += ",";
        }

        result += std::to_string(values[i]);
    }

    return result + "}";
}

std::optional<domain::BookingError>
mapBookingError(const std::string& state) {
    using domain::BookingError;

    if (state == "CB001")
        return BookingError::InvalidSessionId;

    if (state == "CB002")
        return BookingError::EmptySeatSelection;

    if (state == "CB003")
        return BookingError::InvalidSeatId;

    if (state == "CB004")
        return BookingError::DuplicateSeat;

    if (state == "CB005")
        return BookingError::SessionNotFound;

    if (state == "CB006")
        return BookingError::SessionAlreadyStarted;

    if (state == "CB007")
        return BookingError::SeatNotFound;

    if (state == "CB008")
        return BookingError::SeatUnavailable;

    return std::nullopt;
}

domain::TimePoint parseEpochMicroseconds(
    const char* value
) {
    return domain::TimePoint{
        std::chrono::duration_cast<
            domain::TimePoint::duration
        >(
            std::chrono::microseconds{
                std::stoll(value)
            }
        )
    };
}

}

PostgresBookingRepository::PostgresBookingRepository(
    Database& database,
    int actorId,
    std::optional<int> customerId
)
    : database_(database),
      actorId_(actorId),
      customerId_(customerId)
{
    if (
        actorId_ <= 0 ||
        (customerId_ && *customerId_ <= 0)
    ) {
        throw std::invalid_argument(
            "Invalid actor or customer identifier"
        );
    }
}

domain::BookingResult
PostgresBookingRepository::reserve(
    const domain::BookingRequest& request,
    std::chrono::seconds reservationDuration
) {
    using namespace domain;

    if (
        reservationDuration.count() <= 0 ||
        reservationDuration.count() >
            std::numeric_limits<int>::max()
    ) {
        throw std::invalid_argument(
            "Invalid reservation duration"
        );
    }

    try {
        auto result = database_.query(
            R"SQL(
                WITH booking AS MATERIALIZED (
                    SELECT cinema.reserve_booking(
                        $1::integer,
                        $2::integer,
                        $3::integer[],
                        $4::integer,
                        NULLIF($5, '')::integer
                    ) AS payload
                )
                SELECT
                    payload::text,
                    (
                        EXTRACT(EPOCH FROM
                            (payload->>'created_at')::timestamptz
                        ) * 1000000
                    )::bigint,
                    (
                        EXTRACT(EPOCH FROM
                            (payload->>'expires_at')::timestamptz
                        ) * 1000000
                    )::bigint
                FROM booking
            )SQL",
            {
                std::to_string(actorId_),
                std::to_string(request.sessionId),
                toPostgresArray(request.seatIds),
                std::to_string(reservationDuration.count()),
                customerId_
                    ? std::to_string(*customerId_)
                    : ""
            }
        );

        if (PQntuples(result.get()) != 1) {
            throw std::runtime_error(
                "Unexpected booking result"
            );
        }

        for (int column = 0; column < 3; ++column) {
            if (PQgetisnull(result.get(), 0, column)) {
                throw std::runtime_error(
                    "Incomplete booking result"
                );
            }
        }

        auto data = nlohmann::json::parse(
            PQgetvalue(result.get(), 0, 0)
        );

        if (
            data.at("status").get<std::string>()
                != "reserved"
        ) {
            throw std::runtime_error(
                "Unexpected order status"
            );
        }

        Order order{};

        order.id =
            data.at("id").get<std::string>();

        order.sessionId =
            data.at("session_id").get<int>();

        order.status =
            OrderStatus::Reserved;

        order.totalAmount =
            data.at("total_amount_minor").get<Money>();

        order.createdAt = parseEpochMicroseconds(
            PQgetvalue(result.get(), 0, 1)
        );

        order.expiresAt = parseEpochMicroseconds(
            PQgetvalue(result.get(), 0, 2)
        );

        for (const auto& item : data.at("items")) {
            order.items.push_back({
                item.at("seat_id").get<int>(),
                item.at("price_minor").get<Money>()
            });
        }

        return order;

    } catch (const DatabaseError& error) {

        auto businessError =
            mapBookingError(error.sqlState());

        if (businessError.has_value()) {
            return *businessError;
        }

        throw;
    }
}

}
