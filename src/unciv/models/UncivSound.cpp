#include "unciv/models/UncivSound.hpp"

namespace unciv::models {

const UncivSound UncivSound::Bombard("bombard");
const UncivSound UncivSound::Chimes("chimes");
const UncivSound UncivSound::Choir("choir");
const UncivSound UncivSound::Click("click");
const UncivSound UncivSound::Coin("coin");
const UncivSound UncivSound::Construction("construction");
const UncivSound UncivSound::Fire("fire");
const UncivSound UncivSound::Fortify("fortify");
const UncivSound UncivSound::Notification1("notification1");
const UncivSound UncivSound::Notification2("notification2");
const UncivSound UncivSound::Paper("paper");
const UncivSound UncivSound::Policy("policy");
const UncivSound UncivSound::Promote("promote");
const UncivSound UncivSound::Setup("setup");
const UncivSound UncivSound::Silent("");
const UncivSound UncivSound::Slider("slider");
const UncivSound UncivSound::Swap("swap");
const UncivSound UncivSound::Upgrade("upgrade");
const UncivSound UncivSound::Whoosh("whoosh");

const std::vector<UncivSound> UncivSound::builtInSounds = {
    UncivSound::Bombard,
    UncivSound::Chimes,
    UncivSound::Choir,
    UncivSound::Click,
    UncivSound::Coin,
    UncivSound::Construction,
    UncivSound::Fire,
    UncivSound::Fortify,
    UncivSound::Notification1,
    UncivSound::Notification2,
    UncivSound::Paper,
    UncivSound::Policy,
    UncivSound::Promote,
    UncivSound::Setup,
    UncivSound::Silent,
    UncivSound::Slider,
    UncivSound::Swap,
    UncivSound::Upgrade,
    UncivSound::Whoosh
};

const std::vector<UncivSound>& UncivSound::getBuiltInSounds() {
    static const std::vector<UncivSound> kBuiltIn = {
        UncivSound("bombard"),
        UncivSound("chimes"),
        UncivSound("choir"),
        UncivSound("click"),
        UncivSound("coin"),
        UncivSound("construction"),
        UncivSound("fire"),
        UncivSound("fortify"),
        UncivSound("notification1"),
        UncivSound("notification2"),
        UncivSound("paper"),
        UncivSound("policy"),
        UncivSound("promote"),
        UncivSound("setup"),
        UncivSound(""),
        UncivSound("slider"),
        UncivSound("swap"),
        UncivSound("upgrade"),
        UncivSound("whoosh")
    };
    return kBuiltIn;
}

nlohmann::json UncivSound::toJson() const {
    return nlohmann::json{{"fileName", fileName}};
}

UncivSound UncivSound::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return UncivSound(j.get<std::string>());
    }
    if (j.is_object()) {
        auto it = j.find("fileName");
        if (it != j.end() && it->is_string()) {
            return UncivSound(it->get<std::string>());
        }
        auto valIt = j.find("value");
        if (valIt != j.end() && valIt->is_string()) {
            return UncivSound(valIt->get<std::string>());
        }
        return UncivSound("");
    }
    return UncivSound("");
}

void to_json(nlohmann::json& j, const UncivSound& sound) {
    j = sound.toJson();
}

void from_json(const nlohmann::json& j, UncivSound& sound) {
    sound = UncivSound::fromJson(j);
}

} // namespace unciv::models
