# Playing the port in a browser

The port lives in [conceptsforsher/unciv.cpp](https://github.com/conceptsforsher/unciv.cpp) and is
translated one upstream commit at a time. This repository is that same tree plus a
thin front end, so that whatever the port can do can also be played: every push
here builds the game with emscripten and publishes it to GitHub Pages.

## The shape of it

* `src/core`, `src/data`, `src/models` — the port itself, copied across unchanged.
  The port's own `src/render` (SDL2) is left out; nothing else is taken.
* `src/web/WebApi.cpp` — the whole front of the browser build. It keeps one map
  and one civilization, and answers questions about them as json: the state of
  the world, what a city may build, the technologies, the policies, who a unit
  could strike. It holds no rules of its own, so adding to the port adds to the
  page.
* `web/index.html`, `web/main.js`, `web/style.css` — the page: a hex map with fog
  of war, units you can walk and fight with, city production, research, policies,
  and a save kept in the browser.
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
