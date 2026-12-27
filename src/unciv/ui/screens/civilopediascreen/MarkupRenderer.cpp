#include "unciv/ui/screens/civilopediascreen/MarkupRenderer.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <limits>
#include <memory>
#include <utility>

namespace unciv::ui::screens::civilopediascreen {

std::shared_ptr<gdx::Table> MarkupRenderer::render(
    const std::vector<FormattedLine>& lines,
    float labelWidth,
    float padding,
    FormattedLine::IconDisplay iconDisplay,
    std::function<void(const std::string&)> linkAction) {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(padding).align(gdx::Align::left);
    renderTo(*table, lines, labelWidth, iconDisplay, linkAction);
    return table;
}

void MarkupRenderer::renderTo(gdx::Table& table,
                              const std::vector<FormattedLine>& lines,
                              float labelWidth,
                              FormattedLine::IconDisplay iconDisplay,
                              std::function<void(const std::string&)> linkAction) {
    for (const FormattedLine& line : lines) {
        if (line.isEmpty()) {
            table.add().padTop(emptyLineHeight).row();
            continue;
        }
        if (line.separator) {
            const float separatorHeight =
                line.size == (std::numeric_limits<int>::min)() ? 2.0f
                                                               : static_cast<float>(line.size);
            components::extensions::addSeparator(
                table, line.displayColor(), 1, separatorHeight)
                .pad(separatorTopPadding, 0.0f, separatorBottomPadding, 0.0f);
            continue;
        }
        std::shared_ptr<gdx::Actor> actor = line.render(labelWidth, iconDisplay);
        if (line.linkType() == FormattedLine::LinkType::Internal && linkAction) {
            components::input::onClick(*actor, [linkAction, linkValue = line.link]() {
                linkAction(linkValue);
            });
        } else if (line.linkType() == FormattedLine::LinkType::External) {
            components::input::onClick(*actor, [linkValue = line.link]() {
                if (gdx::Gdx::isInitialized()) {
                    gdx::Gdx::net().openURI(linkValue);
                }
            });
            components::input::onRightClick(*actor, [linkValue = line.link]() {
                if (gdx::Gdx::isInitialized()) {
                    gdx::Gdx::app().getClipboard().setContents(linkValue);
                }
            });
        }
        if (labelWidth == 0.0f) {
            table.add(actor).align(line.align()).row();
        } else {
            table.add(actor).width(labelWidth).align(line.align()).row();
        }
    }
    table.pack();
}

} // namespace unciv::ui::screens::civilopediascreen
