#include "unciv/models/stats/INamed.hpp"

#include <utility>

namespace unciv::models::stats {

INamed::INamed(std::string nameValue) : name(std::move(nameValue)) {}

const std::string& INamed::getName() const {
    return name;
}

void INamed::setName(const std::string& newName) {
    name = newName;
}

} // namespace unciv::models::stats
