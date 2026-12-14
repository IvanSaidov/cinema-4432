#pragma once

#include "application/ports/catalog_repository.hpp"
#include "infrastructure/database.hpp"

namespace infrastructure::postgres {

class PostgresCatalogRepository final
    : public application::ports::ICatalogRepository {

public:
    explicit PostgresCatalogRepository(Database& database);

    std::vector<domain::Film>
    getMovies() override;

    std::vector<domain::Session>
    getSessions() override;

    std::optional<std::vector<domain::Seat>>
    getSeats(int sessionId) override;

private:
    Database& database_;
};

}
