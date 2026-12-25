"""Exercise test.sh's slow scope, shared-lib completeness check, and full/pr parallel GUI.

Covers:
  1. `./scripts/test.sh slow` runs Release shared-build freshness + slow-e2e only
     (no static build, GUI, CTest, fast-e2e, or Windows leg), checks and binds
     `build/Release/shared/bin/Lumice` when `LUMICE_BIN` is unset, and enforces
     slow-pool preflight.
  2. `ensure_shared_lib` pins slow/pr to the Release output tree (`build/Release/shared`)
     independently of static `CMAKE_BUILD_TYPE`, refuses to let install-tree copies mask
     missing Release libraries, verifies liblumice_testapi, liblumice, and (for non-CUDA
     configures) liblumice_analytic — plus `build/Release/shared/bin/Lumice` in `slow`
     when `LUMICE_BIN` is unset — for both presence and freshness, and fails early if a
     build exits 0 without producing every required artifact.
  3. `full` and `pr` execute gui-correctness via scripts/gui_parallel.py while
     keeping gui-real-timing serial; `pr --skip-gui` skips both GUI layers cleanly.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

import pytest

from _script_fixtures import python_script

SCRIPT = Path(__file__).resolve().parents[3] / "scripts" / "test.sh"
ROOTS = ["test/e2e-correctness", "test/performance", "test/extra correctness"]
pytestmark = pytest.mark.skipif(shutil.which("bash") is None, reason="test.sh needs bash")


def _write(path: Path, text: str, *, executable: bool = False) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    if executable:
        path.chmod(0o755)
    return path


def _config(root: Path, roots: list[str], *, with_addopts: bool = True) -> None:
    addopts = 'addopts = ["-m", "not slow"]\n' if with_addopts else ""
    _write(
        root / "pyproject.toml",
        "[tool.pytest.ini_options]\ntestpaths = [\n"
        + "".join(f"    {json.dumps(path)},\n" for path in roots)
        + f']\n{addopts}markers = ["slow: slow pool"]\n',
    )


def _touch_mtime(path: Path, mtime: float) -> None:
    os.utime(path, (mtime, mtime))


@pytest.fixture
def sandbox(tmp_path: Path):
    _write(tmp_path / "scripts/test.sh", SCRIPT.read_text(encoding="utf-8"))
    _config(tmp_path, ROOTS)
    for i, root in enumerate(ROOTS):
        _write(
            tmp_path / root / f"test_case_{i}.py",
            "import pytest\n"
            "@pytest.mark.slow\ndef test_slow(): pass\n"
            "def test_fast(): pass\n",
        )
    _write(tmp_path / "build/cmake_build/static/CMakeCache.txt",
           "CMAKE_BUILD_TYPE:STRING=Release\nBUILD_TEST:BOOL=ON\nBUILD_GUI:BOOL=ON\n")
    _write(tmp_path / "test/__init__.py", "")
    _write(tmp_path / "test/e2e/__init__.py", "")
    # Mirror real test/e2e/capi_runner.py::lib_candidates search order, including
    # install-tree and build-tree fallbacks, so tests exercise real candidate filtering.
    _write(
        tmp_path / "test/e2e/capi_runner.py",
        'def lib_candidates(root, build_type="Release"):\n'
        '    return [\n'
        '        root / "build" / build_type / "shared" / "lib" / "liblumice_testapi.dylib",\n'
        '        root / "build" / build_type / "shared" / "lib" / "liblumice_testapi.so",\n'
        '        root / "build" / "cmake_install" / "shared" / "liblumice_testapi.dylib",\n'
        '        root / "build" / "cmake_install" / "shared" / "liblumice_testapi.so",\n'
        '        root / "build" / "cmake_install" / "shared" / "lib" / "liblumice_testapi.dylib",\n'
        '        root / "build" / "cmake_install" / "shared" / "lib" / "liblumice_testapi.so",\n'
        '        root / "build" / "cmake_build" / "shared" / "liblumice_testapi.dylib",\n'
        '        root / "build" / "cmake_build" / "shared" / "liblumice_testapi.so",\n'
        '    ]\n',
    )
    # Default build.sh stub mirrors `./scripts/build.sh -sj <build_type>`:
    # writes all three shared libraries and the build-tree CLI into
    # build/<BuildType>/shared/{lib,bin} (plus install copy for Release).
    _write(
        tmp_path / "scripts/build.sh",
        python_script('''import json
from pathlib import Path
import sys

log = Path("build-sh-calls.jsonl")
with log.open("a", encoding="utf-8") as out:
    out.write(json.dumps(sys.argv[1:]) + "\\n")

mode_file = Path("build-sh-mode.json")
mode = json.loads(mode_file.read_text(encoding="utf-8")) if mode_file.exists() else {}
rc = mode.get("rc", 0)
if rc != 0:
    sys.exit(rc)

build_arg = sys.argv[-1].lower() if len(sys.argv) > 1 else "release"
build_type = {"debug": "Debug", "release": "Release", "minsizerel": "MinSizeRel"}.get(
    build_arg, "Release"
)

lib_dir = Path("build") / build_type / "shared" / "lib"
lib_dir.mkdir(parents=True, exist_ok=True)
Path("build/cmake_build/shared").mkdir(parents=True, exist_ok=True)
for name in mode.get("libs", ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"]):
    (lib_dir / name).write_text("stub", encoding="utf-8")
if mode.get("create_cli", True):
    build_cli = Path("build") / build_type / "shared" / "bin" / "Lumice"
    build_cli.parent.mkdir(parents=True, exist_ok=True)
    build_cli.write_text("#!/bin/sh\\nexit 0\\n", encoding="utf-8")
    build_cli.chmod(0o755)
    if build_type != "Debug":
        install_cli = Path("build/cmake_install/shared/Lumice")
        install_cli.parent.mkdir(parents=True, exist_ok=True)
        install_cli.write_text("#!/bin/sh\\nexit 0\\n", encoding="utf-8")
        install_cli.chmod(0o755)
'''),
        executable=True,
    )
    # Record every invocation of scripts/gui_parallel.py and forward to the binary.
    _write(
        tmp_path / "scripts/gui_parallel.py",
        python_script('''import json
from pathlib import Path
import subprocess
import sys

argv = sys.argv[1:]
with Path("gui-parallel-calls.jsonl").open("a", encoding="utf-8") as out:
    out.write(json.dumps(argv) + "\\n")
if argv[:1] == ["--output-root"]:
    argv = argv[2:]
raise SystemExit(subprocess.call(argv))
'''),
    )
    for bt in ("Release", "Debug"):
        _write(
            tmp_path / f"build/{bt}/static/bin/gui_test",
            python_script('''import json
from pathlib import Path
import sys

with Path("gui-test-calls.jsonl").open("a", encoding="utf-8") as out:
    out.write(json.dumps(sys.argv[1:]) + "\\n")
'''),
            executable=True,
        )
        _write(
            tmp_path / f"build/{bt}/static/bin/gui_unit_test",
            "#!/bin/sh\nprintf 'ran\\n' >> gui-unit-calls\nexit 0\n",
            executable=True,
        )

    bin_dir = tmp_path / "bin"
    _write(bin_dir / "cmake", '#!/bin/sh\nprintf "%s\\n" "$*" >> cmake-calls\nexit 0\n', executable=True)
    _write(bin_dir / "ctest", '#!/bin/sh\nprintf "%s\\n" "$*" >> ctest-calls\nexit 0\n', executable=True)
    _write(bin_dir / "python3", f'#!/bin/sh\nexec "{sys.executable}" "$@"\n', executable=True)
    _write(
        bin_dir / "pytest",
        python_script('''import json
import os
from pathlib import Path
import subprocess
import sys

args = sys.argv[1:]
collect_args = []
i = 0
while i < len(args):
    if args[i] == "-n":
        i += 2
    else:
        collect_args.append(args[i])
        i += 1
result = subprocess.run([sys.executable, "-m", "pytest", *collect_args, "--collect-only", "-q"],
                        capture_output=True, text=True)
print(result.stdout, end="")
print(result.stderr, end="", file=sys.stderr)
ids = [line for line in result.stdout.splitlines() if "::" in line]
with Path("pytest-calls.jsonl").open("a", encoding="utf-8") as out:
    out.write(json.dumps({
        "argv": args,
        "ids": ids,
        "lumice_bin": os.environ.get("LUMICE_BIN"),
        "exit": result.returncode,
    }) + "\\n")
sys.exit(result.returncode)
'''),
        executable=True,
    )
    env = {key: value for key, value in os.environ.items() if not key.startswith("PYTEST_")}
    env.update(
        PATH=str(bin_dir) + os.pathsep + env["PATH"],
        CI="",
        LUMICE_SKIP_GUI_TESTS="",
        LUMICE_WIN_QUICK_LEG="",
        PYTEST_DISABLE_PLUGIN_AUTOLOAD="1",
    )
    env.pop("LUMICE_LIB", None)
    env.pop("LUMICE_BIN", None)
    return tmp_path, env


def _read_jsonl(path: Path) -> list:
    if not path.exists():
        return []
    return [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines() if line]


def _run(sandbox, *args: str, extra_env: dict[str, str] | None = None):
    root, base_env = sandbox
    env = dict(base_env)
    if extra_env:
        env.update(extra_env)
    return subprocess.run(
        ["bash", "scripts/test.sh", *args],
        cwd=root,
        env=env,
        capture_output=True,
        text=True,
        timeout=30,
    )


def _populate_shared_libs(
    root: Path,
    names: list[str],
    *,
    build_type: str = "Release",
    mtime: float | None = None,
) -> Path:
    lib_dir = root / "build" / build_type / "shared" / "lib"
    lib_dir.mkdir(parents=True, exist_ok=True)
    for name in names:
        p = _write(lib_dir / name, "stub")
        if mtime is not None:
            _touch_mtime(p, mtime)
    return lib_dir


def _populate_shared_cli(
    root: Path,
    *,
    build_type: str = "Release",
    mtime: float | None = None,
    executable: bool = True,
) -> Path:
    cli = _write(
        root / "build" / build_type / "shared" / "bin" / "Lumice",
        "#!/bin/sh\nexit 0\n",
        executable=executable,
    )
    if mtime is not None:
        _touch_mtime(cli, mtime)
    return cli


# ---------------------------------------------------------------------------
# --help
# ---------------------------------------------------------------------------


def test_help_documents_slow_and_updated_full_pr_semantics(sandbox):
    result = _run(sandbox, "--help")
    assert result.returncode == 0, result.stderr
    assert "<quick|gui|slow|full|pr|inner>" in result.stdout
    assert "./scripts/test.sh pr [--skip-gui]" in result.stdout
    assert "slow:" in result.stdout
    assert "liblumice_analytic" in result.stdout
    assert "build/Release/shared/bin/Lumice" in result.stdout
    assert "parallel GUI correctness + serial real-timing GUI" in result.stdout
    assert "Never stack quick and pr" in result.stdout


# ---------------------------------------------------------------------------
# slow scope
# ---------------------------------------------------------------------------


def test_slow_scope_runs_only_shared_lib_and_slow_e2e(sandbox):
    root, _ = sandbox
    _populate_shared_libs(root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"])
    build_cli = _populate_shared_cli(root)
    # Remove static cache completely to prove slow needs no static tree.
    (root / "build/cmake_build/static/CMakeCache.txt").unlink()
    # Even without addopts, slow explicitly passes -m slow and does not depend on addopts.
    _config(root, ROOTS, with_addopts=False)

    result = _run(sandbox, "slow", extra_env={"LUMICE_WIN_QUICK_LEG": "1"})
    assert result.returncode == 0, result.stdout + result.stderr
    assert "scope=slow" in result.stdout and "build_type=Release" in result.stdout and "flavor=shared" in result.stdout
    assert "RESULT: PASS" in result.stdout
    assert "[SKIP] shared-lib" in result.stdout
    assert "[PASS] slow-e2e" in result.stdout

    # None of static build, ctest, fast-e2e, gui, or win-quick-leg may run.
    assert not (root / "cmake-calls").exists()
    assert not (root / "ctest-calls").exists()
    assert not (root / "gui-unit-calls").exists()
    assert not (root / "gui-test-calls.jsonl").exists()
    assert not (root / "gui-parallel-calls.jsonl").exists()
    assert "win-quick-leg" not in result.stdout

    calls = _read_jsonl(root / "pytest-calls.jsonl")
    assert len(calls) == 2, calls
    assert calls[0]["argv"] == [ROOTS[0], ROOTS[2], "-n", "3", "-m", "slow"]
    assert calls[1]["argv"] == ["test/performance", "-m", "slow"]
    expected_cli = str(build_cli.resolve())
    assert calls[0]["lumice_bin"] == expected_cli
    assert calls[1]["lumice_bin"] == expected_cli


def test_slow_scope_preserves_caller_lumice_bin_without_requiring_shared_cli(sandbox):
    root, _ = sandbox
    # Only the three shared libs exist; build/Release/shared/bin/Lumice is absent.
    _populate_shared_libs(root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"])
    caller_cli = str(root / "custom-lumice")

    result = _run(sandbox, "slow", extra_env={"LUMICE_BIN": caller_cli})
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[SKIP] shared-lib" in result.stdout
    assert not (root / "build-sh-calls.jsonl").exists()
    calls = _read_jsonl(root / "pytest-calls.jsonl")
    assert len(calls) == 2, calls
    assert calls[0]["lumice_bin"] == caller_cli
    assert calls[1]["lumice_bin"] == caller_cli


def test_slow_scope_rejects_extra_arguments(sandbox):
    result = _run(sandbox, "slow", "--skip-gui")
    assert result.returncode == 2
    assert "unexpected extra arguments" in result.stderr


def test_slow_scope_preflights_testpaths_before_shared_build(sandbox):
    root, _ = sandbox
    _config(root, [ROOTS[0]])
    result = _run(sandbox, "slow")
    assert result.returncode == 2
    assert "testpaths" in result.stderr
    assert not (root / "build-sh-calls.jsonl").exists()
    assert not (root / "pytest-calls.jsonl").exists()


# ---------------------------------------------------------------------------
# ensure_shared_lib Release pinning & completeness (libraries + shared CLI)
# ---------------------------------------------------------------------------


@pytest.mark.parametrize("scope", ["slow", "pr"])
@pytest.mark.parametrize("present,expected_missing", [
    (["liblumice_testapi.so"], "liblumice.so"),
    (["liblumice_testapi.so", "liblumice.so"], "liblumice_analytic.so"),
    (["liblumice_testapi.so", "liblumice_analytic.so"], "liblumice.so"),
])
def test_ensure_shared_lib_rebuilds_when_required_sibling_missing_non_cuda(
    sandbox, scope, present, expected_missing
):
    root, _ = sandbox
    _populate_shared_libs(root, present)
    extra = {"CI": "1"} if scope == "pr" else {}
    result = _run(sandbox, scope, extra_env=extra)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert "[PASS] shared-lib" in result.stdout
    assert expected_missing in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]
    assert (root / "build/cmake_build/shared/.lumice_test_sh_build_stamp").exists()


@pytest.mark.parametrize("scope", ["slow", "pr"])
@pytest.mark.parametrize("release_present", [["liblumice_testapi.so"], []])
def test_shared_check_pins_release_even_when_static_is_debug_and_debug_shared_is_complete(
    sandbox, scope, release_present
):
    """Static Debug tree + complete Debug shared tree must never hide missing Release shared libs."""
    root, _ = sandbox
    _write(
        root / "build/cmake_build/static/CMakeCache.txt",
        "CMAKE_BUILD_TYPE:STRING=Debug\nBUILD_TEST:BOOL=ON\nBUILD_GUI:BOOL=ON\n",
    )
    _populate_shared_libs(
        root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"], build_type="Debug"
    )
    _populate_shared_cli(root, build_type="Debug")
    if release_present:
        _populate_shared_libs(root, release_present, build_type="Release")

    extra = {"CI": "1"} if scope == "pr" else {}
    result = _run(sandbox, scope, extra_env=extra)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert "[PASS] shared-lib" in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]
    if scope == "slow":
        assert "build_type=Release" in result.stdout
        calls = _read_jsonl(root / "pytest-calls.jsonl")
        expected_cli = str((root / "build/Release/shared/bin/Lumice").resolve())
        assert [c["lumice_bin"] for c in calls] == [expected_cli, expected_cli]


@pytest.mark.parametrize("scope", ["slow", "pr"])
@pytest.mark.parametrize("release_has_siblings", [False, True])
def test_install_tree_shared_libs_never_mask_missing_release_testapi(
    sandbox, scope, release_has_siblings
):
    """Complete build/cmake_install/shared copies must not mask missing build/Release/shared testapi."""
    root, _ = sandbox
    for install_dir in (root / "build/cmake_install/shared", root / "build/cmake_install/shared/lib"):
        for name in ("liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"):
            _write(install_dir / name, "install-copy")
    _write(root / "build/cmake_install/shared/Lumice", "#!/bin/sh\nexit 0\n", executable=True)
    if release_has_siblings:
        _populate_shared_libs(root, ["liblumice.so", "liblumice_analytic.so"], build_type="Release")
        _populate_shared_cli(root, build_type="Release")

    extra = {"CI": "1"} if scope == "pr" else {}
    result = _run(sandbox, scope, extra_env=extra)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert "[PASS] shared-lib" in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]


def test_slow_rebuilds_when_libs_only_build_is_missing_shared_cli(sandbox):
    """Three fresh Release libs without build/Release/shared/bin/Lumice must rebuild and bind LUMICE_BIN."""
    root, _ = sandbox
    _populate_shared_libs(root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"])

    result = _run(sandbox, "slow")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert "[PASS] shared-lib" in result.stdout
    assert "build/Release/shared/bin/Lumice" in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]
    calls = _read_jsonl(root / "pytest-calls.jsonl")
    assert len(calls) == 2, calls
    expected_cli = str((root / "build/Release/shared/bin/Lumice").resolve())
    assert calls[0]["lumice_bin"] == expected_cli
    assert calls[1]["lumice_bin"] == expected_cli


def test_slow_fails_early_if_rebuild_succeeds_without_shared_cli(sandbox):
    """If build.sh exits 0 without producing build/Release/shared/bin/Lumice, slow must fail before pytest."""
    root, _ = sandbox
    _populate_shared_libs(root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"])
    _write(root / "build-sh-mode.json", json.dumps({"create_cli": False}))

    result = _run(sandbox, "slow")
    assert result.returncode == 1, result.stdout + result.stderr
    assert "RESULT: FAIL" in result.stdout
    assert "[FAIL] shared-lib" in result.stdout
    assert "build/Release/shared/bin/Lumice" in result.stdout
    assert "[SKIP] slow-e2e" in result.stdout
    assert not (root / "build/cmake_build/shared/.lumice_test_sh_build_stamp").exists()
    assert not (root / "pytest-calls.jsonl").exists()


def test_slow_rebuilds_when_shared_cli_is_stale_even_when_all_libs_are_fresh(sandbox):
    """Stale build/Release/shared/bin/Lumice must trigger rebuild even if all 3 shared libs are newer."""
    root, _ = sandbox
    _populate_shared_libs(
        root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"], mtime=3000.0
    )
    _populate_shared_cli(root, mtime=1000.0)
    src = _write(root / "src/main.cpp", "// modified\n")
    _touch_mtime(root / "src", 500.0)
    _touch_mtime(src, 2000.0)

    result = _run(sandbox, "slow")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[PASS] shared-lib" in result.stdout
    assert "stale (src/main.cpp is newer)" in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]


def test_old_install_cli_never_masks_missing_or_newer_build_tree_cli(sandbox):
    """build/cmake_install/shared/Lumice must neither satisfy missing build CLI nor shadow newer build CLI."""
    root, _ = sandbox
    _populate_shared_libs(
        root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"], mtime=3000.0
    )
    old_install_cli = _write(
        root / "build/cmake_install/shared/Lumice", "#!/bin/sh\nexit 0\n", executable=True
    )
    _touch_mtime(old_install_cli, 1000.0)

    # Case 1: build/Release/shared/bin/Lumice is absent while install CLI exists -> must rebuild.
    result = _run(sandbox, "slow")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[PASS] shared-lib" in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]
    expected_cli = str((root / "build/Release/shared/bin/Lumice").resolve())
    calls = _read_jsonl(root / "pytest-calls.jsonl")
    assert [c["lumice_bin"] for c in calls] == [expected_cli, expected_cli]

    # Case 2: both old install CLI and fresh build-tree CLI exist -> skip rebuild, bind build-tree CLI.
    (root / "build-sh-calls.jsonl").unlink()
    (root / "pytest-calls.jsonl").unlink()
    _touch_mtime(old_install_cli, 1000.0)
    _populate_shared_cli(root, mtime=4000.0)
    result = _run(sandbox, "slow")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[SKIP] shared-lib" in result.stdout
    assert not (root / "build-sh-calls.jsonl").exists()
    calls = _read_jsonl(root / "pytest-calls.jsonl")
    assert [c["lumice_bin"] for c in calls] == [expected_cli, expected_cli]


def test_slow_fails_early_when_caller_lumice_lib_set_without_lumice_bin_or_shared_cli(sandbox):
    """Caller-supplied LUMICE_LIB skips rebuild, so missing shared CLI with unset LUMICE_BIN fails early."""
    root, _ = sandbox
    lib_dir = _populate_shared_libs(root, ["liblumice_testapi.so"])

    result = _run(sandbox, "slow", extra_env={"LUMICE_LIB": str(lib_dir / "liblumice_testapi.so")})
    assert result.returncode == 1, result.stdout + result.stderr
    assert "[FAIL] shared-lib" in result.stdout
    assert "build/Release/shared/bin/Lumice" in result.stdout
    assert "[SKIP] slow-e2e" in result.stdout
    assert not (root / "build-sh-calls.jsonl").exists()
    assert not (root / "pytest-calls.jsonl").exists()


@pytest.mark.parametrize("cache_type", ["BOOL", "UNINITIALIZED"])
def test_ensure_shared_lib_skips_analytic_requirement_on_cuda_configure(sandbox, cache_type):
    root, _ = sandbox
    _write(
        root / "build/cmake_build/shared/CMakeCache.txt",
        f"BUILD_SHARED_LIBS:{cache_type}=ON\nLUMICE_CUDA_ENABLED:BOOL=ON\n",
    )
    _populate_shared_libs(root, ["liblumice_testapi.so", "liblumice.so"])
    _populate_shared_cli(root)

    result = _run(sandbox, "slow")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[SKIP] shared-lib" in result.stdout
    assert not (root / "build-sh-calls.jsonl").exists()


def test_ensure_shared_lib_still_requires_liblumice_on_cuda_configure(sandbox):
    root, _ = sandbox
    _write(
        root / "build/cmake_build/shared/CMakeCache.txt",
        "BUILD_SHARED_LIBS:BOOL=ON\nLUMICE_CUDA_ENABLED:BOOL=ON\n",
    )
    _populate_shared_libs(root, ["liblumice_testapi.so"])
    _write(
        root / "build-sh-mode.json",
        json.dumps({"libs": ["liblumice_testapi.so", "liblumice.so"]}),
    )

    result = _run(sandbox, "slow")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[PASS] shared-lib" in result.stdout
    assert "liblumice.so" in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]


@pytest.mark.parametrize("source", [
    "src/core/foo.cpp", "test/support/lumice_test_api.h",
    "test/support/lumice_test_api.cpp", "cmake/export_surfaces.cmake",
])
def test_ensure_shared_lib_detects_stale_sibling_even_when_testapi_is_fresh(sandbox, source):
    root, _ = sandbox
    lib_dir = _populate_shared_libs(
        root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"], mtime=1000.0
    )
    _populate_shared_cli(root, mtime=3000.0)
    src = _write(root / source, "// modified\n")
    for parent in src.parents:
        if parent == root:
            break
        _touch_mtime(parent, 500.0)
    _touch_mtime(src, 2000.0)
    # Partial rebuild touched only liblumice_testapi and CLI, leaving liblumice stale.
    _touch_mtime(lib_dir / "liblumice_testapi.so", 3000.0)

    result = _run(sandbox, "slow")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[PASS] shared-lib" in result.stdout
    assert f"stale ({source} is newer)" in result.stdout
    assert _read_jsonl(root / "build-sh-calls.jsonl") == [["-sj", "release"]]


@pytest.mark.parametrize("built_libs,missing_name", [
    (["liblumice_testapi.so", "liblumice.so"], "liblumice_analytic.so"),
    (["liblumice_testapi.so", "liblumice_analytic.so"], "liblumice.so"),
])
def test_ensure_shared_lib_fails_if_build_succeeds_without_required_library(
    sandbox, built_libs, missing_name
):
    root, _ = sandbox
    _write(root / "build-sh-mode.json", json.dumps({"libs": built_libs}))

    result = _run(sandbox, "slow")
    assert result.returncode == 1, result.stdout + result.stderr
    assert "RESULT: FAIL" in result.stdout
    assert "[FAIL] shared-lib" in result.stdout
    assert missing_name in result.stdout
    assert "[SKIP] slow-e2e" in result.stdout
    assert not (root / "build/cmake_build/shared/.lumice_test_sh_build_stamp").exists()
    assert not (root / "pytest-calls.jsonl").exists()


# ---------------------------------------------------------------------------
# full / pr parallel gui-correctness, serial gui-real-timing, pr --skip-gui
# ---------------------------------------------------------------------------


@pytest.mark.parametrize("scope", ["full", "pr"])
def test_full_and_pr_run_gui_correctness_parallel_and_real_timing_serial(sandbox, scope):
    root, _ = sandbox
    _populate_shared_libs(root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"])

    result = _run(sandbox, scope)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert "[PASS] gui-correctness" in result.stdout
    assert "[PASS] gui-real-timing" in result.stdout

    parallel_calls = _read_jsonl(root / "gui-parallel-calls.jsonl")
    assert len(parallel_calls) == 1, parallel_calls
    expected_root = str((root / "build/gui-parallel-runs").resolve())
    assert parallel_calls[0][:4] == [
        "--output-root", expected_root,
        "build/Release/static/bin/gui_test", "--fixed-dt",
    ]
    assert parallel_calls[0][4] == "--filter"
    assert parallel_calls[0][5].startswith("-perf_test,")
    assert parallel_calls[0][6:] == ["--no-user-config"]

    gui_calls = _read_jsonl(root / "gui-test-calls.jsonl")
    assert len(gui_calls) == 2, gui_calls
    # First call came through gui_parallel.py with --fixed-dt.
    assert gui_calls[0][0] == "--fixed-dt"
    # Second call (real-timing) went directly to gui_test without --fixed-dt or gui_parallel.py.
    assert gui_calls[1][0] == "--filter"
    assert gui_calls[1][1].startswith("perf_test,")
    assert "--fixed-dt" not in gui_calls[1]


def test_pr_skip_gui_skips_both_gui_layers_without_skipping_other_layers(sandbox):
    root, _ = sandbox
    _populate_shared_libs(root, ["liblumice_testapi.so", "liblumice.so", "liblumice_analytic.so"])

    result = _run(sandbox, "pr", "--skip-gui")
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert re.search(r"\[SKIP\] gui-correctness\s+0s\s+\(--skip-gui passed\)", result.stdout)
    assert re.search(r"\[SKIP\] gui-real-timing\s+0s\s+\(--skip-gui passed\)", result.stdout)
    assert "[PASS] ctest" in result.stdout
    assert "[PASS] fast-e2e" in result.stdout
    assert "[SKIP] shared-lib" in result.stdout
    assert "[PASS] slow-e2e" in result.stdout
    assert not (root / "gui-parallel-calls.jsonl").exists()
    assert not (root / "gui-test-calls.jsonl").exists()
    assert len(_read_jsonl(root / "pytest-calls.jsonl")) == 3


def test_pr_rejects_unknown_option(sandbox):
    result = _run(sandbox, "pr", "--bogus")
    assert result.returncode == 2
    assert "pr: unknown option: --bogus" in result.stderr
