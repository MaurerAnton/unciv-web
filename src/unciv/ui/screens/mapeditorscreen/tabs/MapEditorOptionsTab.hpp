#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen {
class MapEditorScreen;
class MapEditorOdImporter;
class MapEditorWesnothImporter;
} // namespace unciv::ui::screens::mapeditorscreen

namespace unciv::ui::screens::mapeditorscreen::tabs {

/**
 * Replaces the actor displayed inside [cell] of [table], removing any prior actor from
 * the table's child list and adding [newActor] to [table] before invalidating layout.
 */
inline void replaceTableCellActor(gdx::Table& table,
                                  gdx::Cell* cell,
                                  std::shared_ptr<gdx::Actor> newActor) {
    if (cell == nullptr) return;
    if (cell->actor) {
        table.removeActor(cell->actor.get());
    }
    if (newActor) {
        table.addActor(newActor);
    }
    cell->setActor(std::move(newActor));
    table.invalidateHierarchy();
}

/**
 * Manages a group of checkable buttons (such as `gdx::CheckBox`) enforcing minimum and
 * maximum checked counts, mirroring `com.badlogic.gdx.scenes.scene2d.ui.ButtonGroup<T>`.
 */
template <typename T = gdx::Button>
    requires std::is_base_of_v<gdx::Button, T>
class ButtonGroup {
public:
    ButtonGroup() = default;

    void setMinCheckCount(int minCheckCount) noexcept { minCheckCount_ = minCheckCount; }
    int getMinCheckCount() const noexcept { return minCheckCount_; }

    void setMaxCheckCount(int maxCheckCount) noexcept { maxCheckCount_ = maxCheckCount; }
    int getMaxCheckCount() const noexcept { return maxCheckCount_; }

    void setUncheckLast(bool uncheckLast) noexcept { uncheckLast_ = uncheckLast; }
    bool getUncheckLast() const noexcept { return uncheckLast_; }

    void add(const std::shared_ptr<T>& button) {
        if (!button) return;
        buttons_.push_back(button);
        T* rawButton = button.get();

        const bool wasChecked = rawButton->isChecked();
        if (wasChecked) {
            if (maxCheckCount_ == -1 ||
                static_cast<int>(checkedButtons_.size()) < maxCheckCount_) {
                checkedButtons_.push_back(rawButton);
            } else {
                rawButton->setChecked(false);
            }
        } else if (static_cast<int>(checkedButtons_.size()) < minCheckCount_) {
            rawButton->setChecked(true);
            checkedButtons_.push_back(rawButton);
        }

        rawButton->addListener(std::make_shared<gdx::ClickListener>([this, rawButton]() {
            if (rawButton->isDisabled()) return;
            toggleButton(rawButton, /*fireEvents=*/true);
        }));
    }

    bool canCheck(T* button, bool newState, bool fireEvents = false) {
        if (button == nullptr) return false;
        if (button->isChecked() == newState) return false;

        if (!newState) {
            if (static_cast<int>(checkedButtons_.size()) <= minCheckCount_) return false;
            checkedButtons_.erase(
                std::remove(checkedButtons_.begin(), checkedButtons_.end(), button),
                checkedButtons_.end());
            button->setChecked(false);
            if (fireEvents) {
                gdx::ChangeEvent ev;
                button->fire(ev);
            }
            return true;
        }

        if (maxCheckCount_ != -1 &&
            static_cast<int>(checkedButtons_.size()) >= maxCheckCount_) {
            if (uncheckLast_ && !checkedButtons_.empty()) {
                T* last = checkedButtons_.back();
                checkedButtons_.pop_back();
                if (last != nullptr) {
                    last->setChecked(false);
                    if (fireEvents) {
                        gdx::ChangeEvent ev;
                        last->fire(ev);
                    }
                }
            } else {
                return false;
            }
        }

        checkedButtons_.push_back(button);
        button->setChecked(true);
        if (fireEvents) {
            gdx::ChangeEvent ev;
            button->fire(ev);
        }
        return true;
    }

    void setChecked(T* button, bool checked = true, bool fireEvents = false) {
        if (button == nullptr) return;
        if (checked) {
            canCheck(button, true, fireEvents);
        } else {
            canCheck(button, false, fireEvents);
        }
    }

    void setCheckedIndex(int index, bool fireEvents = false) {
        if (index < 0 || index >= static_cast<int>(buttons_.size())) return;
        setChecked(buttons_[static_cast<std::size_t>(index)].get(), true, fireEvents);
    }

    void uncheckAll() {
        const int savedMin = minCheckCount_;
        minCheckCount_ = 0;
        for (const auto& btn : buttons_) {
            if (btn) btn->setChecked(false);
        }
        checkedButtons_.clear();
        minCheckCount_ = savedMin;
    }

    int getCheckedIndex() const {
        if (!checkedButtons_.empty()) {
            T* first = checkedButtons_.front();
            for (std::size_t i = 0; i < buttons_.size(); ++i) {
                if (buttons_[i].get() == first && buttons_[i]->isChecked()) {
                    return static_cast<int>(i);
                }
            }
        }
        for (std::size_t i = 0; i < buttons_.size(); ++i) {
            if (buttons_[i] && buttons_[i]->isChecked()) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    T* getChecked() const {
        const int idx = getCheckedIndex();
        return idx >= 0 ? buttons_[static_cast<std::size_t>(idx)].get() : nullptr;
    }

    const std::vector<std::shared_ptr<T>>& getButtons() const noexcept { return buttons_; }

private:
    void toggleButton(T* button, bool fireEvents) {
        if (button == nullptr) return;
        canCheck(button, !button->isChecked(), fireEvents);
    }

    std::vector<std::shared_ptr<T>> buttons_;
    std::vector<T*> checkedButtons_;
    int minCheckCount_ = 1;
    int maxCheckCount_ = 1;
    bool uncheckLast_ = true;
};

/**
 * Implements the Map Editor Options tab: tile matching criteria, RNG seed copy,
 * clipboard map copy/paste, Wesnoth and Open Doctrines import/export, world wrap toggle,
 * and overlay image file/opacity controls.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.tabs.MapEditorOptionsTab` 1:1.
 */
class MapEditorOptionsTab : public gdx::Table,
                            public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Strictness used when comparing tiles for floodfill and normalization checks.
     * Declaration order is significant: comparisons use `<` / `<=`.
     *
     * Mirrors `MapEditorOptionsTab.TileMatchFuzziness` 1:1.
     */
    enum class TileMatchFuzziness {
        CompleteMatch = 0,
        NoImprovement = 1,
        BaseAndFeatures = 2,
        BaseTerrain = 3,
        LandOrWater = 4
    };

    static constexpr std::size_t TILE_MATCH_FUZZINESS_COUNT = 5;

    static const std::array<TileMatchFuzziness, TILE_MATCH_FUZZINESS_COUNT>&
    tileMatchFuzzinessEntries();

    static const std::string& tileMatchFuzzinessLabel(TileMatchFuzziness value);

    /**
     * Runtime callbacks decoupling `MapEditorOptionsTab` from not-yet-translated
     * `MapEditorScreen`, `MapEditorWesnothImporter`, `MapEditorOdImporter`, and `ToastPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `&editorScreen.tileMap`. */
        std::function<logic::map::TileMap*(MapEditorScreen&)> getTileMap;

        /** Mirrors `&editorScreen.stage`. */
        std::function<gdx::Stage*(MapEditorScreen&)> getStage;

        /** Mirrors `editorScreen.setWorldWrap(newValue)`. */
        std::function<void(MapEditorScreen&, bool newValue)> setWorldWrap;

        /** Mirrors `editorScreen.overlayFile`. */
        std::function<std::optional<gdx::FileHandle>(const MapEditorScreen&)> getOverlayFile;

        /** Mirrors `editorScreen.overlayFile = value`. */
        std::function<void(MapEditorScreen&, std::optional<gdx::FileHandle> file)> setOverlayFile;

        /** Mirrors `editorScreen.overlayAlpha`. */
        std::function<float(const MapEditorScreen&)> getOverlayAlpha;

        /** Mirrors `editorScreen.overlayAlpha = value`. */
        std::function<void(MapEditorScreen&, float alpha)> setOverlayAlpha;

        /** Mirrors `editorScreen.getMapCloneForSave()`. */
        std::function<logic::map::TileMap(MapEditorScreen&)> getMapCloneForSave;

        /** Mirrors `editorScreen.loadMap(loadedMap)`. */
        std::function<void(MapEditorScreen&, logic::map::TileMap loadedMap)> loadMap;

        /** Mirrors `editorScreen.tileMatchFuzziness = value`. */
        std::function<void(MapEditorScreen&, TileMatchFuzziness value)> setTileMatchFuzziness;

        /** Mirrors `MapEditorWesnothImporter(editorScreen).onImportButtonClicked()`. */
        std::function<void(MapEditorScreen&)> importWesnothMap;

        /** Mirrors `MapEditorOdImporter(editorScreen).onImportButtonClicked()`. */
        std::function<void(MapEditorScreen&)> importOdMap;

        /** Mirrors `MapEditorOdImporter(editorScreen).onExportButtonClicked()`. */
        std::function<void(MapEditorScreen&)> exportOdMap;

        /** Mirrors `ToastPopup(message, editorScreen, timeMs)`. */
        std::function<void(const std::string& message, MapEditorScreen& screen, std::int64_t timeMs)>
            showToast;
    };

    explicit MapEditorOptionsTab(MapEditorScreen* editorScreen);
    ~MapEditorOptionsTab() override = default;

    void update();

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

    TileMatchFuzziness getTileMatchFuzziness() const noexcept { return tileMatchFuzziness_; }
    const std::string& getSeedToCopy() const noexcept { return seedToCopy_; }

    const std::shared_ptr<gdx::Label>& getSeedLabel() const noexcept { return seedLabel_; }
    const std::shared_ptr<gdx::TextButton>& getCopySeedButton() const noexcept {
        return copySeedButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getCopyMapButton() const noexcept {
        return copyMapButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getPasteMapButton() const noexcept {
        return pasteMapButton_;
    }
    const std::shared_ptr<gdx::CheckBox>& getWorldWrapCheckBox() const noexcept {
        return worldWrapCheckBox_;
    }
    const std::shared_ptr<gdx::TextButton>& getOverlayFileButton() const noexcept {
        return overlayFileButton_;
    }
    const std::shared_ptr<components::widgets::UncivSlider>& getOverlayAlphaSlider() const noexcept {
        return overlayAlphaSlider_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void copyHandler();
    void pasteHandler();
    void showOverlayFileName();

    /** Check whether we can flip world wrap without ruining geometry. */
    bool canChangeWorldWrap() const;

    gdx::Stage* resolveStage() const;
    void showToast(const std::string& message, std::int64_t timeMs = 2000) const;

    MapEditorScreen* editorScreen_ = nullptr;

    std::shared_ptr<gdx::Label> seedLabel_;
    std::shared_ptr<gdx::TextButton> copySeedButton_;
    ButtonGroup<gdx::CheckBox> tileMatchGroup_;
    std::shared_ptr<gdx::TextButton> copyMapButton_;
    std::shared_ptr<gdx::TextButton> pasteMapButton_;
    std::shared_ptr<gdx::CheckBox> worldWrapCheckBox_;
    std::shared_ptr<gdx::TextButton> overlayFileButton_;
    std::shared_ptr<components::widgets::UncivSlider> overlayAlphaSlider_;

    std::string seedToCopy_;
    TileMatchFuzziness tileMatchFuzziness_ = TileMatchFuzziness::CompleteMatch;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
