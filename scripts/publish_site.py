#!/usr/bin/env python3
"""Stage Pages from a fresh branch tip; publish with optimistic fast-forward retry."""

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import build_site

STATE = "loc/data/loc_history_state.json"
DATA = "loc/data/loc_history.json"
MARKER = "pages-deployment.json"


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args], text=True).strip()


def current_main(repo, remote):
    return git(repo, "ls-remote", "--exit-code", remote, "refs/heads/main").split()[0]


def allowed(path):
    return path in {".nojekyll", "index.html", "bench/index.html", "loc/index.html", DATA} or (
        path.startswith("assets/") and ".." not in Path(path).parts
    )


def stage(repo, pages, target, enforce_history=True):
    """Generate and verify everything before changing the disposable Pages checkout."""
    for rel in (MARKER, DATA):
        path = pages / rel
        if enforce_history and path.exists():
            obj = json.loads(path.read_text())
            tip = obj["source_commit"] if rel == MARKER else obj["provenance"]["tip_commit"]
            if tip not in git(repo, "rev-list", "--first-parent", target).splitlines():
                raise RuntimeError(f"Refusing rollback or divergent Pages history: {tip}")
    before = (pages / "bench/data.js").read_bytes() if (pages / "bench/data.js").exists() else None
    with tempfile.TemporaryDirectory(prefix="lumice-generation-") as tmp:
        out = Path(tmp)
        state = out / STATE
        state.parent.mkdir(parents=True)
        if (pages / STATE).exists():
            shutil.copyfile(pages / STATE, state)
        subprocess.run([
            sys.executable, str(repo / "scripts/loc_history.py"), "build", "--repo", str(repo),
            "--rev", target, "--ref-label", "main", "--state", str(state), "--out", str(out / DATA),
            "--run-report", str(out / "loc-run.json"),
        ], check=True)
        subprocess.run([
            sys.executable, str(repo / "scripts/loc_history.py"), "verify", "--repo", str(repo),
            "--rev", target, "--state", str(state), "--web-data", str(out / DATA),
            "--json-out", str(out / "loc-verify.json"),
        ], check=True)
        build_site.build_site(repo_root=repo, out_dir=out, base_path="/Lumice/", loc_data=out / DATA)
        manifest = json.loads((out / "site-manifest.json").read_text())
        paths = {entry["path"] for entry in manifest["files"]}
        if not all(allowed(path) for path in paths):
            raise RuntimeError("Site manifest contains an unowned path")
        previous = pages / "site-manifest.json"
        if previous.exists():
            old = {entry["path"] for entry in json.loads(previous.read_text())["files"]}
            if not all(allowed(path) for path in old):
                raise RuntimeError("Previous site manifest contains an unowned path")
            for rel in old - paths:
                (pages / rel).unlink(missing_ok=True)
        for rel in paths | {"site-manifest.json", STATE}:
            dest = pages / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(out / rel, dest)
        (pages / MARKER).write_text(json.dumps({"schema_version": 1, "source_commit": target}, indent=2) + "\n")
        retired = pages / "headroom"
        if retired.is_dir() and not retired.is_symlink():
            shutil.rmtree(retired)
        elif retired.exists() or retired.is_symlink():
            retired.unlink()
        after = (pages / "bench/data.js").read_bytes() if (pages / "bench/data.js").exists() else None
        if before != after:
            raise RuntimeError("Benchmark history changed")
        print((out / "loc-run.json").read_text())
        print((out / "loc-verify.json").read_text())


def run(repo, remote, target, publish, out=None, attempts=4):
    target = git(repo, "rev-parse", f"{target}^{{commit}}")
    if git(repo, "rev-parse", "HEAD") != target:
        raise RuntimeError("Checkout must match target source revision")
    for attempt in range(attempts):
        if publish and current_main(repo, remote) != target:
            print("Superseded: remote main has moved; no publication")
            return
        git(repo, "fetch", "--no-tags", remote, "refs/heads/gh-pages")
        tip = git(repo, "rev-parse", "FETCH_HEAD")
        with tempfile.TemporaryDirectory(prefix="lumice-pages-") as tmp:
            pages = Path(tmp) / "pages"
            git(repo, "worktree", "add", "--detach", str(pages), tip)
            try:
                stage(repo, pages, target, enforce_history=publish)
                if out:
                    shutil.copytree(pages, out, ignore=shutil.ignore_patterns(".git"))
                if not publish:
                    print("Read-only verification complete; no commit or push")
                    return
                changed = subprocess.check_output(["git", "-C", str(pages), "status",
                                                   "--porcelain", "--untracked-files=all"], text=True)
                for line in changed.splitlines():
                    rel = line[3:]
                    if not (allowed(rel) or rel in {STATE, MARKER, "site-manifest.json"}
                            or rel == "headroom" or rel.startswith("headroom/")):
                        raise RuntimeError(f"Refusing to commit unowned change: {rel}")
                git(pages, "add", "--all")
                if not git(pages, "diff", "--cached", "--name-only"):
                    print("Pages already current")
                    return
                git(pages, "-c", "user.name=github-actions[bot]", "-c",
                    "user.email=41898282+github-actions[bot]@users.noreply.github.com",
                    "commit", "-m", f"Publish Lumice Pages from {target}")
                if current_main(repo, remote) != target:
                    print("Superseded during generation; no publication")
                    return
                result = subprocess.run(["git", "-C", str(repo), "push", remote,
                                         f"{git(pages, 'rev-parse', 'HEAD')}:refs/heads/gh-pages"])
                if result.returncode == 0:
                    print(f"Published source {target}")
                    return
                print(f"Push rejected (attempt {attempt + 1}); regenerating from fresh Pages tip")
            finally:
                git(repo, "worktree", "remove", "--force", str(pages))
    raise RuntimeError("Pages push retries exhausted; existing remote content preserved")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path("."))
    parser.add_argument("--remote", default="origin")
    parser.add_argument("--rev", default="HEAD")
    parser.add_argument("--publish", action="store_true", help="CI main pushes only")
    parser.add_argument("--out", type=Path, help="Copy verified preview to a new directory")
    args = parser.parse_args()
    run(args.repo.resolve(), args.remote, args.rev, args.publish, args.out)


if __name__ == "__main__":
    main()
