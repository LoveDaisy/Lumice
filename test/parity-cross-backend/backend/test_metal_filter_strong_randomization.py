"""Regression sentinel: entry_exit filter must not collapse on Metal under strong
shape randomization.

Guards the Metal per-instance GetFn-table fix. Before it, the Metal emit gate
remapped each ray's local polygon path to canonical face numbers through a
single fixed-seed prototype crystal's GetFn table shared across the whole
K-shape pool. Under strong face_distance randomization, degenerate draws drop
lateral faces per instance, so the prototype's local->canonical mapping
mis-mapped traced instances and `entry_exit 3->5` collapsed to exactly zero
nonzero pixels on Metal at gauss std >= 0.30, while legacy CPU stayed monotone.

Replays two points of the original `degenerate_pipeline_gaussian_std0NN.json`
sweep (entry_exit 3->5, 400k rays, seed 1) in-process via the C API:
  - `020`: healthy pre-fix control (std <= 0.25 agreed across backends before the fix)
  - `040`: collapse regime (std >= 0.30 where Metal previously dropped to 0)

@pytest.mark.slow: requires the shared-lib build (`./scripts/build.sh -sj release`).
Darwin-only (Metal).
"""

import platform

import numpy as np
import pytest
from PIL import Image

from test.e2e.capi_runner import run_scene_capi_buffered
from test.e2e.runner import get_project_root

pytestmark = pytest.mark.skipif(
    platform.system() != "Darwin", reason="Metal backend is only available on macOS"
)

_CONFIGS_DIR = get_project_root() / "test" / "e2e" / "configs"
_TIMEOUT = 180
_SEED = 1

# Healthy pre-fix control (020) and collapse regime (040).
_STD_TAGS = ["020", "040"]

# Cross-backend nonzero-pixel magnitude band; tolerates K-shape pool granularity
# and CPU sampling noise while tripping on collapse (rel diff 1.0) or gross drift.
_MAGNITUDE_BAND = 0.15


def _run_nonzero_pixels(config_path, backend):
    """Run one in-process C API session and return nonzero grayscale pixel count."""
    result = run_scene_capi_buffered(
        str(config_path), sim_seed=_SEED, backend=backend, timeout_sec=_TIMEOUT
    )
    assert result.routed_backend == backend and not result.fell_back, (
        f"{config_path.name}: expected {backend}, got routed={result.routed_backend!r} "
        f"fell_back={result.fell_back}"
    )
    arr = np.asarray(Image.fromarray(result.rgb_buf).convert("L"))
    return int(np.count_nonzero(arr))


@pytest.mark.slow
@pytest.mark.parametrize("std_tag", _STD_TAGS)
def test_metal_entry_exit_filter_no_collapse(std_tag):
    config = _CONFIGS_DIR / f"degenerate_pipeline_gaussian_std{std_tag}.json"
    assert config.exists(), f"missing fixture {config}"

    cpu_nnz = _run_nonzero_pixels(config, "legacy")
    metal_nnz = _run_nonzero_pixels(config, "metal")

    std = int(std_tag) / 100.0
    assert cpu_nnz > 1000, f"std={std}: CPU filtered output unexpectedly sparse ({cpu_nnz})"

    assert metal_nnz > 0, (
        f"std={std}: Metal filtered output collapsed to 0 nonzero pixels while CPU "
        f"has {cpu_nnz} -- the per-instance GetFn-table regression has returned."
    )

    rel = abs(metal_nnz - cpu_nnz) / cpu_nnz
    assert rel <= _MAGNITUDE_BAND, (
        f"std={std}: Metal nnz {metal_nnz} vs CPU nnz {cpu_nnz} differ by "
        f"{rel:.1%} > {_MAGNITUDE_BAND:.0%} band -- filter match no longer tracks CPU."
    )
