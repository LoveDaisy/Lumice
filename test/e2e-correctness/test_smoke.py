"""Smoke tests for Lumice — run all configs and verify outputs."""

import glob
import json
import os
import shutil
from pathlib import Path

from test.e2e.base import LumiceTestCase
from test.e2e.image_utils import HAS_PILLOW
from test.e2e.runner import get_project_root

if HAS_PILLOW:
    from test.e2e.image_utils import compute_mse, compute_psnr, get_dimensions

# TODO: relocate configs when follow-up task completes
CONFIGS_DIR = get_project_root() / "test" / "e2e" / "configs"
REFERENCES_DIR = get_project_root() / "test" / "e2e-correctness" / "references"

# Test-only budgets; showcase configs and all image thresholds stay unchanged.
# Three runs against the committed references: color at 25M = 43.79–43.82 dB
# (bar 40.5), multi_scatter at 4M = 33.52–33.57 dB (bar 30.5). Both retain the
# original 3 dB calibration margin; 20M color / 2M multi_scatter do not.
_SMOKE_RAY_NUM = {"color": 25_000_000, "multi_scatter": 4_000_000}
# Where a PSNR miss leaves its evidence: the rendered image next to a copy of the reference it
# was judged against. `output_dir` is a per-case temp directory, so without this the one image
# that reads low is gone by the time anyone asks whether it was whole-frame noise or a local
# structure. Overwritten per threshold key, never accumulated; the tree is git-ignored.
PSNR_FAILURE_DIR = get_project_root() / "scratchpad" / "e2e-failures"

# PSNR thresholds per reference image (dB).
# Calibrated by running each config 3 times and taking min_psnr - 3dB.
# Set to None to skip PSNR check for that output.
#
# Six of these (color_01, cza_01, multi_lens_01/02/03, parhelion_01) were re-shot on 2026-09-02,
# when forward binning stopped carrying an extra half pixel and started agreeing with the pixel
# centre the render-domain mask and the GUI shader had always used (doc/geometry/coordinate-convention.md
# "Pixel Centre Convention"). Every pixel of every render moved by up to one pixel, so every
# reference in this table drifted; these six are the ones whose drift was worth acting on, and
# each is re-shot rather than absorbed:
#   * multi_lens_03  - already red before this change (19.3 dB), for a different reason: it is a
#                      dual_fisheye + `visible: upper` scene, and `visible` had just become a
#                      display-layer clip. This is the reshoot window that pays for that too.
#   * color_01, cza_01, parhelion_01 - crossed their thresholds on the binning shift alone
#                      (42.1 -> 32.4, 48.8 -> 34.6, 40.1 -> 33.2 against the old references,
#                      measured with the old binning restored as the control arm, so the shift is
#                      attributable rather than assumed).
#   * multi_lens_01/02 - did NOT cross, but drifted about 4 dB below their own run-to-run floor,
#                      i.e. the old references had stopped describing the current render and the
#                      gates' margin was quietly eroding. They come from the same config as
#                      multi_lens_03 and the same render run.
# Every threshold above ROSE. That is the direction a reshoot is allowed to move them: a reshoot
# that lowers a threshold is absorbing a difference rather than recording one.
#
# Every key below was re-shot together on 2026-09-24, when entry acceptance started weighting each
# crystal orientation by the area it presents to the sun (doc/configuration.md, `proportion`;
# doc/rendering/ev-pipeline-architecture.md §7.2). Every config here uses `ev_mode: absolute`, and the
# weight a ray loses at entry still counts as emitted energy, so every picture got dimmer — by exactly one
# stop where the crystals are randomly oriented and by a scene-dependent amount where they are
# not (doc/rendering/ev-pipeline-architecture.md §7.2). Eleven configs crossed their thresholds;
# the other three (filters_01, halo_22_01, orthographic_180_01) did not, only because a darker image
# scores a higher PSNR against a brighter one than its run-to-run noise would allow: they sat
# 5-8 dB below their own run-to-run floor. For halo_22 that drift was checked against a binary
# built from the pre-fix merge base (30.9 dB against the old reference, i.e. the old reference was
# still right for the old code), so it is this change's and not an older one. Same method as
# everywhere in this table: 3 fresh CLI runs, threshold = min(PSNR_2vs1, PSNR_3vs1) - 3 dB floored
# to 0.5 dB. Six keys came out LOWER than before, by 0.3-0.5 dB (reference_point_markers_01,
# multi_lens_01/02/03, dual_fisheye_ref_01, render_opts_01 — the last of these was calibrated one
# code-review round later than the rest, see its own entry below for numbers). That is the one
# exception to the rule above, and it is recorded rather than absorbed: at a fixed `ray_num`
# roughly half the rays are now rejected at entry, so the render itself is noisier and its
# run-to-run floor fell with it (for reference_point_markers_01, 27.45 -> 26.65 dB). The old
# references against the new render read 21.5 / 29.4 / 28.4 / 29.5 / 24.2 dB — far below any of
# these thresholds, so the gate did see the change; only the noise floor it is set against moved.
# parhelion_01 was also re-verified against this reshoot (see its own entry below) and landed on
# its pre-existing threshold unchanged.
PSNR_THRESHOLDS = {
    # Thresholds for the 11 single-lens-family references (linear + 4 single-
    # fisheye) below were recalibrated by scrum-azimuth-handedness-alignment /
    # task-fix-render-projection-handedness (2026-07-03) after `xy.x` was
    # negated in ProjectExitToPixel's single-lens branch to align screen
    # handedness (right=+az) with the GUI. Method: 3 fresh CLI runs per config
    # against run_1 → threshold = min(PSNR_2vs1, PSNR_3vs1) - 3 dB, floored to
    # 0.5 dB precision. The 3 control-set thresholds (multi_lens_03,
    # ms_multi_crystal_01, dual_fisheye_ref_01 — dual-fisheye family, unaffected
    # by the flip) are preserved from their prior calibration.
    "color_01": 40.5,
    "cza_01": 46.0,
    "filters_01": 36.0,
    "halo_22_01": 30.0,
    # ms_multi_crystal: MS multi-crystal-per-layer + dual_fisheye + D65 + 2M rays
    # is noisier than the single-wavelength configs. Measured run-to-run PSNR
    # ≈ 23.4 dB (stable: 23.41/23.42/23.44); threshold = min - 3dB floored to
    # 20.0 for cross-platform margin (reference generated on macOS, CI on Linux).
    # A structural regression (e.g. the frame band-vs-ring bug) drops PSNR far
    # below 20, so the gate still catches gross regressions.
    # That last sentence stopped being true at the 2026-09-24 reshoot, and the threshold is set
    # against it rather than by the table's method. Run-to-run is now 24.93-24.97 dB, which the
    # method turns into 21.5 — but an ALL-BLACK frame scores 22.0 dB against the new reference
    # (the scene is dim under absolute EV and noise-dominated, so the reference is mostly dark
    # pixels), i.e. 21.5 would pass a render with nothing in it. Neither a brighter
    # intensity_factor nor a doubled ray_num opens the gap by more than ~1.3 dB, because the
    # noise scales with the signal. 23.0 is placed between the two: 1.9 dB under run-to-run and
    # 1.0 dB over black — thin on both sides, recorded as such. (The old reference had a 7 dB gap:
    # black 16.0 dB against run-to-run 23.4.)
    "ms_multi_crystal_01": 23.0,
    "multi_lens_01": 37.0,
    "multi_lens_02": 37.0,
    "multi_lens_03": 42.0,
    "multi_scatter_01": 30.5,
    # orthographic_180: D65 + uniform full-random orientation + 1M rays. Run-to-run
    # at the 2026-09-24 reshoot (3 fresh CLI runs, macOS): 25.93 / 25.93 dB.
    # Threshold = min - 3 dB = 22.93 → 22.5 dB (floored to 0.5 dB precision), leaving
    # room for cross-platform sampling noise (reference generated on macOS, CI runs
    # on Linux). Known blind spot, unchanged by the reshoot: an all-black frame scores
    # 22.9 dB against this reference (19.9 dB against the old one, vs the old 19.5 dB),
    # i.e. whole-frame PSNR on this dim, noise-dominated scene cannot tell black from
    # an honest rerun; fixing that needs a different ruler, not a threshold. Re-introduces orthographic-projection e2e coverage
    # lost when scrum-268.6 scoped smoke to "configs with reference images"
    # (task-270.7 / explore-269 P0). A structural regression (frame bug,
    # wrong projection) drops PSNR far below this floor.
    "orthographic_180_01": 22.5,
    # parhelion: run-to-run at the 2026-09-24 reshoot: 40.58 / 40.67 dB -> 37.5 dB, unchanged
    # (code-review Round 2 flagged this key as missing its calibration evidence; this note closes
    # that gap — the threshold happened to land on the same value as before the reshoot).
    "parhelion_01": 37.5,
    "pyramid_01": 31.5,
    # render_opts: re-shot for 469.7, when `grid.outline` stopped being a no-op and started
    # drawing the celestial horizon — this config sets it, so the reference now carries a two-pixel
    # red line across rows 182-183 that the previous reference (taken while the key did nothing)
    # does not. The old reference scores 29.9 dB against the new render, i.e. the change is real
    # and this key is no longer structurally blind to the render option in its own name. Same
    # calibration method as the rest of this table: 3 fresh CLI runs, threshold =
    # min(PSNR_2vs1, PSNR_3vs1) - 3 dB floored to 0.5 dB precision.
    # Re-shot once more when the absolute-exposure branch landed on top of that change: the two
    # touch the same picture (one draws the horizon, the other sets the scale it is drawn at), so
    # neither side's reference is right for the merged result and the image had to come from a
    # binary carrying both. Run-to-run measured 35.92 / 36.02 dB, i.e. tighter than the 32.78 /
    # 33.06 dB of the previous shoot, so the threshold rises rather than relaxes.
    # Re-shot again at the 2026-09-24 entry-acceptance reshoot (code-review Round 2 flagged this
    # key as missing its calibration evidence for that pass; this note closes that gap): run-to-run
    # 35.81 / 35.38 dB -> 32.0 dB, one of the keys whose floor fell (see the note at the top of this
    # table on why a handful of keys are allowed to drop 0.3-0.5 dB this reshoot rather than rise).
    "render_opts_01": 32.0,
    "dual_fisheye_ref_01": 25.5,
    # zenith_nadir_marker_compat: the ONE config in this table that sets `grid.zenith_nadir` and
    # nothing else marker-related, and it exists to be an unchanged picture rather than a new one.
    # Its reference was shot from the code as it stood BEFORE the marker list (`grid.markers`)
    # existed, so a later render that scores against it is evidence that generalizing the two
    # hardcoded rings into an N-entry list left the legacy key's OUTPUT alone — which is a claim
    # about pixels, not about a branch still being present in the source.
    # dual_fisheye_equal_area at fov 360 with `visible: full` on purpose: it is the only lens shape
    # that images both poles at once, so one frame carries both rings. Same calibration method as
    # the rest of this table: 3 fresh CLI runs, threshold = min(PSNR_2vs1, PSNR_3vs1) - 3 dB
    # floored to 0.5 dB precision (measured 27.19 / 27.45 dB).
    # The 2026-09-24 reshoot (see the top of this table) had to take this image from current code,
    # because the simulated sky under the rings changed brightness. So the compatibility claim above
    # was established against the pre-marker-list code once and is now carried forward, not re-proved
    # by every run: the rings are drawn by the same legacy branch, and only the sky behind them moved.
    # Run-to-run at the reshoot: 27.07 / 27.05 dB -> 24.0 dB, unchanged.
    "zenith_nadir_marker_compat_01": 24.0,
    # reference_point_markers: the other half of the pair above, and the opposite kind of claim —
    # this one records a new capability rather than preserving an old picture, so its reference was
    # shot AFTER the implementation and proves nothing about compatibility.
    # All six ids enabled, six distinguishable colours, one family radius (9 px) and one family
    # opacity (0.85). That combination is the point: a per-entry radius or opacity would show up
    # here as rings of differing size, and a regression that collapsed the id table onto one
    # direction would show up as fewer than six rings. Same lens as the compat scene, and for the
    # same reason — dual_fisheye_equal_area at fov 360 with `visible: full` is the only shape that
    # images the whole sky, and four of the six ids are reflections of the sun that a half-sky view
    # would drop.
    # Same calibration method as the rest of this table: 3 fresh CLI runs, threshold =
    # min(PSNR_2vs1, PSNR_3vs1) - 3 dB floored to 0.5 dB precision. At the 2026-09-24 reshoot
    # the run-to-run floor is 26.65 dB (was 27.45 dB before entry acceptance; see the header),
    # so 26.65 - 3 = 23.65 -> 23.5 dB.
    "reference_point_markers_01": 23.5,
}


def _discover_configs():
    """Return sorted showcase config JSON paths (those with a reference image).

    The smoke leg runs on the fast (`-m "not slow"`) CI path with a 10-minute step
    budget. test/e2e/configs/ also holds heavy gate fixtures added for the Metal
    parity/throughput suites (ms3_*, ms_multi_crystal_complex_filter, parity_*, etc.)
    at 2-5M rays. Running those here would buy no coverage that is not already
    bought: each is validated by the dedicated test it was added for (test_metal_*,
    test_raypath_*, test_ms_filter_leak, test_cpu_backend_route), so a second run
    under this discovery would be repeat coverage charged against the budget — and
    the smoke leg has in fact timed out on one of them (ms3_mixed_pyramid_heavy).
    The smoke test therefore scopes to the showcase configs — identified by having a
    reference image under references/ (exactly the PSNR_THRESHOLDS set).
    """
    return sorted(
        cfg for cfg in CONFIGS_DIR.glob("*.json")
        if list(REFERENCES_DIR.glob(f"{cfg.stem}_*.jpg"))
    )


class TestSmoke(LumiceTestCase):
    """Smoke tests: run every config and verify basic outputs."""

    def _check_one_config(self, cfg_path):
        """Run one config and verify exit code, outputs and PSNR."""
        config_name = cfg_path.stem
        if config_name in _SMOKE_RAY_NUM:
            doc = json.loads(cfg_path.read_text())
            doc["scene"]["ray_num"] = _SMOKE_RAY_NUM[config_name]
            cfg_path = Path(self.output_dir) / f"{config_name}_smoke.json"
            cfg_path.write_text(json.dumps(doc))
        result = self.run_lumice(
            ["-f", str(cfg_path), "-o", self.output_dir]
        )
        self.assertEqual(
            result.returncode,
            0,
            f"{config_name} failed:\n{result.stderr}",
        )

        # Check output files exist and are non-empty
        output_imgs = sorted(
            glob.glob(os.path.join(self.output_dir, "img_*.jpg"))
        )
        self.assertTrue(
            len(output_imgs) > 0,
            f"{config_name}: no output images in {self.output_dir}",
        )

        for img_path in output_imgs:
            size = os.path.getsize(img_path)
            self.assertGreater(
                size, 0, f"{img_path} is empty"
            )

            if HAS_PILLOW:
                # Check PSNR against reference image
                renderer_id = Path(img_path).stem.split("_")[-1]
                ref_name = f"{config_name}_{renderer_id}.jpg"
                ref_path = REFERENCES_DIR / ref_name
                threshold_key = f"{config_name}_{renderer_id}"

                if ref_path.exists() and threshold_key in PSNR_THRESHOLDS:
                    threshold = PSNR_THRESHOLDS[threshold_key]
                    if threshold is not None:
                        mse = compute_mse(img_path, str(ref_path))
                        psnr = compute_psnr(mse)
                        if psnr < threshold:
                            keep = PSNR_FAILURE_DIR / threshold_key
                            keep.mkdir(parents=True, exist_ok=True)
                            shutil.copy2(img_path, keep / Path(img_path).name)
                            shutil.copy2(ref_path, keep / f"reference_{ref_name}")
                        self.assertGreaterEqual(
                            psnr,
                            threshold,
                            f"{ref_name}: PSNR {psnr:.1f} dB < threshold {threshold} dB",
                        )

    def test_stdout_contains_stats(self):
        """Lumice stdout should contain Stats: and Saved: lines."""
        cfg = CONFIGS_DIR / "halo_22.json"
        if not cfg.exists():
            self.skipTest("halo_22.json not found")

        # Both oracles below are substring matches on stdout, so neither one's
        # verdict moves with the ray budget; the shipped 10M-ray count is paid
        # for nothing here. Cut it to 20k, leaving the rest of the scene alone.
        # The per-config PSNR tests above are the ones that need a real budget
        # and keep it.
        doc = json.loads(cfg.read_text())
        doc["scene"]["ray_num"] = 20000
        cfg = Path(self.output_dir) / "halo_22_cheap.json"
        cfg.write_text(json.dumps(doc))

        result = self.run_lumice(
            ["-f", str(cfg), "-o", self.output_dir]
        )
        self.assertEqual(result.returncode, 0)
        self.assertIn("Stats:", result.stdout)
        self.assertIn("Saved:", result.stdout)


def _make_config_test(cfg_path):
    def _test(self):
        self._check_one_config(cfg_path)

    _test.__name__ = f"test_config_{cfg_path.stem}"
    _test.__doc__ = f"{cfg_path.stem}: exits 0, produces non-empty images, PSNR >= threshold."
    return _test


# One pytest item per config, rather than one item looping over all of them: xdist
# distributes by item, so a single looping item pins every config to one worker and
# becomes the whole set's wall clock. `unittest.TestCase` methods cannot be driven by
# @pytest.mark.parametrize (pytest does not support it there), hence the setattr
# generation below. The assert makes "discovered nothing" an import-time hard failure
# instead of a silent collection of zero cases.
_CONFIGS = _discover_configs()
assert _CONFIGS, "No configs with reference images found in test/e2e/configs/"
for _cfg in _CONFIGS:
    setattr(TestSmoke, f"test_config_{_cfg.stem}", _make_config_test(_cfg))
