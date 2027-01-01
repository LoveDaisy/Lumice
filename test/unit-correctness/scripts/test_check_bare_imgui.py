"""Lexer contracts and real index/commit tests for the GUI adoption gate."""
import importlib.util
import json
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "scripts/check_bare_imgui.py"
spec = importlib.util.spec_from_file_location("check_bare_imgui", SCRIPT)
gate = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = gate
spec.loader.exec_module(gate)
LEGACY = "src/gui/popup.cpp"
VIEW = "src/gui/views/canvas.cpp"
COMPONENT = "src/gui/components/controls.hpp"


@pytest.mark.parametrize("name", """Begin End BeginChild EndChild SameLine NewLine Spacing
Separator Text TextUnformatted TextWrapped TextDisabled AlignTextToFramePadding PushID
PopID GetContentRegionAvail GetCursorScreenPos SetCursorScreenPos GetWindowPos GetWindowSize
GetFrameHeight GetTextLineHeight CalcTextSize GetStyle GetColorU32 GetWindowDrawList Image Dummy""".split())
def test_exact_substrate(name):
    assert not gate.inspect(VIEW, f"ImGui::{name}();", "strict")
    assert gate.inspect(VIEW, f"ImGui::{name}Extra();", "strict")


@pytest.mark.parametrize("source,zone,bad", [
    ("ImGui::Checkbox(\"x\", &v);", "legacy", True),
    ("ImGui::CheckboxFlags(\"x\", &v, 1);", "legacy", True),
    ("ImGui::SetTooltip(\"x\");", "legacy", True),
    ("ImGui::SetTooltipV(\"x\", v);", "legacy", True),
    ("ImGui::BeginTable(\"x\", 2);", "legacy", False),
    ("ImGui::BeginTable(\"x\", 2);", "strict", True),
    ("ImGui::BeginTable(\"x\", 2);", "component", False),
    ("ImGui::IsMouseClicked(0);", "legacy", False),
    ("ImGui::IsMouseClicked(0);", "strict", True),
    ("ImGui::GetContentRegionAvail();", "strict", False),
    ('"ImGui::Checkbox(x)"; R"tag(ImGui::Button(x))tag";', "strict", False),
    ("// ImGui::Checkbox(x)\n/* ImGui::Button(x) */", "strict", False),
    ("Other::ImGui::Checkbox(x); Other :: ImGui :: Button(x);", "strict", False),
    ("::Other::ImGui::Checkbox(x);", "strict", False),
    (":: ImGui :: Checkbox (x);", "legacy", True),
    ("return ::ImGui::Checkbox(x);", "legacy", True),
    ("co_return ::ImGui::Button(x);", "strict", True),
    ("// continued comment\\\nImGui::Checkbox(x);", "strict", False),
    ("#if 0\nImGui::Button(x);\n#endif", "strict", True),
    ("#define DRAW(x) ImGui::Button(x)", "strict", True),
    ("char c = ')'; ImGui::Button(foo(1, '('));", "strict", True),
    ("auto n = 1'000; ImGui::Button(x);", "strict", True),
])
def test_spec_examples_and_spelling(source, zone, bad):
    assert bool(gate.inspect(VIEW, source, zone)) == bad


@pytest.mark.parametrize("source", [
    "namespace UI = ImGui;", "namespace UI = :: ImGui;",
    "using ImGui::Button;", "using ::ImGui::Button;",
    "using namespace ImGui;", "using namespace ::ImGui;",
])
@pytest.mark.parametrize("zone", ["strict", "legacy", "component"])
def test_qualification_restrictions(source, zone):
    assert gate.inspect(COMPONENT, source, zone)
    assert not gate.inspect(COMPONENT, source.replace("ImGui", "Other::ImGui"), zone)


@pytest.mark.parametrize("added,bad", [({1}, True), ({2}, True), ({3}, False), ({4}, True), ({5}, True), ({6}, True), ({7}, True), ({8}, False)])
def test_call_token_touch_not_line_envelope(added, bad):
    text = 'ImGui::Checkbox(\n  Label(foo(1)),\n  // comment only\n  R"t(line one\nline two)t",\n  &value\n);\nNeighbor();\n'
    assert bool(gate.inspect(LEGACY, text, "legacy", added)) == bad


def test_literals_opaque_but_nested_calls_are_not():
    text = 'ImGui::Text("text", ImGui::Button(foo(1, 2)), u8R"xx( ) \" ImGui::Button( )xx");'
    errors = gate.inspect(VIEW, text, "strict")
    assert len(errors) == 1 and "ImGui::Button" in errors[0]
    assert not gate.inspect(VIEW, 'L"x\\\nImGui::Button(x)";', "strict")
    assert not gate.inspect(VIEW, "'\\''; U'('; u'(';", "strict")


def test_lf_not_unicode_line_separators():
    source = 'const char* s = " \u0085";\nImGui::Button(x);'
    assert not gate.inspect(VIEW, source, "strict", {3})
    assert ":2:" in gate.inspect(VIEW, source, "strict", {2})[0]


@pytest.mark.parametrize("source", ["ImGui::Button(foo();", '"unterminated', 'R"tag(unterminated', "/* unterminated"])
def test_fail_closed_lex_and_parentheses(source):
    with pytest.raises(gate.CheckError):
        gate.inspect(VIEW, source, "strict", set())


def test_declaration_full_token_touch():
    source = "using\n// explanation\n::ImGui::\nButton\n;"
    assert not gate.inspect(VIEW, source, "strict", {2})
    for line in (1, 3, 4, 5):
        assert gate.inspect(VIEW, source, "strict", {line})


@pytest.mark.parametrize("wrapper", [
    "namespace lumice::gui { bool Checkbox(bool* v) { CALL } }",
    "namespace lumice { namespace gui { bool Checkbox(bool* v) noexcept { CALL } } }",
    "bool lumice::gui::Checkbox(bool* v) { CALL }",
    "bool ::lumice::gui::Checkbox(bool* v) { CALL }",
])
def test_theme_actual_definition(wrapper):
    source = wrapper.replace("CALL", 'ImGui::Checkbox("x", v);')
    assert not gate.inspect("src/gui/theme.cpp", source, "legacy")
    assert gate.inspect(LEGACY, source, "legacy")
    assert gate.inspect("src/gui/theme.cpp", source.replace("ImGui::Checkbox", "ImGui::CheckboxFlags"), "legacy")


@pytest.mark.parametrize("source", [
    'namespace Other { bool Checkbox(bool* v) { ImGui::Checkbox("x", v); } }',
    'namespace lumice::gui { bool Checkbox(bool* v); bool Other() { ImGui::Checkbox("x", v); } }',
    'namespace lumice::gui { struct X { bool Checkbox(bool* v) { ImGui::Checkbox("x", v); } }; }',
    'namespace lumice::gui { namespace { bool Checkbox(bool* v) { ImGui::Checkbox("x", v); } } }',
    '"lumice::gui::Checkbox"; void Other() { ImGui::Checkbox("x", v); }',
])
def test_theme_not_matching_text_or_another_definition(source):
    assert gate.inspect("src/gui/theme.cpp", source, "legacy")


@pytest.mark.parametrize("name", ["ShowDemoWindow", "ShowMetricsWindow"])
def test_diagnostics_only_main(name):
    source = f"ImGui::{name}();"
    assert not gate.inspect("src/gui/main.cpp", source, "strict")
    assert gate.inspect(LEGACY, source, "legacy")
    assert gate.inspect(VIEW, source, "strict")


EXPANDED = ["SliderFloat", "DragFloat", "InputFloat", "InputInt", "Combo",
            "ColorEdit3", "ColorEdit4", "BeginPopupModal"]


@pytest.mark.parametrize("name", EXPANDED)
def test_expanded_families_have_legacy_ratchet_and_component_owner(name):
    source = f'ImGui::{name}(\n  "caption",\n  &value\n);\nNeighbor();'
    assert gate.inspect(LEGACY, source, "legacy", {3})
    assert not gate.inspect(LEGACY, source, "legacy", {5})
    assert not gate.inspect(COMPONENT, source, "component")
    assert not gate.inspect(LEGACY, f'// ImGui::{name}(x)\n"ImGui::{name}(x)";', "legacy")


@pytest.mark.parametrize("name", EXPANDED)
@pytest.mark.parametrize("mode", ["staged", "range"])
def test_expanded_legacy_diff_checks_only_touched_calls(repo, name, mode):
    repo.reg()
    repo.write(LEGACY, f'ImGui::{name}(\n  "old",\n  &old_value\n);\nCaption();\n')
    base = repo.commit()
    repo.write(LEGACY, f'ImGui::{name}(\n  "old",\n  &new_value\n);\nCaption();\n')
    if mode == "staged":
        repo.git("add", ".")
        assert f"ImGui::{name} [legacy]" in repo.run(1)
    else:
        assert f"ImGui::{name} [legacy]" in repo.run(1, "--range", f"{base}..{repo.commit()}")
    repo.write(LEGACY, f'ImGui::{name}(\n  "old",\n  &old_value\n);\nChangedCaption();\n')
    if mode == "staged":
        repo.git("add", ".")
        repo.run()
    else:
        repo.run(0, "--range", f"{base}..{repo.commit()}")


class Repo:
    def __init__(self, root):
        self.root = root
        self.git("init", "-q")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "user.name", "Gate Test")
        self.git("config", "core.hooksPath", str(root / "no-hooks"))
        self.git("config", "commit.gpgsign", "false")
        self.write(LEGACY, 'ImGui::Checkbox(\n  "old",\n  &old_value\n);\nCaption();\n')
        self.commit()

    def git(self, *args):
        return subprocess.run(["git", *args], cwd=self.root, check=True, capture_output=True, text=True).stdout.strip()

    def write(self, path, text):
        p = self.root / path
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)

    def reg(self, legacy=(LEGACY,), components=()):
        self.write(gate.REGISTRY, json.dumps({"legacy": list(legacy), "components": list(components)}))

    def commit(self):
        self.git("add", ".")
        self.git("commit", "-qm", "fixture")
        return self.git("rev-parse", "HEAD")

    def run(self, code=0, *args):
        p = subprocess.run([sys.executable, str(SCRIPT), *(args or ("--staged",))], cwd=self.root, capture_output=True, text=True)
        assert p.returncode == code, p.stdout + p.stderr
        return p.stderr


@pytest.fixture
def repo(tmp_path):
    return Repo(tmp_path)


@pytest.mark.parametrize("prefix", [
    "if (ready) ", "while (ready) ", "for (; ready;) ",
    "const bool accepted = value > ", "const bool accepted = Value() > ",
    "const bool accepted = values[index] > ", "const bool accepted = a < b > ",
])
@pytest.mark.parametrize("name,path", [("Button", VIEW), ("Checkbox", VIEW), ("Checkbox", LEGACY)])
@pytest.mark.parametrize("mode", ["staged", "range"])
def test_global_qualification_after_statement_or_comparison(repo, prefix, name, path, mode):
    repo.reg()
    base = repo.commit()
    args = '"Run"' if name == "Button" else '"Run", &ready'
    repo.write(path, prefix + f'::ImGui::{name}({args});\n')
    if mode == "staged":
        repo.git("add", ".")
        errors = repo.run(1)
    else:
        head = repo.commit()
        errors = repo.run(1, "--range", f"{base}..{head}")
    expected_zone = "legacy" if path == LEGACY else "strict"
    assert f"ImGui::{name} [{expected_zone}]" in errors


@pytest.mark.parametrize("source", [
    '#if 1\n(void)ready;\n#endif\nCALL;\n',
    '#if ENABLED\nCALL;\n#endif\n',
    '#if ENABLED\n(void)ready;\n#else\nCALL;\n#endif\n',
    '#define DRAW CALL\n',
    '#define DRAW /* replacement */ \\\n CALL\n',
    '#define DRAW(x) \\\n CALL\n',
    '#if defined(ENABLED) && \\\n ENABLED\nCALL;\n#endif\n',
])
@pytest.mark.parametrize("name,path", [("Button", VIEW), ("Checkbox", VIEW), ("Checkbox", LEGACY)])
@pytest.mark.parametrize("mode", ["staged", "range"])
def test_global_qualification_at_preprocessor_boundaries(repo, source, name, path, mode):
    repo.reg()
    base = repo.commit()
    args = '"Run"' if name == "Button" else '"Run", &ready'
    repo.write(path, source.replace("CALL", f'::ImGui::{name}({args})'))
    if mode == "staged":
        repo.git("add", ".")
        errors = repo.run(1)
    else:
        errors = repo.run(1, "--range", f"{base}..{repo.commit()}")
    assert f"ImGui::{name}" in errors


@pytest.mark.parametrize("added,bad", [({1}, False), ({2}, True), ({3}, True), ({4}, False), ({5}, True)])
def test_macro_boundary_preserves_physical_token_touch(added, bad):
    source = '#define DRAW \\\n ::ImGui::Checkbox( \\\n "Run", \\\n /* comment */ \\\n &ready)\n'
    assert bool(gate.inspect(VIEW, source, "strict", added)) == bad


@pytest.mark.parametrize("source", [
    '#if ENABLED\nCALL;\n#endif\n', '#define DRAW CALL\n',
    '#define DRAW(x) \\\n CALL\n',
])
@pytest.mark.parametrize("qualifier", ["Other::", "Other\n::", "Other<int>::"])
def test_preprocessor_replacement_keeps_real_nested_qualifiers(repo, source, qualifier):
    repo.reg()
    base = repo.commit()
    # Splice keeps a multiline macro replacement one logical directive.
    qualifier = qualifier.replace("\n", "\\\n") if "#define" in source else qualifier
    repo.write(VIEW, source.replace("CALL", qualifier + 'ImGui::Checkbox("Run", &ready)'))
    repo.git("add", ".")
    repo.run()
    repo.run(0, "--range", f"{base}..{repo.commit()}")


@pytest.mark.parametrize("qualifier", [
    "Other::", "::Other::", "Other<int>::", "Other<>::",
    "Outer::template Inner<T>::", "decltype(object)::",
])
def test_real_nested_qualification_staged_and_range(repo, qualifier):
    repo.reg()
    base = repo.commit()
    repo.write(VIEW, qualifier + 'ImGui::Checkbox("Run", &ready);\n')
    repo.git("add", ".")
    repo.run()
    head = repo.commit()
    repo.run(0, "--range", f"{base}..{head}")


def test_seed_and_index_not_dirty(repo):
    repo.reg()
    repo.git("add", ".")
    repo.run()
    repo.commit()
    repo.write(LEGACY, 'ImGui::Checkbox(\n  "old",\n  &new_value\n);\nCaption();\n')
    repo.git("add", ".")
    repo.write(LEGACY, "// dirty bytes cannot clear staged violation\n")
    assert "ImGui::Checkbox [legacy]" in repo.run(1)
    repo.git("restore", "--staged", LEGACY)
    repo.write(LEGACY, "ImGui::Checkbox(dirty);\n")
    repo.run()
    repo.write(gate.REGISTRY, "not json")  # Dirty policy data is also irrelevant.
    repo.run()


def test_spec_diff_neighbor_comment_removal_and_argument(repo):
    repo.reg()
    repo.commit()
    original = (repo.root / LEGACY).read_text()
    for source, result in [
        (original.replace("Caption();", "OtherCaption();"), 0),
        (original.replace('  "old",', '  "old",\n  // new comment'), 0),
        (original.replace('  "old",', '  "new",'), 1),
        (original.replace("&old_value", "&new_value"), 1),
        (original.replace("ImGui::Checkbox(", "ImGui::\nCheckbox("), 1),
        ("Caption();\n", 0),
    ]:
        repo.write(LEGACY, source)
        repo.git("add", LEGACY)
        repo.run(result)


def test_pure_rename_transfer_and_copy(repo):
    repo.reg()
    repo.commit()
    dest = "src/gui/renamed popup.cpp"
    repo.git("mv", LEGACY, dest)
    repo.reg((dest,))
    repo.git("add", ".")
    repo.run()
    repo.commit()
    repo.write("src/gui/copied.cpp", (repo.root / dest).read_text())
    repo.git("add", ".")
    repo.git("config", "diff.renames", "copies")
    assert "[strict]" in repo.run(1)
    repo.reg((dest, "src/gui/copied.cpp"))
    repo.git("add", ".")
    assert "legacy register" in repo.run(2)


def test_same_zone_rename_checks_edits_and_zone_rename_checks_whole(repo):
    repo.reg()
    repo.commit()
    dest = "src/gui/other.cpp"
    repo.git("mv", LEGACY, dest)
    repo.write(dest, (repo.root / dest).read_text().replace("&old_value", "&new_value"))
    repo.reg((dest,))
    repo.git("add", ".")
    repo.run(1)
    repo.git("reset", "--hard", "HEAD")
    (repo.root / VIEW).parent.mkdir(parents=True)
    repo.git("mv", LEGACY, VIEW)
    repo.reg(())
    repo.git("add", ".")
    assert "[strict]" in repo.run(1)


def test_registry_only_promotion_and_component_removal(repo):
    repo.write(LEGACY, "ImGui::BeginTable(x);\n")
    repo.write(COMPONENT, "ImGui::Button(x);\n")
    repo.reg(components=(COMPONENT,))
    repo.commit()
    repo.reg(legacy=(), components=(COMPONENT,))
    repo.git("add", ".")
    repo.reg(components=(COMPONENT,))  # Dirty policy cannot undo staged promotion.
    assert "ImGui::BeginTable [strict]" in repo.run(1)
    repo.reg(components=())
    repo.git("add", ".")
    assert "unregistered component" in repo.run(2)


@pytest.mark.parametrize("data", [
    {"legacy": [LEGACY, LEGACY], "components": []},
    {"legacy": ["src/gui/missing.cpp"], "components": []},
    {"legacy": [VIEW], "components": []},
    {"legacy": [COMPONENT], "components": [COMPONENT]},
    {"legacy": [], "components": [LEGACY]},
    {"legacy": "not a list", "components": []},
    {"legacy": [], "components": [], "waiver": True},
    [], None,
])
def test_bad_registry_fails_closed(repo, data):
    repo.write(VIEW, "// strict\n")
    repo.write(COMPONENT, "// component\n")
    repo.write(gate.REGISTRY, json.dumps(data))
    repo.git("add", ".")
    repo.run(2)


def test_seed_rejects_new_legacy_and_unregistered_component(repo):
    repo.write("src/gui/new.cpp", "ImGui::Button(x);")
    repo.reg((LEGACY, "src/gui/new.cpp"))
    repo.git("add", ".")
    repo.run(2)
    repo.reg()
    repo.write(COMPONENT, "// component")
    repo.git("add", ".")
    repo.run(2)


def test_new_file_strict_on_subsequent_diff_and_component_registration(repo):
    repo.reg(components=(COMPONENT,))
    repo.write(COMPONENT, "ImGui::BeginTable(x);\n")
    repo.write("src/gui/sibling.cpp", "ImGui::Text(x);\n")
    repo.git("add", ".")
    repo.run()
    repo.commit()
    repo.write("src/gui/sibling.cpp", "ImGui::BeginTable(x);\n")
    repo.git("add", ".")
    repo.run(1)


def test_commit_range_ignores_index_and_worktree(repo):
    repo.reg()
    base = repo.commit()
    repo.write(VIEW, "ImGui::Button(x);\n")
    head = repo.commit()
    repo.write(VIEW, "// clean dirty/index\n")
    repo.git("add", ".")
    repo.run(1, "--range", f"{base}..{head}")
    repo.run(0, "--range", f"{base}..{base}")
    for rng in ("", "HEAD", "HEAD...HEAD", "..HEAD", "HEAD..", "missing..HEAD"):
        repo.run(2, "--range", rng)


def test_missing_registry_and_bad_blobs(repo):
    repo.run(2)
    repo.reg()
    repo.write(VIEW, "ImGui::Button(foo();\n")
    repo.git("add", ".")
    repo.run(2)
    (repo.root / VIEW).write_bytes(b"\xff")
    repo.git("add", ".")
    repo.run(2)


def test_delete_and_registry_ratchet_cannot_readd(repo):
    repo.write(LEGACY, "// clean\n")
    repo.reg()
    repo.commit()
    repo.reg(())
    repo.commit()
    repo.reg()
    repo.git("add", ".")
    repo.run(2)
    repo.reg(())
    repo.git("rm", LEGACY)
    repo.git("add", ".")
    repo.run()


@pytest.mark.parametrize("path,source,expected", [
    (VIEW, "ImGui::BeginTable(x);", 1),
    (COMPONENT, "ImGui::BeginTable(x);", 0),
    (VIEW, "ImGui::IsMouseClicked(0);", 1),
    (VIEW, "ImGui::GetContentRegionAvail();", 0),
    (VIEW, 'R"shader(ImGui::Checkbox(x))shader";', 0),
    ("test/gui/direct.cpp", "ImGui::Checkbox(x);", 0),
    ("src/main.cpp", "ImGui::Checkbox(x);", 0),
])
def test_spec_example_new_destinations_real_git(repo, path, source, expected):
    repo.reg(components=(path,) if path == COMPONENT else ())
    repo.write(path, source + "\n")
    repo.git("add", ".")
    repo.run(expected)


@pytest.mark.parametrize("suffix", ["h", "hpp", "inl", "c", "cc", "cpp", "m", "mm"])
def test_all_product_suffixes_and_binary_attributes(repo, suffix):
    repo.reg()
    repo.write(".gitattributes", "*." + suffix + " -diff\n")
    repo.write("src/gui/scope." + suffix, "ImGui::Button(x);\n")
    repo.git("add", ".")
    repo.run(1)
    repo.commit()
    repo.write("src/gui/scope." + suffix, "ImGui::Button(new_value);\n")
    repo.git("add", ".")
    repo.run(1)


@pytest.mark.parametrize("mode", ["staged", "range"])
@pytest.mark.parametrize("existing", [False, True])
def test_binary_images_do_not_mask_cpp_checks(repo, mode, existing):
    repo.reg()
    repo.write(VIEW, "ImGui::Text(old_value);\n")
    images = ["doc/figs/figure.jpg", "src/gui/figure.png"]
    for path in images:
        repo.write(path, "old image" if existing else "")
        if not existing:
            (repo.root / path).unlink()
    base = repo.commit()
    renamed = "src/gui/renamed popup.cpp"
    repo.git("mv", LEGACY, renamed)
    repo.reg((renamed,))
    for path in images:
        (repo.root / path).write_bytes(b"\xff\xd8\x00\x80\nImGui::Button(image_bytes);\n")
    for source, expected in [("ImGui::Text(new_value);\n", 0), ("ImGui::Button(new_value);\n", 1)]:
        repo.write(VIEW, source)
        if mode == "staged":
            repo.git("add", ".")
            errors = repo.run(expected)
        else:
            errors = repo.run(expected, "--range", f"{base}..{repo.commit()}")
        if expected:
            assert VIEW + ":1: ImGui::Button [strict]" in errors


def test_duplicate_json_keys_and_unreadable_index_blob(repo):
    repo.write(gate.REGISTRY, '{"legacy": [], "components": [], "legacy": []}')
    repo.git("add", ".")
    assert "duplicate registry key" in repo.run(2)
    repo.reg()
    repo.git("add", ".")
    repo.git("update-index", "--add", "--info-only", "--cacheinfo", "100644," + "f" * 40 + "," + VIEW)
    repo.run(2)
