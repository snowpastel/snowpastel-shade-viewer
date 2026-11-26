"""Fetch pinned sources, or verify existing checkouts, without building them."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def git(*args: str, capture: bool = False) -> str:
    result = subprocess.run(
        ["git", "-c", "core.hooksPath=NUL", "-c", "core.fsmonitor=false",
         "-c", "submodule.recurse=false", "-c", "maintenance.auto=false",
         "-c", "gc.auto=0", *args],
        check=True, text=True, encoding="utf-8", errors="replace",
        stdout=subprocess.PIPE if capture else None,
    )
    return result.stdout.strip() if capture else ""


def verify(target: Path, commit: str) -> None:
    if not (target / ".git").exists():
        raise RuntimeError(f"Not an existing Git checkout: {target}")
    actual = git("-C", str(target), "rev-parse", "HEAD", capture=True)
    if actual != commit:
        raise RuntimeError(f"HEAD mismatch at {target}: {actual}; expected {commit}")
    if git("-C", str(target), "status", "--porcelain=v1", "--untracked-files=all", capture=True):
        raise RuntimeError(f"Working tree has changes: {target}")


def obtain(item: dict, cache: Path | None) -> Path:
    name, commit = item["name"], item["commit"]
    if not re.fullmatch(r"[a-zA-Z0-9_.-]+", name) or not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("Invalid source name or commit in lock file")
    target = ROOT / "sources" / name
    if target.exists():
        verify(target, commit)
        return target

    target.parent.mkdir(parents=True, exist_ok=True)
    cached = cache / name if cache else None
    if cached is not None and (cached / ".git").exists():
        git("clone", "--no-hardlinks", "--no-checkout", "--no-recurse-submodules", str(cached), str(target))
        git("-C", str(target), "cat-file", "-e", f"{commit}^{{commit}}")
        git("-C", str(target), "remote", "set-url", "origin", item["url"])
    else:
        git("init", str(target))
        git("-C", str(target), "remote", "add", "origin", item["url"])
        if item.get("sparse_paths"):
            git("-C", str(target), "config", "remote.origin.promisor", "true")
            git("-C", str(target), "config", "remote.origin.partialclonefilter", "blob:none")
            git("-C", str(target), "fetch", "--depth", "1", "--filter=blob:none", "origin", commit)
        else:
            git("-C", str(target), "fetch", "--depth", "1", "origin", commit)

    if item.get("sparse_paths"):
        git("-C", str(target), "sparse-checkout", "set", "--no-cone", *item["sparse_paths"])
    git("-C", str(target), "checkout", "--detach", commit)
    verify(target, commit)
    git("-C", str(target), "fsck", "--full")
    return target


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--references", action="store_true", help="Include research-only shader and preset sources")
    parser.add_argument("--only", action="append", metavar="NAME", help="Select named source(s) instead of the default group")
    parser.add_argument("--verify", action="store_true", help="Read-only HEAD and working-tree verification; no fetch")
    parser.add_argument("--local-cache", type=Path, help="Directory containing previously acquired source checkouts")
    args = parser.parse_args()
    lock = json.loads((ROOT / "sources.lock.json").read_text(encoding="utf-8"))
    names = {s["name"] for s in lock["sources"]}
    if args.only and set(args.only) - names:
        parser.error("Unknown source name: " + ", ".join(sorted(set(args.only) - names)))
    selected = [s for s in lock["sources"] if (
        s["name"] in args.only if args.only else args.references or s["group"] == "baseline"
    )]
    result = []
    for item in selected:
        target = ROOT / "sources" / item["name"]
        if args.verify:
            verify(target, item["commit"])
        else:
            target = obtain(item, args.local_cache.resolve() if args.local_cache else None)
        result.append({"name": item["name"], "commit": item["commit"], "status": "verified"})
    print(json.dumps({"sources": result, "build_performed": False}, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (RuntimeError, ValueError, OSError, subprocess.CalledProcessError) as error:
        print(f"Source preparation failed: {error}", file=sys.stderr)
        raise SystemExit(1)
