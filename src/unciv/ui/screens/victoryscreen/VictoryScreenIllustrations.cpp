#include "unciv/ui/screens/victoryscreen/VictoryScreenIllustrations.hpp"

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <utility>

namespace unciv::ui::screens::victoryscreen {

const std::vector<std::string>& VictoryScreenIllustrations::enablingImages() {
    static const std::vector<std::string> kImages = {"Won", "Lost", "Background"};
    return kImages;
}

std::string VictoryScreenIllustrations::getImageName(
    const models::ruleset::Victory& victory,
    const std::string& element) {
    return std::string(kBasePath) + "/" + victory.name + "/" + element;
}

std::shared_ptr<gdx::Image> VictoryScreenIllustrations::getImageOrNull(
    const std::string& name) {
    if (!images::ImageGetter::imageExists(name)) {
        return nullptr;
    }
    return std::make_shared<ImageWithFixedPrefSize>(images::ImageGetter::getDrawable(name));
}

std::shared_ptr<gdx::Image> VictoryScreenIllustrations::getImageOrNull(
    const models::ruleset::Victory& victory,
    const std::string& element) {
    return getImageOrNull(getImageName(victory, element));
}

bool VictoryScreenIllustrations::victoryHasIllustrations(
    const models::ruleset::Victory& victory) {
    for (const std::string& element : enablingImages()) {
        if (images::ImageGetter::imageExists(getImageName(victory, element))) {
            return true;
        }
    }
    return false;
}

bool VictoryScreenIllustrations::enablePage(
    const logic::civilization::Civilization& civ) {
    const auto victoriesToShow = civ.victoryManager.getVictoriesShownInVictoryScreen();
    for (const models::ruleset::Victory* victory : victoriesToShow) {
        if (victory != nullptr && victoryHasIllustrations(*victory)) {
            return true;
        }
    }
    return false;
}

void VictoryScreenIllustrations::addImageIf(
    std::vector<std::shared_ptr<gdx::Actor>>& out,
    const models::ruleset::Victory& victory,
    const std::string& element,
    const std::function<bool()>& test) {
    if (!test()) {
        return;
    }
    auto image = getImageOrNull(victory, element);
    if (image) {
        out.push_back(std::move(image));
    }
}

// ============================================================================
// ImageWithFixedPrefSize
// ============================================================================

VictoryScreenIllustrations::ImageWithFixedPrefSize::ImageWithFixedPrefSize(
    std::shared_ptr<gdx::Drawable> drawable)
    : gdx::Image(std::move(drawable)) {
    // Use the base class getPrefWidth/getPrefHeight before prefW_/prefH_ are assigned.
    prefW_ = gdx::Image::getPrefWidth();
    prefH_ = gdx::Image::getPrefHeight();
}

// ============================================================================
// FadeTo
// ============================================================================

VictoryScreenIllustrations::FadeTo::FadeTo(
    gdx::Stack& holder,
    const std::vector<std::shared_ptr<gdx::Actor>>& newActors,
    float maxHeight)
    : holder_(&holder), newActors_(newActors) {
    oldActors_ = holder.getChildren();
    if (!oldActors_->empty() && oldActors_->front()) {
        fadeOutFrom_ = oldActors_->front()->getColor().a;
    } else {
        fadeOutFrom_ = 1.0f;
    }
    addAndSize(*holder_, newActors_, maxHeight);
    holder_->invalidateHierarchy();
}

void VictoryScreenIllustrations::FadeTo::dispose() {
    finished_ = true;
    end();
}

bool VictoryScreenIllustrations::FadeTo::act(float delta) {
    if (finished_) {
        return true;
    }
    elapsed_ += delta;
    if (elapsed_ < duration_) {
        const float percent = duration_ > 0.0f
            ? gdx::MathUtils::clamp(elapsed_ / duration_, 0.0f, 1.0f)
            : 1.0f;
        update(percent);
        return false;
    }
    update(1.0f);
    finished_ = true;
    end();
    return true;
}

void VictoryScreenIllustrations::FadeTo::update(float percent) {
    const float alpha = gdx::Interpolation::fade.apply(percent);
    for (const auto& actor : newActors_) {
        if (actor) {
            actor->getColor().a = alpha;
        }
    }
    if (!oldActors_.has_value()) {
        return;
    }
    const float oldAlpha = gdx::Interpolation::fade.apply(1.0f - percent) * fadeOutFrom_;
    for (const auto& actor : *oldActors_) {
        if (actor) {
            actor->getColor().a = oldAlpha;
        }
    }
}

void VictoryScreenIllustrations::FadeTo::end() {
    if (ended_) {
        return;
    }
    ended_ = true;
    if (!oldActors_.has_value()) {
        return;
    }
    auto toRemove = std::move(*oldActors_);
    oldActors_ = std::nullopt;
    if (holder_ != nullptr) {
        for (const auto& actor : toRemove) {
            if (actor) {
                holder_->removeActor(actor.get());
            }
        }
    }
}

void VictoryScreenIllustrations::FadeTo::addAndSize(
    gdx::Stack& holder,
    const std::vector<std::shared_ptr<gdx::Actor>>& actors,
    float maxHeight) {
    struct LocalRect {
        float width = 0.0f;
        float height = 0.0f;
        LocalRect(float w, float h) : width(w), height(h) {}
    };

    for (const auto& actor : actors) {
        if (!actor) {
            continue;
        }
        actor->getColor().a = 0.0f;
        LocalRect imageArea(holder.getWidth() - 30.0f, maxHeight - 30.0f);
        if (auto* fixed = dynamic_cast<ImageWithFixedPrefSize*>(actor.get())) {
            auto trd = std::dynamic_pointer_cast<gdx::TextureRegionDrawable>(
                fixed->getDrawable());
            if (trd) {
                const gdx::TextureRegion& region = trd->getRegion();
                const float pixelW = static_cast<float>(region.getRegionWidth());
                const float pixelH = static_cast<float>(region.getRegionHeight());
                if (pixelW > 0.0f && pixelH > 0.0f) {
                    if (pixelW * imageArea.height > imageArea.width * pixelH) {
                        imageArea.height = imageArea.width * pixelH / pixelW;
                    } else {
                        imageArea.width = imageArea.height * pixelW / pixelH;
                    }
                    fixed->setPrefSize(imageArea.width, imageArea.height);
                }
            }
        }
        actor->setSize(imageArea.width, imageArea.height);
        holder.addActor(actor);
    }
}

// ============================================================================
// VictoryScreenIllustrations
// ============================================================================

VictoryScreenIllustrations::VictoryScreenIllustrations(
    VictoryScreen& parent,
    worldscreen::WorldScreen& worldScreen)
    : VictoryScreenIllustrations(parent, worldScreen, VictoryScreen::makeContext(worldScreen)) {}

VictoryScreenIllustrations::VictoryScreenIllustrations(
    VictoryScreen& parent,
    worldscreen::WorldScreen& /*worldScreen*/,
    const VictoryScreenContext& ctx)
    : parent_(&parent),
      game_(ctx.gameInfo),
      selectedCiv_(ctx.selectedCiv ? ctx.selectedCiv : ctx.viewingCiv) {
    if (!game_) {
        return;
    }
    if (selectedCiv_ == nullptr) {
        return;
    }

    logic::civilization::Civilization* viewingCiv =
        ctx.viewingCiv ? ctx.viewingCiv : ctx.selectedCiv;
    if (viewingCiv == nullptr) {
        return;
    }

    const auto shownVictories = viewingCiv->victoryManager.getVictoriesShownInVictoryScreen();
    for (const models::ruleset::Victory* victory : shownVictories) {
        if (victory != nullptr && victoryHasIllustrations(*victory)) {
            victories_.push_back(victory);
        }
    }
    std::stable_sort(victories_.begin(), victories_.end(),
                     [](const models::ruleset::Victory* a,
                        const models::ruleset::Victory* b) {
                         return models::translations::tr(a->name, /*hideIcons=*/true) <
                                models::translations::tr(b->name, /*hideIcons=*/true);
                     });

    for (const auto& civPtr : game_->civilizations) {
        if (!civPtr) {
            continue;
        }
        if ((civPtr->isMajorCiv && civPtr->isAlive()) || civPtr.get() == selectedCiv_) {
            gdx::OrderedMap<const models::ruleset::Victory*, int> pcts;
            for (const models::ruleset::Victory* victory : victories_) {
                pcts.insertOrAssign(victory, victoryCompletePercent(*victory, *civPtr));
            }
            completionPercentages_.insertOrAssign(civPtr.get(), std::move(pcts));
        }
    }

    tabs_ = std::make_shared<components::widgets::TabbedPager>(
        0.0f,
        std::numeric_limits<float>::max(),
        0.0f,
        std::numeric_limits<float>::max(),
        Constants::defaultFontSize,
        gdx::Color::WHITE,
        gdx::Color::BLUE,
        gdx::Color::CLEAR,
        10.0f,
        gdx::Color::CLEAR,
        &parent,
        static_cast<int>(victories_.size()));
    holder_ = std::make_shared<gdx::Stack>();

    selectedVictory_ = selectVictory();

    top();
    holder_->setTouchable(gdx::Touchable::disabled);

    for (const models::ruleset::Victory* victory : victories_) {
        const std::string iconName = std::string(kIconPath) + "/" + victory->name;
        auto icon = getImageOrNull(iconName);
        const components::input::KeyCharAndCode key = victory->name.empty()
            ? components::input::KeyCharAndCode::UNKNOWN
            : components::input::KeyCharAndCode(victory->name[0]);
        tabs_->addPage(victory->name, holder_, icon, 20.0f, -1, false, false, key);
    }

    tabs_->selectPage(selectedVictory_);
    add(tabs_).top().grow();
}

VictoryScreenIllustrations::~VictoryScreenIllustrations() {
    if (currentFade_) {
        currentFade_->dispose();
        currentFade_.reset();
    }
}

void VictoryScreenIllustrations::select() {
    const models::ruleset::Victory* victory = nullptr;
    for (const models::ruleset::Victory* candidate : victories_) {
        if (candidate->name == selectedVictory_) {
            victory = candidate;
            break;
        }
    }
    if (victory == nullptr) {
        return;
    }
    tabs_->onSelection(nullptr);
    const float stageHeight = getStage() ? getStage()->getHeight() : 720.0f;
    const float maxHeight = stageHeight - 265.0f;

    if (currentFade_) {
        currentFade_->dispose();
        currentFade_.reset();
    }
    auto fadeAction = std::make_shared<FadeTo>(*holder_, getImages(*victory), maxHeight);
    currentFade_ = fadeAction;
    tabs_->replacePage(tabs_->getActivePage(), holder_);
    holder_->addAction(fadeAction);
    tabs_->onSelection([this](int /*index*/,
                              const std::string& name,
                              components::widgets::TabbedPager& /*pager*/) {
        selectedVictory_ = name;
        select();
    });
}

void VictoryScreenIllustrations::activated(int /*index*/,
                                           const std::string& /*caption*/,
                                           components::widgets::TabbedPager& pager) {
    pager.setScrollDisabled(true);
    select();
}

void VictoryScreenIllustrations::deactivated(int /*index*/,
                                             const std::string& /*caption*/,
                                             components::widgets::TabbedPager& pager) {
    pager.setScrollDisabled(false);
    if (currentFade_) {
        currentFade_->dispose();
        currentFade_.reset();
    }
    holder_->clearChildren();
}

std::string VictoryScreenIllustrations::selectVictory() const {
    if (game_->victoryData.has_value()) {
        return game_->victoryData->victoryType;
    }
    struct ScoredVictory {
        const models::ruleset::Victory* victory = nullptr;
        int selectedPercent = 0;
        int otherMaxPercent = 0;
    };
    std::vector<ScoredVictory> scored;
    scored.reserve(victories_.size());
    for (const models::ruleset::Victory* victory : victories_) {
        int selectedPct = 0;
        if (const auto* pcts = completionPercentages_.getPtr(selectedCiv_)) {
            if (const int* val = pcts->getPtr(victory)) {
                selectedPct = *val;
            }
        }
        int otherMax = 0;
        bool hasOther = false;
        for (const auto& civPtr : game_->civilizations) {
            if (!civPtr) {
                continue;
            }
            if (civPtr.get() != selectedCiv_ && civPtr->isMajorCiv && civPtr->isAlive()) {
                const int pct = victoryCompletePercent(*victory, *civPtr);
                if (!hasOther || pct > otherMax) {
                    otherMax = pct;
                    hasOther = true;
                }
            }
        }
        scored.push_back({victory, selectedPct, otherMax});
    }

    std::stable_sort(scored.begin(), scored.end(),
                     [](const ScoredVictory& a, const ScoredVictory& b) {
                         if (a.selectedPercent != b.selectedPercent) {
                             return a.selectedPercent > b.selectedPercent;
                         }
                         return a.otherMaxPercent > b.otherMaxPercent;
                     });

    if (scored.empty()) {
        return "";
    }
    return scored.front().victory->name;
}

int VictoryScreenIllustrations::victoryCompletePercent(
    const models::ruleset::Victory& victory,
    const logic::civilization::Civilization& civ) const {
    int points = 0;
    int total = 0;

    for (const models::ruleset::Milestone& milestone : victory.milestoneObjects()) {
        const bool completed = milestone.hasBeenCompletedBy(civ);
        int milestonePoints = 0;
        const auto milestoneType = milestone.type;

        if (!milestoneType.has_value()) {
            total += 2;
            milestonePoints = completed ? 2 : 0;
        } else {
            switch (*milestoneType) {
                case models::ruleset::MilestoneType::AddedSSPartsInCapital: {
                    total += static_cast<int>(victory.requiredSpaceshipParts.size());
                    milestonePoints = civ.victoryManager.currentsSpaceshipParts.sumValues();
                    break;
                }
                case models::ruleset::MilestoneType::DestroyAllPlayers: {
                    if (selectedCiv_ != nullptr && selectedCiv_->shouldHideCivCount()) {
                        total += game_->gameParameters.maxNumberOfPlayers;
                    } else {
                        int majorCount = 0;
                        for (const auto& other : game_->civilizations) {
                            if (other && other->isMajorCiv) {
                                ++majorCount;
                            }
                        }
                        total += majorCount;
                    }
                    for (const auto& other : game_->civilizations) {
                        if (other && other.get() != &civ && other->isMajorCiv &&
                            civ.knows(*other) && other->isDefeated()) {
                            ++milestonePoints;
                        }
                    }
                    break;
                }
                case models::ruleset::MilestoneType::CaptureAllCapitals: {
                    if (selectedCiv_ != nullptr && selectedCiv_->shouldHideCivCount()) {
                        total += game_->gameParameters.maxNumberOfPlayers;
                    } else {
                        int capitalCount = 0;
                        for (const auto& cityPtr : game_->getCities()) {
                            if (cityPtr != nullptr && cityPtr->isOriginalCapital) {
                                ++capitalCount;
                            }
                        }
                        total += capitalCount;
                    }
                    for (const auto& cityPtr : civ.cities) {
                        if (cityPtr && cityPtr->isOriginalCapital) {
                            ++milestonePoints;
                        }
                    }
                    break;
                }
                case models::ruleset::MilestoneType::CompletePolicyBranches: {
                    int parsed = 0;
                    if (!milestone.params.empty()) {
                        parsed = gdx::str::toIntOrNull(milestone.params[0]).value_or(0);
                    }
                    total += parsed;
                    milestonePoints =
                        static_cast<int>(civ.policies.completedBranches().size());
                    break;
                }
                case models::ruleset::MilestoneType::MoreCountableThanEachPlayer: {
                    std::vector<const logic::civilization::Civilization*> relevantCivs;
                    const logic::GameInfo* civGame = civ.gameInfo ? civ.gameInfo : game_.get();
                    if (civGame != nullptr) {
                        for (const auto& other : civGame->civilizations) {
                            if (other && milestone.getMoreCountableThanOtherCivRelevant(civ, *other)) {
                                relevantCivs.push_back(other.get());
                            }
                        }
                    }
                    if (selectedCiv_ != nullptr && selectedCiv_->shouldHideCivCount()) {
                        total += game_->gameParameters.maxNumberOfPlayers - 1;
                    } else {
                        total += static_cast<int>(relevantCivs.size());
                    }
                    for (const auto* other : relevantCivs) {
                        if (milestone.getMoreCountableThanOtherCivPercent(civ, *other) > 100.0f) {
                            ++milestonePoints;
                        }
                    }
                    break;
                }
                case models::ruleset::MilestoneType::WorldReligion: {
                    for (const auto& other : game_->civilizations) {
                        if (other && other->isMajorCiv && other->isAlive()) {
                            ++total;
                        }
                    }
                    const models::Religion* religion = civ.religionManager.religion != nullptr &&
                        !civ.religionManager.religion->isPantheon()
                        ? civ.religionManager.religion
                        : nullptr;
                    for (const auto& other : game_->civilizations) {
                        if (religion != nullptr && other && other->isMajorCiv &&
                            other->isAlive() && civ.knows(*other) &&
                            other->religionManager.isMajorityReligionForCiv(*religion)) {
                            ++milestonePoints;
                        }
                    }
                    break;
                }
                case models::ruleset::MilestoneType::ScoreAfterTimeOut: {
                    total += game_->gameParameters.maxTurns;
                    milestonePoints = std::min(game_->turns, game_->gameParameters.maxTurns);
                    break;
                }
                case models::ruleset::MilestoneType::HaveCountable: {
                    const int toDo = milestone.getCountableToDo();
                    total += toDo;
                    milestonePoints = std::min(milestone.getCountableDone(civ), toDo);
                    break;
                }
                case models::ruleset::MilestoneType::BuiltBuilding:
                case models::ruleset::MilestoneType::BuildingBuiltGlobally:
                case models::ruleset::MilestoneType::WinDiplomaticVote:
                default: {
                    total += 2;
                    milestonePoints = completed ? 2 : 0;
                    break;
                }
            }
        }
        points += milestonePoints;
    }

    if (total == 0) {
        return 0;
    }
    return points * 100 / total;
}

std::vector<std::shared_ptr<gdx::Actor>> VictoryScreenIllustrations::getImages(
    const models::ruleset::Victory& victory) const {
    if (game_->victoryData.has_value()) {
        const logic::VictoryData& vd = *game_->victoryData;
        if (victory.name == vd.victoryType &&
            selectedCiv_ != nullptr &&
            selectedCiv_->civID == vd.winningCiv) {
            auto image = getImageOrNull(victory, "Won");
            return getWonOrLostStack(
                image, std::optional<std::string>(victory.victoryString), gdx::Color::GOLD);
        }
        auto image = getImageOrNull(victory, "Lost");
        std::optional<std::string> defeatText =
            (victory.name == vd.victoryType)
                ? std::optional<std::string>(victory.defeatString)
                : std::nullopt;
        return getWonOrLostStack(image, defeatText, gdx::Color::MAROON);
    }

    std::vector<std::shared_ptr<gdx::Actor>> result;
    addImageIf(result, victory, "Background", []() { return true; });
    for (const models::ruleset::Milestone& milestone : victory.milestoneObjects()) {
        std::string element = gdx::str::replaceAll(milestone.uniqueDescription, "[", "");
        element = gdx::str::replaceAll(element, "]", "");
        addImageIf(result, victory, element, [&milestone, this]() {
            return selectedCiv_ != nullptr && milestone.hasBeenCompletedBy(*selectedCiv_);
        });
        if (milestone.type != models::ruleset::MilestoneType::AddedSSPartsInCapital) {
            continue;
        }
        for (const auto& [partKey, required] : victory.requiredSpaceshipPartsAsCounter()) {
            const int built =
                selectedCiv_ ? selectedCiv_->victoryManager.currentsSpaceshipParts.get(partKey) : 0;
            addImageIf(result, victory, partKey, [built]() { return built > 0; });
            for (int i = 1; i <= required; ++i) {
                addImageIf(result, victory, partKey + " " + std::to_string(i),
                           [built, i]() { return built >= i; });
            }
        }
    }
    return result;
}

std::vector<std::shared_ptr<gdx::Actor>> VictoryScreenIllustrations::getWonOrLostStack(
    std::shared_ptr<gdx::Image> image,
    const std::optional<std::string>& text,
    const gdx::Color& color) {
    std::vector<std::shared_ptr<gdx::Actor>> actors;
    std::shared_ptr<gdx::Label> label;
    if (text.has_value()) {
        label = components::extensions::toLabel(*text, color, 24, gdx::Align::bottom);
        label->setWrap(true);
    }
    if (image) {
        actors.push_back(image);
    }
    if (label) {
        actors.push_back(label);
    }
    return actors;
}

} // namespace unciv::ui::screens::victoryscreen
