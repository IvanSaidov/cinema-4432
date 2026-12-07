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

add_executable(health.cgi
    src/health.cpp
)

add_library(cinema_http STATIC
    src/http/request.cpp
)

target_include_directories(cinema_http PUBLIC
    include
)

add_executable(cinema.cgi
    src/main.cpp
)

target_link_libraries(cinema.cgi PRIVATE
    cinema_http
    nlohmann_json::nlohmann_json
)

install(
    TARGETS health.cgi cinema.cgi
    RUNTIME DESTINATION .
)

enable_testing()
