#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

/**
 * A widget containing one expander for check boxes.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.MultiCheckboxTable` 1:1.
 *
 * - `title`: title of the `ExpanderTab`
 * - `persistenceID`: persistenceID for the `ExpanderTab`
 * - `values`: In/out set of checked boxes, modified in place
 * - `onUpdate`: Callback, parameter is the String value of the check box that changed.
 */
class MultiCheckboxTable : public gdx::Table {
public:
    MultiCheckboxTable(const std::string& title,
                       const std::string& persistenceID,
                       std::unordered_set<std::string>& values,
                       std::function<void(const std::string&)> onUpdate);

    MultiCheckboxTable(const std::string& title,
                       const std::string& persistenceID,
                       gdx::OrderedSet<std::string>& values,
                       std::function<void(const std::string&)> onUpdate);

    ~MultiCheckboxTable() override = default;

    const std::vector<std::shared_ptr<gdx::CheckBox>>& getCheckBoxes() const noexcept {
        return checkBoxes_;
    }

private:
    void buildFromNames(const std::string& title,
                        const std::string& persistenceID,
                        const std::vector<std::string>& names,
                        std::function<void(const std::string&)> onUpdate);

    bool checkBoxChanged(const gdx::CheckBox& checkBox, const std::string& name);

    std::unordered_set<std::string>* valuesUnordered_ = nullptr;
    gdx::OrderedSet<std::string>* valuesOrdered_ = nullptr;
    std::vector<std::shared_ptr<gdx::CheckBox>> checkBoxes_;
};

} // namespace unciv::ui::screens::newgamescreen
