# Contributing to Lumice

Thank you for your interest in contributing to Lumice! This guide covers the development workflow and conventions used in this project.

## Development Setup

### Prerequisites

- C++17 compiler (GCC 13+, Clang 15+, Apple Clang 15+, or MSVC 2022)
- CMake 3.14+
- Ninja build system
- Python 3.12 for tests/CI alignment (`.python-version`); dependencies are pinned in
  [`test/requirements-e2e.txt`](test/requirements-e2e.txt). Create the dedicated test environment once:

  ```bash
  python3.12 -m venv ~/venvs/lumice && ~/venvs/lumice/bin/python -m pip install -r test/requirements-e2e.txt
  source ~/venvs/lumice/bin/activate
  ```

  Reuse this environment while the lock is unchanged. Lock upgrades are deliberate:
  resolve in a fresh venv, rerun the full test suite, and require green CI before accepting them.
  This environment is only for tests/CI alignment; tools such as `scripts/version.py`
  retain their Python 3.9+ minimum.

### Building

```bash
./scripts/build.sh -j release             # Parallel release build
./scripts/build.sh -gj release            # Build GUI product (no tests)
./scripts/test.sh quick                   # Build + run correctness tests
./scripts/build.sh -k release             # Clean rebuild (preserves dependency cache)
```

Build output: `build/cmake_install/<flavor>/` (install tree), `build/cmake_build/<flavor>/` (CMake
build tree), where `<flavor>` is `shared` with `-s` and `static` without it

### Git hooks (recommended, one-time)

```bash
./scripts/install-hooks.sh    # pre-commit checks + pre-merge-commit guard
```

This mirrors the CI `policy` + `format-check` jobs locally so failures surface
before you push. It installs fixed `pre-commit` and `pre-merge-commit` delegators,
each running the invoking checkout's live script, and leaves git-lfs hooks intact.
The existing main-worktree commit guard remains in place. Local merge commits
into `main` and every `release/*` branch are refused in every checkout: these
branches advance only through a pull request merged on GitHub after its CI instead
(`gh pr merge`, or the engine's PR + CI delivery). The predicate checks HEAD's
symbolic ref: exactly `refs/heads/main` or a `refs/heads/release/` prefix.
Merge-mode `git pull` is refused too; `pre-commit` blocks completing an in-progress
merge, including after refusal or `--no-commit`. Use `git merge --abort` to discard
that state. Fast forwards (`git pull --ff-only`) and merges into other branches
are unaffected. The rule is in `AGENTS.md`, "Collaboration Constraints".
Only git's own `--no-verify` bypasses these gates; no custom switch exists.
Missing checkout scripts or python3 report skipped guards on stderr. Rerun the
installer to deploy updates; merging alone does not reinstall hooks. The CI jobs
are authoritative regardless of whether hooks are installed.

### Running Tests

```bash
./scripts/test.sh quick                   # Build + run correctness tests (GUI needs a display)
./scripts/test.sh full                    # Also run GUI real-timing (local best-effort)
pytest -v                                 # E2E tests, fast subset — pinned by pyproject.toml
                                           # addopts, matches CI (requires Pillow)
```

See `AGENTS.md`'s "Testing and Platform Notes" for the test-scope table (which one to run
when) and `test/AGENTS.md` for the test tree's operating rules (placement gates, isolation,
shared libraries, reference regeneration).

## Branch Naming

| Prefix | Purpose | Example |
|--------|---------|---------|
| `feature/` | New features | `feature/multi-crystal` |
| `bugfix/` | Bug fixes | `bugfix/asin-nan` |
| `release/` | Release preparation | `release/v4.1.0` |
| `refactor/` | Code refactoring | `refactor/config-parser` |

Use lowercase with hyphens. Keep branch names short and descriptive.

## Development Workflow

1. **Create a branch** from `main` using the naming conventions above
2. **Make changes** — keep commits focused and atomic
3. **Run tests locally** — at minimum `./scripts/test.sh quick`
4. **Format code** — run `./scripts/format.sh` before committing
5. **Pass policy checks** — `python3 scripts/check_policies.py` (env-knob centralization, GUI/Presenter API boundary, layer order, using-namespace); installing the hook in step above runs this automatically
6. **Open a pull request** — fill in the PR template (summary, test plan, checklist)
7. **CI checks** — ensure all checks pass (policy, format-check, build, tests)
8. **Merge** — squash or rebase merge to keep history clean

### Commit Messages

Follow the conventional commit format:

```
<type>(<scope>): <subject>
```

- **type**: `feat`, `fix`, `refactor`, `docs`, `test`, `chore`
- **scope**: module name (e.g., `core`, `cli`, `gui`, `config`) or task name
- **subject**: concise description, under 50 characters

## Code Style

- **C++**: Google C++ Style, enforced by `.clang-format` and `.clang-tidy`
- **Editor settings**: `.editorconfig` — 2-space indent, UTF-8, LF line endings
- **Formatting**: Run `./scripts/format.sh` to format all C++ source files

See `CLAUDE.md` for detailed naming conventions and coding guidelines.

## Release Process

A release is its own **Tasuke Goal** — not a commit made directly on `main`. Tasuke runs a goal
in an isolated worktree on its own branch, and manages its review and merge; the release gets
that same treatment. The version's `CHANGELOG.md` section is written in that goal, in one batch,
from a mechanical enumeration of every PR merged since the previous tag — never from memory, and
not accumulated PR by PR beforehand (`CHANGELOG.md`'s own "Maintaining this file" rule says why).
The tag is the owner's to create, on the commit validated by the pre-tag dry run below.

1. **Version number**: the owner decides `X.Y.Z`. Semver is read against what a *user* can
   perceive — CLI, GUI, config files, produced images and files. The C API is part of the
   product only insofar as it ships as a library; while it does not, a C API break alone does
   not force a major bump, though it still earns a `⚠️ Breaking Changes` entry.
   That perception surface shows the number itself: the GUI title bar, `Lumice --version`, both
   binaries' first log line and a saved `.lmc`'s `app_version` field all print the one string
   `LUMICE_GetVersionString()` returns, generated from `CMakeLists.txt`'s `project(VERSION)` —
   the same line `scripts/version.py set` writes. A build that is not a tagged release carries a
   `-dev` suffix (`LUMICE_RELEASE_BUILD` is `OFF` unless `release.yml` sets it), so a locally
   built binary never passes for `X.Y.Z`.
2. **Submit the release goal**: submit a Tasuke Goal titled `Cut release X.Y.Z`; the engine
   gives it the isolated worktree and branch. Rigor and delivery policy are the owner's call,
   set per release; when cutting from a release branch, name that branch as the goal's base
   (see "Releasing from a release branch" below).
3. **Enumerate, then decide per PR**: run the three commands under "Sourcing" in `CHANGELOG.md`
   (merge commits, first-parent non-merges, and the API-version diff — with the branch the
   release is being cut from in place of the tag that does not exist yet). For every PR in the
   output, record in the goal ledger's progress notes a **per-PR disposition**: entry written
   (and under which heading — the
   artifact section plus its `Added` / `Changed` / `Fixed` prefix, or `Breaking Changes`; the
   grouping rule is in `CHANGELOG.md`), or no entry plus one sentence of why. The table is
   the audit trail that the section is complete; it stays in the goal ledger, not in the changelog.

   Then run `python scripts/version.py growth` and record its output line plus a one-sentence
   disposition in the goal ledger's progress notes. The 20:1 insert:delete threshold is a *review*
   trigger, not a gate: above it, the disposition must name where the growth went (capability,
   tests, data assets) and whether a subtraction candidate exists. When a one-off reclassification
   flattens or inflates the ratio (a Git LFS conversion rewriting tens of thousands of fixture
   lines into pointers is the recorded case), the disposition must also state the ratio with that
   change excluded — the next release must not read this window's raw number as its baseline.
4. **Write the section and set the version**: add `## [X.Y.Z] - <UTC date>` at the top of the
   version list in `CHANGELOG.md`, with its entries under the file's headings, then
   `python scripts/version.py set X.Y.Z` — it bumps `CMakeLists.txt`, checks that the dated
   section exists and holds at least one bullet (`--allow-empty-changelog` is the escape hatch
   for a release with genuinely no user-perceptible change), and adds the version's link
   definition. Both files are computed and validated before either is written.
   Then `python scripts/version.py check --tag vX.Y.Z` must exit 0 — pass `--tag` explicitly:
   without it the check compares against the *previous* tag, which no longer matches — and
   read `python scripts/version.py extract-notes X.Y.Z` end to end: that output is the release
   page's body verbatim, so how it reads is how the release page reads.
5. **PR → CI → merge**: the engine pushes the goal branch and opens the PR per the goal's
   delivery policy; the last commit is the cut (`chore(release): cut X.Y.Z` — the standing
   prefix convention), on top of the changelog backfill. Merge as usual.
6. **Pre-tag dry run**: as soon as the release PR merges, dispatch
   `gh workflow run release.yml --ref main` — it runs on `main`'s tip at that moment.
   PR CI does not build the four platform packages, run their packaging checks (Windows
   DLL imports, Linux NEEDED libraries, and packaged engine export surfaces), or perform
   macOS signing and notarization (when signing secrets are configured). Without this gate,
   a packaging defect first appears at the tag-triggered release, not at the PR.
   The dispatch publishes nothing: `prepare` sets `is_release=false`; the tag-only
   version check and `release` job are skipped. Builds and packaging checks still run, and
   packages are uploaded as workflow artifacts kept for 7 days.
   Wait for `gh run view <run-id> --json status,conclusion` to report `completed` and
   `success` before tagging. Record the run's head commit with
   `gh run view <run-id> --json headSha`: that is the commit the tag must name, even if
   `main` has moved on. A later commit needing no changelog entry (a development-tooling
   fix, for example) does not invalidate this evidence and need not be in the release.
7. **Tag** (owner): `git tag vX.Y.Z <validated-head-sha>`, then `git push origin vX.Y.Z`.
   The release workflow (`.github/workflows/release.yml`) triggers on the `v*` tag push, runs
   the same `check --tag` before building — a `CMakeLists.txt` / `CHANGELOG.md` mismatch blocks
   the release — and uses `extract-notes` for the release page body.

There is one shape of release, not two: every version is cut together with its backfilled
section — on `main` in the default flow, on the `release/X.Y.Z` branch in a release-branch
cut (below) — so a "cut only" commit with the notes written some other time does not occur.

### Releasing from a release branch

The default is what the numbered steps above describe: the tag is cut from `main`. The one
exception is a **release branch** — used when, and only when, the fixes that must ship
cannot ride along with a `main` release (typically because a large feature is mid-flight
there and must not gate them). This subsection is the single authority for that policy.

1. **Branch, then land fixes there**: cut a one-off `release/X.Y.Z` branch from the previous
   release's point — the previous tag, or a chosen commit past it toward `main`'s tip. Fixes
   land on the branch: each fix goal's worktree branches off `release/X.Y.Z`, and its PR targets
   it, not `main`.
2. **Cut as usual, against the branch**: the release goal runs the numbered steps above with
   `release/X.Y.Z` in place of `main` for the PR target and dry-run dispatch ref; the owner's
   tag names the dry run's head commit. The changelog enumeration baseline is the release branch
   (`v<prev_tag>..release/X.Y.Z`), not `main`: PRs below the branch point are outside the
   window even if `main` has since merged them, and PRs on the branch are inside it even if
   `main` has not.
3. **Keep the release branch; return its fixes by cherry-pick**: the release line
   never merges back into `main`. After the tag, each fix that shipped on `release/X.Y.Z`
   returns to the main line with its side-branch structure preserved: every original fix
   branch (one PR's commit set) is cherry-picked onto its own `port/<name>` branch cut fresh
   from `origin/main`; conflict resolutions keep the minimal consensus of both sides' intent
   (the fix as shipped on the branch vs. what `main` has grown since the branch point); each
   port opens its own PR into `main`, passes CI, and the ports merge serially. The shape is
   not stylistic: `main` is branch-protected, so a direct push cannot carry the fixes across,
   and per-PR ports are what let CI judge each carried change on `main`'s current base. The
   version's `CHANGELOG.md` section returns the same way, as its own port. Keep
   `release/X.Y.Z` after its tag and after the ports have landed, alongside the tag anchoring
   the version. Only the fixes', the ports', and the release goal's own PR branches die with
   their PR merges; the release branch stays.

While a release branch is active, `main` receives no release and the branch receives merges
only; it is an escape hatch for one version, not a parallel track.

The release produces platform-specific packages:
- **Linux x64**: `.tar.gz` with one CLI and one GUI executable (`Lumice`, `LumiceGUI`) plus two
  internal engine shared libraries under `lib/` (`lib/liblumice.so` baseline,
  `lib/glibc-hwcaps/x86-64-v4/liblumice.so` for AVX-512). No application code chooses between
  them: glibc's own dynamic-linker hwcaps mechanism (glibc ≥ 2.33) picks the `x86-64-v4` copy when
  the running CPU and glibc both qualify, and falls back to the baseline copy otherwise. The
  engine library is an internal implementation detail — its ABI changes freely between versions,
  it is not a supported interface, and its C API headers (`src/include/lumice_*.h`) do not ship with it — see
  `doc/testing/performance-testing.md`, "A local build is not the shipped binary"
- **Linux ARM64**: `.tar.gz` with CLI executable (excludes GUI due to runner GPU limitations)
- **macOS ARM64**: `.tar.gz` with CLI executable and `LumiceGUI.app` bundle
- **Windows x64**: `.zip` with one CLI and one GUI executable (`Lumice.exe`, `LumiceGUI.exe`) plus
  two internal engine DLLs (`lumice-engine.baseline.dll` built by MSVC cl.exe,
  `lumice-engine.x86-64-v3.dll` built by clang-cl). Each shell probes CPUID at startup and
  delay-loads the matching DLL from its own executable directory by absolute path (never PATH or
  cwd), overridable with `--isa=baseline|x86-64-v3` for testing; same internal-implementation
  status as the Linux engine library above — see the same doc section

The release page's body is that version's `CHANGELOG.md` section; GitHub's auto-generated pull-request list follows it as an appendix.

### Before tagging

Both gates must pass before creating a tag:
- Run `python scripts/version.py check --tag vX.Y.Z` locally to verify version and changelog
  consistency. The CI check is a safety net, not a substitute for local verification.
- The pre-tag release dry run above must conclude `success`; tag its validated head commit.
