#include "unciv/ui/screens/newgamescreen/MultiCheckboxTable.hpp"

#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"

#include <utility>

namespace unciv::ui::screens::newgamescreen {

MultiCheckboxTable::MultiCheckboxTable(const std::string& title,
                                       const std::string& persistenceID,
                                       std::unordered_set<std::string>& values,
                                       std::function<void(const std::string&)> onUpdate)
    : gdx::Table(),
      valuesUnordered_(&values) {
    std::vector<std::string> names(values.begin(), values.end());
    buildFromNames(title, persistenceID, names, std::move(onUpdate));
}

MultiCheckboxTable::MultiCheckboxTable(const std::string& title,
                                       const std::string& persistenceID,
                                       gdx::OrderedSet<std::string>& values,
                                       std::function<void(const std::string&)> onUpdate)
    : gdx::Table(),
      valuesOrdered_(&values) {
    std::vector<std::string> names = values.toVector();
    buildFromNames(title, persistenceID, names, std::move(onUpdate));
}

void MultiCheckboxTable::buildFromNames(const std::string& title,
                                        const std::string& persistenceID,
                                        const std::vector<std::string>& names,
                                        std::function<void(const std::string&)> onUpdate) {
    auto sharedOnUpdate =
        std::make_shared<std::function<void(const std::string&)>>(std::move(onUpdate));

    for (const std::string& name : names) {
        auto checkBox = components::extensions::toCheckBox(name, true);
        gdx::CheckBox* rawCheckBox = checkBox.get();
        components::input::onChange(
            *checkBox,
            [this, rawCheckBox, name, sharedOnUpdate](gdx::ChangeEvent*) {
                if (checkBoxChanged(*rawCheckBox, name)) {
                    if (sharedOnUpdate && *sharedOnUpdate) {
                        (*sharedOnUpdate)(name);
                    }
                }
            });
        checkBoxes_.push_back(std::move(checkBox));
    }

    if (!checkBoxes_.empty()) {
        components::widgets::ExpanderTab::Config cfg;
        cfg.title = title;
        cfg.persistenceID = persistenceID;
        cfg.startsOutOpened = false;
        cfg.initContent = [this](gdx::Table& contentTable) {
            components::extensions::pad(contentTable.defaults(), 5.0f, 0.0f);
            for (const auto& checkbox : checkBoxes_) {
                contentTable.add(checkbox).row();
            }
        };
        auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
        add(std::move(expander)).pad(0.0f).padTop(10.0f).colspan(2).growX().row();
    }
}

bool MultiCheckboxTable::checkBoxChanged(const gdx::CheckBox& checkBox, const std::string& name) {
    if (checkBox.isChecked()) {
        if (valuesUnordered_ != nullptr) {
            valuesUnordered_->insert(name);
        }
        if (valuesOrdered_ != nullptr) {
            valuesOrdered_->insert(name);
        }
    } else {
        if (valuesUnordered_ != nullptr) {
            valuesUnordered_->erase(name);
        }
        if (valuesOrdered_ != nullptr) {
            valuesOrdered_->erase(name);
        }
    }

    return true;
}

} // namespace unciv::ui::screens::newgamescreen
