#include <iostream>

#include "http/account_actions.hpp"

#include <nlohmann/json.hpp>

#include "http/request.hpp"
#include "http/catalog_serializer.hpp"

#include "application/services/catalog_service.hpp"

#include "infrastructure/database.hpp"
#include "infrastructure/postgres/postgres_catalog_repository.hpp"

using json = nlohmann::json;

void sendJson(
    int status,
    const json& body,
    const std::string& allow = "GET, POST"
) {
    const char* reason;

    switch (status) {
        case 200:
            reason = "OK";
            break;

        case 400:
            reason = "Bad Request";
            break;

        case 404:
            reason = "Not Found";
            break;

        case 405:
            reason = "Method Not Allowed";
            break;

        case 413:
            reason = "Content Too Large";
            break;

        case 414:
            reason = "URI Too Long";
            break;

        case 415:
            reason = "Unsupported Media Type";
            break;

        default:
            reason = "Internal Server Error";
            break;
    }

    std::cout
        << "Status: "
        << status << " "
        << reason << "\r\n";

    std::cout
        << "Content-Type: application/json; "
        << "charset=UTF-8\r\n";

    std::cout
        << "Cache-Control: no-store\r\n";

    if (status == 405) {
        std::cout
            << "Allow: "
            << allow << "\r\n";
    }

    std::cout
        << "\r\n"
        << body.dump(4)
        << "\n";
}

int main() {

    std::string allowedMethods = "GET, POST";

    try {
        auto request = http::Request::read();

        auto actionIt =
            request.params.find("action");

        std::string action =
            actionIt == request.params.end()
                ? "validate"
                : actionIt->second;

	if (http::handleAccountAction(request, action)) {
    	    return 0;
	}

        if (action == "validate") {

            int sessionId =
                request.requirePositiveInt(
                    "session_id"
                );

            int seatId =
                request.requirePositiveInt(
                    "seat_id"
                );

            sendJson(200, {
                {"success", true},
                {"method", request.method},
                {
                    "message",
                    "Параметры успешно проверены"
                },
                {
                    "data",
                    {
                        {"session_id", sessionId},
                        {"seat_id", seatId}
                    }
                }
            });

            return 0;
        }

        if (
            action != "movies" &&
            action != "sessions" &&
            action != "seats"
        ) {
            throw http::RequestError(
                404,
                "Unknown action"
            );
        }

        allowedMethods = "GET";

        if (request.method != "GET") {
            throw http::RequestError(
                405,
                "Method not allowed"
            );
        }

        int sessionId = 0;

        if (action == "seats") {
            sessionId =
                request.requirePositiveInt(
                    "session_id"
                );
        }

        infrastructure::Database database;

        infrastructure::postgres::
            PostgresCatalogRepository repository(
                database
            );

        application::services::
            CatalogService catalog(repository);

        json data;

        if (action == "movies") {

            data = http::toJsonArray(
                catalog.getMovies()
            );

        } else if (action == "sessions") {

            data = http::toJsonArray(
                catalog.getSessions()
            );

        } else if (action == "seats") {

            auto seats = catalog.getSeats(
                sessionId
            );

            if (!seats.has_value()) {
                throw http::RequestError(
                    404,
                    "Session not found"
                );
            }

            data = http::toJsonArray(
                seats.value()
            );
        }

        sendJson(200, {
            {"success", true},
            {"action", action},
            {"count", data.size()},
            {"data", data}
        });

    } catch (const http::RequestError& error) {

        sendJson(
            error.status,
            {
                {"success", false},
                {"error", error.what()}
            },
            allowedMethods
        );

    } catch (const std::exception& error) {

        std::cerr << error.what() << "\n";

        sendJson(500, {
            {"success", false},
            {"error", "Internal server error"}
        });
    }

    return 0;
}
