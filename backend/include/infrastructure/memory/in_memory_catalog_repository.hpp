#pragma once

#include <map>
#include <vector>

#include "application/ports/catalog_repository.hpp"

namespace infrastructure::memory {

class InMemoryCatalogRepository final
    : public application::ports::ICatalogRepository {

public:
    InMemoryCatalogRepository(
        std::vector<domain::Film> movies,
        std::vector<domain::Session> sessions,
        std::map<int, std::vector<domain::Seat>> seats
    );

    std::vector<domain::Film>
    getMovies() override;

    std::vector<domain::Session>
    getSessions() override;

    std::optional<std::vector<domain::Seat>>
    getSeats(int sessionId) override;

private:
    std::vector<domain::Film> movies_;

    std::vector<domain::Session> sessions_;

    std::map<int, std::vector<domain::Seat>> seats_;
};

}
