"""Exercise the real Pages transaction against disposable Git remotes."""

import json
from pathlib import Path
import shutil
import subprocess
import sys

import pytest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
import publish_site as publisher


def git(repo, *args):
    return publisher.git(repo, *args)


def commit(repo, message):
    git(repo, "add", "--all")
    git(repo, "-c", "user.name=Fixture", "-c", "user.email=fixture@example.com",
        "commit", "-m", message)
    return git(repo, "rev-parse", "HEAD")


@pytest.fixture
def world(tmp_path):
    source = tmp_path / "source"
    source.mkdir()
    git(source, "init", "-b", "main")
    for directory in ("site", "scripts"):
        shutil.copytree(ROOT / directory, source / directory, ignore=shutil.ignore_patterns("__pycache__"))
    for rel in {src for src, _ in publisher.build_site.STAGED_MEDIA}:
        dest = source / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / rel, dest)
    (source / "hello.cpp").write_text("int main() {}\n")
    (source / ".gitignore").write_text("__pycache__/\n")
    commit(source, "Source")
    remote = tmp_path / "remote.git"
    subprocess.run(["git", "clone", "--bare", str(source), str(remote)], check=True)
    git(source, "remote", "add", "origin", str(remote))
    pages = tmp_path / "writer"
    subprocess.run(["git", "clone", str(remote), str(pages)], check=True)
    git(pages, "checkout", "--orphan", "gh-pages")
    git(pages, "rm", "-rf", ".")
    history = "window.BENCHMARK_DATA = " + json.dumps({"entries": {
        name: [{"date": 1, "benches": [{"name": "macOS ARM64", "unit": "rays/sec", "value": 100}]}]
        for name in ("Single-worker Throughput", "Multi-worker Throughput",
                     "Parallel Efficiency", "Metal GPU Throughput")
    }}) + ";\n"
    for rel, content in {"bench/data.js": history,
                         "headroom/data.js": "retired", "unrelated.txt": "preserve"}.items():
        path = pages / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)
    commit(pages, "Legacy Pages")
    git(pages, "push", "origin", "gh-pages")
    return source, remote, pages


def sync(pages):
    git(pages, "pull", "--ff-only", "origin", "gh-pages")


def test_publish_transactions(world, monkeypatch, tmp_path):
    source, remote, pages = world
    original = (pages / "bench/data.js").read_bytes()
    publisher.run(source, "origin", "HEAD", True)
    sync(pages)
    assert not (pages / "headroom").exists()
    assert (pages / "unrelated.txt").read_text() == "preserve"
    assert (pages / "bench/data.js").read_bytes() == original
    for rel in ("index.html", "bench/index.html", "loc/index.html"):
        assert (pages / rel).is_file()
    old_source = git(source, "rev-parse", "HEAD")
    # Several missed first-parent pushes, then an append racing the site push.
    for i in range(2):
        (source / "hello.cpp").write_text(f"int value = {i};\n")
        commit(source, f"Update {i}")
    git(source, "push", "origin", "main")
    original_run = publisher.subprocess.run
    raced = False

    def race(args, **kwargs):
        nonlocal raced
        if "push" in args and not raced:
            raced = True
            (pages / "bench/data.js").write_bytes(original + b"// benchmark-action append\n")
            commit(pages, "Concurrent benchmark append")
            git(pages, "push", "origin", "gh-pages")
        return original_run(args, **kwargs)

    monkeypatch.setattr(publisher.subprocess, "run", race)
    publisher.run(source, "origin", "HEAD", True)
    sync(pages)
    assert raced
    assert (pages / "bench/data.js").read_bytes() == original + b"// benchmark-action append\n"
    state = json.loads((pages / publisher.STATE).read_text())
    assert state["commit_count"] == 3
    assert state["tip_commit"] == git(source, "rev-parse", "HEAD")
    # A benchmark writer continues appending after the site write.
    (pages / "bench/data.js").write_bytes(original + b"// next benchmark append\n")
    commit(pages, "Continued benchmark append")
    git(pages, "push", "origin", "gh-pages")
    tip = git(pages, "rev-parse", "HEAD")
    publisher.run(source, "origin", "HEAD", True)
    assert git(remote, "rev-parse", "gh-pages") == tip
    # Superseded source cannot publish, even before a newer site is published.
    git(source, "checkout", "--detach", old_source)
    publisher.run(source, "origin", "HEAD", True)
    assert git(remote, "rev-parse", "gh-pages") == tip
    # Verification never writes, even for a PR based on an older main.
    publisher.run(source, "origin", "HEAD", False, tmp_path / "preview")
    assert git(remote, "rev-parse", "gh-pages") == tip
    git(source, "checkout", "main")
    (source / "hello.cpp").write_text("int newer;\n")
    commit(source, "New source")
    git(source, "push", "origin", "main")
    # Generation failure cannot truncate existing state or public data.
    (source / "site/pages/home.html").unlink()
    with pytest.raises(publisher.build_site.SiteBuildError):
        publisher.run(source, "origin", "HEAD", True)
    assert git(remote, "rev-parse", "gh-pages") == tip
    assert not git(source, "worktree", "list").count("lumice-pages-")


def test_refuse_newer_or_divergent_history(world):
    source, _, pages = world
    (pages / publisher.MARKER).write_text(json.dumps({"source_commit": "0" * 40}))
    with pytest.raises(RuntimeError, match="rollback or divergent"):
        publisher.stage(source, pages, git(source, "rev-parse", "HEAD"))


def test_missing_bench_and_superseded_during_generation(world, monkeypatch):
    source, remote, pages = world
    (pages / "bench/data.js").unlink()
    commit(pages, "No benchmarks available")
    git(pages, "push", "origin", "gh-pages")
    publisher.run(source, "origin", "HEAD", True)
    sync(pages)
    assert not (pages / "bench/data.js").exists()
    before = git(remote, "rev-parse", "gh-pages")
    (source / "hello.cpp").write_text("int pending_publication;\n")
    commit(source, "Pending publication")
    git(source, "push", "origin", "main")
    original_stage = publisher.stage

    def advance(*args, **kwargs):
        original_stage(*args, **kwargs)
        (source / "hello.cpp").write_text("int arrived_during_generation;\n")
        commit(source, "New main during generation")
        git(source, "push", "origin", "main")

    monkeypatch.setattr(publisher, "stage", advance)
    publisher.run(source, "origin", "HEAD", True)
    assert git(remote, "rev-parse", "gh-pages") == before


def test_concurrent_newer_publisher_wins(world, monkeypatch):
    source, remote, pages = world
    original_run = publisher.subprocess.run
    raced = False
    newest = None

    def newer_publisher(args, **kwargs):
        nonlocal raced, newest
        if "push" in args and not raced:
            raced = True
            (source / "hello.cpp").write_text("int newest;\n")
            newest = commit(source, "Newer main publication")
            git(source, "push", "origin", "main")
            publisher.run(source, "origin", "HEAD", True)
        return original_run(args, **kwargs)

    monkeypatch.setattr(publisher.subprocess, "run", newer_publisher)
    publisher.run(source, "origin", "HEAD", True)
    sync(pages)
    assert raced
    assert json.loads((pages / publisher.MARKER).read_text())["source_commit"] == newest
    assert json.loads((pages / publisher.DATA).read_text())["provenance"]["tip_commit"] == newest
