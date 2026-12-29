#!/usr/bin/env python3
"""CI gate: refuse merge commits inside a PR branch (base..head).

Lumice keeps every PR branch strictly linear on top of its target branch
(`main` or `release/*`) so merging on GitHub produces a single clean bubble.
Combined with GitHub's "Require branches to be up to date before merging",
forbidding merge commits in `base..head` mechanically guarantees that every
merged PR was rebased rather than back-merged (`Merge branch 'main' into ...`).

Usage:
    python3 scripts/check_linear_pr_history.py --base <base_sha> --head <head_sha> [--base-ref <name>]
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent


def find_merge_commits(repo: Path, base: str, head: str) -> list[tuple[str, str]]:
    """Return [(sha, subject), ...] for every merge commit in base..head."""
    proc = subprocess.run(
        ["git", "-C", str(repo), "rev-list", "--merges", "--format=%H\t%s", f"{base}..{head}"],
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        err = proc.stderr.strip() or f"exit {proc.returncode}"
        raise RuntimeError(f"git rev-list failed for {base}..{head}: {err}")
    commits: list[tuple[str, str]] = []
    for line in proc.stdout.splitlines():
        if line.startswith("commit "):
            continue
        if "\t" in line:
            sha, subject = line.split("\t", 1)
            commits.append((sha, subject))
    return commits


def check_linear_history(repo: Path, base: str, head: str, base_ref: str = "main") -> tuple[int, str]:
    try:
        merges = find_merge_commits(repo, base, head)
    except RuntimeError as exc:
        return 1, f"Linear PR history check ERROR: {exc}\n"
    if not merges:
        return 0, f"Linear PR history check passed (0 merge commit(s) in {base[:12]}..{head[:12]}).\n"
    listed = "\n".join(f"  {sha[:12]} {subject}" for sha, subject in merges)
    msg = (
        f"Linear PR history check FAILED: found {len(merges)} merge commit(s) in {base[:12]}..{head[:12]}:\n"
        f"{listed}\n"
        "\n"
        f"PR branches in this repository must stay strictly linear (rebased onto {base_ref}, never back-merged).\n"
        f"Do NOT run bare `gh pr update-branch` or `git merge {base_ref}` on a PR branch.\n"
        "To fix locally:\n"
        f"  git fetch origin {base_ref} && git rebase origin/{base_ref} && git push --force-with-lease\n"
        "When updating a clean PR branch via GitHub CLI, always pass `--rebase`:\n"
        "  gh pr update-branch --rebase <PR>\n"
    )
    return 1, msg


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--base", required=True, help="PR base commit SHA")
    parser.add_argument("--head", required=True, help="PR head commit SHA (not the synthetic merge commit)")
    parser.add_argument("--base-ref", default="main", help="Target branch name for remediation hints")
    parser.add_argument("--repo", type=Path, default=REPO_ROOT, help="Git repository path")
    args = parser.parse_args(argv)
    rc, output = check_linear_history(args.repo, args.base, args.head, args.base_ref)
    stream = sys.stdout if rc == 0 else sys.stderr
    stream.write(output)
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
