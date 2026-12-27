#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

/**
 * Illustrations tab displaying milestone and victory/defeat artwork with crossfade animation.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenIllustrations` 1:1.
 */
class VictoryScreenIllustrations : public gdx::Table,
                                   public components::widgets::TabbedPager::IPageExtensions {
public:
    static constexpr float kFadeDuration = 1.2f;
    static constexpr const char* kBasePath = "VictoryIllustrations";
    static constexpr const char* kIconPath = "VictoryTypeIcons";

    static const std::vector<std::string>& enablingImages();

    /** Check whether the entire "Illustrations" tab in VictoryScreen should display. */
    static bool enablePage(const logic::civilization::Civilization& civ);

    /** Build a texture atlas path for a [victory] and an [element]. */
    static std::string getImageName(const models::ruleset::Victory& victory,
                                    const std::string& element);

    /** Gets an image if it exists as [ImageWithFixedPrefSize]. */
    static std::shared_ptr<gdx::Image> getImageOrNull(const std::string& name);

    /** Gets an image if a texture for [victory] and [element] exists. */
    static std::shared_ptr<gdx::Image> getImageOrNull(const models::ruleset::Victory& victory,
                                                      const std::string& element);

    VictoryScreenIllustrations(VictoryScreen& parent,
                               worldscreen::WorldScreen& worldScreen);
    VictoryScreenIllustrations(VictoryScreen& parent,
                               worldscreen::WorldScreen& worldScreen,
                               const VictoryScreenContext& ctx);
    ~VictoryScreenIllustrations() override;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

    /** Variant of ImageWithCustomSize that reports a fixed prefWidth/prefHeight set through setPrefSize. */
    class ImageWithFixedPrefSize : public gdx::Image {
    public:
        explicit ImageWithFixedPrefSize(std::shared_ptr<gdx::Drawable> drawable);

        void setPrefSize(float w, float h) {
            prefW_ = w;
            prefH_ = h;
        }
        float getPrefWidth() const override { return prefW_; }
        float getPrefHeight() const override { return prefH_; }

    private:
        float prefW_ = 0.0f;
        float prefH_ = 0.0f;
    };

private:
    static bool victoryHasIllustrations(const models::ruleset::Victory& victory);

    /** Action fading over from a previous image set in [holder] to [newActors]. */
    class FadeTo : public gdx::Action {
    public:
        FadeTo(gdx::Stack& holder, const std::vector<std::shared_ptr<gdx::Actor>>& newActors,
               float maxHeight);
        ~FadeTo() override = default;

        void dispose();
        bool act(float delta) override;

    private:
        void update(float percent);
        void end();
        static void addAndSize(gdx::Stack& holder,
                               const std::vector<std::shared_ptr<gdx::Actor>>& actors,
                               float maxHeight);

        gdx::Stack* holder_ = nullptr;
        std::vector<std::shared_ptr<gdx::Actor>> newActors_;
        std::optional<std::vector<std::shared_ptr<gdx::Actor>>> oldActors_;
        float fadeOutFrom_ = 1.0f;
        float duration_ = kFadeDuration;
        float elapsed_ = 0.0f;
        bool finished_ = false;
        bool ended_ = false;
    };

    void select();
    std::string selectVictory() const;
    int victoryCompletePercent(const models::ruleset::Victory& victory,
                               const logic::civilization::Civilization& civ) const;
    std::vector<std::shared_ptr<gdx::Actor>> getImages(
        const models::ruleset::Victory& victory) const;
    static std::vector<std::shared_ptr<gdx::Actor>> getWonOrLostStack(
        std::shared_ptr<gdx::Image> image,
        const std::optional<std::string>& text,
        const gdx::Color& color);
    static void addImageIf(std::vector<std::shared_ptr<gdx::Actor>>& out,
                           const models::ruleset::Victory& victory,
                           const std::string& element,
                           const std::function<bool()>& test);

    VictoryScreen* parent_ = nullptr;
    std::shared_ptr<logic::GameInfo> game_;
    logic::civilization::Civilization* selectedCiv_ = nullptr;

    std::vector<const models::ruleset::Victory*> victories_;
    gdx::OrderedMap<logic::civilization::Civilization*,
                    gdx::OrderedMap<const models::ruleset::Victory*, int>>
        completionPercentages_;

    std::shared_ptr<components::widgets::TabbedPager> tabs_;
    std::shared_ptr<gdx::Stack> holder_;
    std::string selectedVictory_;
    std::shared_ptr<FadeTo> currentFade_;
};

} // namespace unciv::ui::screens::victoryscreen
