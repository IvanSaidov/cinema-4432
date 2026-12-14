#pragma once

#include <optional>
#include <vector>

#include "domain/film.hpp"
#include "domain/session.hpp"
#include "domain/seat.hpp"

namespace application::ports {

class ICatalogRepository {
public:
    virtual ~ICatalogRepository() = default;

    virtual std::vector<domain::Film>
    getMovies() = 0;

    virtual std::vector<domain::Session>
    getSessions() = 0;

    virtual std::optional<std::vector<domain::Seat>>
    getSeats(int sessionId) = 0;
};

}
