cmake_minimum_required(VERSION 3.20)

project(
    cinema_backend
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PostgreSQL REQUIRED)
find_package(nlohmann_json REQUIRED)

add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(
    health.cgi
    src/health.cpp
)

add_library(
    cinema_http STATIC
    src/http/request.cpp
)

target_include_directories(
    cinema_http PUBLIC include
)

add_library(
    cinema_database STATIC
    src/infrastructure/database.cpp
    src/infrastructure/postgres/postgres_catalog_repository.cpp
)

target_include_directories(
    cinema_database PUBLIC include
)

target_link_libraries(
    cinema_database PUBLIC
    PostgreSQL::PostgreSQL
)

add_executable(
    cinema.cgi
    src/main.cpp
)

target_link_libraries(
    cinema.cgi PRIVATE
    cinema_http
    cinema_database
    nlohmann_json::nlohmann_json
)

add_executable(
    db-health.cgi
    src/db_health.cpp
)

target_link_libraries(
    db-health.cgi PRIVATE
    cinema_database
    nlohmann_json::nlohmann_json
)

install(
    TARGETS
    health.cgi
    cinema.cgi
    db-health.cgi
    RUNTIME DESTINATION .
)

enable_testing()

add_library(
    cinema_memory STATIC
    src/infrastructure/memory/in_memory_catalog_repository.cpp
)

target_include_directories(
    cinema_memory PUBLIC include
)

add_executable(
    catalog_test
    tests/unit/catalog_test.cpp
)

target_link_libraries(
    catalog_test PRIVATE
    cinema_memory
    nlohmann_json::nlohmann_json
)

add_test(
    NAME catalog_unit_test
    COMMAND catalog_test
)

find_package(Threads REQUIRED)

target_sources(
    cinema_memory PRIVATE
    src/infrastructure/memory/in_memory_booking_repository.cpp
)

target_link_libraries(
    cinema_memory PUBLIC
    Threads::Threads
)

add_executable(
    booking_test
    tests/unit/booking_test.cpp
)

target_link_libraries(
    booking_test PRIVATE
    cinema_memory
)

add_test(
    NAME booking_unit_test
    COMMAND booking_test
)

add_executable(
    booking_request_test
    tests/unit/booking_request_test.cpp
)

target_link_libraries(
    booking_request_test PRIVATE
    cinema_http
)

add_test(
    NAME booking_request_unit_test
    COMMAND booking_request_test
)

target_sources(
    cinema_memory PRIVATE
    src/infrastructure/memory/in_memory_payment_repository.cpp
)

add_executable(
    payment_test
    tests/unit/payment_test.cpp
)

target_link_libraries(
    payment_test PRIVATE
    cinema_memory
)

add_test(
    NAME payment_unit_test
    COMMAND payment_test
)

target_sources(
    cinema_memory PRIVATE
    src/infrastructure/memory/in_memory_cancellation_repository.cpp
)

add_executable(
    cancellation_test
    tests/unit/cancellation_test.cpp
)

target_link_libraries(
    cancellation_test PRIVATE
    cinema_memory
)

add_test(
    NAME cancellation_unit_test
    COMMAND cancellation_test
)

target_sources(
    cinema_memory PRIVATE
    src/infrastructure/memory/in_memory_ticket_repository.cpp
)

add_executable(
    ticket_test
    tests/unit/ticket_test.cpp
)

target_link_libraries(
    ticket_test PRIVATE
    cinema_memory
)

add_test(
    NAME ticket_unit_test
    COMMAND ticket_test
)

find_package(PkgConfig REQUIRED)

pkg_check_modules(
    SODIUM REQUIRED
    IMPORTED_TARGET libsodium
)

add_library(
    cinema_security STATIC
    src/infrastructure/security/crypto.cpp
)

target_include_directories(
    cinema_security PUBLIC include
)

target_link_libraries(
    cinema_security PUBLIC
    PkgConfig::SODIUM
)

add_executable(
    crypto_test
    tests/unit/crypto_test.cpp
)

target_link_libraries(
    crypto_test PRIVATE
    cinema_security
)

add_test(
    NAME crypto_unit_test
    COMMAND crypto_test
)

add_executable(
    auth_test
    tests/unit/auth_test.cpp
)

target_link_libraries(
    auth_test PRIVATE
    cinema_security
)

add_test(
    NAME auth_unit_test
    COMMAND auth_test
)

target_sources(
    cinema_database PRIVATE
    src/infrastructure/postgres/postgres_booking_repository.cpp
)

target_link_libraries(
    cinema_database PRIVATE
    nlohmann_json::nlohmann_json
)

add_executable(
    checkout_serializer_test
    tests/unit/checkout_serializer_test.cpp
)

target_include_directories(
    checkout_serializer_test PRIVATE include
)

target_link_libraries(
    checkout_serializer_test PRIVATE
    nlohmann_json::nlohmann_json
)

add_test(
    NAME checkout_serializer_unit_test
    COMMAND checkout_serializer_test
)

target_sources(
    cinema_database PRIVATE
    src/infrastructure/postgres/postgres_auth_repository.cpp
)

target_sources(
    cinema.cgi PRIVATE
    src/http/account_actions.cpp
)

target_link_libraries(
    cinema.cgi PRIVATE
    cinema_security
)

target_sources(
    cinema_database PRIVATE
    src/infrastructure/postgres/postgres_order_repository.cpp
)

target_sources(
    cinema_database PRIVATE
    src/infrastructure/postgres/postgres_admin_repository.cpp
)

target_sources(
    cinema.cgi PRIVATE
    src/http/admin_actions.cpp
)

add_executable(
    hash_password
    tools/hash_password.cpp
)

target_link_libraries(
    hash_password PRIVATE
    cinema_security
)

target_sources(
    cinema.cgi PRIVATE
    src/http/checkout_actions.cpp
)

add_executable(
    order_serializer_test
    tests/unit/order_serializer_test.cpp
)

target_include_directories(order_serializer_test PRIVATE include)
target_link_libraries(order_serializer_test PRIVATE nlohmann_json::nlohmann_json)

add_test(NAME order_serializer_unit_test COMMAND order_serializer_test)

add_executable(payment_gateway_test tests/unit/payment_gateway_test.cpp)
target_include_directories(payment_gateway_test PRIVATE include)
add_test(NAME payment_gateway_unit_test COMMAND payment_gateway_test)
