# Playing the port in a browser

The port lives in [conceptsforsher/unciv.cpp](https://github.com/conceptsforsher/unciv.cpp) and is
translated one upstream commit at a time. This repository is that same tree plus a
thin front end, so that whatever the port can do can also be played: every push
here builds the game with emscripten and publishes it to GitHub Pages.

## The shape of it

* `src/core`, `src/data`, `src/models` — the C++20 game engine (maps, cities,
  units, combat, promotions, technologies, policies, AI civilizations, and
  diplomacy). The native `src/render` (SDL2) layer is omitted from the WASM
  target.
* `src/web/WebApi.cpp` — the JSON bridge for the browser build. It drives
  `GameInfo` (the player civilization, AI rivals, barbarians, and diplomacy)
  and exposes C functions for game setup, unit movement and actions, worker
  improvements, unit promotions, combat previews and city bombardment, city
  production/citizens/tile buying, research, policies, diplomacy, and save/load.
* `web/index.html`, `web/main.js`, `web/style.css` — the browser interface:
  a flat-top hex map with fog of war, territory borders, tile yields overlay,
  minimap, reachable/target highlights with live battle odds previews, city
  management, tech tree, policies, Diplomacy tab, Empire overview, New Game
  setup modal, and local browser save slots.
* `third_party/nlohmann/json.hpp` — vendored, because there is no `pkg-config`
  where emscripten looks.

Nothing in the port's own build is changed to make this work; the browser target
lives in this repository's root `CMakeLists.txt`.

## Building it

You need [emscripten](https://emscripten.org) (this repository builds with 3.1.61
in CI):

```sh
emcmake cmake -S . -B build-web -DUNCIV_WASM=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
# unciv.js, unciv.wasm and unciv.data land in build-web/
python3 -m http.server --directory build-web   # then open the page index.html
```

The published page is the same three files next to `web/index.html`.

Without emscripten there is still the native build, which checks that the port
itself is sound:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DUSE_SDL2=OFF
cmake --build build
```

## Keeping up with the port

```sh
./tools/sync-from-port.sh ~/Documents/github/conceptsforsher/unciv.cpp
```

copies `src/` (keeping `src/web`) and `data/` across from wherever the port is
checked out, so this repository only adds to what is already there.
