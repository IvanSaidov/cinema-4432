#include "infrastructure/postgres/postgres_order_repository.hpp"

#include <stdexcept>

namespace infrastructure::postgres {

PostgresOrderRepository::PostgresOrderRepository(
    Database& database,
    int actorId
)
    : database_(database),
      actorId_(actorId)
{
    if (actorId_ <= 0) {
        throw std::invalid_argument(
            "Invalid actor identifier"
        );
    }
}

std::optional<nlohmann::json>
PostgresOrderRepository::getOrder(
    const std::string& orderId
) {
    auto result = database_.query(
        R"SQL(
            WITH booking AS MATERIALIZED (
                SELECT cinema.get_order(
                    $1::integer,
                    $2::uuid
                ) AS payload
            )
            SELECT CASE
                WHEN payload IS NULL THEN NULL
                ELSE jsonb_build_object(
                    'id', payload->'id',
                    'customer_id', payload->'customer_id',
                    'session_id', payload->'session_id',
                    'status', payload->'status',
                    'created_at', payload->'created_at',
                    'expires_at', payload->'expires_at',
                    'paid_payment_id',
                        payload->'paid_payment_id',
                    'total_amount_minor',
                        ((payload->>'total_amount')::numeric
                            * 100)::bigint,
                    'items', (
                        SELECT COALESCE(
                            jsonb_agg(
                                item || jsonb_build_object(
                                    'price_minor',
                                    ((item->>'price')::numeric
                                        * 100)::bigint
                                )
                                ORDER BY
                                    (item->>'seat_id')::integer
                            ),
                            '[]'::jsonb
                        )
                        FROM jsonb_array_elements(
                            payload->'items'
                        ) AS items(item)
                    )
                )
            END
            FROM booking
        )SQL",
        {
            std::to_string(actorId_),
            orderId
        }
    );

    if (PQntuples(result.get()) != 1) {
        throw std::runtime_error(
            "Unexpected order query result"
        );
    }

    if (PQgetisnull(result.get(), 0, 0)) {
        return std::nullopt;
    }

    return nlohmann::json::parse(
        PQgetvalue(result.get(), 0, 0)
    );
}

std::string PostgresOrderRepository::cancelOrder(
    const std::string& orderId
) {
    auto result = database_.query(
        R"SQL(
            SELECT cinema.cancel_order(
                $1::integer,
                $2::uuid
            )
        )SQL",
        {
            std::to_string(actorId_),
            orderId
        }
    );

    if (
        PQntuples(result.get()) != 1 ||
        PQgetisnull(result.get(), 0, 0)
    ) {
        throw std::runtime_error(
            "Unexpected cancellation result"
        );
    }

    return PQgetvalue(result.get(), 0, 0);
}

}
