#include "http/account_actions.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "http/cookie.hpp"
#include "http/admin_actions.hpp"
#include "http/checkout_actions.hpp"
#include "http/uuid.hpp"
#include "http/order_serializer.hpp"
#include "infrastructure/postgres/postgres_order_repository.hpp"
#include "http/booking_request.hpp"
#include "http/checkout_serializer.hpp"

#include "application/services/auth_service.hpp"
#include "application/services/authorization.hpp"
#include "application/services/booking_service.hpp"

#include "infrastructure/database.hpp"
#include "infrastructure/postgres/postgres_auth_repository.hpp"
#include "infrastructure/postgres/postgres_booking_repository.hpp"
#include "infrastructure/security/sodium_auth_security.hpp"

namespace http {

namespace {

using json = nlohmann::json;

std::string env(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

const char* reason(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 503: return "Service Unavailable";
        default: return "Internal Server Error";
    }
}

void reply(
    int status,
    const json& body,
    const std::string& cookie = "",
    const std::string& allow = ""
) {
    std::cout
        << "Status: " << status << " "
        << reason(status) << "\r\n"
        << "Content-Type: application/json; charset=UTF-8\r\n"
        << "Cache-Control: no-store\r\n";

    if (!cookie.empty()) {
        std::cout << "Set-Cookie: " << cookie << "\r\n";
    }

    if (!allow.empty()) {
        std::cout << "Allow: " << allow << "\r\n";
    }

    std::cout << "\r\n" << body.dump(4) << '\n';
}

void success(
    const std::string& action,
    const json& data,
    int status = 200,
    const std::string& cookie = ""
) {
    reply(status, {
        {"success", true},
        {"action", action},
        {"data", data}
    }, cookie);
}

void failure(
    int status,
    const std::string& code,
    const std::string& message
) {
    reply(status, {
        {"success", false},
        {"code", code},
        {"error", message}
    });
}

const std::string& requireField(
    const Request& request,
    const std::string& name
) {
    auto it = request.params.find(name);

    if (it == request.params.end() || it->second.empty()) {
        throw RequestError(
            400,
            "Missing parameter: " + name
        );
    }

    return it->second;
}

const char* roleName(domain::UserRole role) {
    using domain::UserRole;

    switch (role) {
        case UserRole::Customer: return "customer";
        case UserRole::Cashier: return "cashier";
        case UserRole::Controller: return "controller";
        case UserRole::Admin: return "admin";
    }

    throw std::runtime_error("Unknown user role");
}

json userJson(const domain::User& user) {
    return {
        {"id", user.id},
        {"name", user.name},
        {"role", roleName(user.role)}
    };
}

void bookingFailure(domain::BookingError error) {
    using domain::BookingError;

    switch (error) {
        case BookingError::InvalidSessionId:
        case BookingError::InvalidSeatId:
        case BookingError::EmptySeatSelection:
        case BookingError::TooManySeats:
            return failure(
                400, "INVALID_PARAMETER",
                "Invalid booking parameters"
            );

        case BookingError::DuplicateSeat:
            return failure(
                400, "DUPLICATE_SEAT",
                "Duplicate seat"
            );

        case BookingError::SessionNotFound:
            return failure(
                404, "SESSION_NOT_FOUND",
                "Session not found"
            );

        case BookingError::SessionAlreadyStarted:
            return failure(
                409, "SESSION_ALREADY_STARTED",
                "Session already started"
            );

        case BookingError::SeatNotFound:
            return failure(
                404, "SEAT_NOT_FOUND",
                "Seat not found"
            );

        case BookingError::SeatUnavailable:
            return failure(
                409, "SEAT_UNAVAILABLE",
                "Seat unavailable"
            );
    }
}

}

bool handleAccountAction(
    const Request& request,
    const std::string& action
) {
    if (
        action != "register" &&
        action != "login" &&
        action != "logout" &&
        action != "me" &&
        action != "reserve" &&
        action != "order" &&
        action != "orders" &&
        action != "find_customer" &&
        action != "cancel" &&
        !isAdminAction(action) &&
        !isCheckoutAction(action)
    ) {
        return false;
    }

    const std::string method =
        (action == "me" ||
         action == "order" ||
         action == "orders" ||
         action == "find_customer" ||
         isAdminReadAction(action)) ? "GET" : "POST";

    if (request.method != method) {
        reply(405, {
            {"success", false},
            {"code", "METHOD_NOT_ALLOWED"},
            {"error", "Method not allowed"}
        }, "", method);

        return true;
    }

    // Only the configured origin may perform mutations.
    auto origin = env("CINEMA_ORIGIN");

    if (origin.empty()) {
        origin = "http://127.0.0.1:8081";
    }

    if (
        method == "POST" &&
        env("HTTP_ORIGIN") != origin
    ) {
        failure(403, "FORBIDDEN", "Invalid request origin");
        return true;
    }

    // Maintenance keeps reads and session management available.
    if (method == "POST" && action != "login" && action != "logout" &&
        env("CINEMA_MAINTENANCE_MODE") == "1") {
        failure(503, "MAINTENANCE_MODE", "Business operations are temporarily read-only");
        return true;
    }

    const bool secure = origin.rfind("https://", 0) == 0;

    try {
        infrastructure::Database database;

        infrastructure::postgres::
            PostgresAuthRepository repository(database);

        infrastructure::security::
            SodiumAuthSecurity security;

        application::services::
            AuthService auth(repository, security);

        auto token = getSessionCookie(
            env("HTTP_COOKIE")
        );

        if (action == "register") {

            const auto email =
                requireField(request, "email");

            const auto password =
                requireField(request, "password");

            const auto name =
                requireField(request, "name");

            if (
                email.size() > 254 ||
                email.find('@') == std::string::npos ||
                password.size() < 8 ||
                password.size() > 1024 ||
                name.size() > 200
            ) {
                failure(
                    400, "INVALID_PARAMETER",
                    "Invalid registration data"
                );

                return true;
            }

            auto hash =
                infrastructure::security::
                    Crypto::hashPassword(password);

            int id = repository.registerCustomer(
                email, hash, name
            );

            success(action, {
                {"id", id},
                {"name", name},
                {"role", "customer"}
            }, 201);

            return true;
        }

        if (action == "login") {

            auto session = auth.login(
                requireField(request, "email"),
                requireField(request, "password")
            );

            if (!session) {
                failure(
                    401, "INVALID_CREDENTIALS",
                    "Invalid email or password"
                );

                return true;
            }

            success(
                action,
                userJson(session->user),
                200,
                makeSessionCookie(session->token, secure)
            );

            return true;
        }

        if (action == "logout") {

            if (token) {
                auth.logout(*token);
            }

            success(
                action,
                {{"logged_out", true}},
                200,
                clearSessionCookie(secure)
            );

            return true;
        }

        auto user = token
            ? auth.authenticate(*token)
            : std::nullopt;

        if (!user) {
            failure(
                401, "UNAUTHORIZED",
                "Authentication required"
            );

            return true;
        }

        if (action == "me") {
            success(action, userJson(*user));
            return true;
        }

        if (isCheckoutAction(action)) {
            success(
                action,
                executeCheckoutAction(
                    request, action, *user, database
                )
            );
            return true;
        }

        if (isAdminAction(action)) {

            if (!application::services::
                    Authorization::canManageCatalog(*user)) {
                failure(
                    403, "FORBIDDEN",
                    "Administrator privileges required"
                );
                return true;
            }

            success(
                action,
                executeAdminAction(
                    request, action, *user, database
                )
            );

            return true;
        }

        if (action == "find_customer") {

            if (user->role != domain::UserRole::Cashier) {
                failure(
                    403, "FORBIDDEN",
                    "Cashier privileges required"
                );
                return true;
            }

            const auto email =
                requireField(request, "email");

            if (
                email.size() > 254 ||
                email.find('@') == std::string::npos
            ) {
                failure(
                    400, "INVALID_PARAMETER",
                    "Invalid email"
                );
                return true;
            }

            auto result = database.query(
                "SELECT cinema.find_customer($1::integer, $2::text)",
                {
                    std::to_string(user->id),
                    email
                }
            );

            if (PQntuples(result.get()) != 1) {
                throw std::runtime_error(
                    "Unexpected customer lookup result"
                );
            }

            if (PQgetisnull(result.get(), 0, 0)) {
                failure(
                    404, "CUSTOMER_NOT_FOUND",
                    "Customer not found"
                );
                return true;
            }

            auto customer = nlohmann::json::parse(
                PQgetvalue(result.get(), 0, 0)
            );

            if (customer.is_null()) {
                failure(
                    404, "CUSTOMER_NOT_FOUND",
                    "Customer not found"
                );
                return true;
            }

            if (!customer.is_object()) {
                throw std::runtime_error(
                    "Invalid customer lookup result"
                );
            }

            success(action, {
                {"id", customer.at("id")},
                {"name", customer.at("name")},
                {"email", customer.at("email")}
            });

            return true;
        }

        if (action == "orders") {

            if (!application::services::
                    Authorization::canBook(*user)) {
                failure(
                    403, "FORBIDDEN",
                    "Order history forbidden"
                );
                return true;
            }

            auto result = database.query(
                "SELECT cinema.list_orders($1::integer)",
                {std::to_string(user->id)}
            );

            if (
                PQntuples(result.get()) != 1 ||
                PQgetisnull(result.get(), 0, 0)
            ) {
                throw std::runtime_error(
                    "Unexpected order history result"
                );
            }

            auto source = nlohmann::json::parse(
                PQgetvalue(result.get(), 0, 0)
            );

            if (!source.is_array()) {
                throw std::runtime_error(
                    "Invalid order history format"
                );
            }

            auto orders = nlohmann::json::array();

            for (const auto& order : source) {
                orders.push_back(
                    serializeStoredOrder(order)
                );
            }

            success(action, orders);
            return true;
        }

        if (action == "order" || action == "cancel") {

            const auto orderId =
                requireField(request, "order_id");

            if (!isValidUuid(orderId)) {
                failure(
                    400, "INVALID_PARAMETER",
                    "Invalid order identifier"
                );
                return true;
            }

            infrastructure::postgres::
                PostgresOrderRepository orders(
                    database,
                    user->id
                );

            if (action == "order") {

                auto order = orders.getOrder(orderId);

                if (!order) {
                    failure(
                        404, "ORDER_NOT_FOUND",
                        "Order not found"
                    );
                    return true;
                }

                success(
                    action,
                    serializeStoredOrder(*order)
                );

                return true;
            }

            if (!application::services::
                    Authorization::canBook(*user)) {
                failure(
                    403, "FORBIDDEN",
                    "Cancellation forbidden"
                );
                return true;
            }

            auto status = orders.cancelOrder(orderId);

            if (status == "expired") {
                failure(
                    409, "RESERVATION_EXPIRED",
                    "Reservation expired"
                );
                return true;
            }

            if (status != "cancelled") {
                throw std::runtime_error(
                    "Unexpected cancellation status"
                );
            }

            success(action, {
                {"id", orderId},
                {"status", status}
            });

            return true;
        }

        if (action == "reserve") {

            if (!application::services::
                    Authorization::canBook(*user)) {
                failure(
                    403, "FORBIDDEN",
                    "Booking is forbidden"
                );

                return true;
            }

            std::optional<int> customerId;

            if (request.params.count("customer_id")) {

                if (user->role != domain::UserRole::Cashier) {
                    failure(
                        403, "FORBIDDEN",
                        "Only cashier may specify customer"
                    );

                    return true;
                }

                customerId = request.requirePositiveInt(
                    "customer_id"
                );
            }

            auto bookingRequest =
                parseBookingRequest(request);

            infrastructure::postgres::
                PostgresBookingRepository bookingRepository(
                    database,
                    user->id,
                    customerId
                );

            application::services::
                BookingService booking(bookingRepository);

            auto result = booking.reserve(bookingRequest);

            if (auto* order =
                    std::get_if<domain::Order>(&result)) {

                success(action, toJson(*order), 201);

            } else {

                bookingFailure(
                    std::get<domain::BookingError>(result)
                );
            }

            return true;
        }

    } catch (const CheckoutActionError& error) {

        failure(error.status, error.code, error.what());

    } catch (const RequestError& error) {

        failure(
            error.status,
            "INVALID_PARAMETER",
            error.what()
        );

    } catch (const infrastructure::DatabaseError& error) {

        const auto& state = error.sqlState();

        if (
            (action == "delete_film" ||
             action == "delete_session" ||
             action == "delete_hall" ||
             action == "delete_seat" ||
             action == "update_seat") &&
            (state == "23503" || state == "P0001")
        ) {
            failure(
                409, "OBJECT_IN_USE",
                "Object cannot be deleted in its current state"
            );
            return true;
        }

        if (isCheckoutAction(action)) {
            if (state == "CP001") {
                failure(409, "PAYMENT_CONFLICT", "Payment conflict");
                return true;
            }

            if (state == "CR001") {
                failure(409, "SESSION_ALREADY_STARTED", "Refund period ended");
                return true;
            }

            if (state == "CT001") {
                failure(400, "INVALID_PARAMETER", "Invalid ticket");
                return true;
            }

            if (state == "CT002") {
                failure(404, "TICKET_NOT_FOUND", "Ticket not found");
                return true;
            }

            if (state == "CT003") {
                failure(409, "TICKET_ALREADY_USED", "Ticket already used");
                return true;
            }

            if (state == "CT004") {
                failure(409, "TICKET_CANCELLED", "Ticket cancelled");
                return true;
            }

            if (state == "CT005") {
                failure(409, "REFUND_PENDING", "Refund pending");
                return true;
            }

            if (state == "CT006") {
                failure(409, "TICKET_SESSION_MISMATCH", "Wrong session");
                return true;
            }

            if (state == "P0001" || state == "23505") {
                failure(409, "INVALID_STATE", "Operation conflicts with current state");
                return true;
            }
        }

        if (
            error.sqlState() == "P0002" &&
            (action == "order" || action == "cancel")
        ) {

            failure(
                404, "ORDER_NOT_FOUND",
                "Order not found"
            );

        } else if (
            error.sqlState() == "P0001" &&
            action == "cancel"
        ) {

            failure(
                409, "ORDER_ALREADY_PAID",
                "Paid order requires refund"
            );

        } else if (
            isAdminAction(action) &&
            error.sqlState() == "23P01"
        ) {

            failure(
                409, "SESSION_OVERLAP",
                "Sessions overlap"
            );

        } else if (
            isAdminAction(action) &&
            error.sqlState() == "23505"
        ) {

            failure(
                409, "DUPLICATE_OBJECT",
                "Object already exists"
            );

        } else if (
            isAdminAction(action) &&
            error.sqlState() == "P0001"
        ) {

            failure(
                409, "INVALID_STATE",
                "Operation conflicts with current state"
            );

        } else if (
            isAdminAction(action) &&
            error.sqlState() == "P0002"
        ) {

            failure(
                404, "OBJECT_NOT_FOUND",
                "Object not found"
            );

        } else if (
            isAdminAction(action) &&
            (
                error.sqlState() == "22007" ||
                error.sqlState() == "22008" ||
                error.sqlState() == "22003" ||
                error.sqlState() == "23503"
            )
        ) {

            failure(
                400, "INVALID_PARAMETER",
                "Invalid administrative parameters"
            );

        } else if (error.sqlState() == "42501") {

            failure(403, "FORBIDDEN", "Access denied");

        } else if (
            error.sqlState() == "23505" &&
            action == "register"
        ) {

            failure(
                409, "EMAIL_ALREADY_EXISTS",
                "Account already exists"
            );

        } else if (
            error.sqlState() == "22023" ||
            error.sqlState() == "23514"
        ) {

            failure(
                400, "INVALID_PARAMETER",
                "Invalid input data"
            );

        } else {

            std::cerr << "Database SQLSTATE: "
                      << error.sqlState() << '\n';

            failure(
                500, "INTERNAL_ERROR",
                "Database operation failed"
            );
        }

    } catch (const std::exception&) {

        failure(
            500, "INTERNAL_ERROR",
            "Internal server error"
        );
    }

    return true;
}

}
