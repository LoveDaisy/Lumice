"""Batch-size invariance gate for the Metal trace backend.

Changing the GPU dispatch grain (`LUMICE_DISPATCH_RAY_NUM`) and commit grain
(`LUMICE_COMMIT_RAY_NUM`) must not grossly distort the statistical image or
total energy. Both env knobs are read dynamically per GenerateScene call in
`src/server/server.cpp` (`env::DispatchRayNum` / `env::CommitRayNum`), so each
grain runs in-process on the already-warmed worker without paying repeated
fresh-process Metal PSO startup costs.

@pytest.mark.slow — needs shared-lib build; Darwin-only (Metal).
"""

import json
import math
import platform
import re

import numpy as np
import pytest

from test.e2e._parity_metrics import _DS_BH, _DS_BW, _block_mean
from test.e2e.capi_runner import run_scene_capi_buffered
from test.e2e.runner import get_project_root

pytestmark = pytest.mark.skipif(
    platform.system() != "Darwin", reason="Metal backend is only available on macOS"
)

_CONFIGS_DIR = get_project_root() / "test" / "e2e" / "configs"
_SEED = 42  # non-zero -> single-worker deterministic
_SMALL_BATCH = 128
_LARGE_BATCH = 2048
_INVARIANCE_RAYS = 300_000
_TIMEOUT = 180

# Anti-catastrophe floor: guards against re-coupling per-batch geometry sampling
# to the statistical result at gross severity.
_CATASTROPHE_CORR = 0.95
_CATASTROPHE_ENERGY_TOL = 0.05

_INVARIANCE_CONFIGS = ["parity_ms_prob05", "ms_multi_crystal_filtered"]


def _run_batch(config_name: str, batch: int, tmp_path, monkeypatch):
    """Run one in-process Metal C API session at `batch`; return (xyz, batches)."""
    cfg = json.loads((_CONFIGS_DIR / f"{config_name}.json").read_text(encoding="utf-8"))
    cfg["scene"]["ray_num"] = _INVARIANCE_RAYS
    cfg_path = tmp_path / f"{config_name}_b{batch}.json"
    cfg_path.write_text(json.dumps(cfg), encoding="utf-8")

    # Pin both dispatch and commit grain so the statistical comparison varies
    # dispatch grain while "Consume profile: N batches" reflects the grain ratio.
    monkeypatch.setenv("LUMICE_DISPATCH_RAY_NUM", str(batch))
    monkeypatch.setenv("LUMICE_COMMIT_RAY_NUM", str(batch))
    result = run_scene_capi_buffered(
        str(cfg_path), sim_seed=_SEED, backend="metal", timeout_sec=_TIMEOUT
    )
    assert result.routed_backend == "metal" and not result.fell_back, (
        f"{config_name} batch={batch}: Metal did not run "
        f"(routed={result.routed_backend!r} fell_back={result.fell_back}); "
        f"comparison would be meaningless."
    )
    log = "\n".join(result.log_lines)
    m = re.search(r"Consume profile:\s*(\d+)\s*batches", log)
    batches = int(m.group(1)) if m else -1
    assert batches > 0, (
        f"{config_name} batch={batch}: could not read effective batch count "
        f"(Consume profile line missing) - cannot confirm batch took effect."
    )
    return result.flt_buf, batches


def _corr(a: np.ndarray, b: np.ndarray) -> float:
    x = _block_mean(a.astype(np.float64), _DS_BH, _DS_BW).ravel()
    y = _block_mean(b.astype(np.float64), _DS_BH, _DS_BW).ravel()
    if x.std() == 0.0 or y.std() == 0.0:
        return 0.0
    c = float(np.corrcoef(x, y)[0, 1])
    return 0.0 if math.isnan(c) else c


@pytest.mark.slow
@pytest.mark.parametrize("config_name", _INVARIANCE_CONFIGS)
def test_metal_batch_invariance(config_name, tmp_path, monkeypatch):
    small, small_batches = _run_batch(config_name, _SMALL_BATCH, tmp_path, monkeypatch)
    large, large_batches = _run_batch(config_name, _LARGE_BATCH, tmp_path, monkeypatch)

    # Positive control: the two runs genuinely executed at different batch grain.
    assert large_batches * 4 < small_batches, (
        f"{config_name}: batch grain did not actually differ "
        f"(b{_SMALL_BATCH}={small_batches} batches, b{_LARGE_BATCH}={large_batches}); "
        f"comparison would be vacuous."
    )

    cross = _corr(small, large)
    small_y = float(small[..., 1].sum())
    energy_ratio = float(large[..., 1].sum()) / small_y if small_y > 0 else math.inf
    print(
        f"[batch-inv] {config_name}: cross-batch corr(b{_SMALL_BATCH},b{_LARGE_BATCH})={cross:.4f} "
        f"energy_ratio={energy_ratio:.4f}"
    )

    assert cross >= _CATASTROPHE_CORR, (
        f"{config_name}: SEVERE batch dependence - cross-batch corr={cross:.4f} < "
        f"{_CATASTROPHE_CORR}."
    )
    assert abs(energy_ratio - 1.0) <= _CATASTROPHE_ENERGY_TOL, (
        f"{config_name}: SEVERE batch energy dependence - energy_ratio={energy_ratio:.4f} "
        f"outside [1+/-{_CATASTROPHE_ENERGY_TOL}]."
    )
