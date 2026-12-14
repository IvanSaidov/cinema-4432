#include <iostream>
#include <stdexcept>
#include <string>

#include "application/services/catalog_service.hpp"

#include "infrastructure/memory/in_memory_catalog_repository.hpp"

#include "http/catalog_serializer.hpp"

void check(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] " << message << '\n';
}

int main() {
    using namespace domain;

    try {
        infrastructure::memory::
            InMemoryCatalogRepository repository(
                {
                    Film{
                        1,
                        "Интерстеллар",
                        "Фантастика",
                        169,
                        12
                    }
                },
                {
                    Session{
                        1,
                        1,
                        "Интерстеллар",
                        1,
                        "Зал №1",
                        "2027-01-01T18:00:00Z",
                        "550.00",
                        1,
                        3
                    },
                    Session{
                        2,
                        1,
                        "Интерстеллар",
                        2,
                        "Зал №2",
                        "2027-01-01T20:00:00Z",
                        "600.00",
                        0,
                        0
                    }
                },
                {
                    {
                        1,
                        {
                            Seat{
                                1, 1, 1,
                                SeatStatus::Available
                            },
                            Seat{
                                2, 1, 2,
                                SeatStatus::Reserved
                            },
                            Seat{
                                3, 1, 3,
                                SeatStatus::Sold
                            }
                        }
                    }
                }
            );

        application::services::
            CatalogService catalog(repository);

        // Test 1. Movie catalog

        auto movies = catalog.getMovies();

        check(
            movies.size() == 1,
            "Movie catalog size"
        );

        check(
            movies.at(0).title == "Интерстеллар",
            "Movie title"
        );

        // Test 2. Sessions

        auto sessions = catalog.getSessions();

        check(
            sessions.size() == 2,
            "Session catalog size"
        );

        check(
            sessions.at(0).basePrice == "550.00",
            "Session price"
        );

        // Test 3. Seat map

        auto seats = catalog.getSeats(1);

        check(
            seats.has_value(),
            "Existing session"
        );

        check(
            seats->size() == 3,
            "Seat map size"
        );

        check(
            seats->at(0).status ==
                SeatStatus::Available,
            "Available seat"
        );

        check(
            seats->at(1).status ==
                SeatStatus::Reserved,
            "Reserved seat"
        );

        check(
            seats->at(2).status ==
                SeatStatus::Sold,
            "Sold seat"
        );

        // Test 4. Empty seat map

        auto emptySeats = catalog.getSeats(2);

        check(
            emptySeats.has_value() &&
                emptySeats->empty(),
            "Existing session without seats"
        );

        // Test 5. Unknown session

        check(
            !catalog.getSeats(999).has_value(),
            "Unknown session"
        );

        // Test 6. JSON compatibility

        auto moviesJson = http::toJsonArray(movies);

        check(
            moviesJson.at(0).at("title") ==
                "Интерстеллар",
            "Movie JSON serialization"
        );

        auto sessionsJson =
            http::toJsonArray(sessions);

        check(
            sessionsJson.at(0).at("base_price") ==
                "550.00",
            "Session JSON serialization"
        );

        auto seatsJson =
            http::toJsonArray(seats.value());

        check(
            seatsJson.at(0).at("status") ==
                "available",
            "Available seat JSON serialization"
        );

        check(
            seatsJson.at(1).at("status") ==
                "reserved",
            "Reserved seat JSON serialization"
        );

        check(
            seatsJson.at(2).at("status") ==
                "sold",
            "Sold seat JSON serialization"
        );

        std::cout
            << "\nAll catalog tests passed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr
            << "[FAIL] "
            << error.what()
            << '\n';

        return 1;
    }
}
