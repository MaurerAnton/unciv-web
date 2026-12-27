#include "unciv/ui/screens/overviewscreen/GlobalPoliticsDiagramGroup.hpp"

#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ClickableCircle.hpp"
#include "unciv/ui/components/widgets/ShadowedLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

// ============================================================================
// GlobalPoliticsDiagramGroup::Relation
// ============================================================================

/** Wrapper around `RelationshipLevel`, adding War, DefensivePact, and a Z-Order property. */
class GlobalPoliticsDiagramGroup::Relation {
public:
    Relation(int ordinalVal, std::string labelVal, gdx::Color colorVal, int zOrderVal)
        : ordinal_(ordinalVal),
          label_(std::move(labelVal)),
          color_(colorVal),
          zOrder_(zOrderVal) {}

    int ordinal() const noexcept { return ordinal_; }
    const std::string& label() const noexcept { return label_; }
    const gdx::Color& color() const noexcept { return color_; }
    int zOrder() const noexcept { return zOrder_; }

    bool operator==(const Relation& other) const noexcept { return ordinal_ == other.ordinal_; }
    bool operator!=(const Relation& other) const noexcept { return ordinal_ != other.ordinal_; }

    static const Relation& war();
    static const Relation& defensivePact();
    static const Relation& forLevel(logic::civilization::diplomacy::RelationshipLevel level);
    static const std::vector<const Relation*>& entries();

private:
    struct Registry;
    static const Registry& registry();

    static int getZOrder(logic::civilization::diplomacy::RelationshipLevel level) noexcept {
        using logic::civilization::diplomacy::RelationshipLevel;
        switch (level) {
            case RelationshipLevel::Unforgivable: return 7;
            case RelationshipLevel::Enemy: return 5;
            case RelationshipLevel::Afraid: return 4;
            case RelationshipLevel::Competitor: return 2;
            case RelationshipLevel::Neutral: return 0;
            case RelationshipLevel::Favorable: return 1;
            case RelationshipLevel::Friend: return 3;
            case RelationshipLevel::Ally: return 6;
        }
        return 0;
    }

    int ordinal_ = 0;
    std::string label_;
    gdx::Color color_ = gdx::Color::WHITE;
    int zOrder_ = 0;
};

struct GlobalPoliticsDiagramGroup::Relation::Registry {
    Relation war;
    std::array<std::unique_ptr<Relation>,
               logic::civilization::diplomacy::RELATIONSHIP_LEVEL_COUNT>
        relationshipLevels;
    Relation defensivePact;
    std::vector<const Relation*> entries;

    Registry()
        : war(0, "War", gdx::Color::RED, 100),
          defensivePact(99, Constants::defensivePact, gdx::Color::PURPLE, 99) {
        using logic::civilization::diplomacy::RelationshipLevel;
        using logic::civilization::diplomacy::RelationshipLevelUtil;

        entries.reserve(2 + logic::civilization::diplomacy::RELATIONSHIP_LEVEL_COUNT);
        entries.push_back(&war);

        const auto& levels = RelationshipLevelUtil::entries();
        for (std::size_t i = 0; i < levels.size(); ++i) {
            const RelationshipLevel level = levels[i];
            relationshipLevels[i] = std::make_unique<Relation>(
                RelationshipLevelUtil::ordinal(level) + 1,
                RelationshipLevelUtil::name(level),
                RelationshipLevelUtil::color(level).cpy(),
                Relation::getZOrder(level));
            entries.push_back(relationshipLevels[i].get());
        }

        entries.push_back(&defensivePact);
    }
};

const GlobalPoliticsDiagramGroup::Relation::Registry&
GlobalPoliticsDiagramGroup::Relation::registry() {
    static const Registry instance;
    return instance;
}

const GlobalPoliticsDiagramGroup::Relation& GlobalPoliticsDiagramGroup::Relation::war() {
    return registry().war;
}

const GlobalPoliticsDiagramGroup::Relation& GlobalPoliticsDiagramGroup::Relation::defensivePact() {
    return registry().defensivePact;
}

const GlobalPoliticsDiagramGroup::Relation& GlobalPoliticsDiagramGroup::Relation::forLevel(
    logic::civilization::diplomacy::RelationshipLevel level) {
    const auto idx = static_cast<std::size_t>(
        logic::civilization::diplomacy::RelationshipLevelUtil::ordinal(level));
    return *registry().relationshipLevels[idx];
}

const std::vector<const GlobalPoliticsDiagramGroup::Relation*>&
GlobalPoliticsDiagramGroup::Relation::entries() {
    return registry().entries;
}

// ============================================================================
// GlobalPoliticsDiagramGroup::WidgetEntry
// ============================================================================

/** Wrapper for either a civ Nation Portrait (with selection circle) or a relationship line. */
class GlobalPoliticsDiagramGroup::WidgetEntry {
public:
    class Icon;
    class Line;

    virtual ~WidgetEntry() = default;

    virtual std::shared_ptr<gdx::Actor> getWidget() const = 0;
    virtual int getZOrder() const = 0;
    virtual bool isRelationSelected(const gdx::OrderedSet<const Relation*>& selection) const = 0;
    virtual bool isCivSelected(
        const gdx::OrderedSet<logic::civilization::Civilization*>& selection) const = 0;
    virtual void setSelected(bool selected) = 0;

    void setSelected(const gdx::OrderedSet<logic::civilization::Civilization*>& selectedCivs,
                     const gdx::OrderedSet<const Relation*>& selectedRelations) {
        setSelected(isCivSelected(selectedCivs) && isRelationSelected(selectedRelations));
    }
};

class GlobalPoliticsDiagramGroup::WidgetEntry::Icon final : public WidgetEntry {
public:
    std::shared_ptr<components::widgets::IconCircleGroup<images::Portrait>> icon;
    logic::civilization::Civilization* civ = nullptr;

    Icon(std::shared_ptr<components::widgets::IconCircleGroup<images::Portrait>> iconGroup,
         logic::civilization::Civilization* civPtr)
        : icon(std::move(iconGroup)), civ(civPtr) {}

    std::shared_ptr<gdx::Actor> getWidget() const override { return icon; }
    int getZOrder() const override { return 200; }

    bool isRelationSelected(const gdx::OrderedSet<const Relation*>&) const override {
        return true;
    }

    bool isCivSelected(
        const gdx::OrderedSet<logic::civilization::Civilization*>& selection) const override {
        return selection.contains(civ);
    }

    void setSelected(bool selected) override {
        if (icon && icon->circle) {
            icon->circle->getColor().a = selected ? selectedIconCircleAlpha : 0.0f;
        }
        if (icon && icon->actor) {
            icon->actor->getColor().a = selected ? 1.0f : deselectedIconAlpha;
        }
    }

    float x() const { return icon->getX() + icon->getWidth() / 2.0f; }
    float y() const { return icon->getY() + icon->getHeight() / 2.0f; }
};

class GlobalPoliticsDiagramGroup::WidgetEntry::Line final : public WidgetEntry {
public:
    std::shared_ptr<gdx::Image> line;
    const Relation* relation = nullptr;
    logic::civilization::Civilization* civ1 = nullptr;
    logic::civilization::Civilization* civ2 = nullptr;

    Line(std::shared_ptr<gdx::Image> lineImg,
         const Relation* rel,
         logic::civilization::Civilization* firstCiv,
         logic::civilization::Civilization* secondCiv)
        : line(std::move(lineImg)), relation(rel), civ1(firstCiv), civ2(secondCiv) {}

    std::shared_ptr<gdx::Actor> getWidget() const override { return line; }
    int getZOrder() const override { return relation != nullptr ? relation->zOrder() : 0; }

    bool isRelationSelected(const gdx::OrderedSet<const Relation*>& selection) const override {
        return selection.contains(relation);
    }

    bool isCivSelected(
        const gdx::OrderedSet<logic::civilization::Civilization*>& selection) const override {
        return selection.contains(civ1) && selection.contains(civ2);
    }

    void setSelected(bool selected) override {
        if (line) {
            line->setVisible(selected);
        }
    }
};

// ============================================================================
// GlobalPoliticsDiagramGroup::WidgetIndex
// ============================================================================

class GlobalPoliticsDiagramGroup::WidgetIndex {
public:
    int civCount = 0;
    /** Nation portraits indexed by Civilization pointer. */
    gdx::OrderedMap<logic::civilization::Civilization*, std::shared_ptr<WidgetEntry::Icon>>
        civWidgets;
    /** Tracks which civs have any lines. Dead and isolated civs do not react to icon clicks. */
    gdx::OrderedSet<logic::civilization::Civilization*> hasLines;
    /** All portraits and lines sorted by Z-order, each line only once. */
    std::vector<std::shared_ptr<WidgetEntry>> all;

    WidgetIndex(const std::vector<logic::civilization::Civilization*>& undefeatedCivs,
                float freeSize,
                std::function<void(logic::civilization::Civilization*)> toggleSelection)
        : civCount(static_cast<int>(undefeatedCivs.size())),
          toggleSelection_(std::move(toggleSelection)) {
        all.reserve(static_cast<std::size_t>((civCount * (civCount + 1)) / 2));

        // Icons - note their center coordinates are used for line creation.
        for (int index = 0; index < civCount; ++index) {
            if (undefeatedCivs[static_cast<std::size_t>(index)] != nullptr) {
                addCivIcon(index, undefeatedCivs[static_cast<std::size_t>(index)], freeSize);
            }
        }

        // Lines
        for (int fromIndex = 0; fromIndex < civCount; ++fromIndex) {
            logic::civilization::Civilization* civ =
                undefeatedCivs[static_cast<std::size_t>(fromIndex)];
            if (civ == nullptr || civ->isDefeated()) {
                // If defeated (One More Turn mode after losing), keep icon but draw no lines.
                continue;
            }
            auto* civWidgetPtr = civWidgets.getPtr(civ);
            if (civWidgetPtr == nullptr || !(*civWidgetPtr)) {
                continue;
            }
            const auto& civWidget = *civWidgetPtr;

            for (int toIndex = 0; toIndex < fromIndex; ++toIndex) {
                logic::civilization::Civilization* otherCiv =
                    undefeatedCivs[static_cast<std::size_t>(toIndex)];
                // toIndex < fromIndex so city-states query relations toward major civs (showing "Afraid").
                if (otherCiv == nullptr || otherCiv->isDefeated()) {
                    continue;
                }
                const auto* diplomacy = civ->diplomacy.getPtr(otherCiv->civID);
                if (diplomacy == nullptr) {
                    continue; // Skip line if the civs do not know each other.
                }
                auto* otherCivWidgetPtr = civWidgets.getPtr(otherCiv);
                if (otherCivWidgetPtr == nullptr || !(*otherCivWidgetPtr)) {
                    continue;
                }
                addLine(civ, otherCiv, civWidget, *otherCivWidgetPtr, getRelation(*diplomacy));
            }
        }

        std::stable_sort(all.begin(), all.end(), [](const auto& lhs, const auto& rhs) {
            return lhs->getZOrder() < rhs->getZOrder();
        });
    }

    static const Relation* getRelation(
        const logic::civilization::diplomacy::DiplomacyManager& dm) {
        using logic::civilization::diplomacy::DiplomaticModifiers;
        using logic::civilization::diplomacy::DiplomaticStatus;
        using logic::civilization::diplomacy::RelationshipLevel;

        if (dm.diplomaticStatus == DiplomaticStatus::War) {
            return &Relation::war();
        }
        const logic::civilization::Civilization* civInfo = dm.civInfo;
        const logic::civilization::Civilization* otherCiv = dm.getOtherCivOrNull();
        const bool civIsCS = civInfo != nullptr && civInfo->isCityState;
        const bool otherIsCS = otherCiv != nullptr && otherCiv->isCityState;

        if (dm.diplomaticStatus == DiplomaticStatus::DefensivePact && !(civIsCS || otherIsCS)) {
            return &Relation::defensivePact();
        }
        if (civInfo != nullptr && otherCiv != nullptr && civInfo->isHuman() &&
            otherCiv->isHuman() && dm.hasModifier(DiplomaticModifiers::DeclarationOfFriendship)) {
            return &Relation::forLevel(RelationshipLevel::Friend);
        }
        if ((civIsCS && otherCiv != nullptr && civInfo->getAllyCiv() == otherCiv) ||
            (otherIsCS && civInfo != nullptr && otherCiv->getAllyCiv() == civInfo)) {
            return &Relation::forLevel(RelationshipLevel::Ally);
        }
        return &Relation::forLevel(dm.relationshipLevel());
    }

private:
    void addCivIcon(int index, logic::civilization::Civilization* civ, float freeSize) {
        auto portrait = images::ImageGetter::getNationPortrait(civ->nation(), iconSize);
        // White with 0 alpha (mirroring Color.CLEAR_WHITE): not Color::CLEAR (black) so alpha yields gray.
        const gdx::Color clearWhite(1.0f, 1.0f, 1.0f, 0.0f);
        auto civGroup = std::make_shared<components::widgets::IconCircleGroup<images::Portrait>>(
            iconCircleSize, std::move(portrait), false, clearWhite);

        const float angle =
            2.0f * gdx::MathUtils::PI * static_cast<float>(index) /
            static_cast<float>(civCount > 1 ? civCount : 1);
        const gdx::Vector2 vector = logic::map::HexMath::getVectorForAngle(angle);
        civGroup->setPosition(freeSize / 2.0f, freeSize / 2.0f, gdx::Align::center);
        civGroup->moveBy(vector.x * freeSize / 2.25f, vector.y * freeSize / 2.25f);
        civGroup->setTouchable(gdx::Touchable::enabled);
        components::input::onClick(*civGroup, [toggle = toggleSelection_, civ]() {
            if (toggle) {
                toggle(civ);
            }
        });
        components::UncivTooltipBase::addTooltip(
            *civGroup,
            civ->civName,
            26.0f,
            false,
            gdx::Align::topRight,
            gdx::Align::left,
            true);

        auto entry = std::make_shared<WidgetEntry::Icon>(std::move(civGroup), civ);
        civWidgets.insertOrAssign(civ, entry);
        all.push_back(std::move(entry));
    }

    void addLine(logic::civilization::Civilization* civ,
                 logic::civilization::Civilization* otherCiv,
                 const std::shared_ptr<WidgetEntry::Icon>& civWidget,
                 const std::shared_ptr<WidgetEntry::Icon>& otherCivWidget,
                 const Relation* relation) {
        auto statusLine = images::ImageGetter::getLine(
            civWidget->x(),
            civWidget->y(),
            otherCivWidget->x(),
            otherCivWidget->y(),
            lineWidth);
        if (relation != nullptr) {
            statusLine->setColor(relation->color());
        }
        statusLine->setTouchable(gdx::Touchable::disabled);
        auto entry = std::make_shared<WidgetEntry::Line>(
            std::move(statusLine), relation, civ, otherCiv);
        hasLines.insert(civ);
        hasLines.insert(otherCiv);
        all.push_back(std::move(entry));
    }

    std::function<void(logic::civilization::Civilization*)> toggleSelection_;
};

// ============================================================================
// GlobalPoliticsDiagramGroup::DiagramLegendPopup
// ============================================================================

class GlobalPoliticsDiagramGroup::DiagramLegendPopup final : public popups::AnimatedMenuPopup {
public:
    static std::shared_ptr<DiagramLegendPopup> create(GlobalPoliticsDiagramGroup& owner,
                                                      gdx::Stage& stage,
                                                      const gdx::Actor& diagram) {
        std::shared_ptr<DiagramLegendPopup> popup(new DiagramLegendPopup(owner, stage, diagram));
        popup->showMenu();
        return popup;
    }

    std::shared_ptr<gdx::Table> createContentTable() override {
        auto legend = std::make_shared<gdx::Table>();
        legend->setBackground(images::ImageGetter::getDrawable("OtherIcons/Politics-diagram-bg"));
        legend->add(std::make_shared<components::widgets::ShadowedLabel>(
                        "Diagram line colors", Constants::headingFontSize))
            .colspan(3)
            .row();
        for (const Relation* relation : Relation::entries()) {
            addLegendRow(*legend, relation);
        }

        auto wrapper = popups::AnimatedMenuPopup::createContentTable();
        if (wrapper) {
            wrapper->add(std::move(legend)).grow();
        }
        return wrapper;
    }

    void showMenu() { scheduleCreateAndShow(); }

private:
    DiagramLegendPopup(GlobalPoliticsDiagramGroup& owner,
                       gdx::Stage& stage,
                       const gdx::Actor& diagram)
        : popups::AnimatedMenuPopup(DeferShowTag{}, stage, diagram, gdx::Align::center),
          owner_(owner) {}

    void updateCheckBoxes() {
        // Checked states are only out of sync if toggleSelection replaced empty selection with all.
        bool allMatch = true;
        for (const auto& [relation, checkBox] : checkBoxes_) {
            if (!checkBox) {
                continue;
            }
            if (checkBox->isChecked() != owner_.selectedRelations_.contains(relation)) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) {
            return;
        }
        for (auto& [relation, checkBox] : checkBoxes_) {
            (void)relation;
            if (checkBox) {
                checkBox->setChecked(true);
            }
        }
    }

    void addLegendRow(gdx::Table& legendTable, const Relation* relation) {
        if (relation == nullptr) {
            return;
        }
        auto checkBox = std::make_shared<gdx::CheckBox>("", owner_.selectedRelations_.contains(relation));
        components::input::onClick(*checkBox, [this, relation]() {
            owner_.toggleSelection(relation);
            updateCheckBoxes();
        });
        checkBoxes_.insertOrAssign(relation, checkBox);
        legendTable.add(checkBox);

        // Empirical adjustment to equalize visual impact: Afraid has contrast 1.4, Enemy has 9.8.
        const float contrast = static_cast<float>(
            components::extensions::getContrastRatio(gdx::Color::DARK_GRAY, relation->color()));
        const float effectiveContrast = (contrast < 1.0f) ? 1.0f : contrast;
        const float width =
            legendLineWidth + (legendLowContrastWidth - legendLineWidth) / effectiveContrast;
        auto line = images::ImageGetter::getLine(
            0.0f, width / 2.0f, legendLineLength, width / 2.0f, width);
        line->setColor(relation->color());
        legendTable.add(std::move(line)).size(legendLineLength, width).padTop(5.0f);

        legendTable.add(std::make_shared<components::widgets::ShadowedLabel>(relation->label()))
            .padLeft(5.0f)
            .padTop(10.0f)
            .row();
    }

    GlobalPoliticsDiagramGroup& owner_;
    gdx::OrderedMap<const Relation*, std::shared_ptr<gdx::CheckBox>> checkBoxes_;
};

// ============================================================================
// GlobalPoliticsDiagramGroup
// ============================================================================

GlobalPoliticsDiagramGroup::GlobalPoliticsDiagramGroup(
    const std::vector<logic::civilization::Civilization*>& undefeatedCivs,
    float freeSize)
    : gdx::Group(),
      index_(std::make_unique<WidgetIndex>(
          undefeatedCivs,
          freeSize,
          [this](logic::civilization::Civilization* civ) { toggleSelection(civ); })) {
    setSize(freeSize, freeSize);

    // An Image Actor does not respect alpha for its hit area; use a circular hit actor instead.
    auto clickableArea = std::make_shared<components::input::ClickableCircle>(
        freeSize / 1.25f - 25.0f);
    components::input::onActivation(*clickableArea, [this]() {
        if (gdx::Stage* activeStage = getStage()) {
            (void)DiagramLegendPopup::create(*this, *activeStage, *this);
        }
    });
    components::extensions::center(*clickableArea, *this);
    addActor(std::move(clickableArea));

    for (const auto& entry : index_->all) {
        if (entry) {
            addActor(entry->getWidget());
        }
    }

    for (logic::civilization::Civilization* civ : undefeatedCivs) {
        if (civ != nullptr) {
            selectedCivs_.insert(civ);
        }
    }
    for (const Relation* relation : Relation::entries()) {
        selectedRelations_.insert(relation);
    }
}

GlobalPoliticsDiagramGroup::~GlobalPoliticsDiagramGroup() = default;

void GlobalPoliticsDiagramGroup::toggleSelection(logic::civilization::Civilization* civ) {
    // Ignore clicks on dead or isolated civilizations.
    if (civ == nullptr || !index_ || !index_->hasLines.contains(civ)) {
        return;
    }

    if (selectedCivs_.contains(civ)) {
        selectedCivs_.erase(civ);
    } else {
        selectedCivs_.insert(civ);
    }
    if (selectedCivs_.size() < 2) {
        for (logic::civilization::Civilization* key : index_->civWidgets.keys()) {
            selectedCivs_.insert(key);
        }
    }
    updateVisibility();
}

void GlobalPoliticsDiagramGroup::toggleSelection(const Relation* relation) {
    if (relation == nullptr) {
        return;
    }
    if (selectedRelations_.contains(relation)) {
        selectedRelations_.erase(relation);
    } else {
        selectedRelations_.insert(relation);
    }
    if (selectedRelations_.empty()) {
        for (const Relation* entry : Relation::entries()) {
            selectedRelations_.insert(entry);
        }
    }
    updateVisibility();
}

void GlobalPoliticsDiagramGroup::updateVisibility() {
    if (!index_) {
        return;
    }
    for (const auto& entry : index_->all) {
        if (entry) {
            entry->setSelected(selectedCivs_, selectedRelations_);
        }
    }
}

} // namespace unciv::ui::screens::overviewscreen
