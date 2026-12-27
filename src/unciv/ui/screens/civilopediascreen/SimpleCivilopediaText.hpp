#pragma once

#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"
#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"

#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::civilopediascreen {

/**
 * Storage class for instantiation of the simplest form containing only the lines collection.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.SimpleCivilopediaText` 1:1.
 */
class SimpleCivilopediaText : public ICivilopediaText {
public:
    explicit SimpleCivilopediaText(std::vector<FormattedLine> civilopediaTextValue);

    /** Mirrors `constructor(strings: Sequence<String>)`. */
    explicit SimpleCivilopediaText(const std::vector<std::string>& strings);

    /** Mirrors `constructor(first: Sequence<FormattedLine>, strings: Sequence<String>)`. */
    SimpleCivilopediaText(const std::vector<FormattedLine>& first,
                          const std::vector<std::string>& strings);

    ~SimpleCivilopediaText() override = default;

    const std::vector<FormattedLine>& getCivilopediaText() const override {
        return civilopediaText_;
    }
    void setCivilopediaText(std::vector<FormattedLine> lines) override {
        civilopediaText_ = std::move(lines);
    }

    std::string makeLink() const override { return ""; }

private:
    std::vector<FormattedLine> civilopediaText_;
};

} // namespace unciv::ui::screens::civilopediascreen
