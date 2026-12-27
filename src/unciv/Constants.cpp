#include "unciv/Constants.hpp"

namespace unciv {

const gdx::OrderedSet<std::string> Constants::all = {
    Constants::uppercaseAll,
    Constants::lowercaseAll
};

const gdx::OrderedSet<std::string>& Constants::allSet() {
    static const gdx::OrderedSet<std::string> kAllSet = {
        Constants::uppercaseAll,
        Constants::lowercaseAll
    };
    return kAllSet;
}

} // namespace unciv
