#!/usr/bin/env python3
"""Diff-scoped bare ImGui gate. Sole policy: doc/gui/gui-components.md §3.

Read index vs HEAD (--staged, default), or commit B vs A (--range A..B).
Policy data and source both come from those trees, never dirty working bytes.
Exit 1 means policy violations; exit 2 means invalid input/configuration.
"""
from __future__ import annotations

import argparse
import ast
import json
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path, PurePosixPath

REGISTRY = "scripts/gui_component_registry.json"
SUFFIXES = {".h", ".hpp", ".inl", ".c", ".cc", ".cpp", ".m", ".mm"}
SUBSTRATE = set("""Begin End BeginChild EndChild SameLine NewLine Spacing Separator
Text TextUnformatted TextWrapped TextDisabled AlignTextToFramePadding PushID PopID
GetContentRegionAvail GetCursorScreenPos SetCursorScreenPos GetWindowPos GetWindowSize
GetFrameHeight GetTextLineHeight CalcTextSize GetStyle GetColorU32 GetWindowDrawList
Image Dummy""".split())
COVERED = {"Checkbox", "CheckboxFlags", "SetTooltip", "SetTooltipV",
           "SliderFloat", "DragFloat", "InputFloat", "InputInt", "Combo",
           "ColorEdit3", "ColorEdit4", "BeginPopupModal"}
DIAGNOSTICS = {"ShowDemoWindow", "ShowMetricsWindow"}
# Keywords cannot be a namespace qualifier before ::ImGui (notably return ::ImGui).
KEYWORDS = set("""alignas alignof and and_eq asm auto bitand bitor bool break case catch
char char8_t char16_t char32_t class compl concept const consteval constexpr constinit
const_cast continue co_await co_return co_yield decltype default delete do double
dynamic_cast else enum explicit export extern false float for friend goto if inline
int long mutable namespace new noexcept not not_eq nullptr operator or or_eq private
protected public register reinterpret_cast requires return short signed sizeof static
static_assert static_cast struct switch template this thread_local throw true try typedef
typeid typename union unsigned using virtual void volatile wchar_t while xor xor_eq""".split())


class CheckError(Exception):
    pass


def in_scope(path):
    return path.startswith("src/gui/") and PurePosixPath(path).suffix in SUFFIXES


def git(root, *args):
    p = subprocess.run(["git", "-c", "core.quotePath=false", *args], cwd=root, capture_output=True)
    if p.returncode:
        raise CheckError(p.stderr.decode("utf-8", errors="replace").strip())
    return p.stdout


def blob(root, ref, path):
    return git(root, "show", f"{ref}:{path}").decode("utf-8")


def paths(root, ref):
    if ref:
        raw = git(root, "ls-tree", "-r", "--name-only", "-z", ref)
    else:
        raw = git(root, "ls-files", "--cached", "-z")
        if git(root, "ls-files", "--unmerged", "-z"):
            raise CheckError("unmerged index")
    return set(raw.decode("utf-8").rstrip("\0").split("\0")) - {""}


def unique_object(pairs):
    data = {}
    for key, value in pairs:
        if key in data:
            raise CheckError(f"duplicate registry key: {key}")
        data[key] = value
    return data


def registry(root, ref, files):
    if REGISTRY not in files:
        raise CheckError(f"missing {REGISTRY}")
    data = json.loads(blob(root, ref, REGISTRY), object_pairs_hook=unique_object)
    if not isinstance(data, dict) or set(data) != {"components", "legacy"}:
        raise CheckError("registry requires exactly components and legacy lists")
    for key, entries in data.items():
        if (not isinstance(entries, list) or any(not isinstance(p, str) for p in entries)
                or len(entries) != len(set(entries))):
            raise CheckError(f"invalid/duplicate {key} entries")
        for p in entries:
            if (not in_scope(p) or str(PurePosixPath(p)) != p or ".." in p.split("/")
                    or p not in files):
                raise CheckError(f"invalid or missing registered path: {p}")
            if key == "components" and not p.startswith("src/gui/components/"):
                raise CheckError(f"component outside components/: {p}")
            if key == "legacy" and p.startswith(("src/gui/components/", "src/gui/views/")):
                raise CheckError(f"legacy entry in strict/implementation directory: {p}")
        data[key] = set(entries)
    if data["components"] & data["legacy"]:
        raise CheckError("overlapping registers")
    unregistered = {p for p in files if in_scope(p) and p.startswith("src/gui/components/")} - data["components"]
    if unregistered:
        raise CheckError("unregistered component source: " + ", ".join(sorted(unregistered)))
    return data


def zone(path, reg):
    return "component" if path in reg["components"] else "legacy" if path in reg["legacy"] else "strict"


@dataclass(frozen=True)
class Token:
    value: str
    first: int
    last: int
    scope_start: int = 0  # earliest token that may qualify this token


# Literals remain ONE token, including every physical line occupied by a raw literal.
LEX = re.compile(r'''(?P<splice>\\\r?\n)|(?P<space>\s+)|(?P<comment>//(?:\\\n|[^\n])*|/\*.*?\*/)|
    (?P<raw>(?:u8|u|U|L)?R"(?P<delim>[^ ()\\\t\r\n]{0,16})\(.*?\)(?P=delim)")|
    (?P<literal>(?:u8|u|U|L)?(?:"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*'))|
    (?P<number>\d[\w.']*)|(?P<id>[A-Za-z_]\w*)|(?P<punct>::|.)''', re.S | re.X)


def tokens(text):
    out, offsets, directives, line, pos = [], [], [], 1, 0
    line_start, directive, scope_start = True, False, 0
    while pos < len(text):
        m = LEX.match(text, pos)
        if not m:
            raise CheckError(f"cannot tokenize line {line}")
        value = m.group()
        end = line + value.count("\n")
        if m.lastgroup == "space" and "\n" in value:
            line_start = True
            if directive:
                scope_start, directive = len(out), False
        elif m.lastgroup not in {"space", "comment", "splice"}:
            # An unmatched quote/comment opener must not expose literal contents as C++.
            if value in {'"', "'"} or text.startswith("/*", pos):
                raise CheckError(f"unterminated literal/comment at line {line}")
            if line_start and value == "#":
                scope_start, directive = len(out), True
                directives.append(scope_start)
            line_start = False
            out.append(Token("<literal>" if m.lastgroup in {"raw", "literal"} else value, line, end, scope_start))
            offsets.append((pos, m.end()))
        pos, line = m.end(), end
    # A macro declaration is not part of its replacement text. Preserve the tokens
    # (and physical spans) for inspection, but do not let the header qualify a call.
    for first in directives:
        body = first + 3  # # define NAME
        if (body >= len(out) or out[first + 1].value != "define"
                or out[body].scope_start != first):
            continue
        gap = text[offsets[body - 1][1]:offsets[body][0]]
        if out[body].value == "(" and not re.sub(r"\\\r?\n", "", gap):
            last = matching(out, body)
            if out[last].scope_start != first:
                raise CheckError(f"unbalanced macro parameters at line {out[body].first}")
            body = last + 1
        for j in range(body, len(out)):
            t = out[j]
            if t.scope_start != first:
                break
            out[j] = Token(t.value, t.first, t.last, body)
    return out


def matching(ts, start, opening="(", closing=")"):
    depth = 0
    for i in range(start, len(ts)):
        if ts[i].value == opening:
            depth += 1
        elif ts[i].value == closing:
            depth -= 1
            if not depth:
                return i
    raise CheckError(f"unbalanced matched {opening} at line {ts[start].first}")


def theme_bodies(ts):
    """Find only namespace-scope braced definitions of lumice::gui::Checkbox."""
    values = [t.value for t in ts]
    namespace_braces, function_braces, stack, bodies = {}, set(), [], []
    for i, value in enumerate(values):
        if value == "namespace":
            j, names = i + 1, []
            while j < len(ts) and (re.fullmatch(r"[A-Za-z_]\w*", values[j]) or values[j] == "::"):
                if values[j] != "::":
                    names.append(values[j])
                j += 1
            if j < len(ts) and values[j] == "{":
                namespace_braces[j] = names or ["<anonymous>"]
        if value == "Checkbox" and i + 1 < len(ts) and values[i + 1] == "(" and all(s is not None for s in stack):
            j = matching(ts, i + 1) + 1
            if j < len(ts) and values[j] == "noexcept":
                j += 1
                if j < len(ts) and values[j] == "(":
                    j = matching(ts, j) + 1
            k, qualifier = i - 1, []
            while (k >= 1 and values[k] == "::" and values[k - 1] not in KEYWORDS
                   and re.fullmatch(r"[A-Za-z_]\w*", values[k - 1])):
                qualifier.insert(0, values[k - 1])
                k -= 2
            absolute = k >= 0 and values[k] == "::"
            scope = [] if absolute else [n for s in stack for n in s]
            if scope + qualifier == ["lumice", "gui"] and j < len(ts) and values[j] == "{":
                function_braces.add(j)
        if value == "{":
            if i in function_braces:
                bodies.append((i, matching(ts, i, "{", "}")))
            stack.append(namespace_braces.get(i))
        elif value == "}":
            if not stack:
                raise CheckError(f"unbalanced brace at line {ts[i].first}")
            stack.pop()
    return bodies


def touched(ts, start, end, added):
    return added is None or any(any(n in added for n in range(t.first, t.last + 1)) for t in ts[start:end + 1])


def nested_qualifier(values, end, begin=0):
    """Require qualifier syntax within one code/directive/replacement region."""
    def identifier(value):
        return re.fullmatch(r"[A-Za-z_]\w*", value) and value not in KEYWORDS

    def opening_at(last, opening, closing):
        depth = 0
        for j in range(last, begin - 1, -1):
            depth += values[j] == closing
            depth -= values[j] == opening
            if not depth:
                return j
        return -1

    if end < begin:
        return False
    if identifier(values[end]):
        return True
    if values[end] == ")":
        first = opening_at(end, "(", ")")
        return first > begin and values[first - 1] == "decltype"
    if values[end] != ">":
        return False
    depth, j = 1, end - 1
    while j >= begin:
        if values[j] in {")", "]"}:
            j = opening_at(j, "(" if values[j] == ")" else "[", values[j])
            if j < 0:
                return False
        elif values[j] in {";", "{", "}", "="}:
            return False
        elif values[j] == ">":
            depth += 1
        elif values[j] == "<":
            depth -= 1
            if not depth:
                break
        j -= 1
    if j <= begin or not identifier(values[j - 1]):
        return False
    args = values[j + 1:end]
    if not args or (j >= begin + 2 and values[j - 2] == "template"):
        return True
    # Bare builtin type arguments cannot be comparison operands. Identifier-only angle
    # spellings are ambiguous (a < b > ::ImGui is a valid comparison): keep inspecting
    # them rather than granting an exemption merely because '<' and '>' balance.
    level = 0
    for k in range(j + 1, end):
        value = values[k]
        if not level and value in {"bool", "char", "short", "int", "long", "float", "double", "void", "wchar_t"}:
            if values[k + 1] not in {"(", "{"}:
                return True
        level += value in {"<", "(", "[", "{"}
        level -= value in {">", ")", "]", "}"}
    return False


def inspect(path, text, policy_zone, added=None):
    ts, errors = tokens(text), []
    v = [t.value for t in ts]
    bodies = theme_bodies(ts) if path == "src/gui/theme.cpp" else []
    for i, value in enumerate(v):
        # Canonical declarations are forbidden even in registered implementations.
        if value in {"namespace", "using"}:
            j = i + 1
            if value == "namespace":
                j += 2 if j + 1 < len(v) and v[j + 1] == "=" else len(v)
            elif j < len(v) and v[j] == "namespace":
                j += 1
            if j < len(v) and v[j] == "::":
                j += 1
            if j < len(v) and v[j] == "ImGui" and (j + 1 == len(v) or v[j + 1] in {"::", ";"}):
                end = next((k for k in range(j, len(v)) if v[k] == ";"), None)
                if end is None:
                    raise CheckError(f"unterminated ImGui declaration at line {ts[i].first}")
                if touched(ts, i, end, added):
                    errors.append((ts[i].first, "ImGui qualification", "§3.3: use canonical ImGui:: calls, not aliases/using"))
        if value != "ImGui" or v[i + 1:i + 2] != ["::"] or i + 3 >= len(v):
            continue
        start = i
        if i and v[i - 1] == "::":
            start -= 1
            if nested_qualifier(v, start - 1, ts[start].scope_start):
                continue  # Other::ImGui is not the global namespace.
        name = v[i + 2]
        if not re.fullmatch(r"[A-Za-z_]\w*", name) or v[i + 3] != "(":
            continue
        end = matching(ts, i + 3)
        if not touched(ts, start, end, added):
            continue
        if policy_zone == "component":
            continue
        if path == "src/gui/theme.cpp" and name == "Checkbox" and any(a < i < b for a, b in bodies):
            continue
        if path == "src/gui/main.cpp" and name in DIAGNOSTICS:
            continue
        if name in COVERED or name in DIAGNOSTICS or (policy_zone == "strict" and name not in SUBSTRATE):
            hint = "§3.2: use shared field/text/dialog controls or themed checkbox/wrapped help" if name in COVERED else "§3.2: use a semantic component; not strict substrate"
            errors.append((ts[start].first, f"ImGui::{name}", hint))
    return [f"{path}:{line}: {name} [{policy_zone}] {hint}" for line, name, hint in errors]


def changes(root, diff_args):
    # Disable configured copy detection, external diffs and text conversion explicitly.
    opts = ["--no-ext-diff", "--no-textconv", "--text", "--no-color", "--no-renames", "-M", "-l0"]
    raw = git(root, "diff", *opts, "--name-status", "-z", *diff_args).decode("utf-8").split("\0")
    changed, i = {}, 0
    while i < len(raw) and raw[i]:
        status, old = raw[i], raw[i + 1]
        i += 2
        dest = old
        if status.startswith("R"):
            dest, i = raw[i], i + 1
        if status[0] not in "AMDRT":
            raise CheckError(f"unsupported diff status {status}")
        if status != "D":
            changed[dest] = (status[0], old)
    # Discover renames across the whole tree before restricting forced-text patches.
    # Keep both sides of checked renames; unrelated binary payloads must never be decoded.
    checked_paths = {p for dest, (_, src) in changed.items() if in_scope(dest) for p in (src, dest)}
    if not checked_paths:
        return changed, {}
    patch = git(root, "diff", *opts, "-U0", "--src-prefix=a/", "--dst-prefix=b/", *diff_args,
                "--", *(f":(literal){p}" for p in sorted(checked_paths))).decode("utf-8")
    added, path, in_hunk, line = {}, None, False, 0
    for row in patch.split("\n"):
        if row.startswith("diff --git "):
            path, in_hunk = None, False
        elif not in_hunk and row.startswith("+++ "):
            target = row[4:]
            if target.startswith('"'):
                target = ast.literal_eval(target)
            path = target[2:] if target.startswith("b/") else None
        elif row.startswith("@@ "):
            m = re.match(r"@@ -\d+(?:,\d+)? \+(\d+)(?:,\d+)? @@", row)
            if not m:
                raise CheckError("malformed diff hunk")
            line, in_hunk = int(m[1]), True
        elif in_hunk and row.startswith("+"):
            added.setdefault(path, set()).add(line)
            line += 1
        elif in_hunk and row.startswith(" "):
            line += 1
    return changed, added


def check(root, base, head):
    before, after = paths(root, base), paths(root, head)
    new = registry(root, head, after)
    # Introduction is a one-time seed from the pre-gate product tree, not new paths.
    old = registry(root, base, before) if REGISTRY in before else {
        "legacy": {p for p in before if in_scope(p) and not p.startswith(("src/gui/views/", "src/gui/components/"))},
        "components": set(),
    }
    changed, added = changes(root, [base, head] if head else ["--cached", base])
    transfers = {dest for dest, (status, src) in changed.items() if status == "R"
                 and src in old["legacy"] and src not in new["legacy"] and dest in new["legacy"]}
    if new["legacy"] - old["legacy"] - transfers:
        raise CheckError("legacy register may only shrink or transfer detected same-zone renames: "
                         + ", ".join(sorted(new["legacy"] - old["legacy"] - transfers)))
    errors = []
    for path in sorted(p for p in after if in_scope(p)):
        status, src = changed.get(path, ("", path))
        previous = zone(src, old) if src in before else None
        current = zone(path, new)
        full = status == "A" or previous != current
        if full or path in changed:
            errors.extend(inspect(path, blob(root, head, path), current, None if full else added.get(path, set())))
    return errors


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--staged", action="store_true")
    group.add_argument("--range", dest="rng", metavar="A..B")
    args = parser.parse_args(argv)
    try:
        base, head = "HEAD", ""
        if args.rng is not None:
            if args.rng.count("..") != 1 or "..." in args.rng or not all(args.rng.split("..")):
                raise CheckError("--range requires two nonempty commits A..B")
            base, head = args.rng.split("..")
        root = Path(git(Path.cwd(), "rev-parse", "--show-toplevel").decode().strip())
        # Resolve commits before blob/diff operations; no revision-option injection.
        base = git(root, "rev-parse", "--verify", "--end-of-options", base + "^{commit}").decode().strip()
        if head:
            head = git(root, "rev-parse", "--verify", "--end-of-options", head + "^{commit}").decode().strip()
        errors = check(root, base, head)
        if errors:
            print("\n".join(errors), file=sys.stderr)
            return 1
        print("Bare-ImGui check passed.")
        return 0
    except (CheckError, UnicodeError, ValueError, OSError) as exc:
        print(f"Bare-ImGui checker error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
