"""Unit tests for scripts/check_linear_pr_history.py and its CI wiring."""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

import yaml

REPO_ROOT = Path(__file__).resolve().parents[3]
SCRIPT = REPO_ROOT / "scripts" / "check_linear_pr_history.py"
WORKFLOW = REPO_ROOT / ".github" / "workflows" / "ci.yml"


def _git(repo: Path, *args: str) -> str:
    env = {**os.environ, "GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_SYSTEM": os.devnull}
    proc = subprocess.run(
        ["git", "-C", str(repo), *args],
        env=env,
        capture_output=True,
        text=True,
        check=True,
    )
    return proc.stdout.strip()


def _init_repo(tmp_path: Path) -> Path:
    repo = tmp_path / "repo"
    repo.mkdir()
    _git(repo, "init", "-b", "main")
    _git(repo, "config", "user.name", "Test")
    _git(repo, "config", "user.email", "test@example.com")
    (repo / "base.txt").write_text("base\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "initial")
    return repo


def _run_checker(repo: Path, base: str, head: str, base_ref: str = "main") -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--repo", str(repo), "--base", base, "--head", head, "--base-ref", base_ref],
        capture_output=True,
        text=True,
        check=False,
    )


def test_linear_pr_branch_passes(tmp_path):
    repo = _init_repo(tmp_path)
    base = _git(repo, "rev-parse", "main")
    _git(repo, "checkout", "-b", "feat/linear")
    (repo / "a.txt").write_text("a\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "commit 1")
    (repo / "b.txt").write_text("b\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "commit 2")
    head = _git(repo, "rev-parse", "HEAD")

    res = _run_checker(repo, base, head)
    assert res.returncode == 0, res.stderr
    assert "0 merge commit(s)" in res.stdout


def test_linear_pr_branch_behind_advanced_main_passes(tmp_path):
    repo = _init_repo(tmp_path)
    _git(repo, "checkout", "-b", "feat/behind")
    (repo / "feat.txt").write_text("feat\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "feature work")
    head = _git(repo, "rev-parse", "HEAD")

    _git(repo, "checkout", "main")
    (repo / "main2.txt").write_text("main2\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "main advances")
    base = _git(repo, "rev-parse", "main")

    res = _run_checker(repo, base, head)
    assert res.returncode == 0, res.stderr


def test_back_merge_from_main_fails_with_rebase_guidance(tmp_path):
    repo = _init_repo(tmp_path)
    _git(repo, "checkout", "-b", "feat/backmerge")
    (repo / "feat.txt").write_text("feat\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "feature work")

    _git(repo, "checkout", "main")
    (repo / "main2.txt").write_text("main2\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "main advances")
    base = _git(repo, "rev-parse", "main")

    _git(repo, "checkout", "feat/backmerge")
    _git(repo, "merge", "--no-ff", "--no-verify", "-m", "Merge branch 'main' into feat/backmerge", "main")
    merge_sha = _git(repo, "rev-parse", "HEAD")

    # Even if another linear commit follows the back-merge, it must still fail.
    (repo / "after.txt").write_text("after\n", encoding="utf-8")
    _git(repo, "add", ".")
    _git(repo, "commit", "-m", "followup")
    head = _git(repo, "rev-parse", "HEAD")

    res = _run_checker(repo, base, head, base_ref="main")
    assert res.returncode == 1
    assert merge_sha[:12] in res.stderr
    assert "Merge branch 'main' into feat/backmerge" in res.stderr
    assert "git fetch origin main && git rebase origin/main && git push --force-with-lease" in res.stderr
    assert "gh pr update-branch --rebase" in res.stderr


def test_invalid_ref_fails_closed(tmp_path):
    repo = _init_repo(tmp_path)
    res = _run_checker(repo, "deadbeef" * 5, "HEAD")
    assert res.returncode == 1
    assert "ERROR" in res.stderr


def test_ci_new_refs_job_wires_linear_pr_history_gate():
    wf = yaml.load(WORKFLOW.read_text(encoding="utf-8"), Loader=yaml.BaseLoader)
    steps = wf["jobs"]["new-refs"]["steps"]
    matches = [s for s in steps if "check_linear_pr_history.py" in s.get("run", "")]
    assert len(matches) == 1
    run_cmd = matches[0]["run"]
    assert "github.event.pull_request.base.sha" in run_cmd
    assert "github.event.pull_request.head.sha" in run_cmd
    assert "github.event.pull_request.base.ref" in run_cmd
