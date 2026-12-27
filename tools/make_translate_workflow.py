#!/usr/bin/env python3
"""
Generates a run_workflow script for the remaining untranslated Unciv files.

Reads tools/upstream_manifest.json, keeps only entries whose C++ header/source
do not exist yet, groups them by upstream package (never splitting a package
across stages unless it is very large), then emits a two-stage pipeline that
fans out one agent per group.

Usage:
    python3 tools/make_translate_workflow.py --packages view,ui/audio \
        --out /path/to/workflow.py [--batch-loc 2500] [--model inherit]

The generated script prints JSON with per-batch results.
"""

import argparse
import json
import os

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
UPSTREAM = "/home/user/.gemini/antigravity/brain/c5da9168-9ec2-44e3-9ba5-799ce59281b0/scratch/unciv-upstream"

COMMON_RULES = """MANDATORY RULES:
1. Read `{repo}/tools/TRANSLATION_GUIDE.md`, then inspect ALL existing headers under
   `{repo}/src/gdx/` and `{repo}/src/unciv/` that your files depend on. Read the EXACT
   signatures of every type, method and field you call - never guess a name.
2. Read EVERY upstream `.kt` file in your batch IN FULL before writing code.
3. Write BOTH the `.hpp` and the `.cpp` for every `.kt` file listed. The namespace must
   mirror the Kotlin package 1:1 (`com.unciv.a.b` -> `unciv::a::b`).
4. Translate EVERY class, struct, enum, interface, companion object, extension function,
   constant, field, method, algorithm and edge case faithfully. ZERO stubs, ZERO
   `TODO`/`FIXME`/"not implemented", ZERO skipped methods or dropped branches.
5. STRICTLY ENGLISH everywhere (code, comments, identifiers, string literals). Pure ASCII
   only - use UTF-8 hex escapes for any non-ASCII character. No Cyrillic anywhere.
6. DO NOT run local `g++`/`clang++`/`cmake`/`ninja` builds. All builds run in GitHub
   Actions CI, to conserve local machine resources.
7. Cross-platform C++20 that must compile with GCC, Clang, AppleClang, MSVC and Emscripten:
   - start every header with `#pragma once` and include every header you use;
   - a nested class that inherits its ENCLOSING class must be defined AFTER the enclosing
     class's closing `};` (as `class Outer::Inner : public Outer { ... };`);
   - never use `if constexpr` in a non-template function on a non-dependent type;
   - avoid identifiers that are macros on Windows (`ERROR`, `DELETE`, `TRANSPARENT`,
     `OPAQUE`, `IGNORE`, `IN`, `OUT`, `NEAR`, `FAR`, `min`, `max`);
   - never compare a value type against `nullptr`, and never use `.` on a pointer;
   - never pass `nullptr` to `gdx::Table::add(...)` (ambiguous overload); call `add()`
     with zero arguments or `add(std::shared_ptr<gdx::Actor>{})`;
   - never use a default-initialized nested struct (`Style{}`) as a default parameter on a
     constructor inside its enclosing class (GCC/Clang reject it); define the struct
     outside the class and alias `using Style = FooStyle;` inside, or provide an overload;
   - never overload `f(bool)` and `f(bool&)` in the same class: an lvalue `bool` makes both
     viable and exact, which is ambiguous on GCC/Clang/MSVC/Emscripten. Instead keep a real
     `f(bool&)` overload for settable fields and take literals through a constrained
     forwarding template (`template <typename B> requires std::is_same_v<std::remove_cvref_t<B>, bool>
     && !std::is_lvalue_reference_v<B>`, then forward to a distinctly named `fInitial(...)`);
   - never compare/concatenate `const char*` with `std::string` via `+` on the left of a
     string literal - build the result from `std::string(...)` first;
   - disambiguate overloaded functions at the call site rather than deleting overloads.
8. Available runtime (`src/gdx/`): `KotlinCompat.hpp` (OrderedMap, OrderedSet, Random,
   str::*), `Math.hpp` (Vector2, Vector3, Rectangle, MathUtils, Interpolation),
   `Graphics.hpp` (Color, Texture, TextureRegion, NinePatch, TextureAtlas, BitmapFont,
   GlyphLayout, Pixmap, SpriteBatch, OrthographicCamera, Viewport, ExtendViewport),
   `Input.hpp` (Input, InputProcessor, Input::Keys, Input::Buttons), `Scene2D.hpp`
   (Actor, Group, Widget, WidgetGroup, Table, Cell, Label, Image, Button, TextButton,
   CheckBox, TextField, Slider, SelectBox<T>, ScrollPane, Stack, Container, Skin, Stage,
   Drawable, ColorDrawable, NinePatchDrawable, TextureRegionDrawable, EventListener,
   InputListener, ClickListener, ChangeListener, InputEvent, ChangeEvent, Action,
   Actions::*, Align::*), `FilesAndNet.hpp` (FileHandle, Files, Preferences, Sound, Music,
   JsonParser), `Gdx.hpp` (Gdx::files()/graphics()/audio()/input()/app(), Application,
   Graphics, Files, Audio). Use `nlohmann::json` for `toJson()`/`fromJson()`.
9. For a class that is not translated yet (in another batch or another phase), declare it
   yourself as a forward declaration / abstract hook interface and hold it by pointer - do
   not invent a header path, and do not `#include` a file outside the list below.
10. Before finishing, re-read every file you wrote and verify: matching `.hpp`/`.cpp`
    signatures, correct namespaces, all includes present, balanced braces, and that every
    call matches the real declaration from an existing header.
"""

PROMPT_TEMPLATE = """Translate the following Unciv Kotlin files 1:1 into complete, idiomatic,
cross-platform C++20.

{common}

NOTES FOR THIS BATCH:
{notes}

FILES (create/edit ONLY these; do not touch any other file):
{files}

When finished, call `finish` with the batch name, the list of file paths you wrote,
their approximate total LOC, and short notes about anything that needed a hook.
"""

WORKFLOW_HEADER = '''import json, os

REPO = @@REPO@@
UPSTREAM = @@UPSTREAM@@
PHASE_NAME = @@PHASE@@
MODEL = @@MODEL@@

schema = json.loads(@@SCHEMA@@)

BATCHES = json.loads(@@BATCHES@@)

COMMON = json.loads(@@COMMON@@)

PROMPT_HEAD = @@PROMPT_HEAD@@
PROMPT_NOTES = @@PROMPT_NOTES@@
PROMPT_FILES = @@PROMPT_FILES@@
PROMPT_TAIL = @@PROMPT_TAIL@@

def build(index, batch):
    files = "\\n".join(
        "  - Upstream Kotlin: " + UPSTREAM + "/" + f["upstream"] + "\\n"
        "    Target header  : " + REPO + "/" + f["hpp"] + "\\n"
        "    Target source  : " + REPO + "/" + f["cpp"]
        for f in batch["files"]
    )
    return PROMPT_HEAD.format(
        name=batch["name"], count=len(batch["files"]), loc=batch["loc"],
        common=COMMON, notes=batch["notes"], files=files,
        notes_label=PROMPT_NOTES, files_label=PROMPT_FILES, tail=PROMPT_TAIL,
    )

phase(PHASE_NAME)

results = await parallel(
    list(enumerate(BATCHES)),
    lambda item: agent(build(item[0], item[1]), schema=schema,
                       role="Translate " + item[1]["name"], workspace="inherit",
                       model=MODEL),
)

total = 0
for r in results:
    total += r.get("approx_loc", 0)
    log("DONE " + str(r["batch"]) + ": " + str(len(r["files_written"]))
        + " files (~" + str(r["approx_loc"]) + " LOC)")
    if r.get("notes"):
        log("   notes: " + r["notes"])

print(json.dumps({"phase": PHASE_NAME, "batches": len(results),
                  "total_approx_loc": total}, indent=2))
'''

WORKFLOW_SCHEMA = {
    "type": "object",
    "properties": {
        "batch": {"type": "string"},
        "files_written": {"type": "array", "items": {"type": "string"}},
        "approx_loc": {"type": "integer"},
        "notes": {"type": "string"},
    },
    "required": ["batch", "files_written", "approx_loc"],
}

PROMPT_HEAD_TEMPLATE = (
    "Batch {name} ({count} files, {loc} upstream LOC).\n\n"
    "{common}\n\n{notes_label}\n{notes}\n\n{files_label}\n{files}\n{tail}\n"
)

PROMPT_TAIL_TEXT = (
    "When finished, call `finish` with the batch name, the list of file paths you wrote, "
    "their approximate total LOC, and short notes about anything that needed a hook."
)


def matches_package(pkg, specs):
    for p in specs:
        if p.startswith("="):
            if pkg == p[1:]:
                return True
        elif pkg == p or pkg.startswith(p + "/") or pkg.startswith(p):
            return True
    return False


def load_pending(package_prefixes):
    with open(os.path.join(REPO, "tools/upstream_manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)

    pending = []
    for e in manifest["entries"]:
        if package_prefixes and not matches_package(e["package"], package_prefixes):
            continue
        if os.path.isfile(os.path.join(REPO, e["cpp_header"])) or \
           os.path.isfile(os.path.join(REPO, e["cpp_source"])):
            continue
        pending.append(e)
    return pending


def group_by_package(pending):
    groups = {}
    for e in pending:
        groups.setdefault(e["package"], []).append(e)
    return groups


def split_large(items, max_loc):
    """Splits one package's files into chunks of at most max_loc upstream LOC."""
    chunks, current, acc = [], [], 0
    for e in items:
        if current and acc + e["loc"] > max_loc:
            chunks.append(current)
            current, acc = [], 0
        current.append(e)
        acc += e["loc"]
    if current:
        chunks.append(current)
    return chunks


def batch_notes(pkg):
    notes = {
        "view": "The view layer reads the model and produces UI actors. Real headers exist for "
                "all of `src/unciv/models/**` and `src/unciv/logic/**` - include them directly. "
                "Base UI classes come from `src/gdx/Scene2D.hpp`.",
        "ui/audio": "Music and sound playback go through `gdx::Audio`, `gdx::Music` and "
                    "`gdx::Sound` from `src/gdx/FilesAndNet.hpp`; drive them from "
                    "`gdx::Gdx::audio()`.",
        "ui/images": "Textures and atlases come from `gdx::Texture`, `gdx::TextureAtlas`, "
                     "`gdx::Pixmap` in `src/gdx/Graphics.hpp`; files come from "
                     "`gdx::FileHandle` in `src/gdx/FilesAndNet.hpp`.",
        "ui/crashhandling": "Build screens with `gdx::Table`/`gdx::Label` and read the stack "
                            "trace through the hooks the existing engine exposes.",
        "ui/objectdescriptions": "These brackets wrap ruleset objects in `FormattedLine` text. "
                                 "All of `src/unciv/models/ruleset/**` exists - include it.",
        "ui/components": "Reusable widgets. Use `src/gdx/Scene2D.hpp` widgets as the base "
                         "classes and `src/unciv/ui/images/**` helpers where available.",
        "ui/popups": "Popups are `gdx::Table` subclasses placed on a `gdx::Stage`; reuse "
                     "`src/unciv/ui/components/**` widgets when they exist.",
        "ui/screens": "Screens are `gdx::Screen` implementations driven by `gdx::Gdx`; the "
                      "whole engine (`src/unciv/logic/**`, `src/unciv/models/**`, "
                      "`src/unciv/view/**`) and `src/unciv/ui/popups/**` + "
                      "`src/unciv/ui/screens/basescreen/**` are available.",
        "(root)": "Desktop launcher files (`desktop/src/com/unciv/app/desktop/*.kt` -> "
                  "`src/desktop/*.hpp/.cpp`, namespace `unciv::app::desktop`). Note that "
                  "`src/unciv/CMakeLists.txt` compiles ALL `src/desktop/*.cpp` into a single "
                  "`unciv_desktop` executable target, so ONLY `DesktopLauncher.cpp` may define "
                  "`int main(int argc, char* argv[])` (dispatching `--console` / simulation "
                  "mode to `ConsoleLauncher::run(...)`, and `DiscordUpdater`/`DesktopDisplay` "
                  "etc. as classes/functions without duplicate `main`). Guard platform-specific "
                  "headers cleanly for Linux, macOS, Windows MSVC, and Emscripten.",
    }
    for key, value in notes.items():
        if pkg == key or pkg.startswith(key + "/"):
            return value
    return "Translate faithfully; include only headers that exist on disk."


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--packages", default="",
                        help="Comma separated package prefixes; empty means every missing file.")
    parser.add_argument("--out", required=True)
    parser.add_argument("--phase-name", required=True)
    parser.add_argument("--batch-loc", type=int, default=2200)
    parser.add_argument("--model", default="inherit")
    parser.add_argument("--max-batches", type=int, default=8)
    args = parser.parse_args()

    prefixes = tuple(p for p in args.packages.split(",") if p)
    pending = load_pending(prefixes)
    if not pending:
        raise SystemExit("Nothing pending for those packages - already translated.")

    groups = group_by_package(pending)

    batches = []
    for pkg in sorted(groups, key=lambda p: (groups[p][0]["relative_path"])):
        for chunk in split_large(groups[pkg], args.batch_loc):
            name = pkg.replace("/", "::") if pkg != "(root)" else "root"
            if len(chunk) != len(groups[pkg]):
                name += f"-{len(batches)}"
            batches.append({
                "name": name,
                "loc": sum(e["loc"] for e in chunk),
                "notes": batch_notes(pkg),
                "files": [{
                    "upstream": e["upstream_path"],
                    "hpp": e["cpp_header"],
                    "cpp": e["cpp_source"],
                } for e in chunk],
            })

    if len(batches) > args.max_batches:
        # Merge the smallest neighbours until the count fits.
        batches.sort(key=lambda b: b["loc"])
        while len(batches) > args.max_batches:
            a = batches.pop(0)
            b = batches.pop(0)
            merged = {
                "name": a["name"] + "+" + b["name"],
                "loc": a["loc"] + b["loc"],
                "notes": a["notes"] + "\\n" + b["notes"],
                "files": a["files"] + b["files"],
            }
            batches.append(merged)
        batches.sort(key=lambda b: b["name"])

    script = WORKFLOW_HEADER
    replacements = {
        "@@REPO@@": json.dumps(REPO),
        "@@UPSTREAM@@": json.dumps(UPSTREAM),
        "@@PHASE@@": json.dumps(args.phase_name),
        "@@MODEL@@": json.dumps(args.model),
        "@@SCHEMA@@": json.dumps(json.dumps(WORKFLOW_SCHEMA)),
        "@@BATCHES@@": json.dumps(json.dumps(batches)),
        "@@COMMON@@": json.dumps(json.dumps(COMMON_RULES.replace("{repo}", REPO))),
        "@@PROMPT_HEAD@@": json.dumps(PROMPT_HEAD_TEMPLATE),
        "@@PROMPT_NOTES@@": json.dumps("NOTES FOR THIS BATCH:"),
        "@@PROMPT_FILES@@": json.dumps(
            "FILES (create/edit ONLY these; do not touch any other file):"),
        "@@PROMPT_TAIL@@": json.dumps(PROMPT_TAIL_TEXT),
    }
    for placeholder, value in replacements.items():
        if placeholder not in script:
            raise SystemExit(f"template placeholder {placeholder} is missing")
        script = script.replace(placeholder, value)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        f.write(script)

    total_loc = sum(b["loc"] for b in batches)
    print(f"wrote {args.out}")
    print(f"{len(batches)} batches, {len(pending)} files, {total_loc} upstream LOC")
    for b in batches:
        print(f"  {b['name']:44s} {len(b['files']):3d} files  {b['loc']:6d} LOC")


if __name__ == "__main__":
    main()
