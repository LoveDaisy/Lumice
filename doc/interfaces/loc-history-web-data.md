# LOC History Tooling and Web-Data Interface

`scripts/loc_history.py` computes line-of-code (LOC) history across the
first-parent ancestry of a Git revision using only Python's standard library
and Git. It maintains a pure-JSON incremental state file for fast continuation
in fresh checkouts and emits a deterministic web-data JSON payload for
downstream static Pages visualizations.

## 1. Scope and Counting Ruler

### 1.1 Population and Git semantics

- **Commit population**: every commit on `git log --first-parent --reverse <rev>`.
  Merge commits count as the merged tree that landed on the target line, never
  the branch-internal commit sequence of merged pull requests.
- **Explicit revisions and detached CI HEAD**: `--rev <rev>` accepts any Git
  commit-ish (branch name, tag, full or abbreviated SHA, or detached `HEAD`)
  resolved via `git rev-parse --verify <rev>^{commit}`. `--ref-label` sets the
  display label stored in `provenance.ref` independently of `--rev` (for
  example, `--rev HEAD --ref-label main` on a detached CI checkout).
- **Tree entry scope**: only regular file blobs (`100644`, `100755`, etc.) are
  counted. Submodule links (`160000`) and symbolic links (`120000`) are
  excluded.
- **Monotonic committer-timestamp policy**: calendar bucketing (`month`,
  `week`, `recent_day`), rolling window bounds, and `git rev-list --before`
  verification require non-decreasing committer timestamps along the
  first-parent ancestry (`parent.ct <= child.ct`; equal timestamps are
  allowed). If a backdated/clock-skewed first-parent commit violates
  `parent.ct <= child.ct`, `build` raises `NonMonotonicTimestampError` (exit
  code `1`) before writing state, web-data, or CSV outputs rather than silently
  distorting bucket order or tip/window invariants.

### 1.2 Line metrics

- **Physical lines (`lines`)**: number of `\n` bytes plus `1` when a non-empty
  file has no trailing `\n` (empty files have `0` lines).
- **Blank lines (`blank`)**: lines containing only whitespace.
- **Code lines (`code`)**: lines containing at least one non-whitespace
  character outside comments. String literals, character literals, and raw
  string literals remain code.
- **Comment lines (`comment`)**: `lines - blank - code` (non-blank lines that
  contain only comment tokens and whitespace).
- **Program-source SLOC (`sloc`)**: `code` lines of the three program-source
  families (`cpp`, `script`, `config`). The physical-line counterpart (`lines`)
  in web-data views covers the exact same program-source files.

### 1.3 Comment stripping rules by language

| Language | Extensions / names | Comment syntax handled |
|---|---|---|
| `cpp` | `.h`, `.hpp`, `.hh`, `.hxx`, `.h++`, `.cpp`, `.cc`, `.cxx`, `.c++`, `.c`, `.cu`, `.cuh`, `.inl`, `.inc`, `.ipp`, `.mm`, `.metal`, `.glsl`, `.vert`, `.frag`, `.comp`, `.geom`, `.tesc`, `.tese`, `.hlsl`, `.fx`, `.rc` (and `*.<ext>.in` templates) | `//` and `/* */`; string literals, character literals (`'...'`, `u8'...'`, `u'...'`, `U'...'`, `L'...'`), C++14 digit separators (`5'000'000`), and raw string literals (`R"delim(...)delim"` and prefixed variants) stay code. Matches `scripts/count_gui_test_lines.py` semantics. |
| `python` | `.py`, `.py.in` | `#` line comments plus standalone statement string literals (module/class/function docstrings and standalone triple-quoted blocks) detected via Python's `tokenize` module. Triple-quoted strings on the right-hand side of assignments or inside expressions remain code. Files that fail to tokenize keep docstrings as code and increment the `python_untokenizable` telemetry counter. |
| `shell` | `.sh`, `.bash`, `.zsh`, `Makefile`, `GNUmakefile`, `Dockerfile*`, standard Git hook names (`pre-commit`, `pre-merge-commit`, `pre-push`, etc.) | Quote-aware `#` comments (shebang `#!` lines count as comments). |
| `batch` | `.cmd`, `.bat` | Leading `REM` / `@REM` and `::` lines. |
| `ps1` | `.ps1`, `.psm1`, `.psd1` | Quote-aware `#` and `<# ... #>` block comments. |
| `cmake` | `CMakeLists.txt`, `.cmake`, `.cmake.in` | Quote-aware `#` and `#[=[...]=]` bracket comments. |
| `config` | `.yml`, `.yaml`, `.toml`, `.ini`, `.cfg`, `.conf`, `.properties`, `.gitignore`, `.gitattributes`, `.gitmodules`, `.editorconfig`, `.clang-format`, `.clang-tidy`, `.python-version`, `.doxygen-config` | Quote-aware `#` comments. |
| `matlab` | `.m` | `%` line comments (quote-unaware because `'` is also the MATLAB transpose operator). |
| `xml`, `html`, `doc` | `.xml`, `.plist`, `.plist.template`, `.svg`, `.html`, `.htm`, `.md`, `.markdown`, `.rst`, `.txt`, `.adoc`, root `LICENSE`/`SOURCE` | `<!-- ... -->` comments. |
| `obj` | `.obj` | `#` comments. |
| `json`, `data`, `text`, `lfs` | `.json`, `.csv`, `.tsv`, `.proto`, `.lang`, `.log`, unclassified text, Git LFS pointers | None. |

### 1.4 Exclusions, binaries, Git LFS, and vendored separation

- **Non-code families excluded from SLOC**: `doc` (`doc`, `html`), `data`
  (`json`, `obj`, `xml`, `data`, `lfs`), `text` (unclassified text), and
  `binary` are excluded from `own` SLOC and program-source physical line
  series. Their totals at tip are preserved in `latest.non_code`, and any
  unclassified tip file (`lang == "text"` or unknown top-level `dir:*`) is
  listed in `latest.unclassified_files`.
- **Binaries**: files with a binary extension or a NUL byte (`0x00`) within
  the first 8,000 bytes are counted by file count and byte size only.
- **Git LFS pointers**: blobs starting with
  `version https://git-lfs.github.com/spec/v1` are classified as `lang="lfs"`
  (`family="data"`), counting the 3-line pointer blob in the Git object store
  rather than expanding external LFS payloads.
- **Vendored third-party separation**: files under `thirdparty/` or historical
  `cpp/thirdparty/` (such as `cpp/thirdparty/nlohmann_json/json.hpp`, present
  from 2021-10 through 2026-02) are tagged `area="thirdparty"` and exposed as a
  separate `own: false` (`role: "vendored"`) series in the `area` and `lang`
  views. They are excluded from `own_sloc`, `own_lines`, and `latest.own`.

### 1.5 Path evolution and grouping rules

- **Pre-2026-02 `cpp/` root normalization**: before the February 2026
  restructure, sources lived under `cpp/{src,test,bench,doc,cmake,figs,models,scripts}/`.
  Those paths strip the leading `cpp/` so historical series remain continuous
  with today's top-level layout. Files directly under `cpp/` map C-family files
  to `("src", "src/(root)")`, docs to `("doc", "doc")`, and build/config files
  to `("build", "build")`. `cpp/thirdparty/` maps to `("thirdparty", "thirdparty")`.
- **Top-level area view (`area`)**:
  - Named own series: `matlab`, `src`, `test`, `build` (`scripts/`, `cmake/`,
    `.github/`, `.vscode/`, `.claude/`, and root build/config files), `bench`.
  - Own fallback series `other`: captures any own code-family file whose area
    is not one of the five named own areas — for example historical
    `doc/trace_layer.metal` (June 2026) or any future new top-level code
    directory (`dir:<top>`). This guarantees no own code lines are silently
    dropped when paths evolve and keeps `area.own_sloc == lang.own_sloc` exact
    at every commit.
  - Vendored series: `thirdparty` (`own: false`).
- **Language view (`lang`)**: `matlab`, `cpp`, `python`, `shell`
  (`shell` + `ps1` + `batch`), `config` (`cmake` + `config`), plus vendored
  `thirdparty` (`own: false`).
- **`src/` subdivision view (`srcdir`)**: `core`, `server`, `gui`,
  `presenter`, `analytic`, `raypath` (retired 2026-12; retained as a
  historical series with `role: "retired"`), and `other` (`src/config`,
  `src/util`, `src/include`, `src/launcher`, `src/main.cpp`,
  `src/CMakeLists.txt`, pre-2026-02 `cpp/src/{context,protocol,process,consumer,io}`,
  and any future `src/<subdir>/`). Exact current per-directory numbers at the
  latest commit are also published in `latest.by_src_bucket`.

### 1.6 Documented corrections and normalizations

Compared to the initial standalone prototype:

1. **Git hook recognition (`pre-merge-commit`)**: added the standard Git hook
   names (including `pre-merge-commit`) to `SHELL_NAMES` so
   `scripts/hooks/pre-merge-commit` is classified as `shell` rather than
   unclassified `text`.
2. **C++14 digit separators and prefixed character literals**: `RE_CPP`
   explicitly handles digit separators (`5'000'000`) and prefixed character
   literals (`u8'/'`, `u'/'`, `U'/'`, `L'/'`), matching
   `scripts/count_gui_test_lines.py` even when an odd number of digit
   separators precedes a block comment containing an apostrophe.
3. **Python semicolon statement handling**: `blank_python_docstrings` resets
   `prev_op` on non-operator tokens and preserves column offsets when blanking
   multiple statement strings on a single line, preventing expressions such as
   `a = 1; return """..."""` from being misread as docstrings.
4. **Explicit `src/presenter` subdivision**: `src/presenter` is promoted to a
   first-class `srcdir` series alongside `core`, `server`, `gui`, `analytic`,
   and retired `raypath`.
5. **Non-dropping `area` fallback (`other`)**: code-family files outside the
   five primary own areas (such as historical `doc/trace_layer.metal` in June
   2026 or future top-level code directories) route to `area="other"` (own)
   instead of being dropped from the `area` view, preserving exact
   `area.own_* == lang.own_*` identity across all commits.
6. **UTC timestamps and ISO-8601 dates**: all timestamps use UTC ISO-8601
   (`YYYY-MM-DDTHH:MM:SSZ`) and UTC calendar periods (Monday-start ISO weeks,
   first-of-month calendar months, UTC calendar days) so output is
   machine-independent across CI runners and browser timezones.
7. **Safe non-executable JSON state**: replaced `pickle` blob caching with a
   pure-JSON per-commit aggregate state file updated via single-call
   `git diff-tree --stdin --diff-merges=first-parent`.

## 2. Incremental State Contract and Safety Guarantees

`build` persists a pure-JSON state file (`--state <path>`,
`state_schema_version = 1`) containing:

- Compatibility header: `state_schema_version`, `ruler_version`,
  `ruler_fingerprint` (SHA-256 prefix of the canonical classifier and comment
  stripper rules), `root_commit`, `tip_commit`, `commit_count`, and `ref`.
- Lossless per-commit aggregates: sorted `cell_keys` (`[area, bucket, lang]`)
  and `commits` (`sha`, `ct`, `is_merge`, `subject`, `cells`).

### 2.1 Continuation vs. safe rebuild

- **Same-tip rerun (`mode = "up_to_date"`)**: when the loaded state is valid,
  compatible, and `saved.tip_commit == target_sha`, zero commits and zero blobs
  are scanned.
- **Incremental continuation (`mode = "incremental"`)**: when `saved.tip_commit`
  lies on the first-parent chain of `target_sha` (including across merge
  commits and multiple missed pushes) and the visible prefix matches the saved
  history, only the new first-parent commits `(saved_tip, target_sha]` are
  diffed with `git diff-tree --stdin --diff-merges=first-parent` and only
  blobs touched by those commits are read.
- **Safe full rebuild (`mode = "rebuild"`)**: if the state file is corrupt,
  uses an incompatible `state_schema_version`, `ruler_version`, or
  `ruler_fingerprint`, or its `tip_commit` is no longer on the target's
  first-parent chain (e.g., rewritten history), a non-shallow repository
  rebuilds cleanly from root.
- **Determinism**: both the state file and web-data JSON are pure deterministic
  functions of the Git history at `--rev` (wall-clock timings and mode counters
  live only in stderr logs and optional `--run-report`). Bootstrap, multi-push
  incremental continuation, and same-tip reruns produce byte-for-byte identical
  state and web-data files.
- **Atomic writes**: JSON files are written to a sibling temp file and moved
  into place with `os.replace`.

### 2.2 Shallow-history guard

Shallow clones (`git rev-parse --is-shallow-repository == true`) can never
silently truncate history:

- Bootstrap or rebuild in a shallow clone always fails with exit code `1`
  (`ShallowHistoryError`) and writes no output.
- Incremental continuation in a shallow clone is allowed **only** when a valid,
  compatible saved state exists, its `tip_commit` is reachable on the shallow
  first-parent chain, the visible overlap matches the saved state tail, and
  `saved_tip^{tree}` exists locally. If `saved_tip` falls outside the shallow
  window (e.g., `fetch-depth: 1` after a new commit), the tool refuses to
  rebuild and exits `1`.
- Non-shallow bootstrap also verifies that the oldest first-parent commit has
  no declared parents, guarding against grafted repositories.

## 3. Web-Data JSON Interface (`schema_version = 1`)

The output of `--out <path>` is a single static JSON document suitable for
hosting alongside a GitHub Pages frontend.

### 3.1 Top-level object

| Field | Type | Description |
|---|---|---|
| `schema_version` | `int` | Interface schema version (currently `1`). |
| `provenance` | `object` | Revision provenance: `ref`, `root_commit`, `tip_commit`, `tip_short`, `tip_subject`, `first_commit_at`, `last_commit_at`, `first_date`, `last_date`, `first_parent_commits`, `merge_commits`, `ruler_version`, `ruler_fingerprint`, `timezone` (`"UTC"`). |
| `timeline_config` | `object` | `era_split_date` (default `"2026-02-20"`), `recent_window_days` (default `180`), `code_families` (`["cpp", "script", "config"]`). |
| `series` | `object` | Series metadata arrays keyed by view (`"area"`, `"lang"`, `"srcdir"`). Each item has `key`, `label`, `short`, `own` (`bool`), and `role` (`"primary"`, `"muted"`, `"retired"`, or `"vendored"`). |
| `baselines` | `object` | Historical reference points. `end_of_2025` is the last first-parent commit before `2026-01-01T00:00:00Z` (`commit`, `commit_short`, `commit_at`, `date`, `views.<view>.{own_sloc, own_lines, total_sloc, total_lines}`), or `null` if none exists. |
| `latest` | `object` | Detailed snapshot at `provenance.tip_commit`: `commit`, `commit_short`, `commit_at`, `date`, `subject`, `own` (`{files, lines, blank, comment, sloc, bytes}`), `vendored` (same shape), `non_code` (`doc`, `data`, `text`, `binary`), `by_area`, `by_lang`, `by_srcdir`, `by_src_bucket` (exact current `src/<subdir>` breakdown), and `unclassified_files`. |
| `timelines` | `object` | Three aligned timeline tables: `month` (full history, UTC month), `week` (full history, UTC ISO week starting Monday), and `recent_day` (rolling daily UTC timeline over the last `recent_window_days` days). |

### 3.2 Timeline object schema

Each entry in `timelines` (`month`, `week`, `recent_day`) contains parallel
arrays of length `N` (one entry per active period containing at least one
first-parent commit; step-post plots hold each point's value until the next
active period):

| Field | Type | Description |
|---|---|---|
| `granularity` | `string` | `"month"`, `"week"`, or `"day"`. |
| `bucket_start` | `string[]` | UTC period start date (`YYYY-MM-01` for month, Monday `YYYY-MM-DD` for week, `YYYY-MM-DD` for day). |
| `commit` | `string[]` | Full 40-hex SHA of the last first-parent commit in the period. |
| `commit_short` | `string[]` | 9-char prefix of `commit`. |
| `commit_at` | `string[]` | UTC ISO-8601 timestamp (`YYYY-MM-DDTHH:MM:SSZ`) of that commit. |
| `commit_count` | `int[]` | Number of first-parent commits in the period (`>= 1`). |
| `views.<view>` | `object` | For each view in `{"area", "lang", "srcdir"}`: `sloc.<key>[]`, `lines.<key>[]`, `own_sloc[]`, `own_lines[]`, `peak_own_sloc[]`, `peak_own_sloc_at[]`, `peak_own_sloc_commit[]`, `peak_own_lines[]`, `peak_own_lines_at[]`, `peak_own_lines_commit[]`. |

`timelines.recent_day` additionally includes:

- `window_days`: rolling window length in days (default `180`).
- `window_start`, `window_end`: UTC `YYYY-MM-DD` bounds of the window.
- `anchor`: exact snapshot (`commit`, `commit_short`, `commit_at`, `date`,
  `views.<view>.{sloc, lines, own_sloc, own_lines, total_sloc, total_lines}`)
  of the last first-parent commit strictly before `window_start`, or `null` if
  no commit precedes the window. Frontends can use `anchor` as the initial
  left-edge value at `window_start` for step-area charts.

### 3.3 Guaranteed invariants and independent verification

`scripts/loc_history.py verify` checks both algebraic invariants and direct
Git-tree ground truth:

- Algebraic invariants on every timeline point `j`:
  - `sum(views[v].sloc[k][j] for k where own) == views[v].own_sloc[j]` (and same
    for `lines` / `own_lines`).
  - `views.area.own_sloc[j] == views.lang.own_sloc[j]` and
    `views.area.own_lines[j] == views.lang.own_lines[j]`.
  - `views.area.sloc.thirdparty[j] == views.lang.sloc.thirdparty[j]` and
    `views.area.lines.thirdparty[j] == views.lang.lines.thirdparty[j]`.
  - `views.srcdir.own_sloc[j] == views.area.sloc.src[j]` and
    `views.srcdir.own_lines[j] == views.area.lines.src[j]`.
  - `peak_own_sloc[j] >= own_sloc[j]`, `peak_own_lines[j] >= own_lines[j]`,
    `lines[k][j] >= sloc[k][j]`, and `commit_at[j]` / `peak_own_*_at[j]` fall
    inside `bucket_start[j]`.
  - `recent_day` buckets lie within `[window_start, window_end]` with
    `window_end == provenance.last_date` and (when present)
    `anchor.date < window_start`.
  - Every timeline ends at `provenance.tip_commit` with per-series and total
    values matching `latest` (`own`, `vendored`, `by_area`, `by_lang`,
    `by_srcdir`, and `by_src_bucket`).
- Direct independent tree and state cross-checks:
  - Sampled commits across `week`, `month`, and `recent_day`, their declared
    peak commits, `recent_day.anchor`, `baselines.end_of_2025`, and `latest`
    are independently re-counted from raw Git trees (`git ls-tree` +
    `git cat-file`) and compared per-series against the published web-data
    (and cell-for-cell against `--state` when supplied).
  - Sampled `week` commits are cross-checked against
    `git rev-list --first-parent --max-count=1 --before=<week_end>`.
  - When both `--state` and `--web-data` are provided, the full web-data
    payload is also verified for exact equality against the projection rebuilt
    from the verified state records.

## 4. CLI Usage

```bash
# 1. Full bootstrap from a detached CI HEAD (with explicit branch label)
python3 scripts/loc_history.py build \
  --repo . --rev HEAD --ref-label main \
  --state /path/to/loc_history_state.json \
  --out /path/to/loc_history.json \
  --run-report /path/to/run_report.json

# 2. Incremental update in a fresh checkout reusing a persisted state file
python3 scripts/loc_history.py build \
  --repo . --rev HEAD --ref-label main \
  --state /path/to/loc_history_state.json \
  --out /path/to/loc_history.json

# 3. Optional CSV export (loc_by_commit.csv, loc_by_commit_long.csv, loc_weekly.csv)
python3 scripts/loc_history.py build \
  --repo . --rev HEAD --ref-label main \
  --state /path/to/loc_history_state.json \
  --out /path/to/loc_history.json \
  --csv-dir /path/to/csv

# 4. Independent verification (C-family per-file reconciliation + ls-tree chain check)
python3 scripts/loc_history.py verify \
  --repo . --rev 7d0fe5ceb --rev HEAD \
  --state /path/to/loc_history_state.json \
  --web-data /path/to/loc_history.json \
  --sample-weeks 15
```

### Stability and downstream versioning

Downstream Pages UI and CI automation should check `schema_version == 1`.
Additive fields may appear under `schema_version = 1`; breaking renames or
structural changes increment `schema_version`.
