# UnCiv.cpp (Cross-Platform C++20 Unciv Translation & Web Port)

Full 1:1 cross-platform C++20 translation of [Unciv](https://github.com/yairm210/Unciv) (pinned at upstream commit `34114cc97602cdc51aebba1935ee4c153aeed0c7`), alongside the playable browser WebAssembly build.

## Full C++20 Translation Status

Verified by `python3 tools/translation_audit.py --strict`:

- **File coverage**: `715 / 715` upstream Kotlin files translated (`697` `core/src/com/unciv/` + `18` `desktop/src/com/unciv/app/desktop/` = **100.0%**)
- **Line count**: `479,284` Unciv C++20 LOC + `4,937` cross-platform GDX runtime LOC (`484,221` combined C++20 LOC vs `143,364` upstream Kotlin LOC)
- **Stubs / placeholders**: `0` forbidden stubs across all 92 packages
- **Cross-platform CI targets** (`.github/workflows/unciv-full.yml`):
  - Linux (`GCC` with SDL2, `Clang` headless)
  - macOS (`AppleClang`)
  - Windows (`MSVC`)
  - WebAssembly (`Emscripten 3.1.61`)

### Architecture

- `src/gdx/`: Cross-platform C++20 runtime replacing libGDX (`KotlinCompat`, `Math`, `Graphics`, `FilesAndNet` with lenient GDX JSON parser, `Input`, `Scene2D`, `Gdx` with SDL2 and headless backends).
- `src/unciv/`: Complete 1:1 translation of all 697 upstream core files across `models/`, `models/ruleset/` (including all 647 `UniqueType` entries, 210 `DeprecatedUniqueType` entries, `Expressions`, `Conditionals`, `Countables`, `UniqueTriggerActivation`, and all 8 ruleset validators), `logic/` (hex map, pathing, map generator, cities, civilizations, diplomacy, city-states, quests, espionage, religion, combat, trade, multiplayer, and full AI automation), `view/`, `screenreader/`, `utils/`, and `ui/` (all widgets, tile groups, popups, options, and game screens).
- `src/desktop/`: Complete 1:1 translation of all 18 upstream desktop launcher and platform files, producing the `unciv_desktop` executable (supporting both `--console` headless simulation and SDL2 desktop mode).
- `assets/jsons/`: Upstream Civ V Vanilla and Gods & Kings JSON rulesets, tutorials, tile sets, mod categories, and translation templates.
- `tests/unciv/`: Comprehensive C++20 parity test suite (`unciv_full_tests`) covering foundation types, full Vanilla + G&K ruleset loading & validation, expressions/countables/uniques, map generation & combat/city mechanics, serialization/views/utilities, UI/Scene2D runtime wiring, diplomacy, and multi-turn AI simulation.
- `tools/`: Manifest (`upstream_manifest.json`), strict coverage & anti-stub auditor (`translation_audit.py`), and translation contract (`TRANSLATION_GUIDE.md`).

### Building the Full C++20 Port

```bash
# Configure and build the full C++20 library, desktop binary, and parity tests
cmake -S . -B build-full -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBUILD_UNCIV_FULL=ON \
  -DUNCIV_FULL_ONLY=ON \
  -DBUILD_TESTS=ON
cmake --build build-full --parallel

# Run the parity test suite and desktop CLI smoke check
./build-full/src/unciv/unciv_full_tests
./build-full/src/unciv/unciv_desktop --help

# Run the strict 100% translation audit
python3 tools/translation_audit.py --strict
```

### Legacy Browser Build (`src/web/`, `web/`)

The original standalone browser build (`pages.yml` and `build.yml`) remains intact under `src/core/`, `src/data/`, `src/models/`, `src/web/`, and `web/`:

- Maps, terrain, resources, fog of war, hex geometry, and procedural map generation
- Cities, production, buildings, specialists, razing, borders, and happiness breakdowns
- Combat, barbarians, ranged bombardment, promotions, upgrades, and Dijkstra movement
- Multiple AI civilizations, diplomacy, trades, policies, golden ages, and victory tracking
- Live web UI with combat preview cards, minimap, tile yields overlay, Diplomacy tab, Empire overview, and New Game setup
