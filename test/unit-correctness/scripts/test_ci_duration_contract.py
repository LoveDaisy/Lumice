from __future__ import annotations

import importlib.util
import json
import os
import shlex
import subprocess
import sys
from types import SimpleNamespace

import pytest
from pathlib import Path

import yaml

REPO_ROOT = Path(__file__).resolve().parents[3]
WORKFLOW_PATH = REPO_ROOT / ".github" / "workflows" / "ci.yml"
REGISTRY_PATH = REPO_ROOT / "test" / "duration_registry.json"
ENGLISH_DOC_PATH = REPO_ROOT / "doc" / "testing" / "testing-architecture.md"
CHINESE_DOC_PATH = REPO_ROOT / "doc" / "testing" / "testing-architecture_zh.md"
AGENTS_PATH = REPO_ROOT / "AGENTS.md"
def load_workflow():
    return yaml.load(WORKFLOW_PATH.read_text(encoding="utf-8"), Loader=yaml.BaseLoader)


def named_steps(job):
    return {step["name"]: step for step in job["steps"] if "name" in step}


def test_compiler_seed_is_verified_and_saved_before_tests():
    build = load_workflow()["jobs"]["build"]
    steps = build["steps"]
    names = [step.get("name") for step in steps]
    by_name = named_steps(build)
    assert by_name["Build"]["id"] == "build"

    for tool in ("ccache", "sccache"):
        prepare = f"Prepare {tool} seed (main only)"
        stats = f"{tool} statistics (Windows MSVC)" if tool == "sccache" else "ccache statistics (Ubuntu x86_64 / ARM64, macOS)"
        save = f"Save {tool} directory (main only)"
        assert names.index("Build") < names.index(prepare) < names.index(stats) < names.index(save) < names.index("Test")
        assert f"--tool {tool}" in by_name[prepare]["run"]
        assert "steps.build.outcome == 'success'" in by_name[prepare]["if"]
        condition = by_name[save]["if"]
        assert all(
            clause in condition
            for clause in (
                "!cancelled()",
                "github.event_name == 'push'",
                "github.ref == 'refs/heads/main'",
                "steps.build.outcome == 'success'",
                f"steps.{tool}_ready.outcome == 'success'",
                f"steps.{tool}_restore.outputs.cache-hit != 'true'",
            )
        )
        assert by_name[save]["with"]["key"] == f"${{{{ steps.{tool}_restore.outputs.cache-primary-key }}}}"

    assert names.index("Test") < names.index("Save CPM dependencies (main only)")


def test_every_non_build_aggregate_member_has_its_own_target():
    registry = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))
    budgets = registry["phase_budgets"]
    direct = {(budget["job"], budget["phase"]) for budget in budgets}
    aggregates = [budget for budget in budgets if "build" in budget.get("members", [])]
    assert aggregates
    for budget in aggregates:
        for member in budget["members"]:
            if member != "build":
                assert (budget["job"], member) in direct


def test_gui_visual_regression_contract_is_unchanged():
    build = load_workflow()["jobs"]["build"]
    step = named_steps(build)["GUI visual regression (Xvfb + Mesa llvmpipe)"]
    assert 'timeout-minutes' in step and step["timeout-minutes"] == "10"
    assert '--filter "modal_layout,defaults_panel_layout"' in step["run"]
    assert "xvfb-run -a build/Release/static/bin/gui_test" in step["run"]


def test_per_miss_collection_runs_on_every_cache_leg_strictly():
    workflow = load_workflow()
    build = workflow["jobs"]["build"]
    steps = build["steps"]
    names = [step.get("name") for step in steps]
    collect = named_steps(build)["Collect compiler-cache statistics"]
    assert collect["if"] == "always() && (matrix.ccache || matrix.msvc)"
    # Invalid measurement remains an error even though elapsed-time targets warn.
    assert "continue-on-error" not in collect
    run = collect["run"]
    assert "collect_cache_stats.py" in run
    assert "${{ matrix.ccache && 'ccache' || 'sccache' }}" in run
    assert "--phase build" in run
    assert "--report ci-duration/cache-stats.json" in run
    # After Build (the measurement exists) and before the diagnostics that stop
    # the sccache server (the counters must still be readable on Windows).
    assert (
        names.index("Build")
        < names.index("Prepare sccache seed (main only)")
        < names.index("Collect compiler-cache statistics")
        < names.index("sccache statistics (Windows MSVC)")
    )


def test_every_judging_leg_passes_the_cache_report_to_the_checker():
    registry = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))
    per_miss_jobs = {budget["job"] for budget in registry["phase_budgets"] if "per_miss" in budget}
    # All four build-matrix legs carry a per_miss build entry, so all four
    # consume the report — and the report must be passed unconditionally, with
    # no leg-name guard left to desynchronize the workflow from the registry.
    assert per_miss_jobs == {
        "Ubuntu x86_64",
        "Ubuntu ARM64",
        "macOS ARM64",
        "Windows MSVC x86_64",
    }

    check = named_steps(load_workflow()["jobs"]["build"])["Collect and check CTest durations"]["run"]
    assert 'if [ "${{ matrix.name }}"' not in check
    assert "--cache-report ci-duration/cache-stats.json" in check
    workflow_text = WORKFLOW_PATH.read_text(encoding="utf-8")
    assert workflow_text.count("--cache-report ci-duration/cache-stats.json") == 1
    for job_name in ("e2e-test", "e2e-slow"):
        for step in workflow_text_jobs(job_name):
            assert "--cache-report" not in step.get("run", "")


def workflow_text_jobs(job_name):
    return load_workflow()["jobs"][job_name]["steps"]


def test_retired_duration_machinery_has_no_workflow_consumer():
    text = WORKFLOW_PATH.read_text()
    assert "allow-cold-build" not in text and "LUMICE_ALLOW_COLD_BUILD" not in text
    assert "ctest_headroom_tracker" not in text
    registry = json.loads(REGISTRY_PATH.read_text())
    assert registry["version"] == 6
    assert all("machine_factor" not in b for b in registry["phase_budgets"])
    assert not (REPO_ROOT / "scripts/ctest_headroom_tracker.py").exists()


def test_linux_gui_apt_retries_and_avoids_recommended_packages():
    installs = [step for job in load_workflow()["jobs"].values() for step in job.get("steps", [])
                if step.get("name") == "Install Linux GUI dependencies"]
    assert len(installs) == 2
    for step in installs:
        assert "apt-get -o Acquire::Retries=3 update" in step["run"]
        assert "apt-get -o Acquire::Retries=3 install -y --no-install-recommends" in step["run"]


def test_slow_pool_deduplicates_cpu_work_without_dropping_device_anchor():
    slow = load_workflow()["jobs"]["e2e-slow"]
    legs = {leg["name"]: leg for leg in slow["strategy"]["matrix"]["include"]}
    ubuntu = legs["Ubuntu x86_64"]["pytest_args"]
    rest = legs["macOS ARM64 rest"]["pytest_args"]
    cpu_tests = [
        "test_adaptive_allocation_cuts_rare_row_noise_without_moving_the_means",
        "test_fixed_seed_analysis_is_bit_identical_across_ten_sessions_of_one_server",
        "test_relative_ev_breaks_additivity.py", "test_legacy_hot_pixels_hold_the_cmf_ratio",
    ]
    assert all(name in rest and name not in ubuntu for name in cpu_tests)
    assert "test_anchor_backend_agreement" not in rest  # neither ignored nor deselected
    assert "test/parity-cross-backend" in rest
    assert "test/parity-cross-backend/backend/test_divergent_light_parity.py" in legs["macOS ARM64 parity"]["pytest_args"]
    assert "--ignore=test/parity-cross-backend/backend/test_divergent_light_parity.py" in rest
    assert all("test/performance" not in leg["pytest_args"] for leg in legs.values())
    run = named_steps(slow)["Run slow E2E tests"]["run"]
    assert "pytest ${{ matrix.pytest_args }} -n 3 -v -m slow" in run
    assert "e2e-slow-performance" not in run
    assert "phase2-signal" not in WORKFLOW_PATH.read_text()
    # Job-level coverage is unchanged, in particular no path-based skip guards.
    for name in ("e2e-slow", "cuda-compile"):
        guard = load_workflow()["jobs"][name].get("if", "")
        assert "paths" not in guard and "changes" not in guard


@pytest.mark.parametrize("leg_name,cmf_selected", [("Ubuntu x86_64", True), ("macOS ARM64 rest", False)])
def test_hot_pixel_collection_retains_metal_energy_comparison(leg_name, cmf_selected):
    legs = load_workflow()["jobs"]["e2e-slow"]["strategy"]["matrix"]["include"]
    leg = next(leg for leg in legs if leg["name"] == leg_name)
    # Use the real recursive roots and exclusions: --ignore behaves differently
    # for explicit file arguments and would hide a whole-file regression here.
    args = shlex.split(leg["pytest_args"])
    result = subprocess.run(
        [sys.executable, "-m", "pytest", *args, "--collect-only", "-q", "-m", "slow"],
        cwd=REPO_ROOT, capture_output=True, text=True, timeout=60, check=False,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    selected = {line.strip() for line in result.stdout.splitlines() if line.startswith("test/")}
    prefix = "test/e2e-correctness/test_fp32_accum_hot_pixel.py::"
    assert (prefix + "test_legacy_hot_pixels_hold_the_cmf_ratio" in selected) == cmf_selected
    assert prefix + "test_legacy_hot_pixel_energy_matches_metal_to_one_percent" in selected


@pytest.mark.parametrize("route,fell_back", [("legacy", False), ("metal", True)])
def test_device_anchor_probes_before_any_legacy_spread_seed(tmp_path, monkeypatch, route, fell_back):
    path = REPO_ROOT / "test/parity-cross-backend/backend/test_anchor_backend_agreement.py"
    spec = importlib.util.spec_from_file_location("anchor_probe_contract", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    monkeypatch.setattr(module, "_DEVICE_ROUTE", "metal")
    calls = []

    def unavailable(config, backend, seed=42):
        calls.append((json.loads(Path(config).read_text())["scene"]["ray_num"], backend, seed))
        return SimpleNamespace(routed_backend=route, fell_back=fell_back)

    monkeypatch.setattr(module, "_run", unavailable)
    with pytest.raises(pytest.skip.Exception, match="device route unavailable"):
        module.test_device_fused_route_agrees_within_monte_carlo_noise(tmp_path)
    assert calls == [(1024, "metal", 42)]


@pytest.mark.parametrize("system,has_cuda,oracle", [
    ("Darwin", "0", "metal"), ("Linux", "0", "legacy"), ("Linux", "1", "cuda"),
])
def test_lamp_physical_oracles_use_one_route_but_parity_keeps_both(tmp_path, monkeypatch, system, has_cuda, oracle):
    import platform

    monkeypatch.setattr(platform, "system", lambda: system)
    monkeypatch.setenv("LUMICE_HAS_CUDA", has_cuda)
    path = REPO_ROOT / "test/parity-cross-backend/backend/test_divergent_light_parity.py"
    spec = importlib.util.spec_from_file_location("lamp_route_contract", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    for name, test in vars(module).items():
        if name.startswith("test_"):
            for mark in getattr(test, "pytestmark", []):
                if mark.name == "parametrize" and mark.args[0] == "backend":
                    assert mark.args[1] == [oracle], name
    calls = []
    monkeypatch.setattr(module, "_run", lambda doc, path, backend, seed: calls.append(backend))
    monkeypatch.setattr(module, "_assert_replica_parity", lambda cpu, gpu: None)
    module.test_divergent_cpu_gpu_parity("wide", tmp_path)
    assert calls == ["legacy", module._GPU] * len(module._SEEDS)


@pytest.mark.parametrize("event", ["pull_request", "push"])
@pytest.mark.parametrize("leg", ["Ubuntu x86_64", "macOS ARM64 parity", "macOS ARM64 rest"])
def test_slow_duration_evidence_needs_only_correctness(tmp_path, event, leg):
    registry = json.loads(REGISTRY_PATH.read_text())
    job = f"E2E Slow ({leg})"
    budgets = [b for b in registry["phase_budgets"] if b["job"] == job]
    assert [b["phase"] for b in budgets] == ["e2e-slow-correctness"]
    entries = [e for e in registry["entries"] if e["job"] == job]
    assert all(not e["id"].startswith("test/performance/") for e in entries)
    report = tmp_path / "durations-phase1.json"
    report.write_text(json.dumps({e["id"]: 0.1 for e in entries}))
    phases = tmp_path / "e2e-slow-phases"
    phases.mkdir()
    (phases / "correctness.json").write_text(json.dumps({
        "phase": "e2e-slow-correctness", "seconds": 1, "exit_code": 0,
    }))
    run = named_steps(load_workflow()["jobs"]["e2e-slow"])["Check test durations"]["run"]
    run = run.replace("${{ matrix.name }}", leg).replace("$RUNNER_TEMP", str(tmp_path))
    assert "github.event_name" not in run and "--skip-phase" not in run
    result = subprocess.run(["bash", "-e", "-c", run], cwd=REPO_ROOT,
                            capture_output=True, text=True,
                            env={**os.environ, "GITHUB_EVENT_NAME": event})
    assert result.returncode == 0, result.stdout + result.stderr
    assert "::warning" not in result.stdout + result.stderr


def test_metal_history_is_main_only_and_separate_from_cpu_curves():
    jobs = load_workflow()["jobs"]
    for name in ("bench-ipo", "benchmark-summary"):
        assert "github.event_name == 'push' && github.ref == 'refs/heads/main'" in jobs[name]["if"]
    collect = named_steps(jobs["bench-ipo"])["Benchmark Metal (drain-aligned trend)"]
    assert collect["if"] == "matrix.name == 'macOS ARM64'"
    assert collect["timeout-minutes"] == "1"
    assert "ci_metal_benchmark.py collect" in collect["run"]
    steps = named_steps(jobs["benchmark-summary"])
    stores = [s["with"] for s in steps.values() if "github-action-benchmark" in s.get("uses", "")]
    assert [s["name"] for s in stores] == [
        "Single-worker Throughput", "Multi-worker Throughput", "Parallel Efficiency", "Metal GPU Throughput",
    ]
    assert all(s["benchmark-data-dir-path"] == "bench" for s in stores)
    metal = stores[-1]
    assert metal["output-file-path"] == "bench-metal.json"
    assert metal["tool"] == "customBiggerIsBetter" and metal["comment-on-alert"] == "true"
    assert metal["alert-threshold"] == "200%"
