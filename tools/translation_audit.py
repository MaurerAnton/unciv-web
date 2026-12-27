#!/usr/bin/env python3
"""
Translation coverage and LOC parity auditor for the full C++20 Unciv port.

Compares tools/upstream_manifest.json (pinned yairm210/Unciv Kotlin snapshot)
against translated C++20 files under src/unciv/, src/desktop/, and src/gdx/.
"""

import argparse
import json
import os
import re
import sys
from collections import defaultdict


STUB_PATTERNS = [
    re.compile(r'\bTODO\b\s*[:(]?\s*(?:implement|translate|stub|unimplemented)', re.I),
    re.compile(r'\bFIXME\b\s*[:(]?\s*(?:implement|translate|stub|unimplemented)', re.I),
    re.compile(r'not\s+yet\s+implemented', re.I),
    re.compile(r'throw\s+std::(?:logic_error|runtime_error)\s*\(\s*"[^"]*unimplemented', re.I),
]


def count_lines(path: str) -> int:
    if not os.path.isfile(path):
        return 0
    with open(path, encoding="utf-8", errors="replace") as f:
        return sum(1 for _ in f)


def scan_stubs(path: str) -> list[tuple[int, str]]:
    hits = []
    if not os.path.isfile(path):
        return hits
    with open(path, encoding="utf-8", errors="replace") as f:
        for lineno, line in enumerate(f, 1):
            for pat in STUB_PATTERNS:
                if pat.search(line):
                    hits.append((lineno, line.strip()))
                    break
    return hits


def main() -> int:
    parser = argparse.ArgumentParser(description="Audit Unciv Kotlin -> C++20 translation coverage.")
    parser.add_argument("--manifest", default="tools/upstream_manifest.json")
    parser.add_argument("--strict", action="store_true",
                        help="Fail unless 100%% of manifest files exist and 0 forbidden stubs are found.")
    parser.add_argument("--package", default="",
                        help="Filter report to packages starting with this prefix.")
    parser.add_argument("--missing-limit", type=int, default=25,
                        help="Maximum number of missing files to list.")
    args = parser.parse_args()

    with open(args.manifest, encoding="utf-8") as f:
        manifest = json.load(f)

    entries = manifest["entries"]
    if args.package:
        entries = [e for e in entries if e["package"].startswith(args.package)]

    translated_files = 0
    missing = []
    stub_hits = []
    upstream_loc_total = 0
    cpp_loc_total = 0

    pkg_stats = defaultdict(lambda: [0, 0, 0, 0])  # [done_f, total_f, cpp_loc, up_loc]

    for e in entries:
        hdr = e["cpp_header"]
        src = e["cpp_source"]
        pkg = e["package"]
        up_loc = e["loc"]
        upstream_loc_total += up_loc
        pkg_stats[pkg][1] += 1
        pkg_stats[pkg][3] += up_loc

        has_hdr = os.path.isfile(hdr)
        has_src = os.path.isfile(src)
        loc_here = count_lines(hdr) + count_lines(src)

        if has_hdr or has_src:
            translated_files += 1
            cpp_loc_total += loc_here
            pkg_stats[pkg][0] += 1
            pkg_stats[pkg][2] += loc_here
            for p in (hdr, src):
                for ln, txt in scan_stubs(p):
                    stub_hits.append((p, ln, txt))
        else:
            missing.append(e)

    # Also count cross-platform runtime layer under src/gdx/
    gdx_files = 0
    gdx_loc = 0
    if os.path.isdir("src/gdx"):
        for dp, _, fns in os.walk("src/gdx"):
            for fn in sorted(fns):
                if fn.endswith((".hpp", ".cpp")):
                    full = os.path.join(dp, fn)
                    gdx_files += 1
                    gdx_loc += count_lines(full)
                    for ln, txt in scan_stubs(full):
                        stub_hits.append((full, ln, txt))

    total_files = len(entries)
    pct = (100.0 * translated_files / total_files) if total_files else 100.0
    combined_cpp_loc = cpp_loc_total + gdx_loc
    loc_ratio = (100.0 * combined_cpp_loc / upstream_loc_total) if upstream_loc_total else 0.0

    print(f"Unciv Full C++20 Translation Audit (upstream {manifest['upstream_commit'][:12]})")
    print("=" * 78)
    print(f"Files translated : {translated_files:4d} / {total_files:4d} ({pct:5.1f}%)")
    print(f"Unciv C++ LOC    : {cpp_loc_total:7,d}  (upstream Kotlin: {upstream_loc_total:7,d})")
    print(f"GDX Runtime LOC  : {gdx_loc:7,d}  ({gdx_files} files)")
    print(f"Combined C++ LOC : {combined_cpp_loc:7,d}  ({loc_ratio:5.1f}% of upstream LOC)")
    print(f"Forbidden stubs  : {len(stub_hits)}")
    print("-" * 78)

    # Show packages with work done or all if filtered
    for pkg in sorted(pkg_stats.keys()):
        df, tf, cl, ul = pkg_stats[pkg]
        if args.package or df > 0:
            mark = "OK" if df == tf else ".."
            print(f"[{mark}] {pkg:45s} {df:3d}/{tf:<3d}  C++ {cl:6,d} / KT {ul:6,d}")

    if missing and args.missing_limit > 0:
        print("-" * 78)
        print(f"Missing files ({len(missing)} total, showing first {min(len(missing), args.missing_limit)}):")
        for e in missing[:args.missing_limit]:
            print(f"  - {e['upstream_path']} ({e['loc']} LOC) -> {e['cpp_header']}")

    if stub_hits:
        print("-" * 78)
        print(f"Forbidden stub markers ({len(stub_hits)}):")
        for p, ln, txt in stub_hits[:30]:
            print(f"  {p}:{ln}: {txt}")

    if args.strict:
        if missing or stub_hits:
            print("STRICT AUDIT FAILED: untranslated files or forbidden stubs remain.")
            return 1
        print("STRICT AUDIT PASSED: 100% translated, 0 forbidden stubs!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
