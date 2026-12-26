"""Regression guard: a CPU ray path of up to 64 hits is stored, copied and read
whole, however many long paths one layer, one batch or one buffer holds.

Root cause of the defect this guards against: a recorder kept a ray's first 15
faces inline and the rest in a per-buffer arena whose slots were numbered by a
16-bit cursor. The cursor was rewound once per MS layer, so within a layer it
counted every long path of every hit and every small batch. Past 65,534 it
wrapped, and a Release build then allocated and copied out of bounds
(`FATAL: RayBuffer::DupOverflowSlot`, exit by SIGABRT). A thin plate at
max_hits=64 gets there inside ONE default 128-ray dispatch, so nothing about the
shipped defaults kept a user away from it. The two-level storage is retired: a
recorder is now a single self-contained value, with no slot to number or run out
of, and a continuation pool stores no path at all.

Three regimes, so that a future change is caught whichever accumulation it
breaks:
  - default dispatch: one 128-ray dispatch through two MS layers with three
    crystal populations and a raypath colour rule. The second layer's
    continuation pool is many times the dispatch size, which is how the cursor
    ran out with every knob at its default.
  - many small batches: a 2048-ray dispatch at the default geom_clock of 32.
  - one batch: the same dispatch at geom_clock 2048, where a single small batch
    exhausts the cursor by itself.

Both CPU routes run every regime. They are different code paths over the same
storage: the default CPU pool (Simulator::SimulateOneWavelength) and the
explicit CpuTraceBackend, whose hit loop rewinds its own workspace per
32-ray batch and so never reached the old cursor limit. The second route
therefore guards "stays safe" rather than "was red"; it is pinned by the log
line that announces it, because the environment variable that selects it is
easy to get wrong: `LUMICE_TRACE_BACKEND=cpu` is not a valid value, and an
invalid value only logs a warning and falls back to the default CPU pool. A
sentinel that relied on it would pass without ever running the backend it
names. So every case asserts its route from stderr:
  - no `falling back` at all: neither an unknown override nor a per-batch
    compatibility fallback happened;
  - the explicit route announced itself with `routing via CpuTraceBackend`;
  - the default route announced no backend: CreateBackend logs `routing via`
    the moment it returns one, so its absence means the legacy CPU loop ran.

Runs in about 0.1 s per case, so it stays in the default `pytest -v` PR gate.
"""

from __future__ import annotations

import json
import os
import subprocess
from pathlib import Path

import pytest

from test.e2e.runner import find_lumice_binary

ROUTES = ["default_cpu_pool", "cpu_backend"]

WIDTH, HEIGHT = 320, 180
# One default dispatch. Kept at the shipped size on purpose: the proposition is
# that the defaults themselves are safe, not that some larger budget is.
DEFAULT_DISPATCH_RAYS = 128
# One dispatch whole, at the default small-batch size and at one batch.
LARGE_DISPATCH_RAYS = 2048


def _plate(crystal_id: int, height: float, zenith: dict) -> dict:
    return {
        "id": crystal_id,
        "type": "prism",
        "shape": {"height": height},
        "axis": {
            "azimuth": {"type": "uniform", "mean": 0.0, "std": 360.0},
            "zenith": zenith,
            "roll": {"type": "uniform", "mean": 0.0, "std": 360.0},
        },
    }


def _render() -> list[dict]:
    return [
        {
            "id": 1,
            "lens": {"type": "rectangular", "fov": 180.0},
            "resolution": [WIDTH, HEIGHT],
            "view": {"azimuth": 0.0, "elevation": 0.0, "roll": 0.0},
            "visible": "full",
        }
    ]


def _scene(ray_num: int, scattering: list[dict]) -> dict:
    return {
        # A low sun on a thin plate with its axis horizontal: long chains of
        # total internal reflection, the paths that outgrow 15 faces.
        "light_source": {
            "type": "sun",
            "altitude": 5.0,
            "azimuth": 0.0,
            "diameter": 0.5,
            "spectrum": [{"wavelength": 550, "weight": 1.0}],
        },
        "max_hits": 64,
        "ray_num": ray_num,
        "scattering": scattering,
    }


def _two_layer_config(ray_num: int) -> dict:
    """Three crystal populations over two MS layers, plus a raypath colour rule.

    Layer 0 splits between a thin plate and a thicker, tilted one, so the layer
    iterates several (crystal, filter, colour) placements; most of what leaves
    it continues into layer 1, the thin plate again.
    """
    return {
        "crystal": [
            _plate(1, 0.08, {"type": "no_random", "mean": 0.0}),
            _plate(2, 0.2, {"type": "gauss", "mean": 0.0, "std": 5.0}),
        ],
        "filter": [{"id": 1, "type": "raypath", "raypath": [3, 5], "symmetry": "PBD"}],
        "raypath_color": [
            {
                "name": "parhelia",
                "color": [1.0, 0.5, 0.2],
                "match": [{"layer": 0, "crystal": 1, "filter": 1}],
            }
        ],
        "render": _render(),
        "scene": _scene(
            ray_num,
            [
                {
                    "prob": 0.9,
                    "entries": [
                        {"crystal": 1, "proportion": 60.0},
                        {"crystal": 2, "proportion": 40.0},
                    ],
                },
                {"prob": 0.0, "entries": [{"crystal": 1, "proportion": 100.0}]},
            ],
        ),
    }


def _one_layer_config(ray_num: int) -> dict:
    """One layer of the thin plate behind an entry/exit filter of up to 64 hits."""
    return {
        "crystal": [_plate(1, 0.08, {"type": "no_random", "mean": 0.0})],
        "filter": [
            {
                "id": 1,
                "type": "entry_exit",
                "entry": 3,
                "exit": 5,
                "min_len": 1,
                "max_len": 64,
                "action": "filter_in",
                "symmetry": "PBD",
            }
        ],
        "render": _render(),
        "scene": _scene(
            ray_num,
            [{"prob": 0.0, "entries": [{"crystal": 1, "proportion": 100.0, "filter": 1}]}],
        ),
    }


def _run(tmp_path: Path, config: dict, route: str, overrides: dict[str, str]) -> subprocess.CompletedProcess:
    """Run one config on one CPU route under a LUMICE_*-free environment plus `overrides`."""
    config_path = tmp_path / "config.json"
    config_path.write_text(json.dumps(config), encoding="utf-8")
    env = {key: value for key, value in os.environ.items() if not key.startswith("LUMICE_")}
    args = []
    if route == "cpu_backend":
        env["LUMICE_TRACE_BACKEND"] = "cpu_backend"
    else:
        args = ["--backend", "cpu"]
    env.update(overrides)
    return subprocess.run(
        [str(find_lumice_binary()), "-f", str(config_path), "--seed", "42", "--format", "npy", *args],
        cwd=tmp_path,
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
    )


def _assert_ran_whole(result: subprocess.CompletedProcess, route: str, ray_num: int, tmp_path: Path) -> None:
    assert "falling back" not in result.stderr, (
        "the run did not stay on its route\n"
        f"route={route}\nstderr:\n{result.stderr}"
    )
    if route == "cpu_backend":
        assert "routing via CpuTraceBackend" in result.stderr, (
            "CpuTraceBackend was requested but never announced: this case ran another route\n"
            f"stderr:\n{result.stderr}"
        )
    else:
        assert "routing via" not in result.stderr, (
            "the default CPU pool was requested but a trace backend ran\n"
            f"stderr:\n{result.stderr}"
        )
    assert result.returncode == 0, (
        f"route={route}: Lumice exited {result.returncode} "
        f"(an abort here is the long-path storage overflowing again)\nstderr:\n{result.stderr}"
    )
    assert "FATAL:" not in result.stderr, f"route={route}: a fatal invariant gate fired\nstderr:\n{result.stderr}"
    # Not the exit code alone: the dispatch was traced to its end and rendered.
    meta = json.loads((tmp_path / "img_01.json").read_text(encoding="utf-8"))
    assert meta["sim_ray_num"] == ray_num
    image = tmp_path / "img_01.npy"
    assert image.exists(), f"route={route}: no image was written\nstdout:\n{result.stdout}"
    assert image.stat().st_size > WIDTH * HEIGHT * 3, f"route={route}: image is not one float plane"


@pytest.mark.parametrize("route", ROUTES)
def test_default_dispatch_two_layer_long_paths(tmp_path: Path, route: str) -> None:
    """The shipped defaults: one 128-ray dispatch, two MS layers, no override."""
    result = _run(tmp_path, _two_layer_config(DEFAULT_DISPATCH_RAYS), route, {})
    _assert_ran_whole(result, route, DEFAULT_DISPATCH_RAYS, tmp_path)


@pytest.mark.parametrize("route", ROUTES)
def test_one_dispatch_in_many_small_batches(tmp_path: Path, route: str) -> None:
    """2048 rays in one dispatch, traced 32 at a time: the cursor used to count
    every long path of every small batch of the dispatch."""
    overrides = {"LUMICE_DISPATCH_RAY_NUM": str(LARGE_DISPATCH_RAYS), "LUMICE_GEOM_CLOCK": "32"}
    result = _run(tmp_path, _one_layer_config(LARGE_DISPATCH_RAYS), route, overrides)
    _assert_ran_whole(result, route, LARGE_DISPATCH_RAYS, tmp_path)


@pytest.mark.parametrize("route", ROUTES)
def test_one_batch_of_2048_long_path_rays(tmp_path: Path, route: str) -> None:
    """2048 rays as a single small batch: long paths alone exhaust the cursor,
    with no accumulation across batches to help them."""
    overrides = {"LUMICE_DISPATCH_RAY_NUM": str(LARGE_DISPATCH_RAYS), "LUMICE_GEOM_CLOCK": "2048"}
    result = _run(tmp_path, _one_layer_config(LARGE_DISPATCH_RAYS), route, overrides)
    _assert_ran_whole(result, route, LARGE_DISPATCH_RAYS, tmp_path)
