# Unciv Kotlin to Cross-Platform C++20 Translation Guide

This guide defines the mandatory conventions for translating `yairm210/Unciv`
(commit `34114cc97602cdc51aebba1935ee4c153aeed0c7`) 1:1 into cross-platform C++20.

## 1. File and Namespace Mapping
- `core/src/com/unciv/<path>/<Name>.kt` maps 1:1 to:
  - `src/unciv/<path>/<Name>.hpp`
  - `src/unciv/<path>/<Name>.cpp`
- `desktop/src/com/unciv/app/desktop/<Name>.kt` maps 1:1 to:
  - `src/desktop/<Name>.hpp`
  - `src/desktop/<Name>.cpp`
- Namespace mirrors the Kotlin package 1:1:
  - `com.unciv` -> `namespace unciv`
  - `com.unciv.models.stats` -> `namespace unciv::models::stats`
  - `com.unciv.logic.map.tile` -> `namespace unciv::logic::map::tile`
  - `com.unciv.app.desktop` -> `namespace unciv::app::desktop`
- Include paths are always relative to `src/`:
  - `#include "gdx/Gdx.hpp"`
  - `#include "unciv/ForwardDecls.hpp"`
  - `#include "unciv/models/stats/Stats.hpp"`

## 2. Full-Fidelity Translation Rules
- Translate EVERY class, struct, enum, interface, companion object, extension
  function, constant, field, method, and JSON serialization hook in the source
  `.kt` file.
- Do NOT omit methods, simplify algorithms into stubs, or leave `TODO` / `FIXME`
  / `STUB` / "not yet implemented" markers.
- Keep all code, comments, identifiers, and documentation strictly in English.
- Do NOT run local C++ compilation (`g++`, `clang++`, `cmake`) — all builds and
  tests execute in GitHub Actions CI across Linux, Windows, macOS, and WASM.

## 3. Cross-Platform C++20 Portability
- Start every `.hpp` with `#pragma once`.
- Explicitly `#include` every standard library and project header used.
- Use `gdx::OrderedMap`, `gdx::OrderedSet`, `gdx::Random`, `gdx::Vector2`,
  `gdx::Color`, `gdx::FileHandle`, `gdx::JsonParser`, `gdx::str::*`, and
  `gdx::Scene2D` widgets from `src/gdx/`.
- Use `nlohmann::json` (`#include <nlohmann/json.hpp>`) for serialization via
  `toJson()` and `fromJson(const nlohmann::json&)`.
- Never use compiler-specific extensions (`<bits/stdc++.h>`, VLAs, `M_PI` -> use
  `gdx::MathUtils::PI`).
- Avoid Windows macro name collisions (`NOMINMAX` is enabled, avoid unguarded
  identifiers like `ERROR`, `DELETE`, `TRANSPARENT`, `OPAQUE`, `IGNORE`).
- Use `src/unciv/ForwardDecls.hpp` for pointers/references to types in higher
  layers to keep header dependencies acyclic and fast to compile.
