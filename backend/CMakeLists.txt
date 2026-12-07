cmake_minimum_required(VERSION 3.20)

project(cinema_backend VERSION 0.1.0 LANGUAGES CXX)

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

# Apache CGI health check

add_executable(health.cgi
    src/health.cpp
)

# HTTP module

add_library(cinema_http STATIC
    src/http/request.cpp
)

target_include_directories(cinema_http PUBLIC
    include
)

# Database infrastructure

add_library(cinema_database STATIC
    src/infrastructure/database.cpp
    src/infrastructure/catalog_repository.cpp
)

target_include_directories(cinema_database PUBLIC
    include
)

target_link_libraries(cinema_database PUBLIC
    PostgreSQL::PostgreSQL
    nlohmann_json::nlohmann_json
)

# Main CGI application

add_executable(cinema.cgi
    src/main.cpp
)

target_link_libraries(cinema.cgi PRIVATE
    cinema_http
    cinema_database
    nlohmann_json::nlohmann_json
)

# Database health check

add_executable(db-health.cgi
    src/db_health.cpp
)

target_link_libraries(db-health.cgi PRIVATE
    cinema_database
    nlohmann_json::nlohmann_json
)

# Deployment

install(
    TARGETS
        health.cgi
        cinema.cgi
        db-health.cgi
    RUNTIME DESTINATION .
)

enable_testing()
