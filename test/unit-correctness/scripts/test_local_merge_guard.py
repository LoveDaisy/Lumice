"""Local merge gates exercised through real Git, never the delivery repository."""
from __future__ import annotations

import shutil
from pathlib import Path

import pytest

from test_install_hooks import git, install, run, sandbox  # noqa: F401


SOURCE = Path(__file__).resolve().parents[3]


@pytest.fixture
def guarded(sandbox):
    seed, _, env, _ = sandbox
    for name in ("pre-commit", "pre-merge-commit", "worktree-guard.py"):
        shutil.copyfile(SOURCE / "scripts/hooks" / name, seed / "scripts/hooks" / name)
    # Isolate unrelated policy checks, not the production hook or guard under test.
    for name in ("check_policies", "check_new_refs", "check_new_gui_tests",
                 "check_loop_fatal_asserts", "check_new_test_tus", "check_bare_imgui",
                 "check_near_far_macros"):
        (seed / f"scripts/{name}.py").write_text("raise SystemExit(0)\n", encoding="utf-8")
    git(seed, env, "add", ".")
    git(seed, env, "commit", "-qm", "production hooks")
    repo = seed.parent / "scratch clone"
    git(seed, env, "clone", "-q", "--no-local", str(seed), str(repo))
    linked = seed.parent / "guarded linked"
    git(repo, env, "worktree", "add", "-qb", "topic", str(linked))
    hooks = repo / ".git/hooks"
    install(repo, env, hooks)
    return repo, linked, env


def advance(repo, env, name="feature"):
    destination = git(repo, env, "symbolic-ref", "--short", "HEAD")
    git(repo, env, "checkout", "-qb", name)
    (repo / f"{name}.txt").write_text(name, encoding="utf-8")
    git(repo, env, "add", ".")
    git(repo, env, "commit", "-qm", name)
    git(repo, env, "checkout", "-q", destination)


def refused(result, destination="main"):
    assert result.returncode != 0
    for text in (f"refusing a local merge into {destination}", "main and release/*", "AGENTS.md", "Collaboration Constraints",
                 "git merge --abort", "GitHub after its CI", "--no-verify"):
        assert text in result.stderr


@pytest.mark.parametrize("destination", ["main", "release/5.0.1"])
def test_merge_refusal_completion_abort_escape_and_ff_pull(guarded, destination):
    repo, _, env = guarded
    if destination != "main":
        git(repo, env, "checkout", "-qb", destination)
    advance(repo, env)
    before = git(repo, env, "rev-parse", "HEAD")
    refused(run(repo, env, "git", "merge", "--no-ff", "feature", check=False), destination)
    assert git(repo, env, "rev-parse", "HEAD") == before
    assert (repo / ".git/MERGE_HEAD").is_file()
    refused(run(repo, env, "git", "commit", "--no-edit", check=False), destination)
    assert git(repo, env, "rev-parse", "HEAD") == before
    git(repo, env, "merge", "--abort")
    assert not git(repo, env, "status", "--porcelain")
    git(repo, env, "merge", "--no-ff", "--no-verify", "feature")
    parents = git(repo, env, "rev-list", "--parents", "-n", "1", "HEAD").split()
    assert len(parents) == 3 and parents[1] == before and parents[0] != before
    # A remote branch ahead of main, without any local merge into the remote main.
    advance(repo, env, "remote-tip")
    git(repo, env, "push", "-q", "origin", "remote-tip")
    result = run(repo, env, "git", "pull", "--ff-only", "origin", "remote-tip")
    assert "worktree-guard" not in result.stderr
    assert git(repo, env, "rev-parse", "HEAD") == git(repo, env, "rev-parse", "remote-tip")


@pytest.mark.parametrize("destination", ["main", "release/5.0.1"])
def test_pull_merge_mode_and_no_commit_completion_are_refused(guarded, destination):
    repo, _, env = guarded
    if destination != "main":
        git(repo, env, "checkout", "-qb", destination)
    advance(repo, env)
    git(repo, env, "push", "-q", "origin", "feature")
    before = git(repo, env, "rev-parse", "HEAD")
    refused(run(repo, env, "git", "pull", "--no-rebase", "--no-ff", "origin", "feature", check=False), destination)
    assert git(repo, env, "rev-parse", "HEAD") == before
    git(repo, env, "merge", "--abort")
    git(repo, env, "merge", "--no-ff", "--no-commit", "feature")
    refused(run(repo, env, "git", "commit", "--no-edit", check=False), destination)
    # The commit-side escape is Git's own too.
    git(repo, env, "commit", "--no-edit", "--no-verify")
    assert len(git(repo, env, "rev-list", "--parents", "-n", "1", "HEAD").split()) == 3


def refused_back_merge(result, branch):
    assert result.returncode != 0
    for text in (f"refusing a local merge commit on {branch}", "rebase", "AGENTS.md", "Collaboration Constraints",
                 "git merge --abort", "git fetch origin main && git rebase origin/main", "--no-verify"):
        assert text in result.stderr


def test_linked_topic_back_merge_and_linked_main_are_both_refused(guarded):
    repo, linked, env = guarded
    advance(repo, env)
    git(repo, env, "merge", "--ff-only", "feature")
    git(linked, env, "commit", "--allow-empty", "-qm", "diverge")
    before = git(linked, env, "rev-parse", "HEAD")
    refused_back_merge(run(linked, env, "git", "merge", "--no-edit", "main", check=False), "topic")
    assert git(linked, env, "rev-parse", "HEAD") == before
    assert (linked / git(linked, env, "rev-parse", "--git-path", "MERGE_HEAD")).is_file()
    refused_back_merge(run(linked, env, "git", "commit", "--no-edit", check=False), "topic")
    git(linked, env, "merge", "--abort")
    # Rebase succeeds cleanly without triggering the merge guard.
    rebase_res = run(linked, env, "git", "rebase", "main")
    assert "worktree-guard" not in rebase_res.stderr
    assert len(git(linked, env, "rev-list", "--parents", "-n", "1", "HEAD").split()) == 2
    # Explicit --no-verify remains the escape hatch on feature branches.
    git(repo, env, "checkout", "-qb", "feature-target")
    git(linked, env, "checkout", "-q", "main")
    refused(run(linked, env, "git", "merge", "--no-ff", "topic", check=False))
    refused(run(linked, env, "git", "commit", "--no-edit", check=False))
    git(linked, env, "merge", "--abort")
    refused_back_merge(run(repo, env, "git", "merge", "--no-ff", "--no-edit", "topic", check=False), "feature-target")
    git(repo, env, "merge", "--abort")
    git(repo, env, "merge", "--no-ff", "--no-verify", "--no-edit", "topic")
    assert len(git(repo, env, "rev-list", "--parents", "-n", "1", "HEAD").split()) == 3


@pytest.mark.parametrize("destination", ["main", "release/5.0.1"])
def test_direct_merge_entry_and_existing_main_worktree_commit_gate(guarded, destination):
    repo, linked, env = guarded
    if destination != "main":
        git(repo, env, "checkout", "-qb", destination)
    refused(run(repo, env, "python3", "scripts/hooks/worktree-guard.py", "pre-merge-commit", check=False), destination)
    refused_back_merge(run(linked, env, "python3", "scripts/hooks/worktree-guard.py", "pre-merge-commit", check=False), "topic")
    (repo / "test").mkdir()
    (repo / "test/example.txt").write_text("guarded", encoding="utf-8")
    git(repo, env, "add", ".")
    result = run(repo, env, "git", "commit", "-qm", "blocked", check=False)
    assert result.returncode != 0 and "MAIN worktree" in result.stderr


@pytest.mark.parametrize("destination", ["mainline", "release", "release-candidate/5.0.1"])
def test_non_protected_branches_refuse_back_merges_with_rebase_hint(guarded, destination):
    repo, _, env = guarded
    git(repo, env, "checkout", "-qb", destination)
    advance(repo, env)
    refused_back_merge(run(repo, env, "git", "merge", "--no-ff", "--no-edit", "feature", check=False), destination)
    git(repo, env, "merge", "--abort")
    # Fast-forward merges remain allowed without triggering the hook.
    ff = run(repo, env, "git", "merge", "--ff-only", "feature")
    assert "worktree-guard" not in ff.stderr


@pytest.mark.parametrize("hook", ["pre-commit", "pre-merge-commit"])
@pytest.mark.parametrize("missing", ["script", "python3"])
def test_missing_merge_guard_prerequisites_skip_loudly(guarded, hook, missing):
    repo, _, env = guarded
    if missing == "script":
        (repo / "scripts/hooks/worktree-guard.py").unlink()
    else:
        # PATH containing Git (and the grep used by pre-commit), but no Python.
        tools = repo.parent / "tools"
        tools.mkdir()
        for name in ("git", "grep"):
            (tools / name).symlink_to(shutil.which(name))
        env = dict(env, PATH=str(tools))
    result = run(repo, env, "/bin/sh", f"scripts/hooks/{hook}")
    assert "skipped" in result.stderr
    assert ("not in this checkout" if missing == "script" else "python3 not found") in result.stderr
