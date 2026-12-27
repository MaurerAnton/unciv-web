# UnCiv.cpp
A Civ-like game for Desktop (C++ port)

## Done
* Maps, terrain and resources
* Cities, production and buildings
  * Population and specialists
  * City names per civilization (c6ebb733a)
* Policies and golden ages
  * Defeat when every city is gone, and winning by culture (c932fffc3)
* Combat and barbarians (45ca4a019)
  * Flanking, archery at range and unit upkeep (9978ec526, b59e235df, 8b176f062)
  * Besieging and conquering a city, which changes hands at half health (17307f16f, 7ff81ac90)
  * A city under fire raises soldiers instead, and a bowman shoots from where he stands (fe09351db)
  * Civilizations pick their own research when nothing is queued (9d7399dd4)
  * Units carry their own abilities, and some ask for a resource before they can be raised (8b748384a)
  * Horse, spear and catapult: what a unit is, and who it fights well against (2d302ea2d)
    * Damage by the rules of Civ V - thirty points for evenly matched men, less from the hurt (9625a12ba)
    * A horseman rides on after the charge (afa647874)
  * Soldiers with nothing to fight make for whichever of our cities stands empty (4cfbf1817)
  * A turn ends before the next one begins, and a man who never stirred mends (a3730a348)
    * Nobody walks out where an enemy is close enough to reach them (18ec3eba9, 41f37f5ee)
  * Enemies take cities: an automated unit falls on a city that is not its own, and
    nobody simply walks into one (e1018371b)
* Cities past the end of their list of names are called "New ..." (75b6a59ef, 64f8b3fef)
* Gold and Science can be picked as what a city makes (a1995a3e3)
* A wonder raised in a city nobody has seen is spoken of as built in a faraway
  land (e99bf8004)
* The turn the game is on is read as a year - forty to a turn while the world is
  old, and slower the nearer it comes to our own time (3e0e1b2a4)
* Every man fights a third better against the barbarians than against a drilled
  army (cb537b0f8)
* Expansion: a city saves up culture and takes the next tile it wants
* Fog of war: what a civilization can see and what it remembers
  * How far a man sees is his own: two tiles as a rule, one fewer for a siege
    engine that cannot pick its way about (398b612d8)
* The map is made rather than loaded: seeds of one kind of ground grow over the
  free tiles beside them, specks too small to be a country are rubbed out, and
  everybody begins on ground kept apart from everybody else (031960209,
  4d6b5c997, c4736f046, 5db527281)
* Every unit's day passes: the technology that leaves it behind and the better
  man who takes its place, cities told to raise it again when it can no longer
  be raised (1b2fa7317)
* Men come out of a barracks, an armory or a military base already hardened, with
  fifteen years' experience apiece (fe31e4121)
* A city may be told to make nothing at all, and then simply stands idle
  (fa14b6eeb)
* A city's strength is reckoned the way the original game reckons it: plainer for
  a capital, two for every five souls, more for standing on a hill, far more as
  the age advances, whatever the man in the streets is still worth, and what its
  walls are worth on top - walls which also let it swallow more hurt and mend
  itself twenty a turn (5fa9ad064)
* A national wonder belongs to a nation and not to its walls: it is torn down
  when the city falls to somebody else (8116a72fd)
* A city can be put to the torch by the hand that holds it: it loses a soul a
  turn and its last fields with him, and when nobody is left in it, it is
  simply not there (0959cc3b6)
    * And if the city that burned was his own capital, the palace goes up in
      whichever of his cities is left to him (0c71c39bc)
    * A burning city neither grows nor starves while it empties (efef41541)
* A field an enemy city has spread over is given up rather than worked for the
  other fellow for good (b8d9e432e)
* A national wonder is a nation's own and not the world's once only: every
  civilization may raise its own, though only one of its cities may have it or
  be at work on it at a time (cd5a3b474)
* Under Oligarchy a man standing in a city costs nothing to keep, and it is
  Meritocracy - not Aristocracy - that quiets a people's grumbling (805fc5c73)
* A worker fells woodland for its timber unless something worth trapping lives
  in it, and then the camp goes up in the clearing (3425c117f)
* A turn's harvest is reckoned to the nearest loaf; a city starves down to its
  last man and no further, and complains the turn it goes hungry rather than
  waiting for the store to run dry (e40bc9115)
* How hard the game is lives in Difficulties.json: how happy a people starts,
  how much of a crowded city's grumbling counts, and what research costs, with
  the harder levels sparing their rivals most of it (06c68302c, 8b259a3db)
* A city never quite idles: however little there is for it to work with, it
  still turns out one hammer a turn (895b4b55e)
* Happiness is now reckoned out loud, entry by entry - what cities cost, what
  their people cost, what luxuries and policies give back - rather than only
  being totalled, and each notice carries the colour of its kind of news
  (c50a919e2, fe1b74c19, aa0ddd412)
* A city that has fewer fields to work than it has men gives up none of them
  (39b9a6559)
* Paying gold for a building makes the city let go of it before another is
  chosen, so that it can no longer be bought twice over (97bb4e05b)
* A fifteenth city, when every name and every "New" name was spoken for, takes a
  "Newer" one instead of a name already in use (3db82c240)
* A city being razed that somehow counts fewer souls than it has is razed to the
  ground all the same (c5e4a7550)
* Borders grow outwards from what the civilization already owns rather than
  reaching over a neighbour's land, and Mandate of Heaven turns happiness into
  culture only while there is happiness to turn (5df19a9fb)
* Total War speeds every city's work on whoever it is raising for the army and
  sends him out already blooded, and Militarism buys soldiers at a third off
  (040866609)
* Multiple AI rival civilizations sharing the same world map, each founding
  cities, researching technologies, adopting policies, training armies, and
  expanding on their own
* Diplomacy between civilizations: first contact, declaring war, peace treaties
  with AI evaluation and reparations, Open Borders, Declarations of Friendship,
  Denouncements, 30-turn luxury and strategic resource trades, and itemized
  opinion modifiers
* Unit experience, levels, and 24 promotions (`UnitPromotions.json`), along with
  unit upgrades, fortification bonuses, siege setup, Dijkstra shortest-path
  movement, and ranged combat without advancing onto the target tile
* City bombardment defense against nearby enemies, purchasing tiles with gold,
  manual citizen tile assignment, and building specialist slotting
* Worker improvement picker with forest/jungle chopping and marsh clearing,
  unified odd-q flat-top hex geometry, and Domination, Science, and Cultural
  victory tracking
* Upgraded browser interface with live combat preview cards, minimap, tile
  yields overlay, Diplomacy tab, Empire overview, and customizable New Game
  setup

## What's next?
* City-States and influence mechanics
* Embarkation and naval warfare
* Religion and Faith
* Espionage and Great Works

# [Credits and 3rd parties](Credits.md)
