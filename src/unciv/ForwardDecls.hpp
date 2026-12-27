#pragma once

// Central forward declarations mirroring the Unciv package hierarchy.
// Keeps header dependencies acyclic across all 715 translated files.

namespace unciv {
class UncivGame;
class GUI;

namespace models {
template <typename K> class Counter;
struct ImmutableColor;
class InternationalProject;
struct ModConstants;
class Religion;
class Spy;
struct UncivSound;
struct UnitAction;

namespace stats {
enum class Stat;
enum class SubStat;
class GameResource;
class INamed;
class Stats;
class NamedStats;
class StatMap;
} // namespace stats

namespace metadata {
enum class BaseRuleset;
class GameParameters;
class GameSettings;
class GameSetupInfo;
class Player;
} // namespace metadata

namespace skins {
class SkinConfig;
class SkinElement;
class SkinCache;
class SkinStrings;
} // namespace skins

namespace tilesets {
class TileSet;
class TileSetConfig;
class TileSetCache;
} // namespace tilesets

namespace translations {
class Translations;
class TranslationEntry;
class TranslationCache;
} // namespace translations

namespace ruleset {
class Ruleset;
class RulesetCache;
class RulesetObject;
class Building;
class Belief;
class Policy;
class PolicyBranch;
class PolicyBranchData;
class Victory;
class Quest;
class Speed;
class Era;
class GlobalUniques;
class ModOptions;
class Specialist;
class Event;
class EventChoice;
class IConstruction;
class INonPerpetualConstruction;
class IPerpetualConstruction;

namespace nation {
class Difficulty;
class Nation;
class CityStateType;
class Personality;
} // namespace nation

namespace tech {
class Technology;
class TechColumn;
} // namespace tech

namespace tile {
class Terrain;
class TileResource;
class TileImprovement;
class ResourceSupplyList;
} // namespace tile

namespace unit {
class BaseUnit;
class Promotion;
class UnitType;
} // namespace unit

namespace unique {
enum class UniqueType;
enum class UniqueTarget;
class Unique;
class UniqueMap;
class GameContext;
class LocalUniqueCache;
class TemporaryUnique;
} // namespace unique
} // namespace ruleset
} // namespace models

namespace logic {
class GameInfo;
class GameStarter;
class TurnManager;

namespace event {
class Event;
class EventBus;
class EventReceiver;
} // namespace event

namespace map {
class TileMap;
class MapParameters;
class MapSize;
class BFS;

namespace tile {
class Tile;
enum class RoadStatus;
} // namespace tile

namespace mapunit {
class MapUnit;
class UnitPromotions;
} // namespace mapunit
} // namespace map

namespace city {
class City;
class CityStats;
class CityConstructions;
namespace managers {
class CityExpansionManager;
class CityPopulationManager;
class CityReligionManager;
class CityTurnManager;
} // namespace managers
} // namespace city

namespace civilization {
class Civilization;
class Notification;
class PopupAlert;
namespace diplomacy {
class DiplomacyManager;
enum class DiplomaticStatus;
} // namespace diplomacy
namespace managers {
class TechManager;
class PolicyManager;
class ReligionManager;
class GoldenAgeManager;
class GreatPersonManager;
class EspionageManager;
class VictoryManager;
class QuestManager;
class RuinsManager;
class ThreatManager;
class UnitManager;
} // namespace managers
} // namespace civilization

namespace battle {
class ICombatant;
class MapUnitCombatant;
class CityCombatant;
class Battle;
class BattleDamage;
} // namespace battle

namespace trade {
class Trade;
class TradeLogic;
class TradeOffer;
class TradeOffersList;
class TradeRequest;
} // namespace trade

namespace files {
class UncivFiles;
class MapSaver;
} // namespace files

namespace multiplayer {
class Multiplayer;
class OnlineMultiplayerGame;
} // namespace multiplayer
} // namespace logic

namespace ui {
namespace screens {
namespace basescreen {
class BaseScreen;
} // namespace basescreen
namespace worldscreen {
class WorldScreen;
} // namespace worldscreen
namespace cityscreen {
class CityScreen;
} // namespace cityscreen
} // namespace screens
namespace popups {
class Popup;
class ConfirmPopup;
class ToastPopup;
} // namespace popups
} // namespace ui

} // namespace unciv
