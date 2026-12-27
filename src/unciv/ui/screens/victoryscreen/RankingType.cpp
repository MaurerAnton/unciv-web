#include "unciv/ui/screens/victoryscreen/RankingType.hpp"

#include "unciv/ui/images/ImageGetter.hpp"

namespace unciv::ui::screens::victoryscreen {

std::shared_ptr<gdx::Image> getRankingTypeImage(RankingType type) {
    switch (type) {
        case RankingType::Score: {
            auto image = images::ImageGetter::getImage("OtherIcons/Score");
            if (image) {
                image->setColor(gdx::Color::FIREBRICK);
            }
            return image;
        }
        case RankingType::Population:
            return images::ImageGetter::getStatIcon("Population");
        case RankingType::Growth:
            return images::ImageGetter::getStatIcon("Food");
        case RankingType::Production:
            return nullptr;
        case RankingType::Gold:
            return nullptr;
        case RankingType::Territory:
            return images::ImageGetter::getImage("OtherIcons/Hexagon");
        case RankingType::Force:
            return images::ImageGetter::getImage("OtherIcons/Shield");
        case RankingType::Happiness:
            return nullptr;
        case RankingType::Technologies:
            return images::ImageGetter::getStatIcon("Science");
        case RankingType::Culture:
            return nullptr;
        case RankingType::TilesExplored:
            return images::ImageGetter::getImage("UnitPromotionIcons/Scouting");
    }
    return nullptr;
}

} // namespace unciv::ui::screens::victoryscreen
