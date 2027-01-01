"""Keep runnable documentation examples and published limits tied to the product."""

import html
import json
import re
import shutil
import sys
import textwrap
import subprocess

import numpy as np
import pytest
from PIL import Image

from test.e2e.runner import find_lumice_binary, get_project_root


ROOT = get_project_root()
CONFIG_DOCS = (
    "README.md",
    "README_zh.md",
    "site/pages/home.html",
    "doc/configuration.md",
    "doc/configuration_zh.md",
    "doc/user-manual/04-recipes.md",
    "doc/user-manual/04-recipes_zh.md",
    "doc/user-manual/05-faq.md",
    "doc/user-manual/05-faq_zh.md",
)
FENCE = re.compile(
    r"^[ \t]*(?P<fence>`{3,}|~{3,})(?P<language>[^\n]*)\n"
    r"(?P<body>.*?)^[ \t]*(?P=fence)[ \t]*(?:\n|\Z)",
    re.MULTILINE | re.DOTALL,
)
HTML_CODE = re.compile(
    r"<pre\b[^>]*>\s*<code\b[^>]*>(?P<body>.*?)</code>\s*</pre>", re.DOTALL
)


def _code_blocks(relative_path):
    text = (ROOT / relative_path).read_text(encoding="utf-8")
    is_html = relative_path.endswith(".html")
    for match in (HTML_CODE if is_html else FENCE).finditer(text):
        line = text.count("\n", 0, match.start()) + 1
        body = match["body"]
        language = "" if is_html else match["language"].strip()
        yield line, language, html.unescape(body) if is_html else body


@pytest.fixture(scope="module")
def lumice_binary():
    # Missing build artifacts are a failed precondition, not passing doc evidence.
    return find_lumice_binary()


def _run(binary, args, cwd):
    return subprocess.run(
        [str(binary), *args],
        cwd=cwd,
        capture_output=True,
        text=True,
        encoding="utf-8",
        timeout=5,
    )


@pytest.mark.parametrize("relative_path", CONFIG_DOCS)
def test_complete_json_configs(relative_path, lumice_binary, tmp_path):
    complete_count = 0
    for line, language, body in _code_blocks(relative_path):
        if language == "jsonc":
            continue  # Annotated illustrations are explicitly not CLI input.
        location = f"{relative_path}:{line}"
        try:
            config = json.loads(body)
        except json.JSONDecodeError as error:
            # Do not let a syntax error silently remove a complete example from coverage.
            if all(re.search(rf'"{key}"\s*:', body) for key in ("crystal", "scene", "render")):
                pytest.fail(f"{location}: invalid config JSON: {error}")
            continue
        if not isinstance(config, dict) or not {"crystal", "scene", "render"} <= config.keys():
            continue
        complete_count += 1
        config["scene"]["ray_num"] = 100
        if "infinite" in config["scene"]:
            config["scene"]["infinite"] = False
        config_path = tmp_path / f"config_{line}.json"
        config_path.write_text(json.dumps(config), encoding="utf-8")
        result = _run(
            lumice_binary,
            ["-f", str(config_path), "-o", str(tmp_path / f"out_{line}"), "--backend", "cpu", "--seed", "7"],
            tmp_path,
        )
        assert result.returncode == 0, f"{location}\n{result.stdout}\n{result.stderr}"
    assert complete_count, f"{relative_path}: no complete JSON config blocks found"


@pytest.mark.parametrize("suffix", ("", "_zh"))
def test_configuration_capacity_constants(suffix):
    header = (ROOT / "src/include/lumice_scene.h").read_text(encoding="utf-8")
    constants = dict(re.findall(r"^#define\s+(LUMICE_MAX_CONFIG_\w+)\s+(\d+)\b", header, re.MULTILINE))
    assert constants, "No LUMICE_MAX_CONFIG_* definitions found"
    relative_path = f"doc/configuration{suffix}.md"
    text = (ROOT / relative_path).read_text(encoding="utf-8")
    rows = re.findall(r"^\|\s*`(LUMICE_MAX_CONFIG_\w+)`\s*\|\s*(\d+)\s*\|", text, re.MULTILINE)
    assert len(rows) == len(dict(rows)), f"{relative_path}: duplicate capacity rows"
    assert dict(rows) == constants, relative_path
    for name, number in re.findall(r"`(LUMICE_MAX_CONFIG_\w+)`[ \t]*[（(](\d+)[）)]", text):
        assert number == constants[name], f"{relative_path}: {name} inline limit"


def _one_match(pattern, text, location):
    matches = re.findall(pattern, text, re.DOTALL)
    assert len(matches) == 1, f"{location}: expected one match, found {len(matches)}"
    return matches[0]


@pytest.mark.parametrize("suffix", ("", "_zh"))
def test_gui_field_bounds(suffix):
    schema = (ROOT / "src/presenter/field_schema.cpp").read_text(encoding="utf-8")
    max_hits = _one_match(
        r'map\.emplace\("sim\.max_hits",\s*Labelled\(IntField\([^;]+;\s*\},\s*'
        r'(-?\d+),\s*(-?\d+)\),\s*"Max hits"\)\);',
        schema,
        "field_schema.cpp: sim.max_hits",
    )
    ev = _one_match(
        r'map\.emplace\("renderer\.exposure_offset",.*?FixedDomain\((-?[\d.]+)f,\s*'
        r'(-?[\d.]+)f\).*?"EV"\)\);',
        schema,
        "field_schema.cpp: renderer.exposure_offset",
    )
    relative_path = f"doc/gui/gui-guide{suffix}.md"
    text = (ROOT / relative_path).read_text(encoding="utf-8").replace("−", "-")
    for label, source_bounds in (("Max hits", max_hits), ("EV", ev)):
        # Scope the range to this labelled control's own line in either language.
        bounds = _one_match(
            rf"`{label}`[^\n]*?([+-]?\d+)\s*(?:–|~|to)\s*([+-]?\d+)", text, f"{relative_path}: {label}"
        )
        assert tuple(map(float, bounds)) == tuple(map(float, source_bounds)), f"{relative_path}: {label}"


@pytest.mark.parametrize("suffix", ("", "_zh"))
def test_cli_help_entry_points(suffix, lumice_binary, tmp_path):
    relative_path = f"doc/user-manual/03-cli-quickstart{suffix}.md"
    text = (ROOT / relative_path).read_text(encoding="utf-8")
    assert "--rays 50K" in text
    assert "examples/quickstart.json" in text
    assert not any(body.startswith("Usage: ") for _, _, body in _code_blocks(relative_path))
    for command in ([], ["render"], ["benchmark"], ["analyze"]):
        invocation = " ".join(["./Lumice", *command, "-h"])
        assert invocation in text, relative_path
        result = _run(lumice_binary, [*command, "-h"], tmp_path)
        assert result.returncode == 0, result.stderr
        assert "Usage:" in result.stdout


@pytest.mark.parametrize("chapter", (
    "00-overview", "01-install", "02-gui-quickstart", "03-cli-quickstart",
    "03-understanding-parameters", "04-recipes", "05-faq", "07-config-summary",
))
def test_bilingual_manual_structure_and_examples(chapter):
    paths = [f"doc/user-manual/{chapter}{suffix}.md" for suffix in ("", "_zh")]
    texts = [(ROOT / path).read_text(encoding="utf-8") for path in paths]
    # Keep the learning sequence and executable material aligned across languages.
    headings = [re.findall(r"^(#{1,6}) ", text, re.MULTILINE) for text in texts]
    assert headings[0] == headings[1], chapter
    blocks = [[(language, body) for _, language, body in _code_blocks(path)] for path in paths]
    assert blocks[0] == blocks[1], chapter


@pytest.mark.parametrize("suffix", ("", "_zh"))
def test_double_scattering_document_matches_packaged_config(suffix):
    path = f"doc/user-manual/04-recipes{suffix}.md"
    configs = [json.loads(body) for _, language, body in _code_blocks(path) if language == "json"]
    expected = json.loads((ROOT / "examples/44-parhelia.json").read_text(encoding="utf-8"))
    assert expected in configs, path


@pytest.mark.parametrize("name", (
    "quickstart", "22-halo", "sun-dogs", "44-parhelia", "street_lamp_halo", "config_example",
))
def test_packaged_recipes_run_without_warnings(name, lumice_binary, tmp_path):
    result = _run(lumice_binary, [
        "-f", str(ROOT / "examples" / f"{name}.json"), "--rays", "1K",
        "--seed", "7", "-o", str(tmp_path),
    ], tmp_path)
    assert result.returncode == 0, result.stderr
    assert "[W]" not in result.stderr, result.stderr
    assert (tmp_path / "img_01.jpg").is_file()


def test_double_refraction_recipe(lumice_binary, tmp_path):
    config = json.loads((ROOT / "examples/44-parhelia.json").read_text())
    energy = {}
    for layers in (1, 2):
        scene = json.loads(json.dumps(config))
        scene["scene"]["scattering"] = scene["scene"]["scattering"][:layers]
        scene["scene"]["scattering"][-1]["prob"] = 0
        path = tmp_path / f"plate-{layers}.json"
        path.write_text(json.dumps(scene), encoding="utf-8")
        for azimuth in (-44.5, 44.5):
            result = _run(lumice_binary, [
                "analyze", "-f", str(path), "--rays", "100K", "--seed", "7",
                "--roi", "cone", "--center", f"5,{azimuth}", "--radius", "1",
            ], tmp_path)
            assert result.returncode == 0, result.stderr
            assert "# record_full_hits: 0\n" in result.stdout
            match = re.search(r"^# total_energy: (.+)$", result.stdout, re.MULTILINE)
            assert match, result.stdout
            energy[layers, azimuth] = float(match[1])
            if layers == 2:
                assert "(3-5) -> (3-5),100.0000," in result.stdout
    for azimuth in (-44.5, 44.5):
        # At this location the single-refraction tail is tiny; the double-refraction
        # caustic must dominate by far more than Monte Carlo variation can explain.
        assert energy[2, azimuth] > 100 * max(energy[1, azimuth], 0.001)


def test_release_asset_staging(tmp_path):
    workflow = (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8")
    block = _one_match(
        r"      - name: Bundle examples and quickstart \(all platforms\)\n(.*?)(?=      - name:)",
        workflow, "release asset staging",
    )
    assert "if:" not in block, "Assets must be present on every platform"
    assert "shell: python" in block
    script = textwrap.dedent(block.split("run: |\n", 1)[1])
    shutil.copytree(ROOT / "examples", tmp_path / "examples")
    (tmp_path / "doc").mkdir()
    shutil.copy2(ROOT / "doc/release-quickstart.md", tmp_path / "doc/release-quickstart.md")
    (tmp_path / "install").mkdir()
    result = _run(sys.executable, ["-c", script], tmp_path)
    assert result.returncode == 0, result.stderr
    assert (tmp_path / "install/QUICKSTART.md").read_bytes() == (ROOT / "doc/release-quickstart.md").read_bytes()
    for source in (ROOT / "examples").rglob("*"):
        if source.is_file():
            packaged = tmp_path / "install/examples" / source.relative_to(ROOT / "examples")
            assert packaged.read_bytes() == source.read_bytes()


@pytest.mark.parametrize("name", ("quickstart", "22-halo"))
def test_random_orientation_starters_show_ring(name, lumice_binary, tmp_path):
    config = json.loads((ROOT / "examples" / f"{name}.json").read_text())
    result = _run(lumice_binary, [
        "-f", str(ROOT / "examples" / f"{name}.json"), "--rays", "50K",
        "--seed", "7", "-o", str(tmp_path),
    ], tmp_path)
    assert result.returncode == 0, result.stderr
    pixels = np.asarray(Image.open(tmp_path / "img_01.jpg")).max(axis=2)
    height, width = pixels.shape
    y, x = np.mgrid[:height, :width]
    x = x - width / 2
    y = y - height / 2
    scale = min(width, height) / config["render"][0]["lens"]["fov"]
    radius = np.hypot(x, y) / scale
    annulus = (radius >= 21) & (radius <= 25)
    angle = (np.arctan2(y, x) + np.pi) / (2 * np.pi)
    for sector in range(8):
        mask = annulus & (angle >= sector / 8) & (angle < (sector + 1) / 8)
        # A halo spans every sector; fixed-orientation refracted spots do not.
        assert np.count_nonzero(pixels[mask] > 30) >= 8, (name, sector)
