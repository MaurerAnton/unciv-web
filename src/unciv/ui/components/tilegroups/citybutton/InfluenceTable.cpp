#include "unciv/ui/components/tilegroups/citybutton/InfluenceTable.hpp"

#include "gdx/Math.hpp"
#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <array>

namespace unciv::ui::components::tilegroups::citybutton {

InfluenceTable::InfluenceTable(float influence,
                               logic::civilization::diplomacy::RelationshipLevel relationshipLevel,
                               float desiredWidth,
                               float desiredHeight)
    : desiredWidth_(desiredWidth), desiredHeight_(desiredHeight) {
    defaults().pad(1.0f);
    setSize(desiredWidth_, desiredHeight_);

    const auto hooks = CityButton::getRuntimeHooks();
    const auto& skinStrings = detail::resolveSkinStrings(hooks);
    setBackground(skinStrings.getUiBackground(
        "WorldScreen/CityButton/InfluenceBar", std::nullopt, images::ImageGetter::charcoal()));

    const float normalizedInfluence = gdx::MathUtils::clamp(influence, -60.0f, 60.0f) / 30.0f;

    using logic::civilization::diplomacy::RelationshipLevel;
    gdx::Color color = gdx::Color::DARK_GRAY;
    switch (relationshipLevel) {
        case RelationshipLevel::Unforgivable:
            color = gdx::Color::RED;
            break;
        case RelationshipLevel::Enemy:
            color = gdx::Color::ORANGE;
            break;
        case RelationshipLevel::Afraid:
            color = gdx::Color::YELLOW;
            break;
        case RelationshipLevel::Neutral:
        case RelationshipLevel::Friend:
            color = gdx::Color::LIME;
            break;
        case RelationshipLevel::Ally:
            color = gdx::Color::SKY;
            break;
        default:
            color = gdx::Color::DARK_GRAY;
            break;
    }

    std::array<float, 4> percentages = {0.0f, 0.0f, 0.0f, 0.0f};
    if (normalizedInfluence < -1.0f) {
        percentages[0] = -normalizedInfluence - 1.0f;
        percentages[1] = 1.0f;
    } else if (normalizedInfluence < 0.0f) {
        percentages[1] = -normalizedInfluence;
    } else if (normalizedInfluence < 1.0f) {
        percentages[2] = normalizedInfluence;
    } else {
        percentages[2] = 1.0f;
        percentages[3] = normalizedInfluence - 1.0f;
    }

    for (std::size_t i = 0; i < percentages.size(); ++i) {
        add(getBarPiece(percentages[i], color, i < 2U));
    }
}

std::shared_ptr<gdx::Table> InfluenceTable::getBarPiece(float percentage,
                                                        const gdx::Color& color,
                                                        bool negative) const {
    auto piece = std::make_shared<gdx::Table>();
    const float barPieceSize = desiredWidth_ / 4.0f;
    auto full = images::ImageGetter::getWhiteDot();
    auto empty = images::ImageGetter::getWhiteDot();

    full->setColor(color);
    empty->setColor(gdx::Color::DARK_GRAY);

    if (negative) {
        piece->add(empty).size((1.0f - percentage) * barPieceSize, desiredHeight_);
        piece->add(full).size(percentage * barPieceSize, desiredHeight_);
    } else {
        piece->add(full).size(percentage * barPieceSize, desiredHeight_);
        piece->add(empty).size((1.0f - percentage) * barPieceSize, desiredHeight_);
    }
    return piece;
}

void InfluenceTable::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Table::draw(batch, parentAlpha);
}

} // namespace unciv::ui::components::tilegroups::citybutton
