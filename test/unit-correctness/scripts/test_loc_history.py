"""Unit and integration tests for scripts/loc_history.py."""

from __future__ import annotations

import copy
import importlib.util
import json
import os
import shutil
import subprocess
from pathlib import Path

import pytest

import loc_history as LH

REPO_ROOT = Path(__file__).resolve().parents[3]


def _git(repo: Path, *args: str, env_extra: dict[str, str] | None = None) -> str:
    env = os.environ.copy()
    env.setdefault("GIT_AUTHOR_NAME", "Test User")
    env.setdefault("GIT_AUTHOR_EMAIL", "test@example.com")
    env.setdefault("GIT_COMMITTER_NAME", "Test User")
    env.setdefault("GIT_COMMITTER_EMAIL", "test@example.com")
    if env_extra:
        env.update(env_extra)
    proc = subprocess.run(
        ["git", "-C", str(repo), *args],
        env=env,
        capture_output=True,
        text=True,
        check=True,
    )
    return proc.stdout.strip()


def _commit(
    repo: Path,
    *,
    files: dict[str, bytes | str | None],
    timestamp: str,
    message: str,
    allow_empty: bool = False,
) -> str:
    for rel, content in files.items():
        p = repo / rel
        if content is None:
            if p.exists() or p.is_symlink():
                p.unlink()
        else:
            p.parent.mkdir(parents=True, exist_ok=True)
            if isinstance(content, bytes):
                p.write_bytes(content)
            else:
                p.write_text(content, encoding="utf-8")
    _git(repo, "add", "-A")
    args = ["commit", "-m", message]
    if allow_empty:
        args.append("--allow-empty")
    env = {"GIT_AUTHOR_DATE": timestamp, "GIT_COMMITTER_DATE": timestamp}
    _git(repo, *args, env_extra=env)
    return _git(repo, "rev-parse", "HEAD")


# ---------------------------------------------------------------------------
# Ruler & comment-stripping unit tests
# ---------------------------------------------------------------------------

def test_cpp_comment_stripping_matches_gui_test_line_counter():
    script = REPO_ROOT / "scripts" / "count_gui_test_lines.py"
    spec = importlib.util.spec_from_file_location("count_gui_test_lines", str(script))
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)

    for name, src, expected in mod._selfcheck_samples():
        lines, blank, comment, code = LH.text_stats(src.encode("utf-8"), "cpp")
        assert code == expected, f"sample {name}: expected {expected}, got {code}"
        assert lines == blank + comment + code

    # Odd C++14 digit separators followed by a multi-line block comment containing an apostrophe.
    tricky = (
        "size_t n = 5'000'000'000ull; /* it's a comment\n"
        "still a comment\n"
        "end of comment */\n"
        "char c = u8'/'; // trailing\n"
        'const char* glsl = R"GLSL(\n'
        "// inside raw string\n"
        "/* also inside raw string */\n"
        ')GLSL";\n'
    )
    _, _, _, mine_code = LH.text_stats(tricky.encode("utf-8"), "cpp")
    proj_code = mod.count_text(tricky)
    assert mine_code == 6
    assert mine_code == proj_code


def test_python_docstrings_and_semicolon_statement_handling():
    src = (
        '"""Module docstring\n'
        'spanning two lines."""\n'
        "def f():\n"
        '    """Function docstring."""\n'
        '    a = 1; return """not a docstring"""\n'
        '    b = """\n'
        "    assigned data\n"
        '    """\n'
        '    "standalone1"\n'
        '    "standalone2"; x = 1\n'
        "    # pure comment\n"
        "    return a, b, x\n"
    )
    lines, blank, comment, code = LH.text_stats(src.encode("utf-8"), "python")
    # Docstring lines (1, 2, 4), standalone string line (9), comment line (11) -> 5 comment lines.
    # Code lines: def f() (3), a=1; return ... (5), b = """ (6), assigned data (7), """ (8),
    # "standalone2"; x = 1 (10), return (12) -> 7 code lines.
    assert lines == 12
    assert blank == 0
    assert comment == 5
    assert code == 7


def test_python_untokenizable_falls_back_gracefully():
    bad_py = b'"""unterminated\ndef x(:\n'
    diag: dict[str, int] = {}
    lines, blank, comment, code = LH.text_stats(bad_py, "python", diag=diag)
    assert diag.get("python_untokenizable") == 1
    assert lines == 2
    assert blank == 0
    assert comment == 0
    assert code == 2


def test_other_language_comment_rules():
    cmake_src = b"# line comment\n#[[ bracket\ncomment ]]\nproject(Lumice)\n"
    assert LH.text_stats(cmake_src, "cmake") == (4, 0, 3, 1)

    sh_src = b"#!/bin/sh\necho '# not comment'\n# real comment\n"
    assert LH.text_stats(sh_src, "shell") == (3, 0, 2, 1)

    ps1_src = b"<# multi\nline #>\n# single\nWrite-Host 'ok'\n"
    assert LH.text_stats(ps1_src, "ps1") == (4, 0, 3, 1)

    bat_src = b"@REM header\n:: another\necho hi\n"
    assert LH.text_stats(bat_src, "batch") == (3, 0, 2, 1)

    mat_src = b"% matlab comment\nx = a';\n"
    assert LH.text_stats(mat_src, "matlab") == (2, 0, 1, 1)

    # No trailing newline counts final line.
    assert LH.text_stats(b"int a = 1;\nint b = 2;", "cpp") == (2, 0, 0, 2)
    assert LH.text_stats(b"", "cpp") == (0, 0, 0, 0)


# ---------------------------------------------------------------------------
# Path classification & path-evolution tests
# ---------------------------------------------------------------------------

def test_lang_of_and_place_of_path_evolution():
    # Pre-2026-02 `cpp/` prefix normalization
    assert LH.place_of("cpp/src/core/crystal.cpp") == ("src", "src/core")
    assert LH.place_of("cpp/test/test_math.cpp") == ("test", "test")
    assert LH.place_of("cpp/thirdparty/nlohmann_json/json.hpp") == ("thirdparty", "thirdparty")
    assert LH.place_of("cpp/main.cpp") == ("src", "src/(root)")
    assert LH.place_of("cpp/CMakeLists.txt") == ("build", "build")
    assert LH.place_of("cpp/README.md") == ("doc", "doc")

    # Modern src subdivisions including presenter and retired raypath
    assert LH.place_of("src/presenter/session.cpp") == ("src", "src/presenter")
    assert LH.srcdir_series_key("src/presenter") == "presenter"
    assert LH.place_of("src/raypath/solver.cpp") == ("src", "src/raypath")
    assert LH.srcdir_series_key("src/raypath") == "raypath"
    assert LH.place_of("src/util/logger.hpp") == ("src", "src/util")
    assert LH.srcdir_series_key("src/util") == "other"
    assert LH.srcdir_series_key("src/(root)") == "other"

    # Git hooks including pre-merge-commit
    assert LH.lang_of("scripts/hooks/pre-commit") == "shell"
    assert LH.lang_of("scripts/hooks/pre-merge-commit") == "shell"
    assert LH.lang_of("src/server/version_gen.hpp.in") == "cpp"
    assert LH.lang_of("cmake/LumiceAnalyticConfig.cmake.in") == "cmake"
    assert LH.lang_of("scripts/launchd/job.plist.template") == "xml"
    assert LH.lang_of("test/fixtures/li-parity/SOURCE") == "doc"

    # New top-level directory or code file in doc/ falls into own "other" area (never dropped)
    assert LH.place_of("tools/gen.py") == ("dir:tools", "dir:tools")
    assert LH.area_series_key("dir:tools") == "other"
    assert LH.area_series_key("doc") == "other"
    assert LH.area_series_key("thirdparty") == "thirdparty"


def test_ruler_fingerprint_is_stable():
    fp1 = LH.ruler_fingerprint()
    fp2 = LH.ruler_fingerprint()
    assert fp1 == fp2
    assert len(fp1) == 16


# ---------------------------------------------------------------------------
# End-to-end synthetic Git repo: bootstrap, resume, merges, shallow, stale
# ---------------------------------------------------------------------------

def _build_synthetic_repo(tmp_path: Path) -> tuple[Path, dict[str, str]]:
    """Create a rich synthetic Git history exercising every LOC history semantic."""
    repo = tmp_path / "repo"
    repo.mkdir()
    _git(repo, "init", "-b", "main")
    shas: dict[str, str] = {}

    # C0 (2025-11-10): pre-2026 cpp/ layout + vendored thirdparty + MATLAB + symlink + binary
    (repo / "cpp" / "src" / "core").mkdir(parents=True)
    os.symlink("crystal.cpp", repo / "cpp" / "src" / "core" / "link.cpp")
    shas["c0"] = _commit(
        repo,
        files={
            "matlab/sim.m": "% comment\nx = 1;\ny = 2;\n",  # 2 code, 3 lines
            "cpp/src/core/crystal.cpp": "// hdr\nint a = 1;\nint b = 2;\n",  # 2 code, 3 lines
            "cpp/thirdparty/vendor/lib.hpp": "int v1 = 1;\nint v2 = 2;\nint v3 = 3;\n",  # 3 code, 3 lines (vendored)
            "README.md": "# Repo\nSome doc.\n",  # doc (excluded from SLOC)
            "examples/blob.bin": b"\x00\x01\x02\x03",  # binary
        },
        timestamp="2025-11-10T10:00:00Z",
        message="initial pre-2026 layout",
    )

    # C1 (2026-03-01): migrate cpp/ -> root, drop thirdparty & matlab, add gui + raypath + test + LFS
    shas["c1"] = _commit(
        repo,
        files={
            "matlab/sim.m": None,
            "cpp/src/core/crystal.cpp": None,
            "cpp/src/core/link.cpp": None,
            "cpp/thirdparty/vendor/lib.hpp": None,
            "src/core/crystal.cpp": "int a = 1;\nint b = 2;\nint c = 3;\n",  # 3 code
            "src/gui/app.cpp": "int g1 = 1;\nint g2 = 2;\n",  # 2 code
            "src/raypath/old_stack.cpp": "int r1 = 1;\nint r2 = 2;\nint r3 = 3;\nint r4 = 4;\n",  # 4 code
            "test/unit/test_core.cpp": "void t() {}\n",  # 1 code
            "scripts/hooks/pre-merge-commit": "#!/bin/sh\nexit 0\n",  # 1 code, 2 lines
            "test/fixtures/big.json": (
                "version https://git-lfs.github.com/spec/v1\n"
                "oid sha256:0000000000000000000000000000000000000000000000000000000000000000\n"
                "size 12345\n"
            ),
        },
        timestamp="2026-03-01T12:00:00Z",
        message="migrate to root layout and add raypath",
    )

    # C2 (2026-06-10): add code file under doc/ (like historical doc/trace_layer.metal) + peak spike in raypath
    shas["c2"] = _commit(
        repo,
        files={
            "doc/proto.metal": "// shader\nfloat k = 1.0;\nfloat m = 2.0;\n",  # 2 code in own "other" area
            "src/raypath/big.cpp": "".join(f"int x{i} = {i};\n" for i in range(10)),  # +10 code (intra-week peak!)
        },
        timestamp="2026-06-10T09:00:00Z",
        message="add metal prototype and raypath spike",
    )

    # C3 (2026-06-12, SAME WEEK as C2): retire raypath via feature-branch merge commit (--no-ff) and add presenter!
    _git(repo, "checkout", "-b", "feat/presenter")
    _commit(
        repo,
        files={
            "src/presenter/model.cpp": "int p1 = 1;\nint p2 = 2;\nint p3 = 3;\n",
            "src/raypath/old_stack.cpp": None,
            "src/raypath/big.cpp": None,
            "doc/proto.metal": None,
        },
        timestamp="2026-06-11T15:00:00Z",
        message="branch commit 1: add presenter, retire raypath",
    )
    _commit(
        repo,
        files={
            "src/presenter/model.cpp": "int p1 = 1;\nint p2 = 2;\nint p3 = 3;\nint p4 = 4;\n",  # 4 code
            "tools/helper.py": '"""doc."""\ndef run():\n    return 1\n',  # 2 code, 3 lines (new top-level dir!)
        },
        timestamp="2026-06-11T18:00:00Z",
        message="branch commit 2: refine presenter and add tools/helper.py",
    )
    _git(repo, "checkout", "main")
    _git(
        repo,
        "merge",
        "--no-ff",
        "feat/presenter",
        "-m",
        "Merge PR #10: presenter replaces raypath",
        env_extra={"GIT_AUTHOR_DATE": "2026-06-12T10:00:00Z", "GIT_COMMITTER_DATE": "2026-06-12T10:00:00Z"},
    )
    shas["c3_merge"] = _git(repo, "rev-parse", "HEAD")

    # C4 (2026-06-13): mode-only chmod +x change (net zero LOC delta) + empty-tree merge
    os.chmod(repo / "scripts" / "hooks" / "pre-merge-commit", 0o755)
    _git(repo, "add", "-A")
    _git(
        repo,
        "commit",
        "-m",
        "chmod hook executable",
        env_extra={"GIT_AUTHOR_DATE": "2026-06-13T10:00:00Z", "GIT_COMMITTER_DATE": "2026-06-13T10:00:00Z"},
    )
    shas["c4_chmod"] = _git(repo, "rev-parse", "HEAD")

    # C5 (2026-12-20): recent commit so C0..C4 are before recent window (testing anchor!)
    shas["c5_latest"] = _commit(
        repo,
        files={
            "src/analytic/solver.cpp": "int s1 = 1;\nint s2 = 2;\n",  # 2 code
            "src/util/log.hpp": "int u1 = 1;\n",  # 1 code (other src/)
        },
        timestamp="2026-12-20T14:00:00Z",
        message="add analytic solver and util",
    )

    return repo, shas


@pytest.fixture(scope="module")
def synthetic_repo(tmp_path_factory: pytest.TempPathFactory) -> tuple[Path, dict[str, str]]:
    """Build the synthetic multi-commit repository once per module."""
    return _build_synthetic_repo(tmp_path_factory.mktemp("synth"))


def test_full_bootstrap_totals_classification_baselines_and_invariants(
    synthetic_repo: tuple[Path, dict[str, str]],
    tmp_path: Path,
):
    base_repo, shas = synthetic_repo
    repo = tmp_path / "repo"
    shutil.copytree(base_repo, repo, symlinks=True)
    state_p = tmp_path / "state.json"
    web_p = tmp_path / "web.json"
    csv_dir = tmp_path / "csv"

    state, web, report = LH.build_or_update(
        repo,
        rev="HEAD",
        ref_label="main",
        state_path=state_p,
        out_path=web_p,
        csv_dir=csv_dir,
        recent_window_days=30,
    )
    assert report["mode"] == "bootstrap"
    assert report["commits_total"] == 6  # first-parent chain only (branch internal commits excluded!)
    assert report["commits_scanned"] == 6
    assert LH.validate_web_data_invariants(web) == []

    # Provenance
    assert web["provenance"]["root_commit"] == shas["c0"]
    assert web["provenance"]["tip_commit"] == shas["c5_latest"]
    assert web["provenance"]["first_parent_commits"] == 6
    assert web["provenance"]["merge_commits"] == 1
    assert web["provenance"]["first_date"] == "2025-11-10"
    assert web["provenance"]["last_date"] == "2026-12-20"

    # End-of-2025 baseline: C0 had matlab=2, src/core=2 (own=4), thirdparty=3 (vendored)
    b2025 = web["baselines"]["end_of_2025"]
    assert b2025 is not None
    assert b2025["commit"] == shas["c0"]
    assert b2025["views"]["area"]["own_sloc"] == 4
    assert b2025["views"]["area"]["total_sloc"] == 7

    # Intra-week peak in week of 2026-06-08 (C2 had raypath spike + doc/proto.metal before C3 retired them)
    wk = web["timelines"]["week"]
    idx_june = wk["bucket_start"].index("2026-06-08")
    # C2 own SLOC: src/core(3) + src/gui(2) + src/raypath(4+10) + test(1) + build(1) + other/doc(2) = 23
    assert wk["views"]["area"]["peak_own_sloc"][idx_june] == 23
    assert wk["views"]["area"]["peak_own_sloc_commit"][idx_june] == shas["c2"]
    # End-of-week C4 own SLOC: src/core(3) + src/gui(2) + src/presenter(4) + test(1) + build(1) + other/tools(2) = 13
    assert wk["views"]["area"]["own_sloc"][idx_june] == 13
    assert wk["views"]["srcdir"]["sloc"]["raypath"][idx_june] == 0
    assert wk["views"]["srcdir"]["sloc"]["presenter"][idx_june] == 4

    # Recent daily timeline (30d window ending 2026-12-20): anchor = C4, single active day = 2026-12-20
    rec = web["timelines"]["recent_day"]
    assert rec["anchor"] is not None
    assert rec["anchor"]["commit"] == shas["c4_chmod"]
    assert rec["anchor"]["views"]["area"]["own_sloc"] == 13
    assert rec["bucket_start"] == ["2026-12-20"]
    assert rec["views"]["area"]["own_sloc"] == [16]

    # Latest breakdown at C5
    latest = web["latest"]
    assert latest["own"]["sloc"] == 16  # 13 + analytic(2) + util(1)
    assert latest["vendored"]["sloc"] == 0
    assert latest["by_srcdir"]["presenter"]["sloc"] == 4
    assert latest["by_srcdir"]["analytic"]["sloc"] == 2
    assert latest["by_srcdir"]["raypath"]["sloc"] == 0
    assert latest["by_srcdir"]["other"]["sloc"] == 1
    assert latest["by_area"]["other"]["sloc"] == 2  # tools/helper.py never dropped!
    assert latest["by_src_bucket"]["src/presenter"]["sloc"] == 4
    assert latest["by_src_bucket"]["src/util"]["sloc"] == 1
    assert any(u["path"] == "tools/helper.py" for u in latest["unclassified_files"])

    # CSV exports exist and match commit count
    assert (csv_dir / "loc_by_commit.csv").is_file()
    assert (csv_dir / "loc_by_commit_long.csv").is_file()
    assert (csv_dir / "loc_weekly.csv").is_file()

    # Detached HEAD produces byte-for-byte identical outputs
    _git(repo, "checkout", "--detach", shas["c5_latest"])
    det_state = tmp_path / "det_state.json"
    det_web = tmp_path / "det_web.json"
    LH.build_or_update(
        repo,
        rev="HEAD",
        ref_label="main",
        state_path=det_state,
        out_path=det_web,
        recent_window_days=30,
    )
    assert det_state.read_bytes() == state_p.read_bytes()
    assert det_web.read_bytes() == web_p.read_bytes()


def test_incremental_resume_equivalence_merges_missed_pushes_and_sametip(
    synthetic_repo: tuple[Path, dict[str, str]],
    tmp_path: Path,
):
    repo, shas = synthetic_repo
    boot_state = tmp_path / "boot_state.json"
    boot_web = tmp_path / "boot_web.json"
    _, _, boot_rep = LH.build_or_update(
        repo, rev=shas["c5_latest"], ref_label="main", state_path=boot_state, out_path=boot_web
    )

    # Resume step 1: bootstrap at C1
    inc_state = tmp_path / "inc_state.json"
    inc_web = tmp_path / "inc_web.json"
    _, _, r1 = LH.build_or_update(
        repo, rev=shas["c1"], ref_label="main", state_path=inc_state, out_path=inc_web
    )
    assert r1["mode"] == "bootstrap"
    assert r1["commits_scanned"] == 2

    # Resume step 2: jump across C2 + merge C3 + chmod C4 (3 missed pushes including merge!)
    _, _, r2 = LH.build_or_update(
        repo, rev=shas["c4_chmod"], ref_label="main", state_path=inc_state, out_path=inc_web
    )
    assert r2["mode"] == "incremental"
    assert r2["commits_scanned"] == 3
    assert r2["blobs_read"] < boot_rep["blobs_read"]

    # Resume step 3: advance 1 commit to C5
    _, _, r3 = LH.build_or_update(
        repo, rev=shas["c5_latest"], ref_label="main", state_path=inc_state, out_path=inc_web
    )
    assert r3["mode"] == "incremental"
    assert r3["commits_scanned"] == 1
    assert r3["blobs_read"] == 2  # only the 2 newly added files!
    assert inc_state.read_bytes() == boot_state.read_bytes()
    assert inc_web.read_bytes() == boot_web.read_bytes()

    # Resume step 4: same-tip rerun -> zero work, byte-for-byte identical
    _, _, r4 = LH.build_or_update(
        repo, rev=shas["c5_latest"], ref_label="main", state_path=inc_state, out_path=inc_web
    )
    assert r4["mode"] == "up_to_date"
    assert r4["commits_scanned"] == 0
    assert r4["blobs_read"] == 0
    assert r4["diff_events_processed"] == 0
    assert inc_state.read_bytes() == boot_state.read_bytes()
    assert inc_web.read_bytes() == boot_web.read_bytes()


def test_stale_corrupt_incompatible_and_diverged_state_safely_rebuild(
    synthetic_repo: tuple[Path, dict[str, str]],
    tmp_path: Path,
):
    repo, shas = synthetic_repo
    ref_state = tmp_path / "ref_state.json"
    ref_web = tmp_path / "ref_web.json"
    LH.build_or_update(repo, rev="HEAD", ref_label="main", state_path=ref_state, out_path=ref_web)

    # 1. Corrupt JSON triggers safe rebuild
    corrupt_state = tmp_path / "corrupt.json"
    corrupt_web = tmp_path / "corrupt_web.json"
    corrupt_state.write_text("{not valid json", encoding="utf-8")
    _, _, rep = LH.build_or_update(
        repo, rev="HEAD", ref_label="main", state_path=corrupt_state, out_path=corrupt_web
    )
    assert rep["mode"] == "rebuild"
    assert rep["rebuild_reason"] and "corrupt" in rep["rebuild_reason"]
    assert corrupt_web.read_bytes() == ref_web.read_bytes()

    # 2. Incompatible ruler_fingerprint triggers safe rebuild
    bad_fp_state = tmp_path / "bad_fp.json"
    bad_fp_web = tmp_path / "bad_fp_web.json"
    obj = json.loads(ref_state.read_text(encoding="utf-8"))
    obj["ruler_fingerprint"] = "0000000000000000"
    bad_fp_state.write_text(json.dumps(obj), encoding="utf-8")
    _, _, rep2 = LH.build_or_update(
        repo, rev="HEAD", ref_label="main", state_path=bad_fp_state, out_path=bad_fp_web
    )
    assert rep2["mode"] == "rebuild"
    assert rep2["rebuild_reason"] and "ruler fingerprint" in rep2["rebuild_reason"]
    assert bad_fp_web.read_bytes() == ref_web.read_bytes()

    # 3. Diverged history (saved tip not on first-parent chain) triggers safe rebuild
    div_state = tmp_path / "div.json"
    div_web = tmp_path / "div_web.json"
    obj2 = json.loads(ref_state.read_text(encoding="utf-8"))
    obj2["tip_commit"] = "f" * 40
    obj2["commits"][-1]["sha"] = "f" * 40
    div_state.write_text(json.dumps(obj2), encoding="utf-8")
    _, _, rep3 = LH.build_or_update(
        repo, rev="HEAD", ref_label="main", state_path=div_state, out_path=div_web
    )
    assert rep3["mode"] == "rebuild"
    assert rep3["rebuild_reason"] and "not on first-parent chain" in rep3["rebuild_reason"]
    assert div_web.read_bytes() == ref_web.read_bytes()


def test_shallow_clone_cannot_silently_truncate_history(
    synthetic_repo: tuple[Path, dict[str, str]],
    tmp_path: Path,
):
    repo, shas = synthetic_repo
    full_state = tmp_path / "full_state.json"
    full_web = tmp_path / "full_web.json"
    LH.build_or_update(repo, rev="HEAD", ref_label="main", state_path=full_state, out_path=full_web)

    # Save a valid state at C4 (one commit behind HEAD)
    c4_state = tmp_path / "c4_state.json"
    LH.build_or_update(repo, rev=shas["c4_chmod"], ref_label="main", state_path=c4_state)

    # Create a depth=1 shallow clone (only C5 visible)
    shallow1 = tmp_path / "shallow1"
    subprocess.run(
        ["git", "clone", "--depth=1", f"file://{repo}", str(shallow1)],
        check=True,
        capture_output=True,
    )

    # 1. Bootstrap with no state in shallow clone MUST fail (no silent truncation!)
    missing_state = tmp_path / "s1_missing.json"
    s1_out = tmp_path / "s1_out.json"
    with pytest.raises(LH.ShallowHistoryError):
        LH.build_or_update(shallow1, rev="HEAD", state_path=missing_state, out_path=s1_out)
    assert not missing_state.exists()
    assert not s1_out.exists()

    # 2. Stale state at C4 in depth=1 clone (C4 outside shallow window) MUST fail!
    stale_s1 = tmp_path / "s1_stale.json"
    stale_s1.write_bytes(c4_state.read_bytes())
    with pytest.raises(LH.ShallowHistoryError):
        LH.build_or_update(shallow1, rev="HEAD", state_path=stale_s1, out_path=s1_out)

    # 3. Same-tip state at C5 in depth=1 clone succeeds without truncation!
    sametip_s1 = tmp_path / "s1_sametip.json"
    sametip_s1.write_bytes(full_state.read_bytes())
    _, _, rep_same = LH.build_or_update(
        shallow1, rev="HEAD", ref_label="main", state_path=sametip_s1, out_path=s1_out
    )
    assert rep_same["mode"] == "up_to_date"
    assert rep_same["commits_total"] == 6
    assert s1_out.read_bytes() == full_web.read_bytes()

    # 4. Depth=2 shallow clone (C4 and C5 visible) with valid state at C4 increments cleanly!
    shallow2 = tmp_path / "shallow2"
    subprocess.run(
        ["git", "clone", "--depth=2", f"file://{repo}", str(shallow2)],
        check=True,
        capture_output=True,
    )
    s2_state = tmp_path / "s2_state.json"
    s2_out = tmp_path / "s2_out.json"
    s2_state.write_bytes(c4_state.read_bytes())
    _, _, rep_s2 = LH.build_or_update(
        shallow2, rev="HEAD", ref_label="main", state_path=s2_state, out_path=s2_out
    )
    assert rep_s2["mode"] == "incremental"
    assert rep_s2["commits_scanned"] == 1
    assert rep_s2["commits_total"] == 6
    assert s2_state.read_bytes() == full_state.read_bytes()
    assert s2_out.read_bytes() == full_web.read_bytes()


def test_verify_reconcile_and_independent_chains(
    synthetic_repo: tuple[Path, dict[str, str]],
    tmp_path: Path,
):
    repo, shas = synthetic_repo
    state_p = tmp_path / "state.json"
    web_p = tmp_path / "web.json"
    LH.build_or_update(repo, rev="HEAD", ref_label="main", state_path=state_p, out_path=web_p)

    rec = LH.reconcile_c_family_commit(repo, "HEAD")
    assert rec["mismatch_count"] == 0
    assert rec["files_checked"] > 0

    chain = LH.verify_state_and_web_data(repo, state_path=state_p, web_data_path=web_p, sample_weeks=10)
    assert chain["ok"] is True
    assert len(chain["tree_checks"]) >= 3
    assert all(t["match"] for t in chain["tree_checks"])
    assert all(w["match"] for w in chain["week_checks"])

    # Tampering with a state count must be caught by independent tree verification.
    tampered = json.loads(state_p.read_text(encoding="utf-8"))
    tampered["commits"][-1]["cells"][0][5] += 1  # mutate code count
    tampered_p = tmp_path / "tampered.json"
    tampered_p.write_text(json.dumps(tampered), encoding="utf-8")
    bad_chain = LH.verify_state_and_web_data(repo, state_path=tampered_p, web_data_path=web_p, sample_weeks=10)
    assert bad_chain["ok"] is False


def test_verify_catches_algebraically_consistent_web_data_corruption(
    synthetic_repo: tuple[Path, dict[str, str]],
    tmp_path: Path,
):
    repo, _shas = synthetic_repo
    state_p = tmp_path / "state.json"
    web_p = tmp_path / "web.json"
    LH.build_or_update(repo, rev="HEAD", ref_label="main", state_path=state_p, out_path=web_p, recent_window_days=30)
    orig_web = json.loads(web_p.read_text(encoding="utf-8"))

    # 1. Zero every non-final sloc/lines series and own_sloc/own_lines across all timelines
    # while leaving state, commit IDs, peaks, and final tip values untouched.
    # This corruption remains algebraically self-consistent under validate_web_data_invariants.
    zeroed = copy.deepcopy(orig_web)
    for tl_name in ("month", "week", "recent_day"):
        tl = zeroed["timelines"][tl_name]
        n = len(tl["bucket_start"])
        for v_name in ("area", "lang", "srcdir"):
            v = tl["views"][v_name]
            for j in range(n - 1):
                v["own_sloc"][j] = 0
                v["own_lines"][j] = 0
                for s in LH.SERIES_SPEC[v_name]:
                    k = s["key"]
                    v["sloc"][k][j] = 0
                    v["lines"][k][j] = 0
    assert LH.validate_web_data_invariants(zeroed) == []
    zeroed_p = tmp_path / "zeroed_web.json"
    zeroed_p.write_text(json.dumps(zeroed), encoding="utf-8")

    # Caught with both state + web_data AND with web_data alone (direct Git tree check).
    res_both = LH.verify_state_and_web_data(repo, state_path=state_p, web_data_path=zeroed_p, sample_weeks=10)
    assert res_both["ok"] is False
    assert any(t["web_match"] is False for t in res_both["tree_checks"])
    assert res_both["web_data_errors"]

    res_web_only = LH.verify_state_and_web_data(repo, state_path=None, web_data_path=zeroed_p, sample_weeks=10)
    assert res_web_only["ok"] is False
    assert any(t["web_match"] is False for t in res_web_only["tree_checks"])
    assert res_web_only["web_data_errors"]

    assert LH.main(["verify", "--repo", str(repo), "--web-data", str(zeroed_p)]) == 1

    # 2. Suppress intra-week peak metadata in 2026-06-08 week to end-of-week commit (algebraically valid).
    suppressed_peak = copy.deepcopy(orig_web)
    wk = suppressed_peak["timelines"]["week"]
    idx_june = wk["bucket_start"].index("2026-06-08")
    for v_name in ("area", "lang", "srcdir"):
        v = wk["views"][v_name]
        v["peak_own_sloc"][idx_june] = v["own_sloc"][idx_june]
        v["peak_own_sloc_at"][idx_june] = wk["commit_at"][idx_june]
        v["peak_own_sloc_commit"][idx_june] = wk["commit"][idx_june]
    assert LH.validate_web_data_invariants(suppressed_peak) == []
    suppressed_p = tmp_path / "suppressed_peak.json"
    suppressed_p.write_text(json.dumps(suppressed_peak), encoding="utf-8")
    res_sup = LH.verify_state_and_web_data(repo, state_path=state_p, web_data_path=suppressed_p, sample_weeks=10)
    assert res_sup["ok"] is False
    assert any("peak_own_sloc" in e for e in res_sup["web_data_errors"])

    # 3. Inflate peak_own_sloc without changing peak_own_sloc_commit (caught even without state).
    inflated_peak = copy.deepcopy(orig_web)
    inflated_peak["timelines"]["week"]["views"]["area"]["peak_own_sloc"][idx_june] += 5
    assert LH.validate_web_data_invariants(inflated_peak) == []
    inflated_p = tmp_path / "inflated_peak.json"
    inflated_p.write_text(json.dumps(inflated_peak), encoding="utf-8")
    res_inf = LH.verify_state_and_web_data(repo, state_path=None, web_data_path=inflated_p, sample_weeks=10)
    assert res_inf["ok"] is False
    assert any("peak_own_sloc" in e for e in res_inf["web_data_errors"])

    # 4. Corrupt latest.own.bytes, recent_day.anchor, and baselines.end_of_2025 (caught without state).
    bad_latest = copy.deepcopy(orig_web)
    bad_latest["latest"]["own"]["bytes"] += 1
    assert LH.validate_web_data_invariants(bad_latest) == []
    bad_latest_p = tmp_path / "bad_latest.json"
    bad_latest_p.write_text(json.dumps(bad_latest), encoding="utf-8")
    res_latest = LH.verify_state_and_web_data(repo, state_path=None, web_data_path=bad_latest_p, sample_weeks=10)
    assert res_latest["ok"] is False
    assert any("latest.own" in e for e in res_latest["web_data_errors"])

    bad_anchor = copy.deepcopy(orig_web)
    bad_anchor["timelines"]["recent_day"]["anchor"]["views"]["area"]["own_sloc"] = 0
    bad_anchor_p = tmp_path / "bad_anchor.json"
    bad_anchor_p.write_text(json.dumps(bad_anchor), encoding="utf-8")
    res_anchor = LH.verify_state_and_web_data(repo, state_path=None, web_data_path=bad_anchor_p, sample_weeks=10)
    assert res_anchor["ok"] is False
    assert any("recent_day.anchor" in e for e in res_anchor["web_data_errors"])

    bad_b25 = copy.deepcopy(orig_web)
    bad_b25["baselines"]["end_of_2025"]["views"]["area"]["own_sloc"] = 0
    bad_b25_p = tmp_path / "bad_b25.json"
    bad_b25_p.write_text(json.dumps(bad_b25), encoding="utf-8")
    res_b25 = LH.verify_state_and_web_data(repo, state_path=None, web_data_path=bad_b25_p, sample_weeks=10)
    assert res_b25["ok"] is False
    assert any("baselines.end_of_2025" in e for e in res_b25["web_data_errors"])


def test_nonmonotonic_committer_timestamps_rejected_before_writing_outputs(tmp_path: Path):
    repo = tmp_path / "skew_repo"
    repo.mkdir()
    _git(repo, "init", "-b", "main")

    # Parent dated 2026-12-02, child dated 2026-12-02 (equal timestamp: allowed).
    _commit(
        repo,
        files={"src/core/a.cpp": "int a = 1;\n"},
        timestamp="2026-12-02T10:00:00Z",
        message="parent on Dec 2",
    )
    _commit(
        repo,
        files={"src/core/b.cpp": "int b = 2;\n"},
        timestamp="2026-12-02T10:00:00Z",
        message="same-second child on Dec 2",
    )
    state_p = tmp_path / "state.json"
    web_p = tmp_path / "web.json"
    _, web_eq, rep_eq = LH.build_or_update(repo, rev="HEAD", ref_label="main", state_path=state_p, out_path=web_p)
    assert rep_eq["commits_total"] == 2
    assert LH.validate_web_data_invariants(web_eq) == []
    assert LH.verify_state_and_web_data(repo, state_path=state_p, web_data_path=web_p)["ok"] is True
    orig_state_bytes = state_p.read_bytes()
    orig_web_bytes = web_p.read_bytes()

    # Backdated child/tip commit on 2026-12-01 MUST be rejected on both bootstrap and incremental resume
    # before writing or overwriting any output files.
    _commit(
        repo,
        files={"src/core/c.cpp": "int c = 3;\n"},
        timestamp="2026-12-01T10:00:00Z",
        message="backdated tip on Dec 1",
    )
    boot_state = tmp_path / "boot_state.json"
    boot_web = tmp_path / "boot_web.json"
    boot_csv = tmp_path / "boot_csv"
    with pytest.raises(LH.NonMonotonicTimestampError):
        LH.build_or_update(repo, rev="HEAD", state_path=boot_state, out_path=boot_web, csv_dir=boot_csv)
    assert not boot_state.exists()
    assert not boot_web.exists()
    assert not boot_csv.exists()

    # Incremental update from monotonic state must also refuse and preserve prior files untouched.
    with pytest.raises(LH.NonMonotonicTimestampError):
        LH.build_or_update(repo, rev="HEAD", ref_label="main", state_path=state_p, out_path=web_p)
    assert state_p.read_bytes() == orig_state_bytes
    assert web_p.read_bytes() == orig_web_bytes

    # CLI returns non-zero exit code without writing outputs.
    rc = LH.main([
        "build",
        "--repo", str(repo),
        "--rev", "HEAD",
        "--state", str(boot_state),
        "--out", str(boot_web),
    ])
    assert rc == 1
    assert not boot_state.exists()
    assert not boot_web.exists()


def test_cli_build_verify_and_shallow_nonzero_exit(
    synthetic_repo: tuple[Path, dict[str, str]],
    tmp_path: Path,
):
    repo, _shas = synthetic_repo
    state_p = tmp_path / "cli_state.json"
    web_p = tmp_path / "cli_web.json"
    rep_p = tmp_path / "cli_report.json"
    verify_p = tmp_path / "cli_verify.json"

    rc = LH.main([
        "build",
        "--repo", str(repo),
        "--rev", "HEAD",
        "--ref-label", "main",
        "--state", str(state_p),
        "--out", str(web_p),
        "--run-report", str(rep_p),
    ])
    assert rc == 0
    assert (state_p.stat().st_mode & 0o644) == 0o644
    assert (web_p.stat().st_mode & 0o644) == 0o644
    rep = json.loads(rep_p.read_text(encoding="utf-8"))
    assert rep["mode"] == "bootstrap"

    rc_v = LH.main([
        "verify",
        "--repo", str(repo),
        "--rev", "HEAD",
        "--state", str(state_p),
        "--web-data", str(web_p),
        "--json-out", str(verify_p),
    ])
    assert rc_v == 0
    vrep = json.loads(verify_p.read_text(encoding="utf-8"))
    assert vrep["reconcile"][0]["mismatch_count"] == 0
    assert vrep["chain_verify"]["ok"] is True

    shallow = tmp_path / "cli_shallow"
    subprocess.run(
        ["git", "clone", "--depth=1", f"file://{repo}", str(shallow)],
        check=True,
        capture_output=True,
    )
    rc_sh = LH.main([
        "build",
        "--repo", str(shallow),
        "--rev", "HEAD",
        "--state", str(tmp_path / "sh_state.json"),
        "--out", str(tmp_path / "sh_web.json"),
    ])
    assert rc_sh == 1
    assert not (tmp_path / "sh_web.json").exists()
