"""Metal publication rejects invalid routing and keeps CPU chart inputs separate."""

import json
import os
import shlex
from pathlib import Path
import subprocess
import sys

import pytest

import ci_metal_benchmark as metal
from test_ci_duration_contract import load_workflow, named_steps, REPO_ROOT


@pytest.fixture
def sample():
    return {"mode": "multi", "backend": "metal", "fell_back": False,
            "rate_basis": "drain_aligned", "n_drains_in_window": 10,
            "window_sec": 2.0, "window_rays": 20971520, "rays_per_sec": 10485760.0,
            "platform": "macOS ARM64"}


@pytest.mark.parametrize("update", [
    {"backend": "cpu"}, {"fell_back": True}, {"fell_back": 0}, {"fell_back": None},
    {"mode": "single"}, {"rate_basis": "active_short"}, {"rate_basis": "too_few_drains"},
    {"rays_per_sec": 0}, {"rays_per_sec": -1}, {"rays_per_sec": float("nan")},
    {"rays_per_sec": float("inf")}, {"rays_per_sec": True}, {"rays_per_sec": "123"},
    {"window_sec": 0}, {"window_rays": None}, {"n_drains_in_window": 9},
])
def test_reject_invalid_samples(sample, update):
    with pytest.raises(ValueError):
        metal.parse_stdout("[BENCHMARK] " + json.dumps({**sample, **update}))


def test_require_one_complete_json_line(sample):
    line = "[BENCHMARK] " + json.dumps(sample)
    assert metal.parse_stdout("init diagnostics\n" + line + "\n") == sample
    for invalid in ("", "usage: [BENCHMARK] <json>", line + "\n" + line, "[BENCHMARK] {bad"):
        with pytest.raises(ValueError):
            metal.parse_stdout(invalid)


def test_collect_checks_process_and_preserves_scene(tmp_path, monkeypatch, sample):
    config = REPO_ROOT / "examples/bench_config.json"
    out = tmp_path / "probe"
    monkeypatch.setenv("LUMICE_TRACE_BACKEND", "cpu")

    def run(command, **kwargs):
        assert command[-2:] == ["--backend", "metal"]
        document = json.loads(Path(command[3]).read_text())
        original = json.loads(config.read_text())
        original["scene"]["ray_num"] = "infinite"
        assert document == original
        assert "LUMICE_TRACE_BACKEND" not in kwargs["env"]
        assert kwargs["timeout"] < 60
        kwargs["stdout"].write("[BENCHMARK] " + json.dumps(sample) + "\n")
        return subprocess.CompletedProcess(command, 0)

    monkeypatch.setattr(metal.subprocess, "run", run)
    metal.collect(Path("Lumice"), config, out)
    assert json.loads((out / "metal-result.json").read_text()) == sample
    monkeypatch.setattr(metal.subprocess, "run", lambda *a, **kw: subprocess.CompletedProcess(a, 1))
    with pytest.raises(ValueError, match="exited 1"):
        metal.collect(Path("Lumice"), config, out)
    assert not (out / "metal-result.json").exists()


def test_workflow_transforms_cpu_and_metal_without_mixing(tmp_path, sample):
    steps = named_steps(load_workflow()["jobs"]["benchmark-summary"])
    for platform in ("macOS ARM64", "Ubuntu ARM64", "Ubuntu x86_64", "Windows MSVC x86_64"):
        directory = tmp_path / "benchmarks" / ("benchmark-" + platform.replace(" ", "-"))
        directory.mkdir(parents=True)
        (directory / "benchmark-result.txt").write_text("\n".join(json.dumps({
            "mode": mode, "platform": platform, "rays_per_sec": rate,
            "cpu_model": "Fixture CPU", "cores": 4, "workers": workers,
        }) for mode, rate, workers in (("single", 100, 1), ("multi", 300, 4))))
    directory = tmp_path / "benchmarks/benchmark-metal-macos-arm64"
    directory.mkdir()
    source = directory / "metal-result.json"
    source.write_text(json.dumps(sample))
    summary = tmp_path / "summary.md"
    env = {**os.environ, "GITHUB_STEP_SUMMARY": str(summary)}
    for name in ("Generate summary", "Transform benchmark data", "Summarize and transform Metal benchmark"):
        command = steps[name]["run"].replace(
            "python3 scripts/ci_metal_benchmark.py",
            shlex.join([sys.executable, str(REPO_ROOT / "scripts/ci_metal_benchmark.py")]),
        )
        proc = subprocess.run(["bash", "-e", "-o", "pipefail", "-c", command],
                              cwd=tmp_path, env=env, capture_output=True, text=True)
        assert proc.returncode == 0, proc.stdout + proc.stderr
    for suffix, value in (("single", 100), ("multi", 300), ("efficiency", 75)):
        entries = json.loads((tmp_path / f"bench-{suffix}.json").read_text())
        assert len(entries) == 4
        assert {entry["value"] for entry in entries} == {value}
    entries = json.loads((tmp_path / "bench-metal.json").read_text())
    assert entries == [{"name": "macOS ARM64", "unit": "rays/sec", "value": sample["rays_per_sec"],
                        "extra": "Metal; bench_config; 10 drain windows"}]
    assert "Metal GPU Throughput" in summary.read_text()
    assert "OK (no fallback)" in summary.read_text()
    sample["fell_back"] = True
    source.write_text(json.dumps(sample))
    with pytest.raises(ValueError):
        metal.transform(source, tmp_path / "bench-metal.json", summary)
    assert not (tmp_path / "bench-metal.json").exists()
