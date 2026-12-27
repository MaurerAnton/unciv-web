#include "unciv/ui/screens/pickerscreens/PromotionPickerScreen.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "unciv/GUI.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/AskTextPopup.hpp"
#include "unciv/view/CivView.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

namespace {

std::mutex& promotionPickerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

PromotionPickerScreen::RuntimeHooks& promotionPickerHooksSlot() {
    static PromotionPickerScreen::RuntimeHooks hooks;
    return hooks;
}

gdx::Label::LabelStyle buildPromotedLabelStyle(const PromotionScreenColors& colors) {
    gdx::Label::LabelStyle style = basescreen::BaseScreen::defaultLabelStyle;
    style.fontColor = colors.promotedText;
    return style;
}

} // namespace

void PromotionPickerScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(promotionPickerHooksMutex());
    promotionPickerHooksSlot() = std::move(hooks);
}

PromotionPickerScreen::RuntimeHooks PromotionPickerScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(promotionPickerHooksMutex());
    return promotionPickerHooksSlot();
}

void PromotionPickerScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(promotionPickerHooksMutex());
    promotionPickerHooksSlot() = RuntimeHooks{};
}

PromotionPickerScreen::PromotionPickerScreen(view::MapUnitView unitVal,
                                             bool closeOnPick,
                                             std::function<void()> onChange)
    : PromotionPickerScreen(
          unitVal, closeOnPick, unitVal.instanceName(), std::move(onChange)) {}

PromotionPickerScreen::PromotionPickerScreen(view::MapUnitView unitVal,
                                             bool closeOnPick,
                                             std::optional<std::string> originalName,
                                             std::function<void()> onChange)
    : PickerScreen(),
      unit(std::move(unitVal)),
      closeOnPick_(closeOnPick),
      originalName_(std::move(originalName)),
      onChange_(std::move(onChange)),
      colors_(PromotionScreenColors::fromSkin()),
      promotedLabelStyle_(buildPromotedLabelStyle(colors_)),
      canChangeState_(GUI::isAllowedChangeState()),
      canPromoteNow_(canChangeState_ && unit.canBePromoted() &&
                     view::hasMovement(unit) && unit.attacksThisTurn() == 0),
      tree_(unit),
      promotionsTable_(std::make_shared<gdx::Table>()) {
    components::input::onActivation(*closeButton, [this]() {
        if (unit.instanceName() != originalName_) {
            if (onChange_) {
                onChange_();
            }
        }
        getGame().popScreen();
    });
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);

    if (canPromoteNow_) {
        rightSideButton->setText(models::translations::tr("Pick promotion"));
        components::input::onClick(*rightSideButton, models::UncivSound::Silent, [this]() {
            acceptPromotion(selectedPromotion_);
            checkSaveUnitPromotion();
        });
    } else {
        rightSideButton->setVisible(false);
    }

    updateDescriptionLabel();

    if (canChangeState_) {
        // Always allow the user to rename the unit as many times as they like.
        auto renameButton = components::extensions::toTextButton(
            std::string("Choose name for [") + unit.name() + "]");
        components::input::onClick(*renameButton, [this]() {
            openUnitRenamePopup(*this, unit, [this]() {
                getGame().replaceCurrentScreen([this]() { return recreate(); });
            });
        });
        topTable->add(std::move(renameButton)).pad(5.0f).row();
    }

    // Create all buttons without placing them yet, measure.
    const int maxCols = tree_.getMaxColumns();
    const float rawMaxWidth =
        maxCols > 0 ? ((stage->getWidth() - 80.0f) / static_cast<float>(maxCols)) : 300.0f;
    buttonCellMaxWidth_ = std::clamp(rawMaxWidth, 190.0f, 300.0f);

    for (const auto& node : tree_.allNodes()) {
        if (!node) {
            continue;
        }
        promotionToButton_.put(node->promotion.name, getButton(tree_, node));
    }

    float maxPrefWidth = 0.0f;
    for (const auto& [name, btn] : promotionToButton_) {
        (void)name;
        if (btn) {
            maxPrefWidth = std::max(maxPrefWidth, btn->getPrefWidth() + 10.0f);
        }
    }
    buttonCellMinWidth_ = std::clamp(maxPrefWidth, 190.0f, buttonCellMaxWidth_);

    fillTable();

    displayTutorial(models::TutorialTrigger::Experience);
}

models::ruleset::Ruleset PromotionPickerScreen::getCivilopediaRuleset() {
    return unit.civ().ruleset();
}

void PromotionPickerScreen::openUnitRenamePopup(basescreen::BaseScreen& screen,
                                                view::MapUnitView targetUnit,
                                                std::function<void()> actionOnClose) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openUnitRenamePopup) {
        hooks.openUnitRenamePopup(screen, std::move(targetUnit), std::move(actionOnClose));
        return;
    }

    // Fallback mirroring com.unciv.ui.screens.pickerscreens.UnitRenamePopup 1:1.
    const std::string defaultName = models::translations::tr(targetUnit.getBaseUnit().name, true);
    auto unitIcon = components::extensions::surroundWithCircle(
        images::ImageGetter::getUnitIcon(targetUnit.getBaseUnit()), 80.0f);
    const std::string initialText =
        targetUnit.instanceName().has_value() ? *targetUnit.instanceName() : defaultName;

    auto popup = std::make_shared<popups::AskTextPopup>(
        screen,
        std::string("Choose name for [") + targetUnit.getBaseUnit().name + "]",
        std::move(unitIcon),
        initialText,
        "Invalid input! Please enter a different string.",
        32,
        std::function<bool(const std::string&)>{},
        [unitCopy = std::move(targetUnit),
         defaultName,
         onClose = std::move(actionOnClose)](const std::string& userInput) mutable {
            // If the user inputs an empty string OR the original name, clear instanceName
            // so the base name is used.
            if (userInput.empty() || userInput == defaultName) {
                unitCopy.trySetInstanceName(std::nullopt);
            } else {
                unitCopy.trySetInstanceName(userInput);
            }
            if (onClose) {
                onClose();
            }
        });
    popup->open();
}

void PromotionPickerScreen::acceptPromotion(PromotionButton* button) {
    // If user managed to click a disabled button, still do nothing.
    if (button == nullptr || !button->isPickable) {
        return;
    }

    const auto path = tree_.getPathTo(button->node.promotion);
    audio::SoundPlayer::playRepeated(
        models::UncivSound::Promote, std::min(static_cast<int>(path.size()), 2));

    for (const models::ruleset::unit::Promotion* promotion : path) {
        if (promotion != nullptr) {
            unit.tryAddPromotion(promotion->name);
        }
    }

    if (onChange_) {
        onChange_();
    }

    if (!closeOnPick_ || unit.canBePromoted()) {
        getGame().replaceCurrentScreen([this]() { return recreate(false); });
    } else {
        getGame().popScreen();
    }
}

void PromotionPickerScreen::fillTable() {
    std::unordered_set<std::string> placedButtons;

    // Create cell matrix.
    const int maxColumns = tree_.getMaxColumns();
    const int maxRows = tree_.getMaxRows();
    std::vector<std::vector<gdx::Cell*>> cellMatrix(
        static_cast<std::size_t>(maxRows + 1),
        std::vector<gdx::Cell*>(static_cast<std::size_t>(maxColumns + 1), nullptr));

    for (int r = 0; r <= maxRows; ++r) {
        for (int c = 0; c <= maxColumns; ++c) {
            cellMatrix[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)] =
                &promotionsTable_->add();
        }
        promotionsTable_->row();
    }

    // Check whether a horizontal range of cells is inhabited by any actor already.
    auto isTherePlace = [&](int row, int col, int levels) -> bool {
        if (row < 0 || row > maxRows) {
            return false;
        }
        for (int i = 0; i < levels; ++i) {
            if (col + i < 0 || col + i > maxColumns) {
                continue;
            }
            gdx::Cell* cell =
                cellMatrix[static_cast<std::size_t>(row)][static_cast<std::size_t>(col + i)];
            if (cell != nullptr && cell->actor != nullptr) {
                return false;
            }
        }
        return true;
    };

    // Recursively place buttons for node and its successors into free cells.
    auto placeButton = [&](auto&& self,
                           int col,
                           int row,
                           const PromotionTree::PromotionNode& node) -> int {
        const std::string& name = node.promotion.name;
        // If promotion button not yet placed.
        if (placedButtons.find(name) == placedButtons.end()) {
            // If place is free - place button.
            if (isTherePlace(row, col, node.levels)) {
                auto* btnPtr = promotionToButton_.getPtr(name);
                if (btnPtr != nullptr && *btnPtr &&
                    row >= 0 && row <= maxRows && col >= 0 && col <= maxColumns) {
                    gdx::Cell* targetCell =
                        cellMatrix[static_cast<std::size_t>(row)][static_cast<std::size_t>(col)];
                    targetCell->setActor(*btnPtr)
                        .pad(5.0f)
                        .padRight(20.0f)
                        .minWidth(buttonCellMinWidth_)
                        .maxWidth(buttonCellMaxWidth_);
                    promotionsTable_->addActor(*btnPtr);
                    promotionsTable_->invalidateHierarchy();
                }
                placedButtons.insert(name);
            } else if (row < maxRows) {
                // If place is not free - try to find another in the next row.
                return self(self, col, row + 1, node);
            }
        }

        // Filter children who haven't been placed yet (to avoid circular dependencies)
        // and try to place them in the next column.
        std::vector<PromotionTree::PromotionNode*> unplacedChildren;
        for (PromotionTree::PromotionNode* child : node.children) {
            if (child != nullptr &&
                placedButtons.find(child->promotion.name) == placedButtons.end()) {
                unplacedChildren.push_back(child);
            }
        }
        // Prioritize getting groups in a row - relying on sensible json "column" isn't enough.
        std::stable_sort(
            unplacedChildren.begin(),
            unplacedChildren.end(),
            [&node](const PromotionTree::PromotionNode* a,
                    const PromotionTree::PromotionNode* b) {
                const bool aDiff = (a->baseName != node.baseName);
                const bool bDiff = (b->baseName != node.baseName);
                return aDiff < bDiff;
            });

        if (unplacedChildren.empty()) {
            return row;
        }
        int maxReachedRow = row;
        bool hasResult = false;
        for (PromotionTree::PromotionNode* child : unplacedChildren) {
            const int reached = self(self, col + 1, row, *child);
            if (!hasResult || reached > maxReachedRow) {
                maxReachedRow = reached;
                hasResult = true;
            }
        }
        return maxReachedRow;
    };

    // Build each tree starting from root nodes.
    int row = 0;
    for (const auto& node : tree_.allRoots()) {
        if (!node) {
            continue;
        }
        row = placeButton(placeButton, 0, row, *node);
        // Each root tree should start from a completely empty row.
        row += 1;
    }

    topTable->add(promotionsTable_).row();
    saveUnitPromotionForCity();

    if (!unit.getStatusMap().empty()) {
        addStatuses();
    }
    addConnectingLines({});
}

void PromotionPickerScreen::saveUnitPromotionForCity() {
    // If not in a non-puppet own city tile, do not show the option.
    if (!unit.canSaveDefaultPromotions()) {
        return;
    }
    auto checkBoxSaveUnitPromotion = components::extensions::toCheckBox(
        std::string("Default promotions for [") + unit.getBaseUnit().name + "]",
        saveUnitPromotion_,
        [this](bool checked) { saveUnitPromotion_ = checked; });
    topTable->add(std::move(checkBoxSaveUnitPromotion)).left().padTop(10.0f);
}

void PromotionPickerScreen::checkSaveUnitPromotion() {
    if (!saveUnitPromotion_) {
        return;
    }
    // Save the unit's current promotions as default for the next built unit of this type.
    unit.trySaveDefaultPromotions();
}

std::shared_ptr<PromotionButton> PromotionPickerScreen::getButton(
    PromotionTree& treeRef,
    std::shared_ptr<PromotionTree::PromotionNode> node) {
    const bool isPickable =
        canPromoteNow_ &&
        (!node->pathIsAmbiguous || node->distanceToAdopted == 1) &&
        treeRef.canBuyUpTo(node->promotion);

    auto button = std::make_shared<PromotionButton>(
        node, isPickable, promotedLabelStyle_, buttonCellMaxWidth_ - 60.0f);

    std::weak_ptr<PromotionButton> buttonWeak = button;
    components::input::onClick(
        *button,
        [this, buttonWeak, isPickable]() {
            auto btnStrong = buttonWeak.lock();
            if (!btnStrong) {
                return;
            }
            selectedPromotion_ = btnStrong.get();

            const auto path = tree_.getPathTo(btnStrong->node.promotion);
            std::unordered_set<const models::ruleset::unit::Promotion*> pathAsSet(
                path.begin(), path.end());
            const auto& prerequisites = btnStrong->node.parents;

            for (const auto& [name, btn] : promotionToButton_) {
                (void)name;
                if (btn) {
                    btn->updateColor(btn.get() == selectedPromotion_, pathAsSet, prerequisites);
                }
            }

            components::extensions::setEnabled(*rightSideButton, isPickable);
            rightSideButton->setText(models::translations::tr(btnStrong->node.promotion.name));
            updateDescriptionLabel(isPickable, tree_, btnStrong->node, path);

            addConnectingLines(pathAsSet);
        });

    if (isPickable) {
        components::input::onDoubleClick(
            *button,
            models::UncivSound::Silent,
            [this, buttonWeak]() {
                auto btnStrong = buttonWeak.lock();
                if (!btnStrong) {
                    return;
                }
                acceptPromotion(btnStrong.get());
                checkSaveUnitPromotion();
            });
    }

    return button;
}

void PromotionPickerScreen::addStatuses() {
    auto statusTable = std::make_shared<gdx::Table>();
    statusTable->defaults().pad(5.0f);

    auto statuses = unit.getStatusMap().values();
    std::stable_sort(
        statuses.begin(),
        statuses.end(),
        [](const logic::map::mapunit::MapUnit::UnitStatus& a,
           const logic::map::mapunit::MapUnit::UnitStatus& b) {
            return a.turnsLeft < b.turnsLeft;
        });

    const auto& promotionsMap = unit.civ().ruleset().unitPromotions;
    for (const auto& status : statuses) {
        const std::string statusHeader =
            std::string("{") + status.name + "}: " + std::to_string(status.turnsLeft) +
            components::fonts::Fonts::turnStr;
        auto statusButton = components::extensions::toTextButton(statusHeader);

        std::string description = models::translations::tr(statusHeader + "\n");
        if (const auto* statusPromo = promotionsMap.getPtr(status.name)) {
            description +=
                statusPromo->getDescription(std::vector<const models::ruleset::unit::Promotion*>{});
        }
        components::input::onClick(*statusButton, [this, description]() {
            descriptionLabel->setText(description);
        });
        statusTable->add(std::move(statusButton)).left().row();
    }
    topTable->add(std::move(statusTable)).row();
}

void PromotionPickerScreen::addConnectingLines(
    const std::unordered_set<const models::ruleset::unit::Promotion*>& path) {
    promotionsTable_->pack();
    scrollPane->updateVisualScroll();

    for (const auto& line : lines_) {
        if (line) {
            line->remove();
        }
    }
    lines_.clear();

    auto addLine = [&](float x, float y, float width, float height, const gdx::Color& color) {
        if (color.a == 0.0f) {
            return;
        }
        auto line = images::ImageGetter::getWhiteDot();
        line->setBounds(x, y, width, height);
        line->setColor(color);
        promotionsTable_->addActorAt(0, line);
        lines_.push_back(std::move(line));
    };

    for (const auto& [buttonName, button] : promotionToButton_) {
        (void)buttonName;
        if (!button) {
            continue;
        }
        const PromotionTree::PromotionNode& currentNode = button->node;
        for (const std::string& prerequisite : currentNode.promotion.prerequisites) {
            const auto* prerequisiteButtonPtr = promotionToButton_.getPtr(prerequisite);
            if (prerequisiteButtonPtr == nullptr || !(*prerequisiteButtonPtr)) {
                continue;
            }
            const auto& prerequisiteButton = *prerequisiteButtonPtr;
            const PromotionTree::PromotionNode& prerequisiteNode = prerequisiteButton->node;

            gdx::Vector2 buttonCoords(0.0f, button->getHeight() / 2.0f);
            buttonCoords = button->localToStageCoordinates(buttonCoords);
            buttonCoords = promotionsTable_->stageToLocalCoordinates(buttonCoords);

            gdx::Vector2 prerequisiteCoords(
                prerequisiteButton->getWidth(), prerequisiteButton->getHeight() / 2.0f);
            prerequisiteCoords = prerequisiteButton->localToStageCoordinates(prerequisiteCoords);
            prerequisiteCoords = promotionsTable_->stageToLocalCoordinates(prerequisiteCoords);

            const bool isNodeInPath = (path.find(&currentNode.promotion) != path.end());
            const bool isSelectionPath =
                isNodeInPath &&
                (prerequisiteNode.isAdopted ||
                 path.find(&prerequisiteNode.promotion) != path.end());

            gdx::Color lineColor = colors_.otherLines;
            if (isSelectionPath) {
                lineColor = colors_.selected;
            } else if (isNodeInPath) {
                lineColor = colors_.pathToSelection;
            } else if (prerequisiteNode.baseName == currentNode.baseName) {
                lineColor = colors_.groupLines;
            }
            const float lineSize = isSelectionPath ? 4.0f : 2.0f;

            if (buttonCoords.x < prerequisiteCoords.x) {
                const gdx::Vector2 temp = buttonCoords.cpy();
                buttonCoords = prerequisiteCoords;
                prerequisiteCoords = temp;
            }

            const float halfLineSize = lineSize / 2.0f;
            if (buttonCoords.y != prerequisiteCoords.y) {
                const float deltaX = buttonCoords.x - prerequisiteCoords.x;
                const float deltaY = buttonCoords.y - prerequisiteCoords.y;
                const float halfLength = deltaX / 2.0f + halfLineSize;

                addLine(
                    prerequisiteCoords.x,
                    prerequisiteCoords.y - halfLineSize,
                    halfLength,
                    lineSize,
                    lineColor);
                addLine(
                    buttonCoords.x - halfLength,
                    buttonCoords.y - halfLineSize,
                    halfLength,
                    lineSize,
                    lineColor);
                addLine(
                    buttonCoords.x - halfLength,
                    buttonCoords.y + (deltaY > 0.0f ? (-deltaY - halfLineSize) : halfLineSize),
                    lineSize,
                    std::abs(deltaY),
                    lineColor);
            } else {
                addLine(
                    prerequisiteCoords.x,
                    prerequisiteCoords.y - halfLineSize,
                    buttonCoords.x - prerequisiteCoords.x,
                    lineSize,
                    lineColor);
            }
        }
    }

    // Bring highlighted lines above normal connecting lines while keeping them behind buttons.
    if (!lines_.empty()) {
        const int targetIndex = static_cast<int>(lines_.size()) - 1;
        for (const auto& line : lines_) {
            if (line && (line->getColor() == colors_.selected ||
                         line->getColor() == colors_.pathToSelection)) {
                promotionsTable_->removeActor(line.get());
                promotionsTable_->addActorAt(targetIndex, line);
            }
        }
    }
}

void PromotionPickerScreen::setScrollY(float scrollY) {
    splitPane->pack(); // otherwise scrollPane.getMaxY() == 0
    scrollPane->setScrollY(scrollY);
    scrollPane->updateVisualScroll();
}

void PromotionPickerScreen::updateDescriptionLabel() {
    descriptionLabel->setText(models::translations::tr(unit.displayName()));
}

void PromotionPickerScreen::updateDescriptionLabel(
    bool isPickable,
    const PromotionTree& treeRef,
    const PromotionTree::PromotionNode& node,
    const std::vector<const models::ruleset::unit::Promotion*>& path) {
    const bool isAmbiguous =
        node.pathIsAmbiguous && node.distanceToAdopted > 1 && treeRef.canBuyUpTo(node.promotion);

    std::string suffix;
    if (node.isAdopted) {
        suffix.clear();
    } else if (isAmbiguous) {
        suffix = models::translations::tr(
            std::string(" - {Path to [") + node.promotion.name + "] is ambiguous}");
    } else if (!isPickable) {
        suffix.clear();
    } else {
        std::vector<std::string> translatedPath;
        translatedPath.reserve(path.size());
        for (const models::ruleset::unit::Promotion* step : path) {
            if (step != nullptr) {
                translatedPath.push_back(models::translations::tr(step->name));
            }
        }
        suffix = gdx::str::join(translatedPath, " \xE2\x86\x92 ", ": ");
    }

    const std::string topLine = models::translations::tr(unit.displayName()) + suffix;
    const std::string promotionText =
        node.promotion.getDescription(treeRef.possiblePromotions.toVector());
    descriptionLabel->setText(topLine + "\n" + promotionText);

    descriptionLabel->clearListeners();
    const std::string link = node.promotion.makeLink();
    components::input::onActivation(*descriptionLabel, [this, link]() {
        openCivilopedia(link);
    });
    components::input::keyShortcuts(*descriptionLabel).add(
        components::input::KeyboardBinding::Civilopedia);
}

std::shared_ptr<basescreen::BaseScreen> PromotionPickerScreen::recreate() {
    return recreate(closeOnPick_);
}

std::shared_ptr<basescreen::BaseScreen> PromotionPickerScreen::recreate(bool closeOnPickOverride) {
    std::shared_ptr<PromotionPickerScreen> newScreen(
        new PromotionPickerScreen(unit, closeOnPickOverride, originalName_, onChange_));
    newScreen->setScrollY(scrollPane->getScrollY());
    return newScreen;
}

} // namespace unciv::ui::screens::pickerscreens
