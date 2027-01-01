"""CLI behavior tests for Lumice."""

import glob
import hashlib
import json
import os
import platform
import re
import sys
from pathlib import Path

import pytest

from test.e2e.base import LumiceTestCase
from test.e2e.runner import get_project_root, run_lumice

# scripts/version.py's CMakeLists.txt reader is the same ground truth its own `check`
# command trusts; same idiom as test/unit-correctness/scripts/test_check_new_refs.py.
sys.path.insert(0, str(get_project_root() / "scripts"))
import version as lumice_version  # noqa: E402

# TODO: relocate configs when follow-up task completes
CONFIGS_DIR = get_project_root() / "test" / "e2e" / "configs"


def _cheap_halo_22_config(output_dir, ray_num=20000):
    """halo_22.json with ray_num cut from 10,000,000 down to `ray_num`.

    The CLI-surface tests in this file assert on stdout text, the exit code, the
    suffix/count of the produced files, or a JPEG's byte size. Not one of those
    oracles changes its verdict with the ray budget, so paying for 10M rays buys
    them nothing — the shipped fixture is simply the one that happened to be at
    hand. halo_22's crystal, lens and scattering layers are left untouched (the
    scene still has to render something and still has to carry last-layer
    prob=0.0); only the ray count shrinks. Same shape as `_build_config` in
    test/regression-sentinel/test_max_hits_crash.py.

    Not for anything whose oracle is image similarity: a PSNR comparison against
    a committed reference does depend on the ray budget, and shrinking it there
    would trade discriminating power for wall clock.
    """
    doc = json.loads((CONFIGS_DIR / "halo_22.json").read_text())
    doc["scene"]["ray_num"] = ray_num
    out = Path(output_dir) / "halo_22_cheap.json"
    out.write_text(json.dumps(doc))
    return out


class TestCli(LumiceTestCase):
    def test_help_flag(self):
        """Lumice -h should exit 0 and print usage."""
        result = self.run_lumice(["-h"])
        self.assertEqual(result.returncode, 0)
        self.assertIn("Usage:", result.stdout)

    def test_analyze_help_matches_workspace_coordinates_and_cpu_route(self):
        result = self.run_lumice(["analyze", "-h"])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Analyze\nworkspace / AnalysisList", result.stdout)
        self.assertIn("<sun_altitude>,<light_source.azimuth>", result.stdout)
        self.assertIn("defaults to 0 when omitted", result.stdout)
        self.assertIn("analyze always traces on CPU", result.stdout)

    def test_invalid_configs_report_field_reason_and_named_error(self):
        base = json.loads((CONFIGS_DIR / "halo_22.json").read_text())
        cases = [
            ("syntax", "{ invalid", "parse error", "LUMICE_ERR_INVALID_JSON", 2),
            ("missing", "{}", "crystal", "LUMICE_ERR_MISSING_FIELD", 4),
        ]
        for label, field, value in [
            ("wrong_type", "max_hits", "bad"),
            ("zero_rays", "ray_num", 0),
            ("negative_rays", "ray_num", -5),
            ("sentinel_rays", "ray_num", -1),
            ("float_rays", "ray_num", 1.5),
            ("integral_float_rays", "ray_num", 2.0),
        ]:
            doc = json.loads(json.dumps(base))
            doc["scene"][field] = value
            cases.append((label, json.dumps(doc), f"scene.{field}", "LUMICE_ERR_INVALID_VALUE", 5))
        doc = json.loads(json.dumps(base))
        del doc["scene"]["light_source"]["altitude"]
        cases.append(("missing_altitude", json.dumps(doc), "altitude", "LUMICE_ERR_MISSING_FIELD", 4))
        for label, text, diagnostic, code, number in cases:
            path = Path(self.output_dir) / f"{label}.json"
            path.write_text(text)
            for command in ([], ["analyze"], ["benchmark"]):
                with self.subTest(config=label, command=command):
                    result = self.run_lumice([*command, "-f", str(path)], timeout=10)
                    self.assertNotEqual(result.returncode, 0, result.stdout)
                    self.assertIn(diagnostic, result.stderr)
                    self.assertIn(code, result.stderr)
                    self.assertIn(f"error code {number}", result.stderr)
                    self.assertEqual(result.stdout, "")

    def test_missing_config_file_reports_named_error(self):
        path = Path(self.output_dir) / "does_not_exist.json"
        for command in ([], ["analyze"], ["benchmark"]):
            with self.subTest(command=command):
                result = self.run_lumice([*command, "-f", str(path)], timeout=10)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(str(path), result.stderr)
                self.assertIn("LUMICE_ERR_FILE_NOT_FOUND", result.stderr)
                self.assertIn("error code 6", result.stderr)

    def test_version_flag(self):
        """`Lumice --version` prints the single-source product version and exits 0.

        The printed value is checked against scripts/version.py's own CMakeLists.txt
        reader rather than loading the shared lib via ctypes: `--version` has no code
        path other than LUMICE_GetVersionString() to produce this string (src/main.cpp),
        so pinning it to the same CMake ground truth is equivalent in practice and keeps
        this case in the fast subset (no -sj shared-lib build needed). The `-dev` suffix
        is asserted, not tolerated: every build this suite runs against configures with
        the LUMICE_RELEASE_BUILD default (OFF), so a bare X.Y.Z here would mean a release
        binary leaked into the test tree, not a second valid answer.
        """
        result = self.run_lumice(["--version"])
        self.assertEqual(result.returncode, 0, result.stderr)
        expected = f"{lumice_version.read_cmake_version()}-dev"
        self.assertEqual(result.stdout, f"{expected}\n")
        self.assertEqual(result.stderr, "", "--version must leave stderr empty (no startup log line)")

    def test_no_args(self):
        """Lumice with no arguments should exit non-zero."""
        result = self.run_lumice([])
        self.assertNotEqual(result.returncode, 0)

    def test_render_stdout_is_the_product_output_and_the_log_is_stderr(self):
        """stdout carries the product lines alone -- `Saved:` / `Stats:` (and, when a
        raypath_color scene asks for it, `ColorClassSignal:`) -- and every engine log line
        goes to stderr. Pinned as a test rather than checked once by hand because the
        console sink is one line in util/logger.hpp that any later change could turn back
        to stdout without a compile error anywhere; `-v` so the run logs plenty, and the
        second half asserts the log is *there*, on stderr -- moved, not silenced."""
        if not (CONFIGS_DIR / "halo_22.json").exists():
            self.skipTest("halo_22.json not found")
        cfg = _cheap_halo_22_config(self.output_dir)
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir, "-v"])
        self.assertEqual(result.returncode, 0, result.stderr)
        stdout_lines = [line for line in result.stdout.splitlines() if line.strip()]
        self.assertTrue(stdout_lines, "a render prints at least its Saved: line")
        log_line = re.compile(r"^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3} \[[A-Z]\] ")
        for line in stdout_lines:
            self.assertTrue(
                line.startswith(("Saved: ", "Stats: ", "ColorClassSignal:")),
                f"a non-product line on stdout: {line!r}",
            )
            self.assertIsNone(log_line.match(line), f"an engine log line on stdout: {line!r}")
        self.assertTrue(
            any(log_line.match(line) for line in result.stderr.splitlines()),
            f"no engine log line on stderr -- the log was silenced, not moved:\n{result.stderr[:500]}",
        )

    def test_output_directory(self):
        """Lumice -o should write images to the specified directory."""
        if not (CONFIGS_DIR / "halo_22.json").exists():
            self.skipTest("halo_22.json not found")
        cfg = _cheap_halo_22_config(self.output_dir)

        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0)

        output_imgs = glob.glob(os.path.join(self.output_dir, "img_*.jpg"))
        self.assertTrue(
            len(output_imgs) > 0,
            f"No images found in {self.output_dir}",
        )

    def test_output_directory_created_when_missing(self):
        """CLI creates missing parents before rendering; the image is the oracle."""
        cfg = _cheap_halo_22_config(self.output_dir, ray_num=100)
        output_dir = Path(self.output_dir) / "missing" / "nested"
        self.assertFalse(output_dir.parent.exists())
        result = self.run_lumice(["-f", str(cfg), "-o", str(output_dir)])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue((output_dir / "img_01.jpg").is_file())

    def test_output_directory_is_a_file(self):
        """CLI rejects a regular-file output path before starting a simulation."""
        cfg = _cheap_halo_22_config(self.output_dir, ray_num=100)
        output_path = Path(self.output_dir) / "not_a_directory"
        output_path.write_text("keep me")
        result = self.run_lumice(["-f", str(cfg), "-o", str(output_path), "-v"])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(f"output path exists and is not a directory: {output_path}", result.stderr)
        self.assertNotIn("GenerateScene", result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertEqual(output_path.read_text(), "keep me")

    def test_log_flag_help_rows_match_their_levels(self):
        """Every help page describes `-v`/`-d` with the level each flag actually sets.

        The two rows are one shared fragment (`kHelpLogAndHelpOptions`, src/main.cpp)
        printed by all four pages, so this pins fragment text x every consuming page.
        The assertions are whole lines, not keywords: column width, wording or the
        level word moving at all turns this red. `trace level logging` is named
        explicitly -- it is the drift this test exists for (`-v` sets LUMICE_LOG_VERBOSE,
        and trace is a *different*, more chatty level: trace(0) < debug(1) < verbose(2),
        see src/util/logger.hpp). That ParseSharedOption maps the flags to those levels
        is pinned separately by test_v_and_d_flags_log_level_thresholds; these
        two tests together are the pair that keeps help text and flag behavior from
        drifting apart again.
        """
        v_row = "  -v                 Verbose output (verbose-level logging)"
        d_row = "  -d                 Debug output (debug level logging)"
        for args in (["-h"], ["render", "-h"], ["benchmark", "-h"], ["analyze", "-h"]):
            result = self.run_lumice(args)
            self.assertEqual(result.returncode, 0, f"{args}: rc={result.returncode}, stderr={result.stderr}")
            self.assertIn(v_row, result.stdout, f"{args}: the -v row no longer says verbose level")
            self.assertIn(d_row, result.stdout, f"{args}: the -d row no longer says debug level")
            self.assertNotIn("trace level logging", result.stdout, f"{args}: -v described as trace level")

    def test_v_and_d_flags_log_level_thresholds(self):
        """The `-v`/`-d` log thresholds, observed black-box on stderr.

        Seam: CLI flag -> stderr log line. The log pattern's custom `%*` flag prints
        this repo's six-level short tag (T/D/V/I/W/E, src/util/spdlog_levels.hpp),
        so a line's `[D]`/`[T]` tag is the level it was emitted at. Three arms over
        one plain cheap render (`_cheap_halo_22_config`; level order
        trace(0) < debug(1) < verbose(2) < info(3), src/util/logger.hpp):

          default  -- no `[D]`, no `[T]`, and no level-confirmation line: the
                      INFO control arm (the confirmation line fires only when
                      a flag is given explicitly);
          `-v`     -- no `[D]` (a DEBUG or TRACE threshold would let the
                      350-odd `[D]` lines through) AND the parse-time line
                      `[I] Log level set to verbose`: VERBOSE vs INFO is
                      black-box distinguishable through the confirmation line.
                      There is deliberately no `[V]`-tagged arm: the engine's
                      only `ILOG_VERBOSE` site (the dual-fisheye-orthographic
                      overlap note, src/server/render.cpp) became unreachable
                      when both production consume paths grew early-return
                      branches that pre-fill the projected data, and the
                      adjudicated terminal state is zero engine-side VERBOSE
                      sites -- the confirmation line is `-v`'s entire
                      observable surface;
          `-d`     -- a `[D]` line appears AND no `[T]` line (threshold <=
                      DEBUG and > TRACE, i.e. exactly DEBUG) AND
                      `[I] Log level set to debug`. The `[T]` half is not
                      vacuous -- the `ILOG_TRACE` sites (src/core/simulator.cpp
                      `SimulateOneWavelength` / `Run(backend)`) sit on the CPU
                      run path this render executes, as the `[D]` lines from the
                      same functions prove.

        The confirmation lines are matched whole (timestamp, tag, wording), so
        rewording one turns this red together with the doc sentences quoting
        it (doc/user-manual/03-cli-quickstart.md §3).

        Together the `-v` and `-d` arms pin the pair as far as it is observable:
        `-d` = DEBUG exactly, `-v` strictly above DEBUG plus its confirmation
        line. That ParseSharedOption sets these levels is what the help text
        claims (test_log_flag_help_rows_match_their_levels); this test is the
        behavior half of that pair.
        """
        tag_line = re.compile(r"^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3} \[([TD])\] ")
        level_line = re.compile(r"^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3} \[I\] Log level set to (\w+)$")
        cfg = _cheap_halo_22_config(self.output_dir)
        arms = {"default": [], "-v": ["-v"], "-d": ["-d"]}
        for label, flag in arms.items():
            result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir] + flag)
            self.assertEqual(result.returncode, 0, f"{label}: rc={result.returncode}, stderr={result.stderr[:500]}")
            tags = {m.group(1) for line in result.stderr.splitlines() if (m := tag_line.match(line))}
            levels = {m.group(1) for line in result.stderr.splitlines() if (m := level_line.match(line))}
            if label == "default":
                self.assertNotIn("D", tags, f"default arm shows a [D] line -- the level is not INFO:\n{result.stderr[:500]}")
                self.assertNotIn("T", tags, f"default arm shows a [T] line -- the level is not INFO:\n{result.stderr[:500]}")
                self.assertEqual(
                    levels,
                    set(),
                    f"default arm shows a level-confirmation line -- it must fire only on an explicit flag:\n{result.stderr[:500]}",
                )
            elif label == "-v":
                self.assertNotIn(
                    "D",
                    tags,
                    f"-v arm shows a [D] line -- -v set DEBUG (or TRACE), not VERBOSE:\n{result.stderr[:500]}",
                )
                self.assertEqual(
                    levels,
                    {"verbose"},
                    f"-v arm must confirm exactly 'Log level set to verbose' -- without it VERBOSE vs INFO is indistinguishable:\n{result.stderr[:500]}",
                )
            else:
                self.assertIn("D", tags, f"-d arm shows no [D] line:\n{result.stderr[:500]}")
                self.assertNotIn(
                    "T",
                    tags,
                    f"-d arm shows a [T] line -- -d set TRACE, not DEBUG:\n{result.stderr[:500]}",
                )
                self.assertEqual(
                    levels,
                    {"debug"},
                    f"-d arm must confirm exactly 'Log level set to debug':\n{result.stderr[:500]}",
                )


class TestSubcommands(LumiceTestCase):
    """The CLI's subcommand surface: `render` (implicit by default) and `benchmark`.

    `argv[1]` is a subcommand only when it spells one; every other argv[1] is the
    implicit `render`, which is what keeps the bare `Lumice -f config.json` form
    that every quickstart and user script uses working verbatim.
    """

    def _get_config(self):
        if not (CONFIGS_DIR / "halo_22.json").exists():
            self.skipTest("halo_22.json not found")
        return _cheap_halo_22_config(self.output_dir)

    def test_explicit_and_implicit_render_both_render(self):
        """`Lumice render -f ...` and `Lumice -f ...` are the same command."""
        cfg = self._get_config()
        for args in (["render", "-f", str(cfg), "-o", self.output_dir],
                     ["-f", str(cfg), "-o", self.output_dir]):
            for stale in glob.glob(os.path.join(self.output_dir, "img_*.jpg")):
                os.remove(stale)
            result = self.run_lumice(args)
            self.assertEqual(result.returncode, 0, f"{args}: {result.stderr}")
            self.assertTrue(
                glob.glob(os.path.join(self.output_dir, "img_*.jpg")),
                f"{args}: no images found in {self.output_dir}",
            )

    def test_unknown_subcommand_is_the_implicit_render(self):
        """`Lumice foobar -f cfg` is not "unknown subcommand": argv[1] that spells no
        subcommand is the implicit render, so `foobar` is render's unknown option."""
        result = self.run_lumice(["foobar", "-f", "dummy.json"])
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("unknown option: foobar", result.stderr)

    def test_benchmark_flag_is_rejected_with_migration_hint(self):
        """The retired `--benchmark` flag exits non-zero and names its replacement.

        A generic "unknown option" would leave a script author reading the help
        page to find out the mode still exists; the migration hint is the whole
        point of not silently dropping the flag.
        """
        cfg = self._get_config()
        for args in (["--benchmark", "-f", str(cfg)],
                     ["-f", str(cfg), "--benchmark"],
                     ["benchmark", "--benchmark", "-f", str(cfg)]):
            result = self.run_lumice(args)
            self.assertNotEqual(result.returncode, 0, f"{args} should be rejected")
            self.assertIn("--benchmark has been replaced by the 'benchmark' subcommand", result.stderr)
            self.assertIn("benchmark -f <config>", result.stderr)

    def test_subcommand_help_pages(self):
        """Top-level `-h` lists the subcommands plus render's options; each subcommand has its own."""
        top = self.run_lumice(["-h"])
        self.assertEqual(top.returncode, 0)
        self.assertIn("Subcommands:", top.stdout)
        self.assertIn("benchmark", top.stdout)
        self.assertIn("--workers", top.stdout)

        render = self.run_lumice(["render", "--help"])
        self.assertEqual(render.returncode, 0)
        self.assertIn("--workers", render.stdout)
        self.assertNotIn("Subcommands:", render.stdout)

        bench = self.run_lumice(["benchmark", "-h"])
        self.assertEqual(bench.returncode, 0)
        self.assertIn("Usage:", bench.stdout)
        self.assertIn("benchmark -f", bench.stdout)
        # The option ROW, not the word: benchmark's page is allowed to say why there is
        # no --workers, but must not list one.
        self.assertNotIn("  --workers <N>", bench.stdout)
        self.assertNotIn("  -o <dir>", bench.stdout)

    def test_benchmark_subcommand_rejects_render_only_options(self):
        """`benchmark` accepts only its own options; render's are unknown to it."""
        cfg = self._get_config()
        for extra in (["-o", self.output_dir], ["--format", "png"], ["--quality", "80"]):
            result = self.run_lumice(["benchmark", "-f", str(cfg)] + extra)
            self.assertNotEqual(result.returncode, 0, f"benchmark {extra} should be rejected")
            self.assertIn(f"unknown option: {extra[0]}", result.stderr)


class TestOutputFormat(LumiceTestCase):
    """Tests for --format and --quality CLI options."""

    def _get_config(self):
        if not (CONFIGS_DIR / "halo_22.json").exists():
            self.skipTest("halo_22.json not found")
        return _cheap_halo_22_config(self.output_dir)

    def test_output_format_png(self):
        """--format png should produce .png files."""
        cfg = self._get_config()
        result = self.run_lumice(
            ["-f", str(cfg), "-o", self.output_dir, "--format", "png"]
        )
        self.assertEqual(result.returncode, 0)

        output_imgs = glob.glob(os.path.join(self.output_dir, "img_*.png"))
        self.assertTrue(
            len(output_imgs) > 0,
            f"No PNG images found in {self.output_dir}",
        )

    def test_output_format_jpg_explicit(self):
        """--format jpg should produce .jpg files."""
        cfg = self._get_config()
        result = self.run_lumice(
            ["-f", str(cfg), "-o", self.output_dir, "--format", "jpg"]
        )
        self.assertEqual(result.returncode, 0)

        output_imgs = glob.glob(os.path.join(self.output_dir, "img_*.jpg"))
        self.assertTrue(
            len(output_imgs) > 0,
            f"No JPEG images found in {self.output_dir}",
        )

    def test_jpeg_quality(self):
        """--quality should affect JPEG file size (quality 1 < quality 95)."""
        cfg = self._get_config()

        # Run with quality 95 (default)
        dir_q95 = os.path.join(self.output_dir, "q95")
        os.makedirs(dir_q95)
        result = self.run_lumice(
            ["-f", str(cfg), "-o", dir_q95, "--quality", "95"]
        )
        self.assertEqual(result.returncode, 0)

        # Run with quality 1
        dir_q1 = os.path.join(self.output_dir, "q1")
        os.makedirs(dir_q1)
        result = self.run_lumice(
            ["-f", str(cfg), "-o", dir_q1, "--quality", "1"]
        )
        self.assertEqual(result.returncode, 0)

        imgs_q95 = sorted(glob.glob(os.path.join(dir_q95, "img_*.jpg")))
        imgs_q1 = sorted(glob.glob(os.path.join(dir_q1, "img_*.jpg")))
        self.assertTrue(len(imgs_q95) > 0, "No quality-95 images")
        self.assertEqual(len(imgs_q95), len(imgs_q1))

        for f95, f1 in zip(imgs_q95, imgs_q1):
            size_q95 = os.path.getsize(f95)
            size_q1 = os.path.getsize(f1)
            self.assertGreater(
                size_q95, size_q1,
                f"Expected quality 95 ({size_q95}B) > quality 1 ({size_q1}B)",
            )

    def test_invalid_format(self):
        """--format with unsupported value should exit non-zero."""
        result = self.run_lumice(
            ["-f", "dummy.json", "--format", "bmp"]
        )
        self.assertNotEqual(result.returncode, 0)

    def test_invalid_quality_range(self):
        """--quality outside [1, 100] should exit non-zero."""
        for val in ["0", "101"]:
            result = self.run_lumice(
                ["-f", "dummy.json", "--quality", val]
            )
            self.assertNotEqual(
                result.returncode, 0,
                f"--quality {val} should be rejected",
            )

    def test_invalid_quality_non_numeric(self):
        """--quality with non-numeric value should exit non-zero."""
        result = self.run_lumice(
            ["-f", "dummy.json", "--quality", "abc"]
        )
        self.assertNotEqual(result.returncode, 0)

    def test_quality_missing_value(self):
        """--quality as last argument (missing value) should exit non-zero."""
        result = self.run_lumice(
            ["-f", "dummy.json", "--quality"]
        )
        self.assertNotEqual(result.returncode, 0)


class TestSeedOption(LumiceTestCase):
    """`render --seed <N>`: `analyze` already has `--seed` coverage in
    test_raypath_analysis_cli.py; `render` wires the same LUMICE_ServerConfig::sim_seed
    field through its own server_config. `benchmark` refuses it outright -- a fixed seed
    collapses the server to one worker (server.cpp), which would corrupt the per-core/
    parallel comparison it measures.

    Determinism is the oracle: two renders of the same cheap config with the same --seed
    produce byte-identical JPEGs, and a different --seed produces a different one. The
    equal-seed arm is also this feature's own red-state self-proof -- before
    RunRender wired opts.sim_seed into server_config.sim_seed, two "same seed" runs would
    have differed exactly like the "different seed" arm does below, since every run is
    otherwise randomly seeded.
    """

    def _get_config(self):
        if not (CONFIGS_DIR / "halo_22.json").exists():
            self.skipTest("halo_22.json not found")
        return _cheap_halo_22_config(self.output_dir)

    def _render_and_hash(self, subdir, seed):
        out_dir = os.path.join(self.output_dir, subdir)
        os.makedirs(out_dir, exist_ok=True)
        cfg = self._get_config()
        result = self.run_lumice(["-f", str(cfg), "-o", out_dir, "--seed", str(seed)])
        self.assertEqual(result.returncode, 0, result.stderr)
        imgs = sorted(glob.glob(os.path.join(out_dir, "img_*.jpg")))
        self.assertTrue(imgs, f"no images found in {out_dir}")
        return [hashlib.md5(Path(p).read_bytes()).hexdigest() for p in imgs]

    def test_same_seed_is_byte_identical(self):
        self.assertEqual(
            self._render_and_hash("seed_a", 42), self._render_and_hash("seed_b", 42)
        )

    def test_different_seed_differs(self):
        self.assertNotEqual(
            self._render_and_hash("seed_c", 42), self._render_and_hash("seed_d", 43)
        )

    def test_invalid_seed_is_rejected(self):
        for val in ["0", "-1", "abc"]:
            result = self.run_lumice(["-f", "dummy.json", "--seed", val])
            self.assertNotEqual(
                result.returncode, 0, f"--seed {val!r} should be rejected"
            )
            self.assertIn("--seed", result.stderr)

    def test_seed_missing_value(self):
        result = self.run_lumice(["-f", "dummy.json", "--seed"])
        self.assertNotEqual(result.returncode, 0)

    def test_benchmark_rejects_seed_with_explicit_message(self):
        """`benchmark --seed N` must not be silently ignored: a generic "unknown option"
        would leave a script author guessing whether benchmark simply lacks the flag or
        actively cannot support it -- the explicit reason is the point."""
        cfg = self._get_config()
        result = self.run_lumice(["benchmark", "-f", str(cfg), "--seed", "1"])
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("benchmark does not accept --seed", result.stderr)


def _linux_physical_core_count():
    """Distinct (physical id, core id) pairs in /proc/cpuinfo, or None if it has none.

    Deliberately a second reading of the core count, not the engine's own
    (see TestWorkerCount's docstring): the Linux arm is an identity check, and
    one that asked the binary how many cores it counted would agree with it
    whatever it counted.
    """
    try:
        text = Path("/proc/cpuinfo").read_text()
    except OSError:
        return None
    pairs = set()
    for block in text.split("\n\n"):
        fields = dict(
            (k.strip(), v.strip())
            for k, _, v in (line.partition(":") for line in block.splitlines())
            if k.strip() in ("physical id", "core id")
        )
        if len(fields) == 2:
            pairs.add((fields["physical id"], fields["core id"]))
    return len(pairs) or None


class TestWorkerCount(LumiceTestCase):
    """--workers N: the CLI entry point for the simulation worker count.

    The observation point is ServerImpl's startup INFO line
    ``ServerImpl: gpu_route=... worker_count=N (preferred_backend=...)``, which
    already existed for the GPU single-engine assertion (296.6) and reports the
    number the server actually constructed rather than the number the CLI parsed.

    On the no-flag path: ``server_config.num_workers`` is set from a variable
    whose no-flag value is 0, and server.cpp's
    ``num_workers > 0 ? num_workers : min(<core count>, cap)`` guard sends
    that zero to the automatic branch. These tests therefore pin the observable
    consequences (a default in the physically possible range, at or below the
    cap, stable across runs, and different from an explicitly requested value)
    rather than re-deriving the core count in Python, which would be a
    second authority free to drift from the first.

    The automatic rule is a per-platform pair (core-count source, cap), and the
    platforms have different shapes, so the cap assertion splits three ways.
    macOS: ``min(PhysicalCoreCount(), 10)``. Windows: ``LogicalCoreCount()`` with
    no narrower cap at all — there is no such thing as "a cap below the logical
    core count" on that platform, so the Windows arm asserts the identity
    (default == logical CPUs) rather than an inequality. Linux:
    ``PhysicalCoreCount()``, likewise uncapped, so its arm asserts the identity
    against the physical core count read from /proc/cpuinfo.

    The cap's own value is the one number these tests do restate from C++
    (``EXPECTED_DEFAULT_CAP``). There is no way around that: the whole point of
    the assertion is that the shipping default does not exceed a specific
    number, and a test that read the number back out of the binary it is testing
    would agree with any value the binary happened to hold. Changing the
    constant is therefore meant to break this file — that is the alarm, not a
    maintenance cost to be engineered away.
    """

    # Mirrors the macOS branch of ServerImpl::AutomaticWorkerBaseAndCap() in
    # src/server/server.cpp. See the class docstring for why this is deliberately
    # a second copy rather than a lookup.
    EXPECTED_DEFAULT_CAP = 10
    IS_WINDOWS = platform.system() == "Windows"
    IS_LINUX = platform.system() == "Linux"

    WORKER_LINE = re.compile(r"worker_count=(\d+)")

    def _get_config(self):
        if not (CONFIGS_DIR / "halo_22.json").exists():
            self.skipTest("halo_22.json not found")
        return _cheap_halo_22_config(self.output_dir)

    def _run_and_read_worker_count(self, extra_args):
        cfg = self._get_config()
        result = self.run_lumice(
            ["-f", str(cfg), "-o", self.output_dir] + list(extra_args)
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        # An engine log line (ILOG_INFO in server.cpp), so stderr's: the engine's console sink
        # writes there, and stdout carries the product output alone.
        match = self.WORKER_LINE.search(result.stderr)
        self.assertIsNotNone(
            match,
            f"no worker_count= line in stderr:\n{result.stderr}",
        )
        return int(match.group(1))

    def test_explicit_workers_is_what_the_server_constructs(self):
        """--workers N must make the server run exactly N workers."""
        self.assertEqual(self._run_and_read_worker_count(["--workers", "2"]), 2)

    def test_default_is_a_stable_machine_property_and_differs_from_a_request(self):
        """No flag → a stable automatic count; and the flag demonstrably moves it.

        The inequality is the red-state half of the explicit-override contract:
        if --workers were silently ignored, the explicit-2 run above and this one
        would report the same number. Skipped on a machine whose default happens
        to be 2, where the two arms are indistinguishable by construction.
        """
        default_workers = self._run_and_read_worker_count([])
        self.assertGreaterEqual(default_workers, 1)
        # Neither core-count source exceeds logical CPUs — an independent upper
        # bound that does not restate either function's own per-platform logic.
        self.assertLessEqual(default_workers, os.cpu_count() or 1)
        # Deterministic: the default is a property of the machine, not of the run.
        self.assertEqual(self._run_and_read_worker_count([]), default_workers)
        if default_workers == 2:
            self.skipTest(
                "machine default is 2; the explicit-2 arm cannot be told apart from it"
            )
        self.assertNotEqual(
            self._run_and_read_worker_count(["--workers", "2"]), default_workers
        )

    def test_default_never_exceeds_the_cap(self):
        """The automatic worker count is capped, whatever the machine has.

        The name predates the per-platform split and is kept for its history;
        on Windows the "cap" IS the logical core count, and the assertion there
        is an equality (see below), not a bound.

        WINDOWS: the automatic rule is LogicalCoreCount() with no narrower cap,
        so the default must equal os.cpu_count() (logical CPUs) exactly. An
        equality, not "<=", on purpose: it has discriminating power on every
        host — a narrower constant sneaking back in on Windows reads as a
        numeric mismatch here rather than only on a box with more cores than
        that constant.

        LINUX/MACOS — DISCRIMINATING POWER DEPENDS ON THE HOST. On a machine
        with at most EXPECTED_DEFAULT_CAP physical cores the inequality holds
        no matter what the cap does, so this arm alone would pass on a build
        with the cap deleted. The second assertion is the one that does not
        depend on the host: on a machine with MORE cores than the cap, the
        default must be the cap exactly — not merely below it — because that
        is the only value min(cores, cap) can take. os.cpu_count() (logical
        CPUs) is an upper bound on physical cores, so "logical CPUs > cap" is a
        sound-but-not-complete detector of that case: it can fail to fire on a
        host with SMT and few cores, but it never fires wrongly.
        """
        default_workers = self._run_and_read_worker_count([])
        if self.IS_WINDOWS:
            self.assertEqual(
                default_workers,
                os.cpu_count() or 1,
                "on Windows the automatic worker count IS the logical core count",
            )
            return
        if self.IS_LINUX:
            physical = _linux_physical_core_count()
            if physical is None:
                self.skipTest("/proc/cpuinfo carries no (physical id, core id) pairs here")
            self.assertEqual(
                default_workers,
                physical,
                "on Linux the automatic worker count IS the physical core count, uncapped",
            )
            return
        self.assertLessEqual(
            default_workers,
            self.EXPECTED_DEFAULT_CAP,
            "the automatic worker count must not exceed the cap",
        )
        if (os.cpu_count() or 1) > self.EXPECTED_DEFAULT_CAP:
            self.assertEqual(
                default_workers,
                self.EXPECTED_DEFAULT_CAP,
                "on a machine with more cores than the cap the default IS the cap",
            )

    def test_explicit_workers_above_the_cap_is_not_capped(self):
        """An explicit request above the cap is honoured verbatim.

        The red-state half of "the cap bounds the automatic value only": if the
        clamp were applied to the whole expression rather than to the no-flag
        branch, this would come back as EXPECTED_DEFAULT_CAP instead. Asserting
        equality rather than "> cap" is what makes that distinguishable. On
        Windows there is no narrower cap for the request to exceed, so the arm
        only re-states "explicit is verbatim"; it is kept there rather than
        skipped because that contract holds on every platform.

        The requested count deliberately exceeds the cap and may exceed the
        host's core count; the assertion reads the number the server was
        constructed with, not a throughput, so oversubscription does not affect
        it.
        """
        requested = self.EXPECTED_DEFAULT_CAP + 1
        self.assertEqual(
            self._run_and_read_worker_count(["--workers", str(requested)]),
            requested,
        )

    def test_non_positive_workers_is_rejected(self):
        """--workers <= 0 must exit non-zero, not fall back to the default."""
        for val in ["0", "-1"]:
            result = self.run_lumice(["-f", "dummy.json", "--workers", val])
            self.assertNotEqual(
                result.returncode, 0, f"--workers {val} should be rejected"
            )

    def test_non_numeric_workers_is_rejected(self):
        """Including a digit prefix with a trailing tail.

        ``std::stoi("3abc")`` does not throw — it returns 3 and stops. Without a
        check that the whole argument was consumed, "3abc" would be silently
        accepted as 3, which is exactly the silent fallback AC1 forbids.
        """
        for val in ["abc", "3abc", "3.5", "", " "]:
            result = self.run_lumice(["-f", "dummy.json", "--workers", val])
            self.assertNotEqual(
                result.returncode, 0, f"--workers {val!r} should be rejected"
            )

    def test_workers_leading_whitespace_or_sign_is_rejected(self):
        """std::stoi skips leading whitespace and accepts a leading '+'/'-'.

        The trailing-garbage check alone (``pos == size``) does not catch this:
        " 3" and "+3" fully consume under std::stoi and would silently become 3
        without an explicit leading-character check. Requiring the first
        character to be a digit closes that gap (code-review round 1, Minor 2).
        """
        for val in [" 3", "+3"]:
            result = self.run_lumice(["-f", "dummy.json", "--workers", val])
            self.assertNotEqual(
                result.returncode, 0, f"--workers {val!r} should be rejected"
            )

    def test_workers_missing_value(self):
        """--workers as the last argument (missing value) should exit non-zero."""
        result = self.run_lumice(["-f", "dummy.json", "--workers"])
        self.assertNotEqual(result.returncode, 0)

    def test_benchmark_subcommand_rejects_workers(self):
        """`benchmark --workers N` is an unknown option, not an ignored one.

        The benchmark's 1-worker and PhysicalCoreCount()-worker passes are its
        measurement methodology (per-core vs parallel efficiency), not a default
        a preference may override. Under the `--benchmark` flag the option was
        accepted and announced as ignored; under a subcommand there is no reason
        to accept an option that can never take effect, so it is rejected up
        front — and the rejection must not depend on the value being legal,
        otherwise "4" would silently pass where "0" fails.
        """
        cfg = self._get_config()
        for val in ["4", "0"]:
            result = self.run_lumice(["benchmark", "-f", str(cfg), "--workers", val])
            self.assertNotEqual(
                result.returncode, 0, f"benchmark --workers {val} should be rejected"
            )
            self.assertIn("unknown option: --workers", result.stderr)


class TestLastLayerProbWarning(LumiceTestCase):
    """task-gui-ms-prob-footguns Step 3: CLI warns on last-layer prob>0.

    Uses real hand-written configs (feedback_test_must_use_issue_scenario) — the
    parity_single_ms_bd_filter fixture has last-layer prob=0.5, the halo_22
    fixture has last-layer prob=0.0. No fabricated test-only configs.
    """

    def test_warns_on_last_layer_prob_positive(self):
        cfg = CONFIGS_DIR / "parity_single_ms_bd_filter.json"
        if not cfg.exists():
            self.skipTest(f"{cfg} not found")
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0)
        # Warning is emitted via spdlog (LOG_WARNING → stdout). Match on the
        # distinctive prefix to avoid coupling to the full message wording.
        combined = result.stdout + result.stderr
        self.assertIn(
            "Last scattering layer has prob=",
            combined,
            f"expected last-layer-prob warning, got:\nSTDOUT:\n{result.stdout}\n"
            f"STDERR:\n{result.stderr}",
        )

    def test_no_warn_when_last_layer_prob_zero(self):
        cfg = CONFIGS_DIR / "halo_22.json"
        if not cfg.exists():
            self.skipTest(f"{cfg} not found")
        # Only the ray budget is cut; the scattering layers this asserts on are
        # copied through unchanged. See _cheap_halo_22_config.
        cfg = _cheap_halo_22_config(self.output_dir)
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0)
        combined = result.stdout + result.stderr
        self.assertNotIn(
            "Last scattering layer has prob=",
            combined,
            "warning should NOT fire on last-layer prob=0.0 configs",
        )


class TestScatteringProbRequired(LumiceTestCase):
    """`scene.scattering[].prob` is required; the CLI must reject a config omitting it.

    This is the only layer that answers the question the change was actually about.
    The C++ unit tests each prove one parser rejects the document when called
    directly; neither proves the binary a user runs does, because the CLI reaches
    core through the C API, which re-serializes what it parsed. Run the real
    binary or the claim stays unverified.

    Derived from a real repo config rather than a hand-built minimal one, so the
    rejected document differs from a working one in exactly the deleted key.
    """

    def _config_missing_prob(self, layer_index=0):
        """Copy halo_22.json with one layer's `prob` deleted; return the new path."""
        cfg = CONFIGS_DIR / "halo_22.json"
        if not cfg.exists():
            self.skipTest(f"{cfg} not found")
        with open(cfg) as f:
            doc = json.load(f)
        layers = doc["scene"]["scattering"]
        self.assertGreater(len(layers), layer_index)
        self.assertIn(
            "prob",
            layers[layer_index],
            "fixture no longer writes `prob`; this test would pass vacuously",
        )
        del layers[layer_index]["prob"]

        out = Path(self.output_dir) / "halo_22_missing_prob.json"
        with open(out, "w") as f:
            json.dump(doc, f)
        return out

    def test_cli_rejects_missing_prob(self):
        tmp_cfg = self._config_missing_prob()
        result = self.run_lumice(["-f", str(tmp_cfg), "-o", self.output_dir])
        self.assertNotEqual(
            result.returncode,
            0,
            f"CLI accepted a config with no `prob`:\nSTDOUT:\n{result.stdout}\n"
            f"STDERR:\n{result.stderr}",
        )
        # No images: "reports an error" and "produces nothing" are separate claims.
        self.assertEqual(glob.glob(os.path.join(self.output_dir, "img_*.jpg")), [])

    def test_error_message_is_actionable(self):
        """The message is the migration guidance — assert its three load-bearing parts.

        A config outside this repo cannot be enumerated, so whoever wrote one has
        only this text to go on: which layer, that `prob` is the field, and what
        to write to keep the old behavior. A bare "parse error" is not enough.
        """
        tmp_cfg = self._config_missing_prob()
        result = self.run_lumice(["-f", str(tmp_cfg), "-o", self.output_dir])
        # Warnings/errors go through spdlog, which writes to stdout here; check both.
        combined = result.stdout + result.stderr
        context = f"\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
        self.assertIn("scattering[0]", combined, "must name the offending layer" + context)
        self.assertIn("prob", combined, "must name the field" + context)
        self.assertIn('"prob": 0', combined, "must state the migration write-up" + context)


class TestLensFovDefault(LumiceTestCase):
    """A `lens` that states neither `fov` nor `f` renders at the documented default, and says so.

    Same reason the `prob` suite above exists at this layer: the C++ unit test proves core's
    own parser defaults the angle when called directly, and only the binary a user runs proves
    the CLI does too (it reaches core through the C API, which decodes the lens object on its
    own before handing it to core). Derived from a real repo config rather than a hand-built
    one, so the document differs from a working one in exactly the deleted key.

    The oracle is the warning text plus the exit code and the produced image. The angle itself
    is not read back out of the CLI (it has no way to print it); the number is pinned by the
    unit tests in test_json.cpp and test_lens_fov_default.cpp, and what THIS layer proves is
    that the document is accepted and the author is told a default was chosen.
    """

    # The distinctive prefix of core's warning (src/config/render_config.cpp,
    # LensParam::from_json); match on it rather than the full wording.
    WARNING_PREFIX = 'lens: neither "fov" nor "f" given'

    def _config_with_lens_type_only(self, lens_type):
        cfg = CONFIGS_DIR / "halo_22.json"
        if not cfg.exists():
            self.skipTest(f"{cfg} not found")
        doc = json.loads(cfg.read_text())
        doc["scene"]["ray_num"] = 20000  # see _cheap_halo_22_config: the oracle is not the image
        lens = doc["render"][0]["lens"]
        self.assertIn("fov", lens, "fixture no longer writes `fov`; this test would pass vacuously")
        doc["render"][0]["lens"] = {"type": lens_type}
        out = Path(self.output_dir) / f"halo_22_lens_{lens_type}_no_fov.json"
        out.write_text(json.dumps(doc))
        return out

    def _render_and_read_warning(self, lens_type):
        cfg = self._config_with_lens_type_only(lens_type)
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        context = f"\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
        self.assertEqual(result.returncode, 0, "CLI rejected a lens with no fov/f" + context)
        # "renders" and "reports" are separate claims: an image must exist, not just exit 0.
        self.assertEqual(len(glob.glob(os.path.join(self.output_dir, "img_*.jpg"))), 1, context)
        combined = result.stdout + result.stderr
        self.assertIn(self.WARNING_PREFIX, combined, "must tell the author a default was chosen" + context)
        return combined

    def test_linear_without_fov_renders_and_warns_with_ninety(self):
        combined = self._render_and_read_warning("linear")
        self.assertIn("fov=90", combined, "the non-globe default is 90 degrees")

    def test_globe_without_fov_renders_and_warns_with_thirty(self):
        combined = self._render_and_read_warning("globe")
        self.assertIn("fov=30", combined, "the globe default is 30 degrees")

    def test_stated_fov_is_not_told_it_was_defaulted(self):
        """Control: the untouched fixture states `fov`, so the warning must stay silent."""
        cfg = _cheap_halo_22_config(self.output_dir)
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn(self.WARNING_PREFIX, result.stdout + result.stderr)


class TestAxisSlotTypeRequired(LumiceTestCase):
    """A crystal's `axis` slot written as an object must name its `type`.

    Same reason the `prob` suite above exists at this layer: the C++ unit tests
    each prove one parser rejects the document when called directly, and neither
    proves the binary a user runs does. The CLI reaches core only through the C
    API, which re-serializes what it parsed — so a check landed in core alone
    would leave core's own test green while the CLI went on accepting the file.
    Run the real binary or the claim stays unverified.

    Derived from a real repo config, so the rejected document differs from a
    working one in exactly the deleted key.
    """

    def _config_axis_slot_without_type(self, slot):
        """Copy halo_22.json with crystal 0's `axis.<slot>.type` deleted."""
        cfg = CONFIGS_DIR / "halo_22.json"
        if not cfg.exists():
            self.skipTest(f"{cfg} not found")
        with open(cfg) as f:
            doc = json.load(f)
        axis = doc["crystal"][0]["axis"]
        self.assertIn(
            "type",
            axis.get(slot, {}),
            f"fixture no longer writes axis.{slot}.type; this test would pass vacuously",
        )
        del axis[slot]["type"]

        out = Path(self.output_dir) / f"halo_22_axis_{slot}_no_type.json"
        with open(out, "w") as f:
            json.dump(doc, f)
        return out

    def _config_axis_without_zenith(self):
        cfg = CONFIGS_DIR / "halo_22.json"
        if not cfg.exists():
            self.skipTest(f"{cfg} not found")
        with open(cfg) as f:
            doc = json.load(f)
        axis = doc["crystal"][0]["axis"]
        self.assertIn("zenith", axis, "fixture no longer writes axis.zenith")
        del axis["zenith"]

        out = Path(self.output_dir) / "halo_22_axis_no_zenith.json"
        with open(out, "w") as f:
            json.dump(doc, f)
        return out

    def test_cli_rejects_axis_slot_without_type(self):
        """Both slots the fixture writes, separately.

        Before this narrowing the slots produced *different* wrong answers —
        `zenith` kept a fixed angle and discarded `std`, `azimuth` kept a
        360-degree sweep and discarded what `mean` asked for — so one slot is not
        evidence for the other.
        """
        for slot in ("zenith", "azimuth"):
            with self.subTest(slot=slot):
                tmp_cfg = self._config_axis_slot_without_type(slot)
                result = self.run_lumice(["-f", str(tmp_cfg), "-o", self.output_dir])
                self.assertNotEqual(
                    result.returncode,
                    0,
                    f"CLI accepted an axis.{slot} object with no `type`:\n"
                    f"STDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}",
                )
                # "reports an error" and "produces nothing" are separate claims.
                self.assertEqual(glob.glob(os.path.join(self.output_dir, "img_*.jpg")), [])

    def test_cli_rejects_axis_without_zenith(self):
        tmp_cfg = self._config_axis_without_zenith()
        result = self.run_lumice(["-f", str(tmp_cfg), "-o", self.output_dir])
        self.assertNotEqual(
            result.returncode,
            0,
            f"CLI accepted an `axis` with no `zenith`:\n"
            f"STDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}",
        )
        self.assertEqual(glob.glob(os.path.join(self.output_dir, "img_*.jpg")), [])

    def test_error_message_is_actionable(self):
        """The message is the migration guidance — assert its load-bearing parts.

        A config outside this repo cannot be enumerated, so whoever wrote one has
        only this text to go on: which crystal, which slot, and both legal ways to
        write it. A bare "parse error" is not enough.
        """
        tmp_cfg = self._config_axis_slot_without_type("azimuth")
        result = self.run_lumice(["-f", str(tmp_cfg), "-o", self.output_dir])
        combined = result.stdout + result.stderr
        context = f"\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
        self.assertIn("crystal[id=1]", combined, "must name the offending crystal" + context)
        self.assertIn("axis.azimuth", combined, "must name the offending slot" + context)
        self.assertIn('"azimuth": 20', combined, "must show the bare-number form" + context)
        self.assertIn('"type": "gauss"', combined, "must show the object form" + context)

    def test_missing_zenith_message_is_actionable(self):
        """The old text here was nlohmann's raw `out_of_range.403`, which names
        neither the crystal nor a way forward. The document is rejected exactly as
        before; only the message changed, so that is what is asserted."""
        tmp_cfg = self._config_axis_without_zenith()
        result = self.run_lumice(["-f", str(tmp_cfg), "-o", self.output_dir])
        combined = result.stdout + result.stderr
        context = f"\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
        self.assertNotIn("out_of_range.403", combined, "still nlohmann's raw message" + context)
        self.assertIn("crystal[id=1]", combined, "must name the offending crystal" + context)
        self.assertIn("zenith", combined, "must name the missing slot" + context)
        self.assertIn("omit `axis`", combined, "must say how to opt out of `axis`" + context)


class TestBenchmarkIsaField(LumiceTestCase):
    """`Lumice benchmark`'s JSON must say which ISA tier the binary was compiled for.

    Why the key exists at all: a Release build's ISA tier is `LUMICE_ISA_LEVEL`
    (`baseline` | `x86-64-v3` | `x86-64-v4` | `native`); local `scripts/build.sh` takes
    the `native` default, every CI job passes `baseline`, the Linux release builds
    `baseline` and `x86-64-v4` side by side, the Windows release builds `baseline`
    (MSVC cl.exe) and `x86-64-v3` (clang-cl) side by side, and real MSVC cl.exe has no
    equivalent flag wired up. So a throughput number recorded off a local build is not
    the shipped binary's number, and a Windows-vs-other comparison of two local builds
    is ISA-asymmetric by default. The `isa` key makes an already-recorded number answer
    that on its own.

    Why this test is not "run it and read the output": the cross-check below reads
    `CMakeCache.txt`, which CMake writes at configure time. That is a different
    producer from the `LUMICE_ISA_LEVEL_STR` macro → `LUMICE_GetEngineIsaLevel()` →
    JSON path being checked, so the two do not share a failure mode: if the generator expression
    resolving the macro were written wrong (inverted, or missing one of its two
    conjuncts), the cache would still hold what CMake actually consumed and this
    would go red.
    """

    _ISA_VALUES = {"native", "baseline", "x86-64-v3", "x86-64-v4"}

    def _run_benchmark(self):
        """Run `Lumice benchmark` on the shared bench config with a ray budget small
        enough for the fast leg, and return the parsed `[BENCHMARK]` lines."""
        cfg = json.loads((CONFIGS_DIR / "bench_light_single_ms.json").read_text())
        cfg["scene"]["ray_num"] = 200000
        tmp_cfg = Path(self.output_dir) / "bench_isa.json"
        tmp_cfg.write_text(json.dumps(cfg))

        result = self.run_lumice(["benchmark", "-f", str(tmp_cfg)])
        context = f"\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
        self.assertEqual(result.returncode, 0, "benchmark run failed" + context)

        rows = [
            json.loads(line.split("[BENCHMARK]", 1)[1].strip())
            for line in result.stdout.splitlines()
            if "[BENCHMARK]" in line
        ]
        self.assertTrue(rows, "no [BENCHMARK] line was emitted" + context)
        return rows

    def _find_cmake_cache(self) -> Path | None:
        """Locate the CMakeCache.txt belonging to the binary under test.

        Three layouts exist in this repo: `scripts/build.sh` installs to
        `build/cmake_install/<flavor>/`, a standing tree's build-only path writes
        `build/<BUILD_TYPE>/<flavor>/bin/Lumice`, and CI may configure directly
        with `cmake -S . -B build`. The first two share the configure record at
        `build/cmake_build/<flavor>/`; derive that candidate before walking up
        from the executable, where an unrelated plain-cmake cache may live.
        """
        binary = Path(self.lumice_bin).resolve()
        root = get_project_root().resolve()

        candidates = []
        parts = binary.parts
        if "cmake_install" in parts:
            flavor = parts[parts.index("cmake_install") + 1]
            candidates.append(root / "build" / "cmake_build" / flavor / "CMakeCache.txt")
        else:
            try:
                built = binary.relative_to(root / "build").parts
            except ValueError:
                built = ()
            if (
                len(built) == 4
                and built[0] in {"Debug", "Release", "MinSizeRel", "RelWithDebInfo"}
                and built[1] in {"static", "shared"}
                and built[2] == "bin"
            ):
                candidates.append(root / "build" / "cmake_build" / built[1] / "CMakeCache.txt")
        candidates.extend(parent / "CMakeCache.txt" for parent in binary.parents)
        candidates.append(root / "build" / "CMakeCache.txt")

        for candidate in candidates:
            if candidate.is_file():
                return candidate
        return None

    @staticmethod
    def _read_cache_entry(cache_text: str, key: str) -> str | None:
        """Read one `KEY:TYPE=VALUE` line out of CMakeCache.txt's flat text format."""
        for line in cache_text.splitlines():
            name, sep, value = line.partition("=")
            if sep and name.split(":", 1)[0] == key:
                return value.strip()
        return None

    _RATE_BASES = {"drain_aligned", "too_few_drains", "steady", "active_short", "wall_fallback"}
    _MAX_WORK_RATIO = 3.0

    def test_isa_key_is_present_and_well_formed(self):
        """Schema and rate-estimator wiring — runs unconditionally, independent of any build layout."""
        for row in self._run_benchmark():
            self.assertIn("isa", row, f"[BENCHMARK] row lacks the isa key: {row}")
            self.assertIn(
                row["isa"],
                self._ISA_VALUES,
                f"isa={row['isa']!r} is outside {sorted(self._ISA_VALUES)}: {row}",
            )
            basis = str(row.get("rate_basis", ""))
            self.assertIn(basis, self._RATE_BASES, f"unknown rate_basis {basis!r} in {row}")
            wall_sec = float(row["wall_sec"])
            if wall_sec > 0.0:
                work_ratio = float(row["rays_per_sec"]) * wall_sec / float(row["rays"])
                self.assertLessEqual(
                    work_ratio,
                    self._MAX_WORK_RATIO,
                    f"[BENCHMARK] claims {work_ratio:.1f}x more work than wall_sec permits: {row}",
                )

    def test_isa_key_matches_the_configure_time_record(self):
        """Cross-check layer — the `isa` value against CMake's own configure record.

        The oracle below keys on `compiler_id == "MSVC"`, and that is exactly the
        right key even though CMake's `MSVC` boolean is also true for clang-cl: under
        clang-cl `LUMICE_COMPILER_ID_SNAPSHOT` reads "Clang", and CMakeLists.txt
        defines the macro for clang-cl too (`lumice_apply_isa_march()` runs in both the
        GCC/Clang and the clang-cl branch; only real cl.exe never defines it). So a
        clang-cl Release build at `x86-64-v3` is expected to report "x86-64-v3", which
        is what the Windows release's second variant is measured to do. The one way
        for this oracle to go wrong is the failure it exists to catch: gating the macro
        on `if(MSVC)` alone, which would leave a clang-cl binary reporting "baseline"
        while this test expects the tier.
        """
        cache_path = self._find_cmake_cache()
        if cache_path is None:
            self.skipTest(
                "no CMakeCache.txt found for this binary — cross-check skipped, "
                "schema assertions still cover the key (see the other test here)"
            )
        cache_text = cache_path.read_text()

        isa_level = self._read_cache_entry(cache_text, "LUMICE_ISA_LEVEL")
        build_type = self._read_cache_entry(cache_text, "CMAKE_BUILD_TYPE")
        compiler_id = self._read_cache_entry(cache_text, "LUMICE_COMPILER_ID_SNAPSHOT")
        missing = [
            name
            for name, value in (
                ("LUMICE_ISA_LEVEL", isa_level),
                ("CMAKE_BUILD_TYPE", build_type),
                ("LUMICE_COMPILER_ID_SNAPSHOT", compiler_id),
            )
            if value is None
        ]
        if missing:
            # A build tree configured before LUMICE_COMPILER_ID_SNAPSHOT existed, or a
            # multi-config generator with no single CMAKE_BUILD_TYPE. Say so rather
            # than raising KeyError or inventing an expectation.
            self.skipTest(f"{cache_path} lacks {', '.join(missing)} — cross-check skipped")

        # The tier name is reported only when its -march flag was actually applied:
        # Release config on a non-MSVC compiler. Everything else (Debug, MinSizeRel,
        # MSVC, or the baseline tier itself) compiles without a flag and must say so.
        expected = (
            isa_level
            if (build_type == "Release" and compiler_id != "MSVC")
            else "baseline"
        )
        for row in self._run_benchmark():
            self.assertEqual(
                row["isa"],
                expected,
                f"isa={row['isa']!r} but {cache_path} records "
                f"LUMICE_ISA_LEVEL={isa_level}, CMAKE_BUILD_TYPE={build_type}, "
                f"LUMICE_COMPILER_ID_SNAPSHOT={compiler_id} (expected {expected!r})",
            )


class TestConfigSilentNoopWarnings(LumiceTestCase):
    """The two config shapes that used to be silent no-ops now say so at startup.

    Both were hit twice by the diagnostics-universality probe matrix and are just
    as reachable by hand: a top-level `filter` entry no scattering entry binds
    (the config loads, renders, and the output is byte-identical to the same
    document without the filter), and `render: []` (the simulation runs to
    completion, exits 0, and writes no image anywhere). The misplaced-key cases
    cover the third shape of the same family: a `filter` key written where the
    parser ignores it as an unknown key.

    Same layer rationale as TestScatteringProbRequired: the C++ unit tests prove
    the parser warns when called directly; only the binary a user runs proves the
    CLI does. Derived from halo_22 by exactly one edit per case.
    """

    def _mutated_halo_22(self, mutate, name):
        """halo_22.json with the ray budget cut (see `_cheap_halo_22_config`) plus one
        mutation. These cases assert on log text and exit codes, not image content,
        so the ray budget buys nothing. Returns the new config's path."""
        doc = json.loads((CONFIGS_DIR / "halo_22.json").read_text())
        doc["scene"]["ray_num"] = 20000
        mutate(doc)
        out = Path(self.output_dir) / name
        out.write_text(json.dumps(doc))
        return out

    def test_warn_unreferenced_top_level_filter(self):
        """A declared filter no entry binds is inert — the warning names it and the fix."""
        cfg = self._mutated_halo_22(
            lambda d: d.update(filter=[{"id": 1, "type": "none"}]),
            "halo_22_unreferenced_filter.json",
        )
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0, result.stderr)
        combined = result.stdout + result.stderr
        context = f"\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
        self.assertIn("declared but never bound", combined, "expected unbound-filter warning" + context)
        self.assertIn("[1]", combined, "warning must list the inert filter's id" + context)

    def test_no_warn_when_all_filters_bound(self):
        """Negative control: a declared filter an entry binds stays silent (AC2's mirror)."""
        def bind(d):
            d["filter"] = [{"id": 1, "type": "none"}]
            d["scene"]["scattering"][0]["entries"][0]["filter"] = 1

        cfg = self._mutated_halo_22(bind, "halo_22_bound_filter.json")
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0, result.stderr)
        combined = result.stdout + result.stderr
        self.assertNotIn(
            "declared but never bound",
            combined,
            f"warning fired on a fully bound config:\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}",
        )

    def test_warn_empty_render_list(self):
        """`render: []` runs to completion with zero output — the warning is the only
        difference, and it must not be fatal (exit 0). Analysis-only configs share
        the shape but commit through the analysis path, not this one."""
        cfg = self._mutated_halo_22(lambda d: d.update(render=[]), "halo_22_empty_render.json")
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0, "empty render is legal, not an error")
        combined = result.stdout + result.stderr
        context = f"\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
        self.assertIn('render" list is empty', combined, "expected empty-render warning" + context)
        self.assertEqual(glob.glob(os.path.join(self.output_dir, "img_*.jpg")), [], "still writes no image")

        # AC2's positive/negative symmetry in one place: the unmodified config (non-empty
        # render) must stay silent. This is the same cheap render the case above ran.
        plain = _cheap_halo_22_config(self.output_dir)
        plain_result = self.run_lumice(["-f", str(plain), "-o", self.output_dir])
        self.assertEqual(plain_result.returncode, 0, plain_result.stderr)
        self.assertNotIn(
            'render" list is empty',
            plain_result.stdout + plain_result.stderr,
            "warning fired on a config with a non-empty render list",
        )

    def test_warn_misplaced_filter_key_at_scene_level(self):
        """A `filter` key on `scene` is ignored as an unknown key — the natural
        hand-authoring mistake of declaring filters one level too deep."""
        cfg = self._mutated_halo_22(
            lambda d: d["scene"].update(filter=[{"id": 1, "type": "none"}]),
            "halo_22_scene_filter_key.json",
        )
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0, result.stderr)
        combined = result.stdout + result.stderr
        self.assertIn(
            "has no effect here",
            combined,
            f"expected misplaced-key warning:\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}",
        )

    def test_warn_misplaced_filter_key_at_layer_level(self):
        """The same key on a scattering layer (one shallower than the entry that
        actually reads it) — the more likely typo, since `entries[].filter` is the
        binding spelling and siblings sit right next to it."""
        cfg = self._mutated_halo_22(
            lambda d: d["scene"]["scattering"][0].update(filter=1),
            "halo_22_layer_filter_key.json",
        )
        result = self.run_lumice(["-f", str(cfg), "-o", self.output_dir])
        self.assertEqual(result.returncode, 0, result.stderr)
        combined = result.stdout + result.stderr
        self.assertIn(
            "has no effect here",
            combined,
            f"expected misplaced-key warning:\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}",
        )


@pytest.mark.parametrize("command", ([], ["render"]))
@pytest.mark.parametrize("budget,expected", (("50000", 50000), ("50K", 50000), ("50k", 50000), ("1M", 1000000)))
def test_render_rays_override(command, budget, expected, tmp_path):
    config = json.loads((get_project_root() / "examples/quickstart.json").read_text())
    config["scene"]["ray_num"] = "infinite"
    config["scene"]["geom_clock"] = 16
    path = tmp_path / "scene.json"
    path.write_text(json.dumps(config))
    result = run_lumice([*command, "-f", str(path), "--rays", budget, "--seed", "7", "-o", str(tmp_path)], timeout=15)
    assert result.returncode == 0, result.stderr
    assert re.search(rf"Stats: sim_rays={expected}\b", result.stdout), result.stdout
    assert (tmp_path / "img_01.jpg").is_file()
    assert json.loads(path.read_text()) == config


@pytest.mark.parametrize("command", ([], ["render"]))
@pytest.mark.parametrize("value", (
    None, "0", "0K", "-1", "1.5M", "+1", " 1", "1Kx", "K", "", "18446744073709551616", "18446744074G",
))
def test_render_rays_rejects_invalid(command, value):
    args = [*command, "--rays"] + ([] if value is None else [value])
    result = run_lumice(args)
    assert result.returncode == 1
    diagnostic = "requires an argument" if value is None else "must be a positive integer"
    assert f"--rays {diagnostic}" in result.stderr


@pytest.mark.parametrize("command", ([], ["render"]))
def test_render_rays_help(command):
    result = run_lumice([*command, "--help"])
    assert result.returncode == 0
    assert "--rays <N>" in result.stdout
    assert "K/M/G suffix" in result.stdout


@pytest.mark.parametrize("budget", ("1m", "1G", "1g"))
def test_render_large_ray_suffixes_parse(budget):
    # Stop before tracing a billion rays: a missing file must be the first error.
    result = run_lumice(["render", "-f", "nonexistent-budget-config.json", "--rays", budget])
    assert result.returncode == 1
    assert "LUMICE_ERR_FILE_NOT_FOUND" in result.stderr
    assert "--rays must" not in result.stderr


def test_render_rays_preserves_simulation_parameters(tmp_path):
    config = json.loads((get_project_root() / "examples/quickstart.json").read_text())
    config["scene"].update(ray_num=50000, max_hits=2, geom_clock=16, ray_allocation="adaptive")
    path = tmp_path / "scene.json"
    for override in (False, True):
        if override:
            config["scene"]["ray_num"] = "infinite"
        path.write_text(json.dumps(config))
        result = run_lumice([
            "-f", str(path), "--seed", "7", "--format", "npy", "-o", str(tmp_path / str(override)),
            *(["--rays", "50K"] if override else []),
        ], timeout=10)
        assert result.returncode == 0, result.stderr
    assert (tmp_path / "False/img_01.npy").read_bytes() == (tmp_path / "True/img_01.npy").read_bytes()


def test_render_rays_does_not_mask_invalid_scene_budget(tmp_path):
    config = json.loads((get_project_root() / "examples/quickstart.json").read_text())
    config["scene"]["ray_num"] = 0
    path = tmp_path / "scene.json"
    path.write_text(json.dumps(config))
    result = run_lumice(["-f", str(path), "--rays", "50K", "-o", str(tmp_path)])
    assert result.returncode == 1
    assert "scene.ray_num" in result.stderr
    assert "LUMICE_ERR_INVALID_VALUE" in result.stderr
