#include "unciv/ui/popups/options/KeyBindingsTab.hpp"

#include "unciv/GUI.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"

#include <algorithm>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

KeyBindingsTab::KeyBindingsTab(OptionsPopup& optionsPopup, float labelWidth)
    : OptionsPopupTab(optionsPopup),
      labelWidth_(labelWidth),
      keyBindings_(settings.keyBindings) {
    using objectdescriptions::FormattedLineData;

    std::vector<FormattedLineData> lines;
    lines.reserve(4);

    FormattedLineData::Params wipParams;
    wipParams.text = "This is a work in progress.";
    wipParams.color = "FIREBRICK";
    wipParams.centered = true;
    lines.emplace_back(wipParams);

    lines.emplace_back();

    lines.emplace_back("Please see the Tutorial.", "Tutorial/Keyboard Bindings");

    FormattedLineData::Params sepParams;
    sepParams.separator = true;
    lines.emplace_back(sepParams);

    disclaimer_ = OptionsPopupHelpers::renderMarkupLines(
        lines,
        labelWidth_,
        /*padding=*/2.5f,
        [](const std::string& link) { GUI::openCivilopedia(link); });

    top();
}

components::widgets::KeyCapturingButton::KeyCharAndCode KeyBindingsTab::toWidgetKey(
    const components::input::KeyCharAndCode& key) {
    return components::widgets::KeyCapturingButton::KeyCharAndCode(key.character, key.code);
}

components::input::KeyCharAndCode KeyBindingsTab::toInputKey(
    const components::widgets::KeyCapturingButton::KeyCharAndCode& key) {
    return components::input::KeyCharAndCode(key.ch, key.code);
}

KeyBindingsTab::GroupedWidgetsMap& KeyBindingsTab::getGroupedWidgets() {
    // Lazy initialization triggers on activate(), not on construction when Options opens.
    if (!groupedWidgetsInitialized_) {
        groupedWidgetsInitialized_ = true;
        groupedWidgets_ = createGroupedWidgets();
    }
    return groupedWidgets_;
}

KeyBindingsTab::GroupedWidgetsMap KeyBindingsTab::createGroupedWidgets() {
    using components::input::KeyboardBinding;
    using components::input::KeyboardBindingCategory;
    using components::input::KeyboardBindingUtil;
    using components::widgets::KeyCapturingButton;

    // For each category sorted by translated label, hold a sorted collection of visible bindings
    // associated with their KeyCapturingButton in an insertion-order-preserving map.
    const auto collator = settings.getCollatorFromLocale();

    gdx::OrderedMap<KeyboardBindingCategory, std::vector<KeyboardBinding>> grouped;
    for (const KeyboardBinding binding : KeyboardBindingUtil::entries()) {
        if (KeyboardBindingUtil::hidden(binding)) {
            continue;
        }
        grouped[KeyboardBindingUtil::category(binding)].push_back(binding);
    }

    std::vector<std::pair<KeyboardBindingCategory, BindingWidgetMap>> sortedCategories;
    sortedCategories.reserve(grouped.size());

    for (auto& [category, bindings] : grouped) {
        std::sort(bindings.begin(), bindings.end(),
                  [&collator](KeyboardBinding a, KeyboardBinding b) {
                      const std::string labelA =
                          models::translations::tr(KeyboardBindingUtil::label(a));
                      const std::string labelB =
                          models::translations::tr(KeyboardBindingUtil::label(b));
                      return collator.compare(labelA, labelB) < 0;
                  });

        BindingWidgetMap widgetMap;
        for (const KeyboardBinding binding : bindings) {
            auto button = std::make_shared<KeyCapturingButton>(
                toWidgetKey(KeyboardBindingUtil::defaultKey(binding)),
                KeyCapturingButton::KeyCapturingButtonStyle{},
                [this](const KeyCapturingButton::KeyCharAndCode&) { onKeyHit(); });
            widgetMap.insertOrAssign(binding, std::move(button));
        }
        sortedCategories.emplace_back(category, std::move(widgetMap));
    }

    std::sort(sortedCategories.begin(), sortedCategories.end(),
              [&collator](const auto& lhs, const auto& rhs) {
                  const std::string labelA =
                      models::translations::tr(KeyboardBindingUtil::categoryLabel(lhs.first));
                  const std::string labelB =
                      models::translations::tr(KeyboardBindingUtil::categoryLabel(rhs.first));
                  return collator.compare(labelA, labelB) < 0;
              });

    GroupedWidgetsMap result;
    for (auto& [category, widgetMap] : sortedCategories) {
        result.insertOrAssign(category, std::move(widgetMap));
    }
    return result;
}

void KeyBindingsTab::update() {
    clearChildren();
    keyBindings_.readFromSettings(settings.keyBindings);

    if (disclaimer_) {
        add(disclaimer_).center().row();
    }

    for (const auto& [category, bindings] : getGroupedWidgets()) {
        add(getCategoryWidget(category, bindings)).row();
    }
}

std::shared_ptr<components::widgets::ExpanderTab> KeyBindingsTab::getCategoryWidget(
    components::input::KeyboardBindingCategory category,
    const BindingWidgetMap& bindings) {
    using components::input::KeyboardBindingUtil;
    using components::widgets::ExpanderTab;

    ExpanderTab::Config config;
    config.title = KeyboardBindingUtil::categoryLabel(category);
    config.startsOutOpened = false;
    config.defaultPad = 0.0f;
    config.headerPad = 5.0f;
    config.persistenceID = "KeyBindings." + KeyboardBindingUtil::categoryName(category);
    config.initContent = [this, bindings](gdx::Table& inner) {
        inner.defaults().padTop(5.0f);
        for (const auto& [binding, widget] : bindings) {
            inner.add(components::extensions::toLabel(KeyboardBindingUtil::label(binding)))
                .padRight(10.0f)
                .minWidth(labelWidth_ / 2.0f);
            inner.add(widget).row();
            if (widget) {
                widget->setCurrent(toWidgetKey(keyBindings_[binding]));
            }
        }
    };
    return std::make_shared<ExpanderTab>(std::move(config));
}

void KeyBindingsTab::onKeyHit() {
    using components::input::KeyCharAndCode;
    using components::input::KeyboardBindingCategory;
    using components::input::KeyboardBindingUtil;

    const auto& widgets = getGroupedWidgets();
    for (const auto& [category, bindings] : widgets) {
        const auto& scope = KeyboardBindingUtil::checkConflictsIn(category);
        if (scope.empty()) {
            continue;
        }

        std::unordered_set<KeyCharAndCode> usedKeys;
        std::unordered_set<KeyCharAndCode> conflictingKeys;

        for (const KeyboardBindingCategory scopeCat : scope) {
            const auto* scopeMap = widgets.getPtr(scopeCat);
            if (scopeMap == nullptr) {
                continue;
            }
            for (const auto& [scopeBinding, widget] : *scopeMap) {
                if (!widget) {
                    continue;
                }
                const KeyboardBindingCategory bindingCat =
                    KeyboardBindingUtil::category(scopeBinding);
                const KeyCharAndCode key = toInputKey(widget->getCurrent());
                // Do not reuse any key from a different category in scope,
                // nor use the same key twice within this category if it is in scope.
                if (usedKeys.contains(key) || bindingCat != category) {
                    conflictingKeys.insert(key);
                } else {
                    usedKeys.insert(key);
                }
            }
        }

        for (const auto& [binding, widget] : bindings) {
            (void)binding;
            if (widget) {
                const KeyCharAndCode currentKey = toInputKey(widget->getCurrent());
                widget->setMarkConflict(conflictingKeys.contains(currentKey));
            }
        }
    }
}

void KeyBindingsTab::save() {
    if (!hasChildren()) {
        // Never initialized current values; do not overwrite settings with unbound defaults.
        return;
    }
    for (const auto& [category, bindings] : getGroupedWidgets()) {
        (void)category;
        for (const auto& [binding, widget] : bindings) {
            if (widget) {
                keyBindings_.put(binding, toInputKey(widget->getCurrent()));
            }
        }
    }
    keyBindings_.writeToSettings(settings.keyBindings);
}

void KeyBindingsTab::activated(int index,
                               const std::string& caption,
                               components::widgets::TabbedPager& pager) {
    OptionsPopupTab::activated(index, caption, pager);
    update();
}

void KeyBindingsTab::deactivated(int /*index*/,
                                 const std::string& /*caption*/,
                                 components::widgets::TabbedPager& /*pager*/) {
    save();
}

} // namespace unciv::ui::popups::options
