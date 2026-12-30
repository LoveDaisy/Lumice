"""Keep runnable documentation examples and published limits tied to the product."""

import html
import json
import re
import subprocess

import pytest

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
def test_cli_help_blocks(suffix, lumice_binary, tmp_path):
    relative_path = f"doc/user-manual/03-cli-quickstart{suffix}.md"
    blocks = [body for _, _, body in _code_blocks(relative_path) if body.startswith("Usage: ")]
    commands = ([], ["benchmark"], ["analyze"])
    assert len(blocks) == len(commands), f"{relative_path}: expected all three help pages"
    for command, documented in zip(commands, blocks):
        result = _run(lumice_binary, [*command, "-h"], tmp_path)
        assert result.returncode == 0, result.stderr
        # Help embeds argv[0]; installation paths and .exe differ across platforms.
        actual = result.stdout.replace(str(lumice_binary), "./build/cmake_install/static/Lumice")
        assert documented == actual, f"{relative_path}: Lumice {' '.join([*command, '-h'])}"
