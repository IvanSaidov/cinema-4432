#include "http/admin_actions.hpp"

#include <optional>
#include <regex>

#include "application/services/authorization.hpp"
#include "infrastructure/postgres/postgres_admin_repository.hpp"

namespace http {

namespace {

std::string field(
    const Request& request,
    const std::string& name,
    std::size_t maxLength = 255
) {
    auto it = request.params.find(name);

    if (
        it == request.params.end() ||
        it->second.empty() ||
        it->second.size() > maxLength
    ) {
        throw RequestError(
            400,
            "Invalid parameter: " + name
        );
    }

    return it->second;
}

std::optional<int> optionalId(
    const Request& request,
    const std::string& name
) {
    if (!request.params.count(name)) {
        return std::nullopt;
    }

    return request.requirePositiveInt(name);
}

std::string seatType(const Request& request) {
    auto value = field(request, "seat_type", 8);
    if (value != "standard" && value != "vip") {
        throw RequestError(400, "Invalid seat type");
    }
    return value;
}

int ageRating(const Request& request) {
    auto value = field(request, "age_rating", 2);

    if (
        value != "0" &&
        value != "6" &&
        value != "12" &&
        value != "16" &&
        value != "18"
    ) {
        throw RequestError(
            400,
            "Invalid age rating"
        );
    }

    return std::stoi(value);
}

std::string price(const Request& request) {
    auto value = field(request, "base_price", 11);

    static const std::regex pattern(
        R"(^[0-9]{1,8}(\.[0-9]{1,2})?$)"
    );

    if (
        !std::regex_match(value, pattern) ||
        value.find_first_of("123456789") ==
            std::string::npos
    ) {
        throw RequestError(400, "Invalid price");
    }

    return value;
}

std::string startsAt(const Request& request) {
    auto value = field(request, "starts_at", 32);

    static const std::regex pattern(
        R"(^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}(\.[0-9]{1,6})?(Z|[+-][0-9]{2}:[0-9]{2})$)"
    );

    if (!std::regex_match(value, pattern)) {
        throw RequestError(
            400,
            "Timestamp with timezone required"
        );
    }

    return value;
}

std::string date(
    const Request& request,
    const std::string& name
) {
    auto value = field(request, name, 10);

    static const std::regex pattern(
        R"(^[0-9]{4}-[0-9]{2}-[0-9]{2}$)"
    );

    if (!std::regex_match(value, pattern)) {
        throw RequestError(400, "Invalid date");
    }

    return value;
}

}

bool isAdminReadAction(
    const std::string& action
) {
    return
        action == "halls" ||
        action == "hall_seats" ||
        action == "reports";
}

bool isAdminAction(
    const std::string& action
) {
    return
        isAdminReadAction(action) ||
        action == "save_film" ||
        action == "save_hall" ||
        action == "add_seat" ||
        action == "create_session" ||
        action == "move_session" ||
        action == "delete_film" ||
        action == "delete_session" ||
        action == "update_seat" ||
        action == "delete_seat" ||
        action == "delete_hall";
}

nlohmann::json executeAdminAction(
    const Request& request,
    const std::string& action,
    const domain::User& user,
    infrastructure::Database& database
) {
    if (!application::services::
            Authorization::canManageCatalog(user)) {
        throw RequestError(
            403,
            "Administrator privileges required"
        );
    }

    infrastructure::postgres::
        PostgresAdminRepository repository(
            database,
            user.id
        );

    if (action == "halls") {
        return repository.getHalls();
    }

    if (action == "hall_seats") {
        return repository.getHallSeats(
            request.requirePositiveInt("hall_id")
        );
    }

    if (action == "save_film") {

        int id = repository.saveFilm(
            optionalId(request, "id"),
            field(request, "title"),
            field(request, "genre", 100),
            request.requirePositiveInt(
                "duration_minutes"
            ),
            ageRating(request)
        );

        return {{"id", id}};
    }

    if (action == "save_hall") {

        int id = repository.saveHall(
            optionalId(request, "id"),
            field(request, "name", 100)
        );

        return {{"id", id}};
    }

    if (action == "add_seat") {

        int id = repository.addSeat(
            request.requirePositiveInt("hall_id"),
            request.requirePositiveInt("row_number"),
            request.requirePositiveInt("seat_number"),
            request.params.count("seat_type")
                ? std::optional<std::string>(seatType(request))
                : std::nullopt
        );

        return {{"id", id}};
    }

    if (action == "create_session") {

        int id = repository.createSession(
            request.requirePositiveInt("film_id"),
            request.requirePositiveInt("hall_id"),
            startsAt(request),
            price(request)
        );

        return {{"id", id}};
    }

    if (action == "move_session") {

        int id = repository.moveSession(
            request.requirePositiveInt("session_id"),
            startsAt(request),
            price(request)
        );

        return {{"id", id}};
    }

    if (action == "update_seat") {
        return {{"id", repository.updateSeat(
            request.requirePositiveInt("seat_id"),
            request.requirePositiveInt("row_number"),
            request.requirePositiveInt("seat_number"),
            seatType(request)
        )}};
    }
    if (action == "delete_seat") {
        return {{"id", repository.deleteSeat(request.requirePositiveInt("seat_id"))}};
    }
    if (action == "delete_hall") {
        return {{"id", repository.deleteHall(request.requirePositiveInt("hall_id"))}};
    }

    if (action == "delete_film") {

        int id = repository.deleteFilm(
            request.requirePositiveInt("film_id")
        );

        return {{"id", id}};
    }

    if (action == "delete_session") {

        int id = repository.deleteSession(
            request.requirePositiveInt("session_id")
        );

        return {{"id", id}};
    }

    if (action == "reports") {

        auto from = date(request, "date_from");
        auto to = date(request, "date_to");

        if (from > to) {
            throw RequestError(
                400,
                "Invalid report period"
            );
        }

        return repository.getReports(
            from,
            to,
            optionalId(request, "hall_id")
        );
    }

    throw RequestError(
        404,
        "Unknown admin action"
    );
}

}
