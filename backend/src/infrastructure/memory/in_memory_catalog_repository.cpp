#include "infrastructure/memory/in_memory_catalog_repository.hpp"

#include <algorithm>
#include <utility>

namespace infrastructure::memory {

InMemoryCatalogRepository::InMemoryCatalogRepository(
    std::vector<domain::Film> movies,
    std::vector<domain::Session> sessions,
    std::map<int, std::vector<domain::Seat>> seats
)
    : movies_(std::move(movies)),
      sessions_(std::move(sessions)),
      seats_(std::move(seats))
{
}

std::vector<domain::Film>
InMemoryCatalogRepository::getMovies() {
    return movies_;
}

std::vector<domain::Session>
InMemoryCatalogRepository::getSessions() {
    return sessions_;
}

std::optional<std::vector<domain::Seat>>
InMemoryCatalogRepository::getSeats(
    int sessionId
) {
    auto session = std::find_if(
        sessions_.begin(),
        sessions_.end(),
        [sessionId](const domain::Session& item) {
            return item.id == sessionId;
        }
    );

    if (session == sessions_.end()) {
        return std::nullopt;
    }

    auto seats = seats_.find(sessionId);

    if (seats == seats_.end()) {
        return std::vector<domain::Seat>{};
    }

    return seats->second;
}

}
