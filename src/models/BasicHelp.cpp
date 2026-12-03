#include "models/BasicHelp.hpp"

namespace unciv {

BasicHelp::BasicHelp(const std::string& id, const std::string& text, const std::string& type)
    : id(id), text(text), type(type) {}

nlohmann::json BasicHelp::toJson() const {
    nlohmann::json j;
    j["id"] = id;
    j["text"] = text;
    j["type"] = type;
    return j;
}

std::unique_ptr<BasicHelp> BasicHelp::fromJson(const nlohmann::json& j) {
    return std::make_unique<BasicHelp>(j["id"], j["text"], j["type"]);
}

} // namespace unciv