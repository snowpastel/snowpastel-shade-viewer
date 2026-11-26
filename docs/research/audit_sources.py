"""Inventory pinned upstream sources without executing upstream code.

Run from any directory. --verify checks the saved hashes and Git identities.
The shader scan is textual, not a preprocessor, compiler, or dependency resolver.
"""
from __future__ import annotations

import argparse
from collections import Counter
from datetime import datetime, timedelta, timezone
import hashlib
import json
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
REPOS = {
    "reshade-6.8.0": ("v6.8.0", "18deaa52de0c425a78b329e9cb3c497281cd00ec"),
    "reshade-shaders-slim": ("slim", "fd0022170615ce0d8162d219bff07232fa6dd84f"),
    "quint": ("master", "98fed77b26669202027f575a6d8f590426c21ebd"),
    "gshade-reference": ("master", "1faaafb252099ff7aebaa7aebba0f7c9b4b26397"),
    "ipsushade-reference": ("master", "e14388f190e1dc5de460ae11e7f0e9b780c8f308"),
    "secondlife-viewer-26.5": ("existing baseline", "c74c2c9bcbee16aef25b47487fb3211d4d5fe238"),
}


def git(repo: Path, *args: str) -> str:
    return subprocess.check_output(
        ["git", "-c", "core.fsmonitor=false", "-c", "core.hooksPath=NUL", "-C", str(repo), *args],
        encoding="utf-8", errors="strict",
    ).strip()


def digest(path: Path) -> str:
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def write_json(name: str, value: object) -> None:
    (HERE / name).write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def inventory() -> None:
    sources = []
    hashes = {}
    for name, (ref, expected) in REPOS.items():
        repo = ROOT / "sources" / name
        head = git(repo, "rev-parse", "HEAD")
        if head != expected:
            raise RuntimeError(f"Unexpected HEAD: {name}: {head}")
        status = git(repo, "status", "--porcelain=v1", "--untracked-files=all")
        if status:
            raise RuntimeError(f"Upstream working tree changed: {name}: {status}")
        staged = git(repo, "ls-files", "--stage", "-z").split("\0")
        gitlinks = []
        tracked = []
        for item in filter(None, staged):
            mode = item.split(" ", 1)[0]
            path = item.split("\t", 1)[1]
            (gitlinks if mode == "160000" else tracked).append(path)
        materialized = [p for p in tracked if (repo / p).is_file()]
        file_hashes = {p: digest(repo / p) for p in sorted(materialized)}
        hashes[name] = file_hashes
        sparse = git(repo, "config", "--get", "core.sparseCheckout") if name in {
            "gshade-reference", "ipsushade-reference"
        } else "false"
        subprocess.run(
            ["git", "-c", "core.fsmonitor=false", "-C", str(repo), "fsck", "--full"],
            check=True, capture_output=True,
        )
        sources.append({
            "name": name, "path": f"sources/{name}",
            "origin": git(repo, "remote", "get-url", "origin"),
            "selected_ref": ref, "commit": head,
            "commit_date": git(repo, "show", "-s", "--format=%cI", "HEAD"),
            "shallow": git(repo, "rev-parse", "--is-shallow-repository"),
            "sparse_checkout": sparse,
            "tracked_non_submodule_files": len(tracked),
            "materialized_files": len(materialized),
            "materialized_bytes": sum((repo / p).stat().st_size for p in materialized),
            "omitted_files": len(tracked) - len(materialized),
            "submodules_not_initialized": gitlinks,
            "working_tree_clean": True, "git_fsck_full": "passed",
        })
    write_json("file_hashes.json", hashes)
    write_json("sources.json", {
        "record_date_jst": "2026-11-27",
        "generated_at_jst": datetime.now(timezone(timedelta(hours=9))).isoformat(),
        "scope": "Static analysis only. No upstream scripts, build, Viewer launch, login, or redistribution.",
        "sources": sources,
    })

    shader_roots = [ROOT / "sources" / n for n in REPOS if n != "secondlife-viewer-26.5"]
    shader_files = sorted(p for r in shader_roots for p in r.rglob("*") if p.suffix.lower() in {".fx", ".fxh"})
    known_fx = {p.name.casefold() for p in shader_files if p.suffix.lower() == ".fx"}
    shaders = []
    for path in shader_files:
        data = path.read_text(encoding="utf-8-sig", errors="replace")
        shaders.append({
            "path": path.relative_to(ROOT).as_posix(),
            "includes_textual": re.findall(r'^\s*#\s*include\s*[<"]([^>"\n]+)', data, re.M),
            "uniform_declarations_textual": len(re.findall(r"\buniform\s+", data)),
            "pass_declarations_textual": len(re.findall(r"\bpass\s*(?:\w+\s*)?\{", data)),
            "external_texture_literals_textual": sorted(set(re.findall(r'\bsource\s*=\s*"([^"\n]+\.(?:png|jpg|jpeg|bmp|dds|cube))"', data, re.I))),
            "depth_markers_textual": bool(re.search(r":\s*DEPTH\b|GetLinearizedDepth|qUINT::(?:linear_)?depth|qUINT::sDepthBufferTex|qUINT::get_depth", data)),
            "license_marker_first_80_lines": [line.strip() for line in data.splitlines()[:80] if re.search(r"SPDX|[Ll]icense|[Cc]opyright|[Aa]ll rights reserved", line)][:10],
        })
    write_json("shader_inventory.json", {"method": "Text scan; comments, macros and conditional branches are not resolved; counts are not compiled parameter/pass counts.", "files": shaders})

    presets = []
    active_counter: Counter[str] = Counter()
    for path in sorted((ROOT / "sources/ipsushade-reference/reshade-presets").rglob("*.ini")):
        data = path.read_text(encoding="utf-8-sig", errors="replace")
        root_values = {}
        sections = []
        section = ""
        for line in data.splitlines():
            line = line.strip()
            if not line or line.startswith((";", "#")):
                continue
            if line.startswith("[") and line.endswith("]"):
                section = line[1:-1]
                sections.append(section)
            elif not section and "=" in line:
                key, value = line.split("=", 1)
                root_values[key] = value
        active = [x for x in root_values.get("Techniques", "").split(",") if x]
        sorting = [x for x in root_values.get("TechniqueSorting", "").split(",") if x]
        fx = sorted({x.rsplit("@", 1)[1] for x in active if "@" in x})
        active_counter.update(fx)
        presets.append({
            "path": path.relative_to(ROOT).as_posix(), "active_techniques": active,
            "active_effect_files": fx, "sorting_entry_count": len(sorting),
            "section_count": len(sections),
            "active_fx_not_in_acquired_sources": [x for x in fx if x.casefold() not in known_fx],
        })
    write_json("preset_inventory.json", {
        "method": "Parse root Techniques separately from TechniqueSorting and inactive sections. File-name existence is not proof of technique/version/include/texture compatibility.",
        "ini_file_count": len(presets),
        "presets_with_active_techniques": sum(bool(p["active_techniques"]) for p in presets),
        "active_fx_frequency": dict(active_counter.most_common()), "files": presets,
    })
    print(json.dumps({"repositories": len(sources), "shader_and_header_files": len(shaders), "preset_ini_files": len(presets), "source_checks": "passed"}))


def verify() -> None:
    hashes = json.loads((HERE / "file_hashes.json").read_text(encoding="utf-8"))
    checked = 0
    for name, file_hashes in hashes.items():
        repo = ROOT / "sources" / name
        if git(repo, "rev-parse", "HEAD") != REPOS[name][1]:
            raise RuntimeError(f"HEAD changed: {name}")
        if git(repo, "status", "--porcelain=v1", "--untracked-files=all"):
            raise RuntimeError(f"Working tree changed: {name}")
        for path, expected in file_hashes.items():
            if digest(repo / path) != expected:
                raise RuntimeError(f"Hash mismatch: {name}/{path}")
            checked += 1
    print(json.dumps({"repositories": len(hashes), "files_verified": checked, "result": "passed"}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    verify() if args.verify else inventory()
