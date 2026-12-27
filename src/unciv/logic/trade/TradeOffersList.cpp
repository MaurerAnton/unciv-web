#include "unciv/logic/trade/TradeOffersList.hpp"

#include "unciv/json/UncivJson.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace unciv::logic::trade {

TradeOffersList::TradeOffersList(std::initializer_list<TradeOffer> init) {
    offers_.reserve(init.size());
    for (const TradeOffer& offer : init) {
        add(offer);
    }
}

bool TradeOffersList::add(const TradeOffer& element) {
    for (auto it = offers_.begin(); it != offers_.end(); ++it) {
        if (it->name == element.name && it->type == element.type) {
            it->amount += element.amount;
            if (it->amount == 0) {
                offers_.erase(it);
            }
            return true;
        }
    }
    offers_.push_back(element);
    return true;
}

bool TradeOffersList::add(TradeOffer&& element) {
    for (auto it = offers_.begin(); it != offers_.end(); ++it) {
        if (it->name == element.name && it->type == element.type) {
            it->amount += element.amount;
            if (it->amount == 0) {
                offers_.erase(it);
            }
            return true;
        }
    }
    offers_.push_back(std::move(element));
    return true;
}

void TradeOffersList::addAll(const TradeOffersList& other) {
    if (this == &other) {
        const Container snapshot = offers_;
        for (const TradeOffer& offer : snapshot) {
            add(offer);
        }
        return;
    }
    for (const TradeOffer& offer : other.offers_) {
        add(offer);
    }
}

void TradeOffersList::addAll(const std::vector<TradeOffer>& other) {
    for (const TradeOffer& offer : other) {
        add(offer);
    }
}

TradeOffersList& TradeOffersList::operator+=(const TradeOffer& element) {
    add(element);
    return *this;
}

TradeOffersList& TradeOffersList::operator+=(const TradeOffersList& other) {
    addAll(other);
    return *this;
}

TradeOffersList& TradeOffersList::operator+=(const std::vector<TradeOffer>& other) {
    addAll(other);
    return *this;
}

TradeOffersList TradeOffersList::without(const TradeOffersList& otherTradeOffersList) const {
    TradeOffersList tradeOffersListCopy;
    tradeOffersListCopy.reserve(offers_.size() + otherTradeOffersList.offers_.size());
    for (const TradeOffer& offer : offers_) {
        tradeOffersListCopy.add(offer.copy());
    }
    for (const TradeOffer& offer : otherTradeOffersList.offers_) {
        tradeOffersListCopy.add(offer.copyWithAmount(-offer.amount));
    }
    return tradeOffersListCopy;
}

bool TradeOffersList::remove(const TradeOffer& element) {
    const auto it = std::find(offers_.begin(), offers_.end(), element);
    if (it == offers_.end()) {
        return false;
    }
    offers_.erase(it);
    return true;
}

void TradeOffersList::removeAt(std::size_t index) {
    if (index >= offers_.size()) {
        throw std::out_of_range("TradeOffersList::removeAt index out of range");
    }
    offers_.erase(offers_.begin() + static_cast<std::ptrdiff_t>(index));
}

bool TradeOffersList::contains(const TradeOffer& element) const {
    return std::find(offers_.begin(), offers_.end(), element) != offers_.end();
}

TradeOffersList TradeOffersList::clone() const {
    TradeOffersList result;
    result.reserve(offers_.size());
    for (const TradeOffer& offer : offers_) {
        result.add(offer.copy());
    }
    return result;
}

nlohmann::json TradeOffersList::toJson() const {
    nlohmann::json arr = nlohmann::json::array();
    for (const TradeOffer& offer : offers_) {
        arr.push_back(offer.toJson());
    }
    return arr;
}

void TradeOffersList::loadFromJson(const nlohmann::json& j) {
    offers_.clear();
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_array()) {
        offers_.reserve(unwrapped.size());
        for (const auto& elem : unwrapped) {
            add(TradeOffer::fromJson(elem));
        }
    } else if (unwrapped.is_object()) {
        if (const auto it = unwrapped.find("items"); it != unwrapped.end() && it->is_array()) {
            offers_.reserve(it->size());
            for (const auto& elem : *it) {
                add(TradeOffer::fromJson(elem));
            }
        }
    }
}

TradeOffersList TradeOffersList::fromJson(const nlohmann::json& j) {
    TradeOffersList list;
    list.loadFromJson(j);
    return list;
}

void to_json(nlohmann::json& j, const TradeOffersList& list) {
    j = list.toJson();
}

void from_json(const nlohmann::json& j, TradeOffersList& list) {
    list.loadFromJson(j);
}

} // namespace unciv::logic::trade
