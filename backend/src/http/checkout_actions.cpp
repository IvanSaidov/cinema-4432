#include "http/checkout_actions.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <vector>

#include "http/uuid.hpp"
#include "infrastructure/payment/demo_payment_gateway.hpp"
#include <iostream>
#include "http/order_serializer.hpp"

#include "application/services/authorization.hpp"
#include "infrastructure/postgres/postgres_order_repository.hpp"

namespace http {

namespace {

using json = nlohmann::json;
using infrastructure::Database;
using infrastructure::DatabaseError;

using application::ports::IPaymentGateway;

// Operational log, not the transactional audit journal. Never log ticket
// tokens, passwords, cookies or customer email addresses here.
void logCheckout(const domain::User& user, const char* action,
                 const std::string& outcome) {
    std::clog << json{{"event", action}, {"actor_id", user.id},
                      {"outcome", outcome}}.dump() << '\n';
}

[[noreturn]] void reject(
    int status,
    const std::string& code,
    const std::string& message
) {
    throw CheckoutActionError(status, code, message);
}

std::string uuidField(
    const Request& request,
    const std::string& name
) {
    auto it = request.params.find(name);

    if (
        it == request.params.end() ||
        !isValidUuid(it->second)
    ) {
        reject(
            400,
            "INVALID_PARAMETER",
            "Invalid UUID: " + name
        );
    }

    auto value = it->second;

    std::transform(
        value.begin(),
        value.end(),
        value.begin(),
        [](char c) {
            return c >= 'A' && c <= 'F'
                ? static_cast<char>(c - 'A' + 'a')
                : c;
        }
    );

    return value;
}

class CheckoutRepository {
public:
    CheckoutRepository(Database& database, int actorId, std::string provider)
        : database_(database),
          actor_(std::to_string(actorId)), provider_(provider)
    {
    }

    std::optional<json> payment(
        const std::string& attempt
    ) {
        return one(
            R"SQL(
                SELECT row_to_json(p)::text
                FROM cinema.get_payment(
                    $1::integer,
                    $2::text,
                    $3::text
                ) p
            )SQL",
            {actor_, provider_, attempt}
        );
    }

    void recordPayment(
        const std::string& order,
        const std::string& attempt,
        std::int64_t amount,
        bool approved
    ) {
        database_.query(
            R"SQL(
                SELECT *
                FROM cinema.record_payment(
                    $1::uuid,
                    $2::text,
                    $3::text,
                    $4::numeric / 100,
                    $5::boolean
                )
            )SQL",
            {
                order,
                provider_,
                attempt,
                std::to_string(amount),
                approved ? "true" : "false"
            }
        );
    }

    std::optional<json> refundContext(
        const std::string& ticket
    ) {
        return one(
            R"SQL(
                SELECT row_to_json(r)::text
                FROM cinema.get_ticket_refund_context(
                    $1::integer,
                    $2::uuid
                ) r
            )SQL",
            {actor_, ticket}
        );
    }

    std::string beginRefund(
        const std::string& paymentId,
        const std::string& ticket,
        const std::string& requestId
    ) {
        auto result = database_.query(
            R"SQL(
                SELECT cinema.begin_refund(
                    $1::integer,
                    $2::bigint,
                    NULLIF($3, '')::uuid,
                    $4::text
                )
            )SQL",
            {actor_, paymentId, ticket, requestId}
        );

        if (
            PQntuples(result.get()) != 1 ||
            PQgetisnull(result.get(), 0, 0)
        ) {
            throw std::runtime_error(
                "Missing refund identifier"
            );
        }

        return PQgetvalue(result.get(), 0, 0);
    }

    json refundResult(const std::string& refundId) {
        auto result = one(
            R"SQL(
                SELECT row_to_json(r)::text
                FROM cinema.get_refund_result(
                    $1::integer,
                    $2::bigint
                ) r
            )SQL",
            {actor_, refundId}
        );

        if (!result) {
            throw std::runtime_error(
                "Missing refund result"
            );
        }

        return *result;
    }

    json refundRequest(const std::string& refundId) {
        auto result = one(R"SQL(
            SELECT (to_jsonb(r) || jsonb_build_object(
                'amount_minor', (r.amount * 100)::bigint))::text
            FROM cinema.get_refund_request($1::integer,$2::bigint) r
        )SQL", {actor_, refundId});
        if (!result) throw std::runtime_error("Missing refund request");
        return *result;
    }

    void settleRefund(const std::string& refundId, bool approved) {
        database_.query(
            R"SQL(
                SELECT cinema.settle_refund(
                    $1::bigint,
                    $2::boolean
                )
            )SQL",
            {refundId, approved ? "true" : "false"}
        );
    }

    json redeem(
        const std::string& ticket,
        int session
    ) {
        auto result = one(
            R"SQL(
                WITH redeemed AS MATERIALIZED (
                    SELECT cinema.redeem_ticket_details(
                        $1::integer,
                        $2::uuid,
                        $3::integer
                    ) AS payload
                )
                SELECT (
                    r.payload || jsonb_build_object(
                        'row_number', p.row_number,
                        'seat_number', p.seat_number,
                        'hall_name', h.name,
                        'film_title', f.title
                    )
                )::text
                FROM redeemed r
                JOIN cinema_dev.seats p
                    ON p.id = (r.payload->>'seat_id')::integer
                JOIN cinema_dev.sessions s
                    ON s.id = (r.payload->>'session_id')::integer
                JOIN cinema_dev.halls h
                    ON h.id = s.hall_id
                JOIN cinema_dev.films f
                    ON f.id = s.film_id
            )SQL",
            {
                actor_,
                ticket,
                std::to_string(session)
            }
        );

        if (!result) {
            throw std::runtime_error(
                "Missing ticket result"
            );
        }

        return *result;
    }

private:
    Database& database_;
    std::string actor_;
    std::string provider_;

    std::optional<json> one(
        const std::string& sql,
        const std::vector<std::string>& params
    ) {
        auto result = database_.query(sql, params);

        if (PQntuples(result.get()) == 0) {
            return std::nullopt;
        }

        if (PQntuples(result.get()) != 1) {
            throw std::runtime_error(
                "Unexpected result count"
            );
        }

        if (PQgetisnull(result.get(), 0, 0)) {
            return std::nullopt;
        }

        return json::parse(
            PQgetvalue(result.get(), 0, 0)
        );
    }
};

std::string numericId(const json& value) {
    return std::to_string(
        value.get<std::int64_t>()
    );
}

// Server-controlled educational payment provider.
// The browser cannot choose the amount or payment result.
json finishRefund(
    CheckoutRepository& repository,
    const std::string& refundId,
    IPaymentGateway& gateway
) {
    auto result = repository.refundResult(refundId);

    if (result.at("refund_status") == "pending") {

        auto request = repository.refundRequest(refundId);
        if (request.at("provider") != gateway.provider()) {
            throw std::runtime_error("Refund provider mismatch");
        }
        const bool approved = gateway.refund({
            request.at("request_id").get<std::string>(),
            request.at("payment_external_id").get<std::string>(),
            request.at("amount_minor").get<std::int64_t>(),
            request.at("currency").get<std::string>()
        });
        repository.settleRefund(refundId, approved);

        result = repository.refundResult(refundId);
    }

    if (result.at("refund_status") != "succeeded") {
        reject(
            409,
            "REFUND_FAILED",
            "Refund was not completed"
        );
    }

    return {
        {"refund_id", numericId(result.at("refund_id"))},
        {"ticket_id", result.at("ticket_id")},
        {"order_id", result.at("order_id")},
        {"payment_id", numericId(result.at("payment_id"))},
        {"amount", result.at("amount_minor")},
        {"status", result.at("refund_status")},
        {"ticket_status", result.at("ticket_status")},
        {"order_status", result.at("order_status")},
        {"refunded_at", result.at("settled_at")}
    };
}

json pay(
    const Request& request,
    const domain::User& user,
    Database& database,
    CheckoutRepository& repository,
    IPaymentGateway& gateway
) {
    const auto orderId = uuidField(request, "order_id");
    const auto attempt = uuidField(request, "attempt_id");

    infrastructure::postgres::PostgresOrderRepository
        orders(database, user.id);

    auto order = orders.getOrder(orderId);

    if (!order) {
        reject(404, "ORDER_NOT_FOUND", "Order not found");
    }

    auto payment = repository.payment(attempt);

    if (
        payment &&
        payment->at("order_id") != orderId
    ) {
        reject(
            409,
            "PAYMENT_CONFLICT",
            "Payment belongs to another order"
        );
    }

    if (!payment) {
        const auto status =
            order->at("status").get<std::string>();

        if (status == "expired") {
            reject(
                409,
                "RESERVATION_EXPIRED",
                "Reservation expired"
            );
        }

        if (status == "cancelled") {
            reject(
                409,
                "ORDER_CANCELLED",
                "Order cancelled"
            );
        }

        if (status != "reserved") {
            reject(
                409,
                "ORDER_ALREADY_PAID",
                "Order already paid"
            );
        }

        const auto amount =
            order->at("total_amount_minor")
                .get<std::int64_t>();

        repository.recordPayment(
            orderId,
            attempt,
            amount,
            gateway.pay({orderId, attempt, amount, "RUB"})
        );

        payment = repository.payment(attempt);
    }

    order = orders.getOrder(orderId);

    if (!order || !payment) {
        throw std::runtime_error(
            "Cannot retrieve payment result"
        );
    }

    auto current = serializeStoredOrder(*order);
    const auto status =
        payment->at("payment_status")
            .get<std::string>();

    json tickets = json::array();

    if (status == "succeeded") {
        tickets = current.at("tickets");
    }

    return {
        {"order_id", orderId},
        {"order_status", current.at("status")},
        {"payment", {
            {"id", numericId(payment->at("payment_id"))},
            {"status", status},
            {"amount", payment->at("amount_minor")},
            {"paid_at", payment->at("recorded_at")},
            {"compensation_status",
                payment->at("compensation_status")}
        }},
        {"tickets", tickets}
    };
}

json refund(
    const Request& request,
    CheckoutRepository& repository,
    IPaymentGateway& gateway
) {
    const auto ticket = uuidField(request, "ticket_id");

    auto context = repository.refundContext(ticket);

    if (!context) {
        reject(404, "TICKET_NOT_FOUND", "Ticket not found");
    }

    const auto eligibility =
        context->at("eligibility").get<std::string>();

    if (eligibility == "used") {
        reject(
            409,
            "TICKET_ALREADY_USED",
            "Ticket already used"
        );
    }

    std::string refundId;

    try {
        refundId = repository.beginRefund(
            numericId(context->at("payment_id")),
            ticket,
            "ticket-refund:" + ticket
        );

    } catch (const DatabaseError& error) {

        if (
            error.sqlState() == "P0001" &&
            eligibility == "cancelled"
        ) {
            reject(
                409,
                "TICKET_CANCELLED",
                "Ticket cancelled"
            );
        }

        throw;
    }

    return finishRefund(repository, refundId, gateway);
}

json compensate(
    const Request& request,
    CheckoutRepository& repository,
    IPaymentGateway& gateway
) {
    const auto orderId = uuidField(request, "order_id");
    const auto attempt = uuidField(request, "attempt_id");

    auto payment = repository.payment(attempt);

    if (!payment || payment->at("order_id") != orderId) {
        reject(
            404,
            "PAYMENT_NOT_FOUND",
            "Payment not found"
        );
    }

    if (payment->at("payment_status") != "unapplied") {
        reject(
            409,
            "INVALID_STATE",
            "Payment does not require compensation"
        );
    }

    const auto paymentId =
        numericId(payment->at("payment_id"));

    auto refundId = repository.beginRefund(
        paymentId,
        "",
        "compensation:" + paymentId
    );

    return finishRefund(repository, refundId, gateway);
}

}

bool isCheckoutAction(const std::string& action) {
    return
        action == "pay" ||
        action == "refund" ||
        action == "validate_ticket" ||
        action == "compensate_payment";
}

nlohmann::json executeCheckoutAction(
    const Request& request,
    const std::string& action,
    const domain::User& user,
    Database& database
) {
    using application::services::Authorization;

    infrastructure::payment::DemoPaymentGateway gateway;
    CheckoutRepository repository(database, user.id, gateway.provider());

    if (action == "validate_ticket") {

        if (!Authorization::canValidateTicket(user)) {
            reject(403, "FORBIDDEN", "Controller required");
        }

        auto result = repository.redeem(
            uuidField(request, "ticket_id"),
            request.requirePositiveInt("session_id")
        );

        result["price"] = result.at("price_minor");
        result.erase("price_minor");
        logCheckout(user, "validate_ticket", "used");

        return result;
    }

    if (action == "compensate_payment") {

        if (user.role != domain::UserRole::Cashier) {
            reject(403, "FORBIDDEN", "Cashier required");
        }

        auto result = compensate(request, repository, gateway);
        logCheckout(user, "compensate_payment", result.at("status").get<std::string>());
        return result;
    }

    if (!Authorization::canBook(user)) {
        reject(403, "FORBIDDEN", "Operation forbidden");
    }

    if (action == "pay") {
        auto result = pay(request, user, database, repository, gateway);
        logCheckout(user, "pay", result.at("payment").at("status").get<std::string>());
        return result;
    }

    if (action == "refund") {
        auto result = refund(request, repository, gateway);
        logCheckout(user, "refund", result.at("status").get<std::string>());
        return result;
    }

    reject(404, "UNKNOWN_ACTION", "Unknown action");
}

}
