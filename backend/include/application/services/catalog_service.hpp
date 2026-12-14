#pragma once

#include "application/ports/catalog_repository.hpp"

namespace application::services {

class CatalogService {
public:
    explicit CatalogService(
        ports::ICatalogRepository& repository
    )
        : repository_(repository)
    {
    }

    std::vector<domain::Film>
    getMovies() {
        return repository_.getMovies();
    }

    std::vector<domain::Session>
    getSessions() {
        return repository_.getSessions();
    }

    std::optional<std::vector<domain::Seat>>
    getSeats(int sessionId) {
        return repository_.getSeats(sessionId);
    }

private:
    ports::ICatalogRepository& repository_;
};

}
