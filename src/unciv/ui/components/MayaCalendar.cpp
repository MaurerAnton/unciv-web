#include "unciv/ui/components/MayaCalendar.hpp"

#include "gdx/Scene2D.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/civilization/NextTurnAutomation.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::components {

namespace {

std::mutex& mayaHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MayaCalendar::RuntimeHooks& mayaHooksSlot() {
    static MayaCalendar::RuntimeHooks hooks;
    return hooks;
}

} // namespace

std::string MayaCalendar::codePointToUtf8(char32_t codePoint) {
    std::string out;
    if (codePoint <= 0x7FU) {
        out.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | ((codePoint >> 6) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (codePoint & 0x3FU)));
    } else if (codePoint <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | ((codePoint >> 12) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((codePoint >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (codePoint & 0x3FU)));
    } else if (codePoint <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | ((codePoint >> 18) & 0x07U)));
        out.push_back(static_cast<char>(0x80U | ((codePoint >> 12) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((codePoint >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (codePoint & 0x3FU)));
    }
    return out;
}

const std::array<char32_t, 20>& MayaCalendar::digits() {
    static const std::array<char32_t, 20> kDigits = [] {
        std::array<char32_t, 20> arr{};
        for (std::size_t i = 0; i < arr.size(); ++i) {
            arr[i] = static_cast<char32_t>(static_cast<std::uint32_t>(zero) +
                                           static_cast<std::uint32_t>(i));
        }
        return arr;
    }();
    return kDigits;
}

std::string MayaCalendar::digitIcon(char32_t ch) {
    const int offset = static_cast<int>(ch) - static_cast<int>(zero);
    return std::string(iconFolder) + std::to_string(offset);
}

const std::array<std::pair<char32_t, std::string>, 23>& MayaCalendar::allSymbols() {
    static const std::array<std::pair<char32_t, std::string>, 23> kAllSymbols = [] {
        std::array<std::pair<char32_t, std::string>, 23> arr{};
        arr[0] = {tun, std::string(tunIcon)};
        arr[1] = {katun, std::string(katunIcon)};
        arr[2] = {baktun, std::string(baktunIcon)};
        const auto& digitArray = digits();
        for (std::size_t i = 0; i < digitArray.size(); ++i) {
            arr[3 + i] = {digitArray[i], digitIcon(digitArray[i])};
        }
        return arr;
    }();
    return kAllSymbols;
}

std::string MayaCalendar::toMayaNumerals(int value) {
    std::vector<int> digitStack;
    int residue = value;
    while (true) {
        digitStack.push_back(residue % 20);
        residue /= 20;
        if (residue == 0) {
            break;
        }
    }

    std::string result;
    while (!digitStack.empty()) {
        const int digit = digitStack.back();
        digitStack.pop_back();
        result += codePointToUtf8(static_cast<char32_t>(static_cast<int>(zero) + digit));
    }
    return result;
}

MayaCalendar::MayaYear::MayaYear(int year) {
    const int mayaDays = (year + 3000) * 365 + (year + 3000) / 4 + daysOn30000101BCE;
    const int totalTuns = (mayaDays >= 0) ? (mayaDays / 360) : (13 * 20 * 20 + mayaDays / 360);
    const int totalKatuns = totalTuns / 20;
    baktuns = totalKatuns / 20;
    katuns = totalKatuns - baktuns * 20;
    tuns = totalTuns - totalKatuns * 20;
}

std::string MayaCalendar::MayaYear::toString() const {
    const std::string baktunDigit =
        codePointToUtf8(static_cast<char32_t>(static_cast<int>(zero) + baktuns));
    const std::string katunDigit =
        codePointToUtf8(static_cast<char32_t>(static_cast<int>(zero) + katuns));
    const std::string tunDigit =
        codePointToUtf8(static_cast<char32_t>(static_cast<int>(zero) + tuns));
    return baktunDigit + std::string(baktunUtf8) +
           katunDigit + std::string(katunUtf8) +
           tunDigit + std::string(tunUtf8);
}

std::string MayaCalendar::yearToMayaDate(int year) {
    return MayaYear(year).toString();
}

bool MayaCalendar::isNewCycle(int year, int otherYear) {
    return MayaYear(year).baktuns != MayaYear(otherYear).baktuns;
}

void MayaCalendar::startTurnForMaya(logic::civilization::Civilization& civInfo) {
    if (civInfo.gameInfo == nullptr) {
        return;
    }
    const logic::GameInfo& game = *civInfo.gameInfo;
    const int year = game.getYear();
    if (!isNewCycle(year, game.getYear(-1))) {
        return;
    }
    civInfo.greatPeople.triggerMayanGreatPerson();

    const RuntimeHooks hooks = getRuntimeHooks();
    bool isFullAutoPlay = false;
    if (UncivGame::isCurrentInitialized()) {
        const auto ws = UncivGame::current().worldScreen();
        if (ws != nullptr && hooks.isAutoPlayingAndFullAutoPlayAI) {
            isFullAutoPlay = hooks.isAutoPlayingAndFullAutoPlayAI(*ws);
        }
    }

    if (civInfo.isAI() || isFullAutoPlay) {
        if (hooks.chooseGreatPersonViaGameView) {
            hooks.chooseGreatPersonViaGameView(civInfo);
        } else {
            logic::automation::civilization::NextTurnAutomation::chooseGreatPerson(civInfo);
        }
    }
}

MayaCalendar::PopupDescriptor MayaCalendar::buildPopupDescriptor(
    const logic::civilization::Civilization& civInfo,
    int year,
    std::function<void()> openVictoryScreen) {
    PopupDescriptor desc;
    desc.name = "MayaCalendar";
    desc.title = "The Mayan Long Count";
    desc.titleFontSize = Constants::headingFontSize;
    desc.titleColor = civInfo.nation().getOuterColor().cpy();
    desc.separatorColor = gdx::Color::DARK_GRAY;
    desc.description =
        "Your scientists and theologians have devised a systematic approach to measuring "
        "long time spans - the Long Count. During the festivities whenever the current "
        "b'ak'tun ends, a Great Person will join you.";

    const long long absYear = std::llabs(static_cast<long long>(year));
    const std::string rawYearText =
        "[" + std::to_string(absYear) + "] " + (year < 0 ? "BC" : "AD");
    desc.yearText = models::translations::tr(rawYearText);
    desc.comparisonText =
        "While the rest of the world calls the current year [" + desc.yearText +
        "], in the Maya Calendar that is:";

    const MayaYear mayaYear(year);
    desc.mayaDateText = mayaYear.toString();
    desc.mayaDateFontSize = 42;
    desc.breakdownText =
        "[" + std::to_string(mayaYear.baktuns) + "] b'ak'tun, [" +
        std::to_string(mayaYear.katuns) + "] k'atun, [" +
        std::to_string(mayaYear.tuns) + "] tun";
    desc.openVictoryScreen = std::move(openVictoryScreen);
    desc.forceOpen = true;
    return desc;
}

void MayaCalendar::openPopup(ui::screens::basescreen::BaseScreen& previousScreen,
                             logic::civilization::Civilization& civInfo,
                             int year,
                             std::function<void()> openVictoryScreen) {
    PopupDescriptor desc = buildPopupDescriptor(civInfo, year, std::move(openVictoryScreen));

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openPopup) {
        hooks.openPopup(previousScreen, desc);
        return;
    }

    // Standalone Scene2D fallback when the Popup subsystem has not registered its runtime hook.
    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    gdx::Stage* stage = gameHooks.getScreenStage ? gameHooks.getScreenStage(previousScreen) : nullptr;
    if (stage == nullptr) {
        return;
    }

    auto popupTable = std::make_shared<gdx::Table>();
    popupTable->setName(desc.name);

    auto titleLabel = std::make_shared<gdx::Label>(models::translations::tr(desc.title));
    titleLabel->setColor(desc.titleColor);
    popupTable->add(titleLabel).row();

    auto separator = std::make_shared<gdx::Image>(
        std::make_shared<gdx::ColorDrawable>(desc.separatorColor));
    popupTable->add(separator).height(2.0f).fillX().row();

    popupTable->add(std::make_shared<gdx::Label>(models::translations::tr(desc.description))).row();
    popupTable->add(std::make_shared<gdx::Label>(models::translations::tr(desc.comparisonText)))
        .padTop(10.0f)
        .row();
    popupTable->add(std::make_shared<gdx::Label>(desc.mayaDateText)).row();
    popupTable->add(std::make_shared<gdx::Label>(models::translations::tr(desc.breakdownText)))
        .padBottom(10.0f)
        .row();

    std::weak_ptr<gdx::Table> weakPopup = popupTable;
    if (desc.openVictoryScreen) {
        auto victoryBtn = std::make_shared<gdx::TextButton>(
            models::translations::tr("Victory status"));
        auto action = desc.openVictoryScreen;
        victoryBtn->addListener(std::make_shared<gdx::ClickListener>([weakPopup, action]() {
            if (auto locked = weakPopup.lock()) {
                locked->remove();
            }
            if (action) {
                action();
            }
        }));
        popupTable->add(victoryBtn);
    }

    auto closeBtn = std::make_shared<gdx::TextButton>(models::translations::tr("Close"));
    closeBtn->addListener(std::make_shared<gdx::ClickListener>([weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    }));
    popupTable->add(closeBtn).row();
    popupTable->pack();
    stage->addActor(popupTable);
}

void MayaCalendar::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mayaHooksMutex());
    mayaHooksSlot() = std::move(hooks);
}

MayaCalendar::RuntimeHooks MayaCalendar::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mayaHooksMutex());
    return mayaHooksSlot();
}

void MayaCalendar::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mayaHooksMutex());
    mayaHooksSlot() = RuntimeHooks{};
}

std::string toMayaNumerals(int value) {
    return MayaCalendar::toMayaNumerals(value);
}

} // namespace unciv::ui::components
