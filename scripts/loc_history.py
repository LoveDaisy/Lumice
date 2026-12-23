#!/usr/bin/env python3
"""Incremental first-parent LOC history collector, web-data builder, and verifier.

Counts lines across every tree on a revision's first-parent Git history using
only Python's standard library and Git, persisting a pure-JSON incremental
state file and emitting a deterministic web-data JSON payload for static web
visualizations.

Ruler summary
-------------
- Population: every commit on `git log --first-parent --reverse <rev>`. A merge
  commit counts as the tree it put on the branch (the merged result), never the
  branch-internal history of the merged PR. Submodules (`160000`) and symlinks
  (`120000`) are excluded; only regular file blobs (`100xxx`) are counted.
- Physical lines (`lines`): number of `\\n` bytes plus 1 when a non-empty file
  has no trailing `\\n`.
- Code lines (`code`): lines containing at least one non-whitespace character
  outside comments. String literals, char literals, and raw string literals
  remain code.
- Comment lines (`comment`): `lines - blank - code`.
- Program-source SLOC (`sloc`): `code` lines of the `cpp`, `script`, and
  `config` families. Documentation (`doc`), data (`data`, including JSON and
  Git LFS 3-line pointer blobs), unclassified text (`text`), and binaries
  (`binary`) are tracked in state and tip diagnostics but excluded from SLOC
  and program-source physical line series.
- Vendored separation: files under `thirdparty/` or historical
  `cpp/thirdparty/` are separated from `own_*` totals and exposed in a
  dedicated `thirdparty` series.
- Path evolution: pre-2026-02 `cpp/{src,test,bench,doc,cmake,figs,models,scripts}/`
  paths map to the corresponding top-level areas; `src/` subdivisions track
  `core`, `server`, `gui`, `presenter`, `analytic`, retired `raypath`, and
  `other`; any own code-family file outside the five named own areas maps to
  `other` in the `area` view so cross-view `own` totals always reconcile.

Subcommands
-----------
  build   Bootstrap or incrementally update JSON state and emit web-data JSON.
  verify  Run independent per-file C-family reconciliation against
          `scripts/count_gui_test_lines.py` and independent `git ls-tree` /
          `git cat-file` cross-checks against state and web-data outputs.
"""

from __future__ import annotations

import argparse
import collections
import csv
import dataclasses
import datetime as dt
import hashlib
import importlib.util
import io
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import token as _token
import tokenize
from pathlib import Path
from typing import Any

RULER_VERSION = "v3"
STATE_SCHEMA_VERSION = 1
WEB_DATA_SCHEMA_VERSION = 1
DEFAULT_ERA_SPLIT_DATE = "2026-02-20"
DEFAULT_RECENT_WINDOW_DAYS = 180
UTC = dt.timezone.utc

# ---------------------------------------------------------------------------
# Language, family, and directory classification
# ---------------------------------------------------------------------------

CPP_EXT = frozenset({
    "h", "hpp", "hh", "hxx", "h++", "cpp", "cc", "cxx", "c++", "c", "cu",
    "cuh", "inl", "inc", "ipp", "mm", "metal", "glsl", "vert", "frag", "comp",
    "geom", "tesc", "tese", "hlsl", "fx", "rc",
})
SHELL_EXT = frozenset({"sh", "bash", "zsh"})
BATCH_EXT = frozenset({"cmd", "bat"})
MARKUP_XML_EXT = frozenset({"xml", "plist", "svg"})
MARKUP_HTML_EXT = frozenset({"html", "htm"})
SHELL_NAMES = frozenset({
    "applypatch-msg", "pre-applypatch", "post-applypatch",
    "pre-commit", "pre-merge-commit", "prepare-commit-msg", "commit-msg",
    "post-commit", "pre-rebase", "post-checkout", "post-merge", "pre-push",
    "pre-receive", "update", "proc-receive", "post-receive", "post-update",
    "push-to-checkout", "pre-auto-gc", "post-rewrite", "sendemail-validate",
    "fsmonitor-watchman", "p4-changelist", "p4-prepare-changelist",
    "p4-post-changelist", "p4-pre-submit", "post-index-change",
})
CONFIG_EXT = frozenset({
    "yml", "yaml", "toml", "ini", "cfg", "conf", "properties", "gitignore",
    "gitattributes", "gitmodules", "editorconfig", "clang-format", "clang-tidy",
    "python-version", "doxygen-config",
})
PS1_EXT = frozenset({"ps1", "psm1", "psd1"})
JSON_EXT = frozenset({"json"})
DOC_EXT = frozenset({"md", "markdown", "rst", "txt", "adoc"})
DATA_EXT = frozenset({"csv", "tsv", "proto", "lang", "log"})
BIN_EXT = frozenset({
    "png", "jpg", "jpeg", "gif", "bmp", "webp", "ico", "icns", "tiff", "pdf",
    "zip", "gz", "tgz", "tar", "7z", "rar", "xz", "bz2", "exe", "dll", "so",
    "dylib", "a", "lib", "bin", "o", "dsym", "class", "jar", "wav", "mp3",
    "ogg", "flac", "mp4", "mov", "ttf", "otf", "woff", "woff2", "pyc", "dmg",
    "pkg", "msi", "dat", "npy", "npz", "hdr", "exr",
})
# "*.<ext>.in" templates inherit the extension before ".in".
TEMPLATE_EXT = CPP_EXT | frozenset({
    "cmake", "json", "py", "plist", "yml", "rc", "html", "xml",
})

FAMILY_OF: dict[str, str] = {
    "cpp": "cpp",
    "python": "script",
    "shell": "script",
    "batch": "script",
    "ps1": "script",
    "matlab": "script",
    "cmake": "config",
    "config": "config",
    "json": "data",
    "obj": "data",
    "xml": "data",
    "data": "data",
    "lfs": "data",
    "doc": "doc",
    "html": "doc",
    "text": "text",
    "binary": "binary",
}
CODE_FAMILIES = ("cpp", "script", "config")
CODE_FAMILY_SET = frozenset(CODE_FAMILIES)

LFS_POINTER_MAGIC = b"version https://git-lfs.github.com/spec/v1"

# Pre-2026-02 repository layout kept C++ sources/tests/docs under `cpp/`.
OLD_ROOT_SUBDIRS = frozenset({
    "src", "test", "bench", "doc", "cmake", "figs", "models", "scripts",
})
AREA_BY_TOP: dict[str, str] = {
    "src": "src",
    "test": "test",
    "bench": "bench",
    "scripts": "build",
    "cmake": "build",
    ".github": "build",
    ".vscode": "build",
    ".claude": "build",
    "doc": "doc",
    "docs": "doc",
    "examples": "assets",
    "resources": "assets",
    "models": "assets",
    "figs": "assets",
    "matlab": "matlab",
    "thirdparty": "thirdparty",
}
ROOT_DOC = frozenset({
    "license", "licence", "copying", "authors", "notice", "version", "source",
})

# View definitions for the web-data interface.
SERIES_SPEC: dict[str, list[dict[str, Any]]] = {
    "area": [
        {"key": "matlab", "label": "MATLAB prototype (matlab/)", "short": "matlab/", "own": True, "role": "primary"},
        {"key": "src", "label": "Product source (src/)", "short": "src/", "own": True, "role": "primary"},
        {"key": "test", "label": "Tests (test/)", "short": "test/", "own": True, "role": "primary"},
        {"key": "build", "label": "Build, CI & scripts", "short": "build/CI", "own": True, "role": "primary"},
        {"key": "bench", "label": "Benchmarks (bench/)", "short": "bench/", "own": True, "role": "primary"},
        {"key": "other", "label": "Other own code (non-code dirs / new top-level dirs)", "short": "other", "own": True, "role": "muted"},
        {"key": "thirdparty", "label": "Vendored third-party (excluded from own totals)", "short": "thirdparty", "own": False, "role": "vendored"},
    ],
    "lang": [
        {"key": "matlab", "label": "MATLAB", "short": "MATLAB", "own": True, "role": "primary"},
        {"key": "cpp", "label": "C / C++ / CUDA / Metal / ObjC++", "short": "C-family", "own": True, "role": "primary"},
        {"key": "python", "label": "Python", "short": "Python", "own": True, "role": "primary"},
        {"key": "shell", "label": "Shell / Batch / PowerShell", "short": "Shell", "own": True, "role": "primary"},
        {"key": "config", "label": "CMake / YAML / TOML / Config", "short": "CMake/Cfg", "own": True, "role": "primary"},
        {"key": "thirdparty", "label": "Vendored third-party (excluded from own totals)", "short": "thirdparty", "own": False, "role": "vendored"},
    ],
    "srcdir": [
        {"key": "core", "label": "src/core", "short": "core", "own": True, "role": "primary"},
        {"key": "server", "label": "src/server", "short": "server", "own": True, "role": "primary"},
        {"key": "gui", "label": "src/gui", "short": "gui", "own": True, "role": "primary"},
        {"key": "presenter", "label": "src/presenter", "short": "presenter", "own": True, "role": "primary"},
        {"key": "analytic", "label": "src/analytic", "short": "analytic", "own": True, "role": "primary"},
        {"key": "raypath", "label": "src/raypath (retired 2026-12)", "short": "raypath", "own": True, "role": "retired"},
        {"key": "other", "label": "Other src/ (config, util, include, launcher, legacy)", "short": "other src/", "own": True, "role": "muted"},
    ],
}

PRIMARY_AREA_KEYS = frozenset({"matlab", "src", "test", "build", "bench", "thirdparty"})
SRC_SUBDIVISIONS = ("core", "server", "gui", "presenter", "analytic", "raypath")
SRC_SUBDIVISION_SET = frozenset(SRC_SUBDIVISIONS)
LANG_GROUP: dict[str, str] = {
    "cpp": "cpp",
    "python": "python",
    "shell": "shell",
    "ps1": "shell",
    "batch": "shell",
    "cmake": "config",
    "config": "config",
    "matlab": "matlab",
}


class LocHistoryError(RuntimeError):
    """Base error for LOC history operations."""


class ShallowHistoryError(LocHistoryError):
    """Raised when a shallow clone prevents safe bootstrap or rebuild."""


class NonMonotonicTimestampError(LocHistoryError):
    """Raised when first-parent committer timestamps decrease along the chain."""


def _validate_monotonic_pairs(pairs: list[tuple[str, int]]) -> None:
    """Require non-decreasing committer timestamps along first-parent ancestry."""
    for (prev_sha, prev_ct), (curr_sha, curr_ct) in zip(pairs, pairs[1:]):
        if curr_ct < prev_ct:
            raise NonMonotonicTimestampError(
                f"non-monotonic first-parent committer timestamp: "
                f"commit {curr_sha[:12]} ({_utc_iso(curr_ct)}, ct={curr_ct}) "
                f"precedes parent {prev_sha[:12]} ({_utc_iso(prev_ct)}, ct={prev_ct})"
            )


def lang_of(path: str) -> str:
    """Classify a repository-relative POSIX path into a language key."""
    name = path.rsplit("/", 1)[-1]
    lower = name.lower()
    if lower == "cmakelists.txt":
        return "cmake"
    if lower in ("makefile", "gnumakefile", "dockerfile") or lower.startswith("dockerfile."):
        return "shell"
    stem, dot, ext = lower.rpartition(".")
    if not dot:
        if name in SHELL_NAMES:
            return "shell"
        return "doc" if lower in ROOT_DOC else "text"
    if ext == "in":
        ext2 = stem.rpartition(".")[2] if "." in stem else ""
        if ext2 in TEMPLATE_EXT:
            ext = ext2
    if ext == "template":
        return "xml" if stem.endswith(".plist") else "text"
    if ext == "cmake":
        return "cmake"
    if ext in CPP_EXT:
        return "cpp"
    if ext == "py":
        return "python"
    if ext in PS1_EXT:
        return "ps1"
    if ext in JSON_EXT:
        return "json"
    if ext in SHELL_EXT:
        return "shell"
    if ext in BATCH_EXT:
        return "batch"
    if ext in MARKUP_XML_EXT:
        return "xml"
    if ext in MARKUP_HTML_EXT:
        return "html"
    if ext in CONFIG_EXT:
        return "config"
    if ext == "m":
        return "matlab"
    if ext == "obj":
        return "obj"
    if ext in DOC_EXT:
        return "doc"
    if ext in DATA_EXT:
        return "data"
    if ext in BIN_EXT:
        return "binary"
    return "text"


def place_of(path: str) -> tuple[str, str]:
    """Return `(area, bucket)` for a repository-relative POSIX path.

    `bucket` is the two-level directory under `src/`, `test/`, or `bench/`
    (e.g., `src/presenter`), or the area itself otherwise. Pre-2026-02 paths
    under `cpp/{src,test,bench,doc,cmake,figs,models,scripts}/` are normalized
    to their modern top-level equivalents.
    """
    parts = path.split("/")
    if len(parts) >= 2 and parts[0] == "cpp" and parts[1] in OLD_ROOT_SUBDIRS:
        parts = parts[1:]
    top = parts[0]
    if len(parts) == 1:
        fam = FAMILY_OF[lang_of(path)]
        return ("build", "build") if fam in ("script", "config", "data") else ("doc", "doc")
    if top == "cpp":
        if len(parts) == 2:
            fam = FAMILY_OF[lang_of(path)]
            if fam == "cpp":
                return "src", "src/(root)"
            return ("doc", "doc") if fam == "doc" else ("build", "build")
        return ("thirdparty", "thirdparty") if parts[1] == "thirdparty" else ("dir:cpp", "dir:cpp")
    area = AREA_BY_TOP.get(top, "dir:" + top)
    if area in ("src", "test", "bench") and len(parts) >= 3:
        return area, parts[0] + "/" + parts[1]
    return area, area


def area_series_key(area: str) -> str:
    """Map an area name for a code-family row into a series key of the `area` view."""
    return area if area in PRIMARY_AREA_KEYS else "other"


def srcdir_series_key(bucket: str) -> str:
    """Map a `src/` bucket into a series key of the `srcdir` view."""
    if bucket.startswith("src/"):
        sub = bucket[4:]
        if sub in SRC_SUBDIVISION_SET:
            return sub
    return "other"


# ---------------------------------------------------------------------------
# Comment strippers and line counter
# ---------------------------------------------------------------------------

# Comment strippers: every branch starts with a concrete byte (no leading
# lookbehind) so Python's `re` engine uses a fast leading-byte scan.
RE_CPP = re.compile(
    rb"//[^\n]*"
    rb"|/\*(?s:.*?)\*/"
    rb'|"(?:\\.|[^"\\\n])*"'
    rb'|R"(?<![A-Za-z0-9_]R")(?P<d1>[^ ()\\\t\v\f\r\n]{0,16})\((?s:.*?)\)(?P=d1)"'
    rb'|u8R"(?<![A-Za-z0-9_]u8R")(?P<d2>[^ ()\\\t\v\f\r\n]{0,16})\((?s:.*?)\)(?P=d2)"'
    rb'|[uUL]R"(?<![A-Za-z0-9_][uUL]R")(?P<d3>[^ ()\\\t\v\f\r\n]{0,16})\((?s:.*?)\)(?P=d3)"'
    rb"|u8'(?<![A-Za-z0-9_]u8')(?:\\.|[^'\\\n])*'"
    rb"|[uUL]'(?<![A-Za-z0-9_][uUL]')(?:\\.|[^'\\\n])*'"
    rb"|'(?<=[0-9]')(?=[0-9A-Za-z_])"
    rb"|'(?:\\.|[^'\\\n])*'"
)
RE_CPP_NO_RAW = re.compile(
    rb"//[^\n]*"
    rb"|/\*(?s:.*?)\*/"
    rb'|"(?:\\.|[^"\\\n])*"'
    rb"|'(?<=[0-9]')(?=[0-9A-Za-z_])"
    rb"|'(?:\\.|[^'\\\n])*'"
)
RE_PY = re.compile(
    rb'"""(?:\\.|[^\\])*?"""'
    rb"|'''(?:\\.|[^\\])*?'''"
    rb'|"(?:\\.|[^"\\\n])*"'
    rb"|'(?:\\.|[^'\\\n])*'"
    rb"|#[^\n]*",
    re.S,
)
RE_HASH = re.compile(rb'"(?:\\.|[^"\\\n])*"' rb"|'[^'\n]*'" rb"|#[^\n]*")
RE_CMAKE = re.compile(
    rb'"(?:\\.|[^"\\\n])*"'
    rb"|#\[(?P<eq>=*)\[(?s:.*?)\](?P=eq)\]"
    rb"|#[^\n]*"
)
RE_PS1 = re.compile(
    rb'"(?:\\.|[^"\\\n])*"'
    rb"|'[^'\n]*'"
    rb"|<#(?s:.*?)#>"
    rb"|#[^\n]*"
)
RE_MATLAB = re.compile(rb"%[^\n]*")
RE_BATCH = re.compile(rb"(?im)^[ \t]*(?:@?[ \t]*rem(?![^\s\n])|::)[^\n]*")
RE_MARKUP = re.compile(rb"<!--(?s:.*?)-->")

STRIPPERS: dict[str, re.Pattern[bytes]] = {
    "cpp": RE_CPP,
    "python": RE_PY,
    "shell": RE_HASH,
    "batch": RE_BATCH,
    "config": RE_HASH,
    "obj": RE_HASH,
    "cmake": RE_CMAKE,
    "ps1": RE_PS1,
    "matlab": RE_MATLAB,
    "xml": RE_MARKUP,
    "html": RE_MARKUP,
    "doc": RE_MARKUP,
}
NEEDS: dict[str, tuple[bytes, ...]] = {
    "cpp": (b"//", b"/*"),
    "python": (b"#", b'"""', b"'''"),
    "shell": (b"#",),
    "batch": (b"rem", b"REM", b"Rem", b"::"),
    "config": (b"#",),
    "obj": (b"#",),
    "cmake": (b"#",),
    "ps1": (b"#", b"<#"),
    "matlab": (b"%",),
    "xml": (b"<!--",),
    "html": (b"<!--",),
    "doc": (b"<!--",),
}
COMMENT_LEAD: dict[str, tuple[bytes, ...] | None] = {
    "cpp": (b"/",),
    "python": (b"#",),
    "shell": (b"#",),
    "config": (b"#",),
    "obj": (b"#",),
    "cmake": (b"#",),
    "ps1": (b"#", b"<"),
    "matlab": (b"%",),
    "batch": None,
    "xml": None,
    "html": None,
    "doc": None,
}
_DOCSTRING_PREV = frozenset({_token.NEWLINE, _token.INDENT, _token.DEDENT})


def ruler_fingerprint() -> str:
    """Compute a deterministic fingerprint over all ruler and classifier definitions."""
    spec = {
        "ruler_version": RULER_VERSION,
        "cpp_ext": sorted(CPP_EXT),
        "shell_ext": sorted(SHELL_EXT),
        "batch_ext": sorted(BATCH_EXT),
        "markup_xml_ext": sorted(MARKUP_XML_EXT),
        "markup_html_ext": sorted(MARKUP_HTML_EXT),
        "shell_names": sorted(SHELL_NAMES),
        "config_ext": sorted(CONFIG_EXT),
        "ps1_ext": sorted(PS1_EXT),
        "json_ext": sorted(JSON_EXT),
        "doc_ext": sorted(DOC_EXT),
        "data_ext": sorted(DATA_EXT),
        "bin_ext": sorted(BIN_EXT),
        "template_ext": sorted(TEMPLATE_EXT),
        "family_of": sorted(FAMILY_OF.items()),
        "code_families": list(CODE_FAMILIES),
        "old_root_subdirs": sorted(OLD_ROOT_SUBDIRS),
        "area_by_top": sorted(AREA_BY_TOP.items()),
        "root_doc": sorted(ROOT_DOC),
        "strippers": sorted(
            (k, rx.pattern.decode("latin-1"), rx.flags) for k, rx in STRIPPERS.items()
        ),
        "cpp_fast_stripper": (RE_CPP_NO_RAW.pattern.decode("latin-1"), RE_CPP_NO_RAW.flags),
        "comment_lead": sorted(
            (k, None if v is None else [b.decode("latin-1") for b in v])
            for k, v in COMMENT_LEAD.items()
        ),
    }
    raw = json.dumps(spec, sort_keys=True, separators=(",", ":")).encode("utf-8")
    return hashlib.sha256(raw).hexdigest()[:16]


def _blank_comment(lang: str):
    lead = COMMENT_LEAD[lang]
    if lead is None:
        def repl_all(m: re.Match[bytes]) -> bytes:
            s = m.group(0)
            nl = s.count(b"\n")
            return (b"\n" * nl) if nl else b" "

        return repl_all

    lead_bytes = frozenset(b[0] for b in lead)

    def repl_lead(m: re.Match[bytes]) -> bytes:
        s = m.group(0)
        if s[0] in lead_bytes:
            nl = s.count(b"\n")
            return (b"\n" * nl) if nl else b" "
        return s

    return repl_lead


_BLANK_REPLACERS = {lang: _blank_comment(lang) for lang in STRIPPERS}


def _decode_python(data: bytes) -> str:
    try:
        enc = tokenize.detect_encoding(io.BytesIO(data).readline)[0]
    except Exception:  # noqa: BLE001 -- invalid coding cookie falls back byte-transparently
        enc = "latin-1"
    try:
        return data.decode(enc)
    except (LookupError, UnicodeDecodeError):
        return data.decode("latin-1")


def blank_python_docstrings(text: str) -> str | None:
    """Replace standalone Python statement strings (docstrings) with spaces.

    Returns `None` if `text` fails to tokenize (caller keeps docstrings as code).
    Column positions are preserved on every line so multiple spans on one line
    never shift offsets.
    """
    try:
        toks = list(tokenize.generate_tokens(io.StringIO(text).readline))
    except Exception:  # noqa: BLE001 -- TokenError / SyntaxError / IndentationError
        return None
    spans: list[tuple[tuple[int, int], tuple[int, int]]] = []
    prev: int | None = None
    prev_op = ""
    for tok in toks:
        kind = tok.type
        if kind in (_token.NL, _token.COMMENT):
            continue
        if kind == _token.STRING and (
            prev is None or prev in _DOCSTRING_PREV or (prev == _token.OP and prev_op == ";")
        ):
            spans.append((tok.start, tok.end))
        prev_op = tok.string if kind == _token.OP else ""
        prev = kind
    if not spans:
        return text
    lines = text.split("\n")
    for (r1, c1), (r2, c2) in spans:
        if r1 == r2:
            line = lines[r1 - 1]
            lines[r1 - 1] = line[:c1] + (" " * (c2 - c1)) + line[c2:]
        else:
            lines[r1 - 1] = lines[r1 - 1][:c1]
            for r in range(r1, r2 - 1):
                lines[r] = ""
            end_line = lines[r2 - 1]
            lines[r2 - 1] = (" " * c2) + end_line[c2:]
    return "\n".join(lines)


def strip_comments(
    data: bytes,
    lang: str,
    *,
    diag: dict[str, int] | None = None,
) -> bytes:
    """Replace comment characters with spaces, preserving newlines."""
    rx = STRIPPERS.get(lang)
    if rx is None or not any(tok in data for tok in NEEDS[lang]):
        return data
    if lang == "cpp":
        if b'R"' not in data and b"u8'" not in data:
            rx = RE_CPP_NO_RAW
    elif lang == "python" and (b'"""' in data or b"'''" in data):
        text = blank_python_docstrings(_decode_python(data))
        if text is None:
            if diag is not None:
                diag["python_untokenizable"] = diag.get("python_untokenizable", 0) + 1
        else:
            data = text.encode("utf-8", "surrogateescape")
    return rx.sub(_BLANK_REPLACERS[lang], data)


def text_stats(
    data: bytes,
    lang: str,
    *,
    diag: dict[str, int] | None = None,
) -> tuple[int, int, int, int]:
    """Return `(lines, blank, comment, code)` for one text blob."""
    if not data:
        return (0, 0, 0, 0)
    lines = data.count(b"\n") + (0 if data[-1:] == b"\n" else 1)
    raw = data.split(b"\n")
    if raw[-1] == b"":
        raw.pop()
    blank = sum(1 for line in raw if not line.strip())
    stripped = strip_comments(data, lang, diag=diag)
    if stripped is data:
        code = lines - blank
    else:
        s_lines = stripped.split(b"\n")
        if s_lines[-1] == b"":
            s_lines.pop()
        code = sum(1 for line in s_lines if line.strip())
    comment = lines - blank - code
    if comment < 0:
        raise LocHistoryError(
            f"negative comment count for lang={lang}: lines={lines} blank={blank} code={code}"
        )
    return (lines, blank, comment, code)


# ---------------------------------------------------------------------------
# Git queries (detached HEAD safe, shallow-aware, streaming)
# ---------------------------------------------------------------------------

@dataclasses.dataclass(frozen=True)
class CommitMeta:
    sha: str
    parents: tuple[str, ...]
    ct: int
    subject: str

    @property
    def is_merge(self) -> bool:
        return len(self.parents) >= 2


@dataclasses.dataclass(frozen=True)
class DiffEvent:
    old_mode: str
    new_mode: str
    old_oid: str
    new_oid: str
    path: str


def run_git(repo: Path, *args: str, stdin_bytes: bytes | None = None) -> bytes:
    proc = subprocess.run(
        ["git", "-C", str(repo), *args],
        input=stdin_bytes,
        capture_output=True,
    )
    if proc.returncode != 0:
        stderr = proc.stderr.decode("utf-8", "replace").strip()
        raise LocHistoryError(f"git {' '.join(args)} failed (exit {proc.returncode}): {stderr}")
    return proc.stdout


def resolve_commit(repo: Path, rev: str) -> str:
    """Resolve any revision (branch, tag, SHA, detached HEAD) to a 40-hex commit SHA."""
    out = run_git(repo, "rev-parse", "--verify", f"{rev}^{{commit}}").decode("ascii").strip()
    if len(out) < 40:
        raise LocHistoryError(f"unexpected commit SHA for rev={rev!r}: {out!r}")
    return out


def is_shallow_repo(repo: Path) -> bool:
    out = run_git(repo, "rev-parse", "--is-shallow-repository").decode("ascii").strip()
    return out == "true"


def commit_tree_exists(repo: Path, sha: str) -> bool:
    proc = subprocess.run(
        ["git", "-C", str(repo), "cat-file", "-e", f"{sha}^{{tree}}"],
        capture_output=True,
    )
    return proc.returncode == 0


def load_first_parent_commits(repo: Path, tip_sha: str) -> list[CommitMeta]:
    """Return oldest-first first-parent commits reachable from `tip_sha`."""
    raw = run_git(
        repo,
        "log",
        "--first-parent",
        "--reverse",
        "-z",
        "--format=%H%x01%P%x01%ct%x01%s",
        tip_sha,
    )
    commits: list[CommitMeta] = []
    for rec in raw.split(b"\x00"):
        if not rec:
            continue
        parts = rec.split(b"\x01", 3)
        if len(parts) != 4:
            raise LocHistoryError(f"malformed git log record: {rec!r}")
        sha = parts[0].decode("ascii")
        parents = tuple(parts[1].decode("ascii").split()) if parts[1] else ()
        ct = int(parts[2].decode("ascii"))
        subject = parts[3].decode("utf-8", "replace")
        commits.append(CommitMeta(sha=sha, parents=parents, ct=ct, subject=subject))
    if not commits:
        raise LocHistoryError(f"no first-parent commits found for {tip_sha}")
    return commits


def collect_first_parent_diffs(repo: Path, commit_shas: list[str]) -> list[list[DiffEvent]]:
    """Compute first-parent raw tree diffs for each commit in `commit_shas` in one git call."""
    if not commit_shas:
        return []
    stdin_payload = ("\n".join(commit_shas) + "\n").encode("ascii")
    raw = run_git(
        repo,
        "diff-tree",
        "--stdin",
        "--root",
        "--diff-merges=first-parent",
        "--always",
        "-r",
        "-z",
        "--no-renames",
        "--raw",
        "--no-abbrev",
        "--format=%x02%H%x00",
        stdin_bytes=stdin_payload,
    )
    chunks = raw.split(b"\x02")[1:]
    if len(chunks) != len(commit_shas):
        raise LocHistoryError(
            f"diff-tree returned {len(chunks)} chunks for {len(commit_shas)} commits"
        )
    all_events: list[list[DiffEvent]] = []
    for expected_sha, chunk in zip(commit_shas, chunks):
        toks = chunk.split(b"\x00")
        hdr = toks[0].strip().decode("ascii")
        if hdr != expected_sha:
            raise LocHistoryError(
                f"diff-tree chunk SHA mismatch: expected {expected_sha}, got {hdr}"
            )
        events: list[DiffEvent] = []
        i = 1
        while i < len(toks):
            meta = toks[i]
            if not meta or meta == b"\n":
                i += 1
                continue
            meta = meta.lstrip(b"\n")
            if not meta.startswith(b":"):
                raise LocHistoryError(f"unexpected diff-tree token {meta!r} at {expected_sha}")
            fields = meta[1:].split(b" ")
            if len(fields) < 5 or i + 1 >= len(toks):
                raise LocHistoryError(f"truncated diff-tree entry at {expected_sha}: {meta!r}")
            old_mode = fields[0].decode("ascii")
            new_mode = fields[1].decode("ascii")
            old_oid = fields[2].decode("ascii")
            new_oid = fields[3].decode("ascii")
            path = toks[i + 1].decode("utf-8", "surrogateescape")
            i += 2
            events.append(DiffEvent(old_mode, new_mode, old_oid, new_oid, path))
        all_events.append(events)
    return all_events


def is_countable_mode(mode: str) -> bool:
    """Regular file blob modes (`100644`, `100755`, etc.); excludes symlinks & submodules."""
    return mode.startswith("100")


def read_blobs_batch(
    repo: Path,
    oid_langs: dict[str, set[str]],
    binary_only_oids: set[str],
) -> tuple[dict[str, tuple[bool, int, dict[str, tuple[int, int, int, int]]]], dict[str, int]]:
    """Read required blobs via streaming `git cat-file --batch` / `--batch-check`.

    Returns:
      blob_cache: oid -> (is_binary_content, size_bytes, {lang: (lines, blank, comment, code)})
      telemetry:  blobs_read, binary_size_checks, bytes_read, binary_by_content, lfs_pointers,
                  python_untokenizable
    """
    blob_cache: dict[str, tuple[bool, int, dict[str, tuple[int, int, int, int]]]] = {}
    telemetry: dict[str, int] = {
        "blobs_read": 0,
        "binary_size_checks": 0,
        "bytes_read": 0,
        "binary_by_content": 0,
        "lfs_pointers": 0,
        "python_untokenizable": 0,
    }

    need_content = sorted(oid_langs.keys())
    if need_content:
        proc = subprocess.Popen(
            ["git", "-C", str(repo), "cat-file", "--batch"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            bufsize=1 << 20,
        )

        def writer() -> None:
            assert proc.stdin is not None
            try:
                for oid in need_content:
                    proc.stdin.write(oid.encode("ascii") + b"\n")
            finally:
                proc.stdin.close()

        t_writer = threading.Thread(target=writer, daemon=True)
        t_writer.start()
        assert proc.stdout is not None
        out = proc.stdout
        while True:
            header = out.readline()
            if not header:
                break
            parts = header.split()
            if len(parts) < 3 or parts[1] != b"blob":
                raise LocHistoryError(f"git cat-file --batch unexpected header: {header!r}")
            oid = parts[0].decode("ascii")
            size = int(parts[2])
            data = out.read(size)
            if len(data) != size:
                raise LocHistoryError(f"truncated blob read for {oid}: expected {size}, got {len(data)}")
            out.read(1)  # trailing LF
            telemetry["blobs_read"] += 1
            telemetry["bytes_read"] += size
            if b"\x00" in data[:8000]:
                telemetry["binary_by_content"] += 1
                blob_cache[oid] = (True, size, {})
                continue
            if data.startswith(LFS_POINTER_MAGIC):
                telemetry["lfs_pointers"] += 1
                blob_cache[oid] = (False, size, {"lfs": text_stats(data, "text", diag=telemetry)})
                continue
            per_lang = {
                lang: text_stats(data, lang, diag=telemetry)
                for lang in sorted(oid_langs[oid])
                if lang != "binary"
            }
            blob_cache[oid] = (False, size, per_lang)
        t_writer.join()
        stderr = proc.stderr.read().decode("utf-8", "replace").strip() if proc.stderr else ""
        proc.wait()
        if proc.returncode != 0 or telemetry["blobs_read"] != len(need_content):
            raise LocHistoryError(
                f"git cat-file --batch read {telemetry['blobs_read']}/{len(need_content)} "
                f"(exit {proc.returncode}): {stderr}"
            )

    need_sizes = sorted(binary_only_oids - set(oid_langs.keys()))
    if need_sizes:
        stdin_payload = ("\n".join(need_sizes) + "\n").encode("ascii")
        out_bytes = run_git(
            repo,
            "cat-file",
            "--batch-check=%(objectname) %(objecttype) %(objectsize)",
            stdin_bytes=stdin_payload,
        )
        lines = [ln for ln in out_bytes.splitlines() if ln]
        if len(lines) != len(need_sizes):
            raise LocHistoryError(
                f"git cat-file --batch-check returned {len(lines)}/{len(need_sizes)} records"
            )
        for line in lines:
            parts = line.split()
            if len(parts) != 3 or parts[1] != b"blob":
                raise LocHistoryError(f"git cat-file --batch-check unexpected line: {line!r}")
            oid = parts[0].decode("ascii")
            size = int(parts[2])
            blob_cache[oid] = (True, size, {})
            telemetry["binary_size_checks"] += 1

    return blob_cache, telemetry


def inspect_tip_unclassified(repo: Path, tip_sha: str) -> list[dict[str, Any]]:
    """List regular files at `tip_sha` with `lang == 'text'` or unknown `dir:*` area."""
    raw = run_git(
        repo,
        "ls-tree",
        "-r",
        "-z",
        "--full-tree",
        "--format=%(objectmode)%x01%(objecttype)%x01%(objectname)%x01%(objectsize)%x09%(path)",
        tip_sha,
    )
    flagged: list[tuple[str, str, str, str, int]] = []
    for rec in raw.split(b"\x00"):
        if not rec:
            continue
        head, path_b = rec.split(b"\t", 1)
        mode_b, typ_b, oid_b, size_b = head.split(b"\x01")
        if typ_b != b"blob" or not is_countable_mode(mode_b.decode("ascii")):
            continue
        path = path_b.decode("utf-8", "surrogateescape")
        lang = lang_of(path)
        area, _bucket = place_of(path)
        if lang == "text" or area.startswith("dir:"):
            flagged.append((path, oid_b.decode("ascii"), lang, area, int(size_b)))
    if not flagged:
        return []
    oid_langs: dict[str, set[str]] = collections.defaultdict(set)
    for _path, oid, lang, _area, _size in flagged:
        if lang != "binary":
            oid_langs[oid].add(lang)
    blob_cache, _ = read_blobs_batch(repo, oid_langs, set())
    result = []
    for path, oid, lang, area, size in sorted(flagged):
        lines = 0
        eff_lang = lang
        if lang != "binary":
            is_bin, _sz, per_lang = blob_cache[oid]
            if is_bin:
                eff_lang = "binary"
            elif "lfs" in per_lang:
                eff_lang = "lfs"
                lines = per_lang["lfs"][0]
            else:
                lines = per_lang[lang][0]
        result.append({
            "path": path,
            "area": area,
            "lang": eff_lang,
            "lines": lines,
            "bytes": size,
        })
    return result


# ---------------------------------------------------------------------------
# Delta application and canonical state representation
# ---------------------------------------------------------------------------

CellKey = tuple[str, str, str]  # (area, bucket, lang)


def _apply_blob_delta(
    agg: dict[CellKey, list[int]],
    path: str,
    oid: str,
    sign: int,
    path_meta: dict[str, tuple[str, str, str]],
    blob_cache: dict[str, tuple[bool, int, dict[str, tuple[int, int, int, int]]]],
) -> None:
    meta = path_meta.get(path)
    if meta is None:
        area, bucket = place_of(path)
        meta = path_meta[path] = (area, bucket, lang_of(path))
    area, bucket, lang = meta
    is_bin, size, per_lang = blob_cache[oid]
    eff_lang = lang
    if lang != "binary":
        if is_bin:
            eff_lang = "binary"
        elif "lfs" in per_lang:
            eff_lang = "lfs"
    key: CellKey = (area, bucket, eff_lang)
    cell = agg.get(key)
    if cell is None:
        cell = [0, 0, 0, 0, 0, 0]
        agg[key] = cell
    cell[0] += sign
    cell[5] += sign * size
    if eff_lang != "binary":
        st = per_lang[eff_lang]
        cell[1] += sign * st[0]
        cell[2] += sign * st[1]
        cell[3] += sign * st[2]
        cell[4] += sign * st[3]
    if all(v == 0 for v in cell):
        del agg[key]


def replay_commits(
    repo: Path,
    commits: list[CommitMeta],
    initial_agg: dict[CellKey, list[int]],
) -> tuple[list[dict[str, Any]], dict[str, int]]:
    """Apply first-parent diffs for `commits` starting from `initial_agg`."""
    all_events = collect_first_parent_diffs(repo, [c.sha for c in commits])
    path_meta: dict[str, tuple[str, str, str]] = {}
    oid_langs: dict[str, set[str]] = collections.defaultdict(set)
    binary_only_oids: set[str] = set()
    total_events = 0

    for events in all_events:
        for ev in events:
            old_c = is_countable_mode(ev.old_mode)
            new_c = is_countable_mode(ev.new_mode)
            if not old_c and not new_c:
                continue
            if old_c and new_c and ev.old_oid == ev.new_oid:
                continue
            total_events += 1
            meta = path_meta.get(ev.path)
            if meta is None:
                area, bucket = place_of(ev.path)
                meta = path_meta[ev.path] = (area, bucket, lang_of(ev.path))
            lang = meta[2]
            for active, oid in ((old_c, ev.old_oid), (new_c, ev.new_oid)):
                if not active:
                    continue
                if lang == "binary":
                    binary_only_oids.add(oid)
                else:
                    oid_langs[oid].add(lang)

    blob_cache, telemetry = read_blobs_batch(repo, oid_langs, binary_only_oids)
    telemetry["diff_events_processed"] = total_events

    agg: dict[CellKey, list[int]] = {k: list(v) for k, v in initial_agg.items()}
    commit_records: list[dict[str, Any]] = []

    for commit, events in zip(commits, all_events):
        for ev in events:
            old_c = is_countable_mode(ev.old_mode)
            new_c = is_countable_mode(ev.new_mode)
            if not old_c and not new_c:
                continue
            if old_c and new_c and ev.old_oid == ev.new_oid:
                continue
            if old_c:
                _apply_blob_delta(agg, ev.path, ev.old_oid, -1, path_meta, blob_cache)
            if new_c:
                _apply_blob_delta(agg, ev.path, ev.new_oid, +1, path_meta, blob_cache)
        for key, vals in agg.items():
            if any(v < 0 for v in vals):
                raise LocHistoryError(
                    f"negative aggregate count at commit {commit.sha} key={key}: {vals}"
                )
        commit_records.append({
            "sha": commit.sha,
            "ct": commit.ct,
            "is_merge": commit.is_merge,
            "subject": commit.subject,
            "agg": {k: list(v) for k, v in agg.items()},
        })

    return commit_records, telemetry


def encode_state(
    commit_records: list[dict[str, Any]],
    *,
    ref_label: str,
) -> dict[str, Any]:
    """Encode internal commit records into a canonical, deterministic JSON state dict."""
    if not commit_records:
        raise LocHistoryError("cannot encode empty commit history")
    all_keys = sorted({k for rec in commit_records for k in rec["agg"]})
    key_to_idx = {k: idx for idx, k in enumerate(all_keys)}
    encoded_commits = []
    for rec in commit_records:
        cells = [
            [key_to_idx[k], *vals]
            for k, vals in sorted(rec["agg"].items(), key=lambda kv: key_to_idx[kv[0]])
        ]
        encoded_commits.append({
            "sha": rec["sha"],
            "ct": rec["ct"],
            "is_merge": rec["is_merge"],
            "subject": rec["subject"],
            "cells": cells,
        })
    return {
        "state_schema_version": STATE_SCHEMA_VERSION,
        "ruler_version": RULER_VERSION,
        "ruler_fingerprint": ruler_fingerprint(),
        "ref": ref_label,
        "root_commit": encoded_commits[0]["sha"],
        "tip_commit": encoded_commits[-1]["sha"],
        "commit_count": len(encoded_commits),
        "cell_keys": [list(k) for k in all_keys],
        "commits": encoded_commits,
    }


def decode_and_validate_state(raw_obj: Any) -> tuple[list[dict[str, Any]] | None, str | None]:
    """Validate a loaded JSON state object and decode into internal commit records.

    Returns `(commit_records, None)` on success, or `(None, reason)` on any
    incompatibility or structural corruption.
    """
    if not isinstance(raw_obj, dict):
        return None, "corrupt state: top-level JSON is not an object"
    if raw_obj.get("state_schema_version") != STATE_SCHEMA_VERSION:
        return (
            None,
            f"state schema version mismatch (found {raw_obj.get('state_schema_version')!r}, "
            f"expected {STATE_SCHEMA_VERSION})",
        )
    if raw_obj.get("ruler_version") != RULER_VERSION:
        return (
            None,
            f"ruler version mismatch (found {raw_obj.get('ruler_version')!r}, "
            f"expected {RULER_VERSION})",
        )
    expected_fp = ruler_fingerprint()
    if raw_obj.get("ruler_fingerprint") != expected_fp:
        return (
            None,
            f"ruler fingerprint mismatch (found {raw_obj.get('ruler_fingerprint')!r}, "
            f"expected {expected_fp!r})",
        )

    cell_keys_raw = raw_obj.get("cell_keys")
    commits_raw = raw_obj.get("commits")
    if not isinstance(cell_keys_raw, list) or not isinstance(commits_raw, list) or not commits_raw:
        return None, "corrupt state: missing or empty cell_keys/commits"

    cell_keys: list[CellKey] = []
    for item in cell_keys_raw:
        if not (isinstance(item, list) and len(item) == 3 and all(isinstance(x, str) for x in item)):
            return None, "corrupt state: invalid cell_keys entry"
        if item[2] not in FAMILY_OF:
            return None, f"corrupt state: unknown language {item[2]!r} in cell_keys"
        cell_keys.append((item[0], item[1], item[2]))

    n_keys = len(cell_keys)
    records: list[dict[str, Any]] = []
    prev_ct: int | None = None
    for c in commits_raw:
        if not isinstance(c, dict):
            return None, "corrupt state: commit entry is not an object"
        sha = c.get("sha")
        ct = c.get("ct")
        is_merge = c.get("is_merge")
        subject = c.get("subject")
        cells = c.get("cells")
        if (
            not isinstance(sha, str)
            or len(sha) < 40
            or not isinstance(ct, int)
            or isinstance(ct, bool)
            or not isinstance(is_merge, bool)
            or not isinstance(subject, str)
            or not isinstance(cells, list)
        ):
            return None, "corrupt state: malformed commit fields"
        if prev_ct is not None and ct < prev_ct:
            return None, "corrupt state: non-monotonic committer timestamps"
        prev_ct = ct
        agg: dict[CellKey, list[int]] = {}
        for row in cells:
            if not (isinstance(row, list) and len(row) == 7):
                return None, "corrupt state: malformed cell row"
            if any(not isinstance(x, int) or isinstance(x, bool) for x in row):
                return None, "corrupt state: non-integer cell values"
            idx = row[0]
            if idx < 0 or idx >= n_keys:
                return None, "corrupt state: cell key index out of range"
            vals = row[1:]
            if any(v < 0 for v in vals):
                return None, "corrupt state: negative count in cell row"
            agg[cell_keys[idx]] = vals
        records.append({
            "sha": sha,
            "ct": ct,
            "is_merge": is_merge,
            "subject": subject,
            "agg": agg,
        })

    if raw_obj.get("commit_count") != len(records):
        return None, "corrupt state: commit_count mismatch"
    if raw_obj.get("root_commit") != records[0]["sha"]:
        return None, "corrupt state: root_commit mismatch"
    if raw_obj.get("tip_commit") != records[-1]["sha"]:
        return None, "corrupt state: tip_commit mismatch"
    return records, None


def load_state_file(path: Path) -> tuple[list[dict[str, Any]] | None, str | None]:
    if not path.exists():
        return None, "state file missing"
    try:
        text = path.read_text(encoding="utf-8")
        raw_obj = json.loads(text)
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
        return None, f"corrupt state file: {exc}"
    return decode_and_validate_state(raw_obj)


# ---------------------------------------------------------------------------
# Web-data projection (pure stdlib)
# ---------------------------------------------------------------------------

def _utc_iso(ct: int) -> str:
    return dt.datetime.fromtimestamp(ct, UTC).strftime("%Y-%m-%dT%H:%M:%SZ")


def _utc_date(ct: int) -> dt.date:
    return dt.datetime.fromtimestamp(ct, UTC).date()


def _project_commit_views(
    agg: dict[CellKey, list[int]],
) -> dict[str, dict[str, dict[str, int]]]:
    """Project one commit's `(area, bucket, lang)` aggregate into the three web views.

    Returns `{view_name: {'sloc': {key: int}, 'lines': {key: int}}}`.
    """
    out: dict[str, dict[str, dict[str, int]]] = {
        v: {
            "sloc": {s["key"]: 0 for s in SERIES_SPEC[v]},
            "lines": {s["key"]: 0 for s in SERIES_SPEC[v]},
        }
        for v in SERIES_SPEC
    }
    for (area, bucket, lang), vals in agg.items():
        if FAMILY_OF[lang] not in CODE_FAMILY_SET:
            continue
        lines = vals[1]
        code = vals[4]
        ak = area_series_key(area)
        out["area"]["sloc"][ak] += code
        out["area"]["lines"][ak] += lines

        lk = "thirdparty" if area == "thirdparty" else LANG_GROUP[lang]
        out["lang"]["sloc"][lk] += code
        out["lang"]["lines"][lk] += lines

        if area == "src":
            sk = srcdir_series_key(bucket)
            out["srcdir"]["sloc"][sk] += code
            out["srcdir"]["lines"][sk] += lines
    return out


def _own_keys(view_name: str) -> list[str]:
    return [s["key"] for s in SERIES_SPEC[view_name] if s["own"]]


def _view_totals(proj_view: dict[str, dict[str, int]], view_name: str) -> dict[str, int]:
    own = _own_keys(view_name)
    all_keys = [s["key"] for s in SERIES_SPEC[view_name]]
    return {
        "own_sloc": sum(proj_view["sloc"][k] for k in own),
        "own_lines": sum(proj_view["lines"][k] for k in own),
        "total_sloc": sum(proj_view["sloc"][k] for k in all_keys),
        "total_lines": sum(proj_view["lines"][k] for k in all_keys),
    }


def _pack_timeline(
    records: list[dict[str, Any]],
    projections: list[dict[str, dict[str, dict[str, int]]]],
    indices: list[int],
    granularity: str,
) -> dict[str, Any]:
    """Bucket the selected commit indices by `month`, `week` (ISO Monday UTC), or `day`."""
    buckets: dict[str, list[int]] = {}
    for idx in indices:
        d = _utc_date(records[idx]["ct"])
        if granularity == "month":
            bkey = f"{d.year:04d}-{d.month:02d}-01"
        elif granularity == "week":
            monday = d - dt.timedelta(days=d.weekday())
            bkey = monday.isoformat()
        elif granularity == "day":
            bkey = d.isoformat()
        else:
            raise LocHistoryError(f"unsupported granularity: {granularity}")
        buckets.setdefault(bkey, []).append(idx)

    sorted_keys = sorted(buckets.keys())
    bucket_start: list[str] = []
    commits_out: list[str] = []
    commits_short: list[str] = []
    commit_at: list[str] = []
    commit_count: list[int] = []
    views_out: dict[str, dict[str, Any]] = {}

    for bkey in sorted_keys:
        idxs = buckets[bkey]
        last_idx = idxs[-1]
        last_rec = records[last_idx]
        bucket_start.append(bkey)
        commits_out.append(last_rec["sha"])
        commits_short.append(last_rec["sha"][:9])
        commit_at.append(_utc_iso(last_rec["ct"]))
        commit_count.append(len(idxs))

    for v in SERIES_SPEC:
        own_k = _own_keys(v)
        sloc_series: dict[str, list[int]] = {s["key"]: [] for s in SERIES_SPEC[v]}
        lines_series: dict[str, list[int]] = {s["key"]: [] for s in SERIES_SPEC[v]}
        own_sloc: list[int] = []
        own_lines: list[int] = []
        peak_sloc: list[int] = []
        peak_sloc_at: list[str] = []
        peak_sloc_commit: list[str] = []
        peak_lines: list[int] = []
        peak_lines_at: list[str] = []
        peak_lines_commit: list[str] = []

        for bkey in sorted_keys:
            idxs = buckets[bkey]
            last_proj = projections[idxs[-1]][v]
            for s in SERIES_SPEC[v]:
                k = s["key"]
                sloc_series[k].append(last_proj["sloc"][k])
                lines_series[k].append(last_proj["lines"][k])
            own_sloc.append(sum(last_proj["sloc"][k] for k in own_k))
            own_lines.append(sum(last_proj["lines"][k] for k in own_k))

            best_s_val = -1
            best_s_idx = idxs[0]
            best_l_val = -1
            best_l_idx = idxs[0]
            for idx in idxs:
                pv = projections[idx][v]
                sv = sum(pv["sloc"][k] for k in own_k)
                lv = sum(pv["lines"][k] for k in own_k)
                if sv > best_s_val:
                    best_s_val = sv
                    best_s_idx = idx
                if lv > best_l_val:
                    best_l_val = lv
                    best_l_idx = idx
            peak_sloc.append(best_s_val)
            peak_sloc_at.append(_utc_iso(records[best_s_idx]["ct"]))
            peak_sloc_commit.append(records[best_s_idx]["sha"])
            peak_lines.append(best_l_val)
            peak_lines_at.append(_utc_iso(records[best_l_idx]["ct"]))
            peak_lines_commit.append(records[best_l_idx]["sha"])

        views_out[v] = {
            "sloc": sloc_series,
            "lines": lines_series,
            "own_sloc": own_sloc,
            "own_lines": own_lines,
            "peak_own_sloc": peak_sloc,
            "peak_own_sloc_at": peak_sloc_at,
            "peak_own_sloc_commit": peak_sloc_commit,
            "peak_own_lines": peak_lines,
            "peak_own_lines_at": peak_lines_at,
            "peak_own_lines_commit": peak_lines_commit,
        }

    return {
        "granularity": granularity,
        "bucket_start": bucket_start,
        "commit": commits_out,
        "commit_short": commits_short,
        "commit_at": commit_at,
        "commit_count": commit_count,
        "views": views_out,
    }


def _build_latest_breakdown(
    tip_rec: dict[str, Any],
    unclassified_files: list[dict[str, Any]],
) -> dict[str, Any]:
    agg: dict[CellKey, list[int]] = tip_rec["agg"]
    own = {"files": 0, "lines": 0, "blank": 0, "comment": 0, "sloc": 0, "bytes": 0}
    vendored = {"files": 0, "lines": 0, "blank": 0, "comment": 0, "sloc": 0, "bytes": 0}
    non_code: dict[str, dict[str, int]] = {
        "doc": {"files": 0, "lines": 0, "blank": 0, "comment": 0, "code": 0, "bytes": 0},
        "data": {"files": 0, "lines": 0, "blank": 0, "comment": 0, "code": 0, "bytes": 0},
        "text": {"files": 0, "lines": 0, "blank": 0, "comment": 0, "code": 0, "bytes": 0},
        "binary": {"files": 0, "bytes": 0},
    }
    by_area: dict[str, dict[str, int]] = {
        s["key"]: {"files": 0, "lines": 0, "sloc": 0} for s in SERIES_SPEC["area"]
    }
    by_lang: dict[str, dict[str, int]] = {
        s["key"]: {"files": 0, "lines": 0, "sloc": 0} for s in SERIES_SPEC["lang"]
    }
    by_srcdir: dict[str, dict[str, int]] = {
        s["key"]: {"files": 0, "lines": 0, "sloc": 0} for s in SERIES_SPEC["srcdir"]
    }
    by_src_bucket: dict[str, dict[str, int]] = {}

    for (area, bucket, lang), vals in sorted(agg.items()):
        files, lines, blank, comment, code, nbytes = vals
        fam = FAMILY_OF[lang]
        if fam in CODE_FAMILY_SET:
            target = vendored if area == "thirdparty" else own
            target["files"] += files
            target["lines"] += lines
            target["blank"] += blank
            target["comment"] += comment
            target["sloc"] += code
            target["bytes"] += nbytes

            ak = area_series_key(area)
            by_area[ak]["files"] += files
            by_area[ak]["lines"] += lines
            by_area[ak]["sloc"] += code

            lk = "thirdparty" if area == "thirdparty" else LANG_GROUP[lang]
            by_lang[lk]["files"] += files
            by_lang[lk]["lines"] += lines
            by_lang[lk]["sloc"] += code

            if area == "src":
                sk = srcdir_series_key(bucket)
                by_srcdir[sk]["files"] += files
                by_srcdir[sk]["lines"] += lines
                by_srcdir[sk]["sloc"] += code
                sb = by_src_bucket.setdefault(bucket, {"files": 0, "lines": 0, "sloc": 0})
                sb["files"] += files
                sb["lines"] += lines
                sb["sloc"] += code
        elif fam == "binary":
            non_code["binary"]["files"] += files
            non_code["binary"]["bytes"] += nbytes
        else:
            nc = non_code[fam]
            nc["files"] += files
            nc["lines"] += lines
            nc["blank"] += blank
            nc["comment"] += comment
            nc["code"] += code
            nc["bytes"] += nbytes

    return {
        "commit": tip_rec["sha"],
        "commit_short": tip_rec["sha"][:9],
        "commit_at": _utc_iso(tip_rec["ct"]),
        "date": _utc_date(tip_rec["ct"]).isoformat(),
        "subject": tip_rec["subject"],
        "own": own,
        "vendored": vendored,
        "non_code": non_code,
        "by_area": by_area,
        "by_lang": by_lang,
        "by_srcdir": by_srcdir,
        "by_src_bucket": dict(sorted(by_src_bucket.items())),
        "unclassified_files": unclassified_files,
    }


def build_web_data(
    commit_records: list[dict[str, Any]],
    *,
    ref_label: str,
    unclassified_files: list[dict[str, Any]],
    era_split_date: str = DEFAULT_ERA_SPLIT_DATE,
    recent_window_days: int = DEFAULT_RECENT_WINDOW_DAYS,
) -> dict[str, Any]:
    """Build the deterministic web-data JSON payload from commit records."""
    if not commit_records:
        raise LocHistoryError("cannot build web data from empty history")
    if recent_window_days < 1:
        raise LocHistoryError("recent_window_days must be >= 1")
    _validate_monotonic_pairs([(r["sha"], r["ct"]) for r in commit_records])

    projections = [_project_commit_views(rec["agg"]) for rec in commit_records]
    all_indices = list(range(len(commit_records)))

    month_tl = _pack_timeline(commit_records, projections, all_indices, "month")
    week_tl = _pack_timeline(commit_records, projections, all_indices, "week")

    tip_date = _utc_date(commit_records[-1]["ct"])
    window_start_date = tip_date - dt.timedelta(days=recent_window_days - 1)
    recent_indices: list[int] = []
    anchor_idx: int | None = None
    for idx, rec in enumerate(commit_records):
        if _utc_date(rec["ct"]) >= window_start_date:
            recent_indices.append(idx)
        else:
            anchor_idx = idx

    recent_tl = _pack_timeline(commit_records, projections, recent_indices, "day")
    recent_tl["window_days"] = recent_window_days
    recent_tl["window_start"] = window_start_date.isoformat()
    recent_tl["window_end"] = tip_date.isoformat()
    if anchor_idx is not None:
        anchor_rec = commit_records[anchor_idx]
        anchor_proj = projections[anchor_idx]
        recent_tl["anchor"] = {
            "commit": anchor_rec["sha"],
            "commit_short": anchor_rec["sha"][:9],
            "commit_at": _utc_iso(anchor_rec["ct"]),
            "date": _utc_date(anchor_rec["ct"]).isoformat(),
            "views": {
                v: {
                    "sloc": dict(anchor_proj[v]["sloc"]),
                    "lines": dict(anchor_proj[v]["lines"]),
                    **_view_totals(anchor_proj[v], v),
                }
                for v in SERIES_SPEC
            },
        }
    else:
        recent_tl["anchor"] = None

    # End-of-2025 baseline (last first-parent commit strictly before 2026-01-01T00:00:00Z).
    cutoff_2026 = int(dt.datetime(2026, 1, 1, tzinfo=UTC).timestamp())
    ref2025_idx: int | None = None
    for idx, rec in enumerate(commit_records):
        if rec["ct"] < cutoff_2026:
            ref2025_idx = idx
    end_of_2025: dict[str, Any] | None = None
    if ref2025_idx is not None:
        r25 = commit_records[ref2025_idx]
        p25 = projections[ref2025_idx]
        end_of_2025 = {
            "commit": r25["sha"],
            "commit_short": r25["sha"][:9],
            "commit_at": _utc_iso(r25["ct"]),
            "date": _utc_date(r25["ct"]).isoformat(),
            "views": {v: _view_totals(p25[v], v) for v in SERIES_SPEC},
        }

    first_rec = commit_records[0]
    tip_rec = commit_records[-1]
    return {
        "schema_version": WEB_DATA_SCHEMA_VERSION,
        "provenance": {
            "ref": ref_label,
            "root_commit": first_rec["sha"],
            "tip_commit": tip_rec["sha"],
            "tip_short": tip_rec["sha"][:9],
            "tip_subject": tip_rec["subject"],
            "first_commit_at": _utc_iso(first_rec["ct"]),
            "last_commit_at": _utc_iso(tip_rec["ct"]),
            "first_date": _utc_date(first_rec["ct"]).isoformat(),
            "last_date": _utc_date(tip_rec["ct"]).isoformat(),
            "first_parent_commits": len(commit_records),
            "merge_commits": sum(1 for r in commit_records if r["is_merge"]),
            "ruler_version": RULER_VERSION,
            "ruler_fingerprint": ruler_fingerprint(),
            "timezone": "UTC",
        },
        "timeline_config": {
            "era_split_date": era_split_date,
            "recent_window_days": recent_window_days,
            "code_families": list(CODE_FAMILIES),
        },
        "series": SERIES_SPEC,
        "baselines": {
            "end_of_2025": end_of_2025,
        },
        "latest": _build_latest_breakdown(tip_rec, unclassified_files),
        "timelines": {
            "month": month_tl,
            "week": week_tl,
            "recent_day": recent_tl,
        },
    }


def export_csv_tables(commit_records: list[dict[str, Any]], csv_dir: Path) -> None:
    """Optionally emit wide, long, and weekly CSV tables using stdlib `csv`."""
    csv_dir.mkdir(parents=True, exist_ok=True)
    areas = sorted({area for rec in commit_records for (area, _b, _l) in rec["agg"]})
    fam_cols = ["cpp", "script", "config", "data", "doc", "text"]
    wide_cols = (
        ["seq", "commit", "date", "is_merge", "subject"]
        + [f"{fam}_{k}" for fam in fam_cols for k in ("files", "lines", "blank", "comment", "code")]
        + ["binary_files", "files", "lines", "blank", "comment", "code", "bytes"]
        + [f"{k}__{area}" for area in areas for k in ("files", "lines", "code", "sloc")]
    )
    long_cols = [
        "seq", "commit", "date", "is_merge", "subject", "area", "bucket", "lang", "family",
        "files", "lines", "blank", "comment", "code", "bytes",
    ]

    wide_rows: list[dict[str, Any]] = []
    long_rows: list[list[Any]] = []
    weekly_buckets: dict[str, list[dict[str, Any]]] = {}

    for seq, rec in enumerate(commit_records):
        date_iso = _utc_iso(rec["ct"])
        is_merge_i = 1 if rec["is_merge"] else 0
        fam_tot: dict[str, list[int]] = collections.defaultdict(lambda: [0] * 5)
        area_tot: dict[str, list[int]] = collections.defaultdict(lambda: [0] * 5)
        area_sloc: dict[str, int] = collections.defaultdict(int)
        total_bytes = 0
        for (area, bucket, lang), vals in sorted(rec["agg"].items()):
            fam = FAMILY_OF[lang]
            long_rows.append([
                seq, rec["sha"], date_iso, is_merge_i, rec["subject"],
                area, bucket, lang, fam, *vals,
            ])
            total_bytes += vals[5]
            f = fam_tot[fam]
            at = area_tot[area]
            for k in range(5):
                f[k] += vals[k]
                at[k] += vals[k]
            if fam in CODE_FAMILY_SET:
                area_sloc[area] += vals[4]
        wide: dict[str, Any] = {
            "seq": seq,
            "commit": rec["sha"],
            "date": date_iso,
            "is_merge": is_merge_i,
            "subject": rec["subject"],
        }
        for fam in fam_cols:
            f = fam_tot.get(fam, [0] * 5)
            for k, name in enumerate(("files", "lines", "blank", "comment", "code")):
                wide[f"{fam}_{name}"] = f[k]
        wide["binary_files"] = fam_tot.get("binary", [0] * 5)[0]
        for k, name in enumerate(("files", "lines", "blank", "comment", "code")):
            wide[name] = sum(fam_tot[f][k] for f in fam_tot if f != "binary")
        wide["bytes"] = total_bytes
        for area in areas:
            at = area_tot.get(area, [0] * 5)
            wide[f"files__{area}"] = at[0]
            wide[f"lines__{area}"] = at[1]
            wide[f"code__{area}"] = at[4]
            wide[f"sloc__{area}"] = area_sloc.get(area, 0)
        wide_rows.append(wide)

        d = _utc_date(rec["ct"])
        monday = (d - dt.timedelta(days=d.weekday())).isoformat()
        weekly_buckets.setdefault(monday, []).append(wide)

    with (csv_dir / "loc_by_commit.csv").open("w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=wide_cols, extrasaction="ignore")
        w.writeheader()
        w.writerows(wide_rows)

    with (csv_dir / "loc_by_commit_long.csv").open("w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(long_cols)
        w.writerows(long_rows)

    weekly_cols = ["week_start", "n_commits", "last_commit", "last_commit_date"] + [
        c for c in wide_cols if c not in ("seq", "commit", "date", "is_merge", "subject")
    ]
    with (csv_dir / "loc_weekly.csv").open("w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=weekly_cols, extrasaction="ignore")
        w.writeheader()
        for monday in sorted(weekly_buckets):
            rows = weekly_buckets[monday]
            last = dict(rows[-1])
            last["week_start"] = monday
            last["n_commits"] = len(rows)
            last["last_commit"] = rows[-1]["commit"]
            last["last_commit_date"] = rows[-1]["date"]
            w.writerow(last)


# ---------------------------------------------------------------------------
# High-level build / incremental update orchestrator
# ---------------------------------------------------------------------------

def _atomic_write_json(path: Path, payload: dict[str, Any], *, compact: bool = True) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    text = (
        json.dumps(payload, ensure_ascii=False, separators=(",", ":"))
        if compact
        else json.dumps(payload, ensure_ascii=False, indent=2) + "\n"
    )
    fd, tmp_name = tempfile.mkstemp(prefix=f".{path.name}.", suffix=".tmp", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as fh:
            fh.write(text)
        os.chmod(tmp_name, 0o644)
        os.replace(tmp_name, path)
    except BaseException:
        try:
            os.unlink(tmp_name)
        except OSError:
            pass
        raise


def build_or_update(
    repo: Path,
    *,
    rev: str = "HEAD",
    ref_label: str | None = None,
    state_path: Path | None = None,
    out_path: Path | None = None,
    csv_dir: Path | None = None,
    force_rebuild: bool = False,
    era_split_date: str = DEFAULT_ERA_SPLIT_DATE,
    recent_window_days: int = DEFAULT_RECENT_WINDOW_DAYS,
    pretty: bool = False,
) -> tuple[dict[str, Any], dict[str, Any], dict[str, Any]]:
    """Bootstrap or incrementally continue LOC history and produce web data.

    Returns `(state_payload, web_data_payload, run_report)`.
    """
    t0 = time.monotonic()
    label = ref_label if ref_label is not None else rev
    target_sha = resolve_commit(repo, rev)
    shallow = is_shallow_repo(repo)
    chain = load_first_parent_commits(repo, target_sha)
    sha_to_idx = {c.sha: i for i, c in enumerate(chain)}

    mode = "bootstrap"
    rebuild_reason: str | None = None
    saved_records: list[dict[str, Any]] | None = None

    if force_rebuild:
        rebuild_reason = "forced rebuild"
    elif state_path is not None:
        saved_records, err = load_state_file(state_path)
        if err is not None:
            rebuild_reason = err
        else:
            assert saved_records is not None
            saved_tip = saved_records[-1]["sha"]
            if saved_tip not in sha_to_idx:
                rebuild_reason = f"saved tip {saved_tip[:12]} is not on first-parent chain of {target_sha[:12]}"
                saved_records = None
            else:
                k = sha_to_idx[saved_tip]
                if not shallow:
                    expected_prefix = [c.sha for c in chain[: k + 1]]
                    saved_shas = [r["sha"] for r in saved_records]
                    if saved_shas != expected_prefix:
                        rebuild_reason = "saved history prefix does not match repository first-parent chain"
                        saved_records = None
                else:
                    overlap = k + 1
                    if overlap > len(saved_records):
                        rebuild_reason = "shallow history overlap exceeds saved state length"
                        saved_records = None
                    else:
                        saved_tail = [r["sha"] for r in saved_records[-overlap:]]
                        visible_prefix = [c.sha for c in chain[:overlap]]
                        if saved_tail != visible_prefix:
                            rebuild_reason = "shallow history overlap does not match saved state tail"
                            saved_records = None
                        elif not commit_tree_exists(repo, saved_tip):
                            rebuild_reason = f"saved tip tree {saved_tip[:12]} missing in shallow checkout"
                            saved_records = None

    telemetry: dict[str, int] = {
        "blobs_read": 0,
        "binary_size_checks": 0,
        "bytes_read": 0,
        "binary_by_content": 0,
        "lfs_pointers": 0,
        "python_untokenizable": 0,
        "diff_events_processed": 0,
    }
    commits_scanned = 0

    if saved_records is not None:
        k = sha_to_idx[saved_records[-1]["sha"]]
        new_commits = chain[k + 1 :]
        if not new_commits:
            mode = "up_to_date"
            commit_records = saved_records
        else:
            _validate_monotonic_pairs(
                [(saved_records[-1]["sha"], saved_records[-1]["ct"])]
                + [(c.sha, c.ct) for c in new_commits]
            )
            mode = "incremental"
            commits_scanned = len(new_commits)
            try:
                appended, telemetry = replay_commits(repo, new_commits, saved_records[-1]["agg"])
            except LocHistoryError as exc:
                if shallow:
                    raise ShallowHistoryError(
                        f"incremental replay failed in shallow repository ({exc}); "
                        "fetch full history before rebuilding"
                    ) from exc
                # Fall back to safe full rebuild on non-shallow repository.
                saved_records = None
                rebuild_reason = f"incremental replay failed ({exc})"
            else:
                commit_records = saved_records + appended

    if saved_records is None:
        if shallow:
            reason_note = f" ({rebuild_reason})" if rebuild_reason else ""
            raise ShallowHistoryError(
                f"Refusing to bootstrap/rebuild LOC history from a shallow Git repository"
                f"{reason_note}; fetch full history (e.g. `fetch-depth: 0` or "
                "`git fetch --unshallow`) so history cannot be silently truncated."
            )
        if chain[0].parents:
            raise ShallowHistoryError(
                f"Refusing to bootstrap: oldest visible first-parent commit {chain[0].sha[:12]} "
                "still declares parent commit(s) (grafted or truncated history)."
            )
        _validate_monotonic_pairs([(c.sha, c.ct) for c in chain])
        had_prior_state = state_path is not None and state_path.exists()
        mode = "rebuild" if had_prior_state else "bootstrap"
        commits_scanned = len(chain)
        commit_records, telemetry = replay_commits(repo, chain, {})

    unclassified = inspect_tip_unclassified(repo, target_sha)
    state_payload = encode_state(commit_records, ref_label=label)
    web_payload = build_web_data(
        commit_records,
        ref_label=label,
        unclassified_files=unclassified,
        era_split_date=era_split_date,
        recent_window_days=recent_window_days,
    )

    if state_path is not None:
        _atomic_write_json(state_path, state_payload, compact=not pretty)
    if out_path is not None:
        _atomic_write_json(out_path, web_payload, compact=not pretty)
    if csv_dir is not None:
        export_csv_tables(commit_records, csv_dir)

    elapsed = round(time.monotonic() - t0, 3)
    run_report = {
        "mode": mode,
        "rebuild_reason": rebuild_reason,
        "shallow_repo": shallow,
        "ref": label,
        "tip_commit": target_sha,
        "commits_total": len(commit_records),
        "commits_scanned": commits_scanned,
        **telemetry,
        "unclassified_at_tip": len(unclassified),
        "elapsed_seconds": elapsed,
    }
    return state_payload, web_payload, run_report


# ---------------------------------------------------------------------------
# Independent verification chains
# ---------------------------------------------------------------------------

def _load_gui_test_line_counter(repo: Path):
    script = repo / "scripts" / "count_gui_test_lines.py"
    if not script.is_file():
        script = Path(__file__).resolve().parent / "count_gui_test_lines.py"
    spec = importlib.util.spec_from_file_location("count_gui_test_lines", str(script))
    if spec is None or spec.loader is None:
        raise LocHistoryError(f"cannot load {script}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def reconcile_c_family_commit(repo: Path, rev: str) -> dict[str, Any]:
    """Independently compare C-family code lines per-file against `count_gui_test_lines.py`."""
    commit_sha = resolve_commit(repo, rev)
    proj = _load_gui_test_line_counter(repo)
    raw = run_git(
        repo,
        "ls-tree",
        "-r",
        "-z",
        "--full-tree",
        "--format=%(objectmode)%x01%(objecttype)%x01%(objectname)%x09%(path)",
        commit_sha,
    )
    cpp_entries: list[tuple[str, str]] = []
    oid_langs: dict[str, set[str]] = collections.defaultdict(set)
    for rec in raw.split(b"\x00"):
        if not rec:
            continue
        head, path_b = rec.split(b"\t", 1)
        mode_b, typ_b, oid_b = head.split(b"\x01")
        if typ_b != b"blob" or not is_countable_mode(mode_b.decode("ascii")):
            continue
        path = path_b.decode("utf-8", "surrogateescape")
        if lang_of(path) == "cpp":
            oid = oid_b.decode("ascii")
            cpp_entries.append((path, oid))
            oid_langs[oid].add("cpp")

    # Fetch exact raw bytes once via batch to feed both independent counters.
    unique_oids = sorted(oid_langs.keys())
    raw_blobs: dict[str, bytes] = {}
    if unique_oids:
        proc = subprocess.Popen(
            ["git", "-C", str(repo), "cat-file", "--batch"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            bufsize=1 << 20,
        )

        def writer() -> None:
            assert proc.stdin is not None
            try:
                for oid in unique_oids:
                    proc.stdin.write(oid.encode("ascii") + b"\n")
            finally:
                proc.stdin.close()

        t_w = threading.Thread(target=writer, daemon=True)
        t_w.start()
        assert proc.stdout is not None
        while True:
            hdr = proc.stdout.readline()
            if not hdr:
                break
            parts = hdr.split()
            oid = parts[0].decode("ascii")
            sz = int(parts[2])
            raw_blobs[oid] = proc.stdout.read(sz)
            proc.stdout.read(1)
        t_w.join()
        proc.wait()
        if proc.returncode != 0:
            raise LocHistoryError(f"cat-file --batch failed during reconcile (exit {proc.returncode})")

    files_checked = 0
    mine_total = 0
    proj_total = 0
    mismatches: list[dict[str, Any]] = []
    for path, oid in sorted(cpp_entries):
        data = raw_blobs[oid]
        if b"\x00" in data[:8000] or data.startswith(LFS_POINTER_MAGIC):
            continue
        files_checked += 1
        _lines, _blank, _comment, mine_code = text_stats(data, "cpp")
        text = data.decode("utf-8", "replace")
        proj_stripped = proj.strip_comments(text)
        proj_code = sum(1 for ln in proj_stripped.split("\n") if ln.strip())
        mine_total += mine_code
        proj_total += proj_code
        if mine_code != proj_code:
            mine_lines = strip_comments(data, "cpp").decode("utf-8", "replace").split("\n")
            proj_lines = proj_stripped.split("\n")
            diff_ln = [
                i + 1
                for i, (a, b) in enumerate(zip(mine_lines, proj_lines))
                if bool(a.strip()) != bool(b.strip())
            ]
            mismatches.append({
                "path": path,
                "mine_code": mine_code,
                "proj_code": proj_code,
                "delta": mine_code - proj_code,
                "diff_lines": diff_ln[:10],
            })

    return {
        "rev": rev,
        "commit": commit_sha,
        "files_checked": files_checked,
        "mine_total": mine_total,
        "proj_total": proj_total,
        "mismatch_count": len(mismatches),
        "mismatches": mismatches,
    }


def independent_tree_agg(repo: Path, commit_sha: str) -> dict[CellKey, list[int]]:
    """Independently compute `(area, bucket, lang)` counts via `git ls-tree` + `cat-file`."""
    raw = run_git(
        repo,
        "ls-tree",
        "-r",
        "-z",
        "--full-tree",
        "--format=%(objectmode)%x01%(objecttype)%x01%(objectname)%x01%(objectsize)%x09%(path)",
        commit_sha,
    )
    entries: list[tuple[str, str, str, str, str, int]] = []
    oid_langs: dict[str, set[str]] = collections.defaultdict(set)
    binary_only_oids: set[str] = set()
    for rec in raw.split(b"\x00"):
        if not rec:
            continue
        head, path_b = rec.split(b"\t", 1)
        mode_b, typ_b, oid_b, size_b = head.split(b"\x01")
        if typ_b != b"blob" or not is_countable_mode(mode_b.decode("ascii")):
            continue
        path = path_b.decode("utf-8", "surrogateescape")
        oid = oid_b.decode("ascii")
        area, bucket = place_of(path)
        lang = lang_of(path)
        entries.append((path, oid, area, bucket, lang, int(size_b)))
        if lang == "binary":
            binary_only_oids.add(oid)
        else:
            oid_langs[oid].add(lang)

    blob_cache, _ = read_blobs_batch(repo, oid_langs, binary_only_oids)
    agg: dict[CellKey, list[int]] = {}
    for _path, oid, area, bucket, lang, size in entries:
        is_bin, _sz, per_lang = blob_cache[oid]
        eff_lang = lang
        if lang != "binary":
            if is_bin:
                eff_lang = "binary"
            elif "lfs" in per_lang:
                eff_lang = "lfs"
        key: CellKey = (area, bucket, eff_lang)
        cell = agg.setdefault(key, [0, 0, 0, 0, 0, 0])
        cell[0] += 1
        cell[5] += size
        if eff_lang != "binary":
            st = per_lang[eff_lang]
            cell[1] += st[0]
            cell[2] += st[1]
            cell[3] += st[2]
            cell[4] += st[3]
    return agg


def _date_in_bucket(iso_ts: str, bkey: str, granularity: str) -> bool:
    """Return True if ISO-8601 UTC timestamp `iso_ts` lies within calendar bucket `bkey`."""
    if not isinstance(iso_ts, str) or not isinstance(bkey, str) or len(iso_ts) < 10:
        return False
    try:
        d = dt.date.fromisoformat(iso_ts[:10])
        b = dt.date.fromisoformat(bkey)
    except ValueError:
        return False
    if granularity == "month":
        return d.year == b.year and d.month == b.month and b.day == 1
    if granularity == "week":
        return b.weekday() == 0 and b <= d <= b + dt.timedelta(days=6)
    if granularity == "day":
        return d == b
    return False


def _sample_indices(n: int, count: int) -> list[int]:
    """Return up to `count` evenly spaced indices in `[0, n)`, including both endpoints."""
    if n <= 0:
        return []
    k = max(1, count)
    if n <= k:
        return list(range(n))
    if k == 1:
        return [n - 1]
    step = (n - 1) / (k - 1)
    return sorted({round(i * step) for i in range(k)} | {0, n - 1})


def validate_web_data_invariants(web_data: dict[str, Any]) -> list[str]:
    """Check algebraic and structural invariants across all timelines and views."""
    errors: list[str] = []
    if web_data.get("schema_version") != WEB_DATA_SCHEMA_VERSION:
        errors.append(f"unexpected schema_version: {web_data.get('schema_version')!r}")
    prov = web_data.get("provenance", {})
    tip_commit = prov.get("tip_commit")
    latest = web_data.get("latest", {})
    if latest.get("commit") != tip_commit:
        errors.append("latest.commit != provenance.tip_commit")
    if latest.get("date") != prov.get("last_date"):
        errors.append("latest.date != provenance.last_date")
    if latest.get("commit_at") != prov.get("last_commit_at"):
        errors.append("latest.commit_at != provenance.last_commit_at")

    for section in ("own", "vendored"):
        sec = latest.get(section, {})
        if all(k in sec for k in ("lines", "blank", "comment", "sloc")):
            if sec["lines"] != sec["blank"] + sec["comment"] + sec["sloc"]:
                errors.append(f"latest.{section}.lines != blank + comment + sloc")

    by_src_bucket = latest.get("by_src_bucket", {})
    by_area_src = latest.get("by_area", {}).get("src", {})
    if isinstance(by_src_bucket, dict) and isinstance(by_area_src, dict):
        for metric in ("files", "lines", "sloc"):
            if metric in by_area_src:
                b_sum = sum(v.get(metric, 0) for v in by_src_bucket.values())
                if b_sum != by_area_src[metric]:
                    errors.append(
                        f"latest.by_src_bucket sum({metric}) {b_sum} != latest.by_area.src.{metric} {by_area_src[metric]}"
                    )

    for tl_name in ("month", "week", "recent_day"):
        tl = web_data.get("timelines", {}).get(tl_name)
        if not isinstance(tl, dict):
            errors.append(f"missing timeline {tl_name}")
            continue
        bkeys = tl.get("bucket_start", [])
        n = len(bkeys)
        if n == 0:
            errors.append(f"empty timeline {tl_name}")
            continue
        gran = tl.get("granularity")
        for field in ("commit", "commit_short", "commit_at", "commit_count"):
            arr = tl.get(field)
            if not isinstance(arr, list) or len(arr) != n:
                errors.append(f"{tl_name}.{field} length mismatch (expected {n})")
        if len(tl.get("commit", [])) != n or len(tl.get("commit_at", [])) != n or len(tl.get("commit_count", [])) != n:
            continue
        for j in range(n):
            if j > 0 and bkeys[j] <= bkeys[j - 1]:
                errors.append(f"{tl_name}.bucket_start not strictly increasing at {j}: {bkeys[j - 1]} >= {bkeys[j]}")
            if tl["commit_count"][j] < 1:
                errors.append(f"{tl_name}.commit_count[{j}] < 1")
            if not _date_in_bucket(tl["commit_at"][j], bkeys[j], gran):
                errors.append(f"{tl_name}.commit_at[{j}] ({tl['commit_at'][j]}) outside bucket {bkeys[j]}")
        if tl["commit"][-1] != tip_commit:
            errors.append(f"{tl_name}.commit[-1] != provenance.tip_commit")
        if tl["commit_at"][-1] != prov.get("last_commit_at"):
            errors.append(f"{tl_name}.commit_at[-1] != provenance.last_commit_at")

        if tl_name == "recent_day":
            w_start = tl.get("window_start")
            w_end = tl.get("window_end")
            if w_end != prov.get("last_date"):
                errors.append(f"recent_day.window_end ({w_end}) != provenance.last_date ({prov.get('last_date')})")
            if isinstance(w_start, str) and isinstance(w_end, str):
                if bkeys[0] < w_start or bkeys[-1] > w_end:
                    errors.append(
                        f"recent_day buckets [{bkeys[0]}..{bkeys[-1]}] outside [{w_start}..{w_end}]"
                    )
                anchor = tl.get("anchor")
                if anchor is not None and anchor.get("date", "") >= w_start:
                    errors.append(f"recent_day.anchor.date ({anchor.get('date')}) >= window_start ({w_start})")

        views = tl["views"]
        for v_name in ("area", "lang", "srcdir"):
            v = views[v_name]
            own_k = _own_keys(v_name)
            for j in range(n):
                s_sum = sum(v["sloc"][k][j] for k in own_k)
                l_sum = sum(v["lines"][k][j] for k in own_k)
                if s_sum != v["own_sloc"][j]:
                    errors.append(f"{tl_name}.{v_name}[{j}]: sum(own sloc) {s_sum} != own_sloc {v['own_sloc'][j]}")
                if l_sum != v["own_lines"][j]:
                    errors.append(f"{tl_name}.{v_name}[{j}]: sum(own lines) {l_sum} != own_lines {v['own_lines'][j]}")
                if v["peak_own_sloc"][j] < v["own_sloc"][j]:
                    errors.append(f"{tl_name}.{v_name}[{j}]: peak_own_sloc < own_sloc")
                if v["peak_own_lines"][j] < v["own_lines"][j]:
                    errors.append(f"{tl_name}.{v_name}[{j}]: peak_own_lines < own_lines")
                if not _date_in_bucket(v["peak_own_sloc_at"][j], bkeys[j], gran):
                    errors.append(f"{tl_name}.{v_name}.peak_own_sloc_at[{j}] outside bucket {bkeys[j]}")
                if not _date_in_bucket(v["peak_own_lines_at"][j], bkeys[j], gran):
                    errors.append(f"{tl_name}.{v_name}.peak_own_lines_at[{j}] outside bucket {bkeys[j]}")
                for s in SERIES_SPEC[v_name]:
                    k = s["key"]
                    if v["lines"][k][j] < v["sloc"][k][j]:
                        errors.append(f"{tl_name}.{v_name}.{k}[{j}]: lines < sloc")
        for j in range(n):
            if views["area"]["own_sloc"][j] != views["lang"]["own_sloc"][j]:
                errors.append(f"{tl_name}[{j}]: area.own_sloc != lang.own_sloc")
            if views["area"]["own_lines"][j] != views["lang"]["own_lines"][j]:
                errors.append(f"{tl_name}[{j}]: area.own_lines != lang.own_lines")
            if views["area"]["sloc"]["thirdparty"][j] != views["lang"]["sloc"]["thirdparty"][j]:
                errors.append(f"{tl_name}[{j}]: area.thirdparty.sloc != lang.thirdparty.sloc")
            if views["area"]["lines"]["thirdparty"][j] != views["lang"]["lines"]["thirdparty"][j]:
                errors.append(f"{tl_name}[{j}]: area.thirdparty.lines != lang.thirdparty.lines")
            if views["srcdir"]["own_sloc"][j] != views["area"]["sloc"]["src"][j]:
                errors.append(f"{tl_name}[{j}]: srcdir.own_sloc != area.src.sloc")
            if views["srcdir"]["own_lines"][j] != views["area"]["lines"]["src"][j]:
                errors.append(f"{tl_name}[{j}]: srcdir.own_lines != area.src.lines")

        if views["area"]["own_sloc"][-1] != latest["own"]["sloc"]:
            errors.append(f"{tl_name}.area.own_sloc[-1] != latest.own.sloc")
        if views["area"]["own_lines"][-1] != latest["own"]["lines"]:
            errors.append(f"{tl_name}.area.own_lines[-1] != latest.own.lines")
        if views["area"]["sloc"]["thirdparty"][-1] != latest["vendored"]["sloc"]:
            errors.append(f"{tl_name}.area.thirdparty.sloc[-1] != latest.vendored.sloc")
        if views["area"]["lines"]["thirdparty"][-1] != latest["vendored"]["lines"]:
            errors.append(f"{tl_name}.area.thirdparty.lines[-1] != latest.vendored.lines")
        for v_name, latest_key in (("area", "by_area"), ("lang", "by_lang"), ("srcdir", "by_srcdir")):
            latest_map = latest.get(latest_key, {})
            for s in SERIES_SPEC[v_name]:
                k = s["key"]
                entry = latest_map.get(k, {})
                if views[v_name]["sloc"][k][-1] != entry.get("sloc"):
                    errors.append(f"{tl_name}.{v_name}.sloc.{k}[-1] != latest.{latest_key}.{k}.sloc")
                if views[v_name]["lines"][k][-1] != entry.get("lines"):
                    errors.append(f"{tl_name}.{v_name}.lines.{k}[-1] != latest.{latest_key}.{k}.lines")
    return errors


def _diff_web_data_against_expected(
    actual: dict[str, Any],
    expected: dict[str, Any],
    *,
    max_errors: int = 50,
) -> list[str]:
    """Compare published web-data against the exact projection rebuilt from state."""
    errors: list[str] = []

    def add(msg: str) -> None:
        if len(errors) < max_errors:
            errors.append(msg)

    if actual.get("schema_version") != expected["schema_version"]:
        add(f"state_web mismatch at schema_version: got {actual.get('schema_version')!r}, expected {expected['schema_version']!r}")

    for section in ("provenance", "timeline_config", "baselines", "latest"):
        act_sec = actual.get(section)
        exp_sec = expected[section]
        if not isinstance(act_sec, dict):
            add(f"state_web mismatch at {section}: not an object")
            continue
        for k in sorted(set(act_sec.keys()) | set(exp_sec.keys())):
            if act_sec.get(k) != exp_sec.get(k):
                add(f"state_web mismatch at {section}.{k}")

    if actual.get("series") != expected["series"]:
        add("state_web mismatch at series")

    act_tls = actual.get("timelines", {})
    for tl_name in ("month", "week", "recent_day"):
        act_tl = act_tls.get(tl_name)
        exp_tl = expected["timelines"][tl_name]
        if not isinstance(act_tl, dict):
            add(f"state_web mismatch at timelines.{tl_name}: missing or not an object")
            continue
        meta_keys = ["granularity", "bucket_start", "commit", "commit_short", "commit_at", "commit_count"]
        if tl_name == "recent_day":
            meta_keys.extend(["window_days", "window_start", "window_end", "anchor"])
        for k in meta_keys:
            if act_tl.get(k) != exp_tl.get(k):
                add(f"state_web mismatch at timelines.{tl_name}.{k}")
        act_views = act_tl.get("views", {})
        for v_name in ("area", "lang", "srcdir"):
            act_v = act_views.get(v_name)
            exp_v = exp_tl["views"][v_name]
            if not isinstance(act_v, dict):
                add(f"state_web mismatch at timelines.{tl_name}.views.{v_name}: missing")
                continue
            for arr_key in (
                "own_sloc",
                "own_lines",
                "peak_own_sloc",
                "peak_own_sloc_at",
                "peak_own_sloc_commit",
                "peak_own_lines",
                "peak_own_lines_at",
                "peak_own_lines_commit",
            ):
                act_arr = act_v.get(arr_key)
                exp_arr = exp_v[arr_key]
                if act_arr != exp_arr:
                    if isinstance(act_arr, list) and len(act_arr) == len(exp_arr):
                        j = next(i for i, (a, b) in enumerate(zip(act_arr, exp_arr)) if a != b)
                        add(
                            f"state_web mismatch at timelines.{tl_name}.views.{v_name}.{arr_key}[{j}]: "
                            f"got {act_arr[j]!r}, expected {exp_arr[j]!r}"
                        )
                    else:
                        add(f"state_web mismatch at timelines.{tl_name}.views.{v_name}.{arr_key}")
            for metric in ("sloc", "lines"):
                act_m = act_v.get(metric, {})
                exp_m = exp_v[metric]
                for s in SERIES_SPEC[v_name]:
                    k = s["key"]
                    act_arr = act_m.get(k)
                    exp_arr = exp_m[k]
                    if act_arr != exp_arr:
                        if isinstance(act_arr, list) and len(act_arr) == len(exp_arr):
                            j = next(i for i, (a, b) in enumerate(zip(act_arr, exp_arr)) if a != b)
                            add(
                                f"state_web mismatch at timelines.{tl_name}.views.{v_name}.{metric}.{k}[{j}]: "
                                f"got {act_arr[j]!r}, expected {exp_arr[j]!r}"
                            )
                        else:
                            add(f"state_web mismatch at timelines.{tl_name}.views.{v_name}.{metric}.{k}")
    return errors


def verify_state_and_web_data(
    repo: Path,
    *,
    state_path: Path | None,
    web_data_path: Path | None,
    sample_weeks: int = 8,
) -> dict[str, Any]:
    """Cross-check state and web-data against independent `ls-tree` + `git rev-list` chains.

    For every sampled tree, compares both state aggregates (when `--state` is
    provided) and published web-data per-series projections, peak metadata,
    `latest` breakdowns, `recent_day.anchor`, and `baselines.end_of_2025`
    directly against independently counted Git trees (`git ls-tree` +
    `git cat-file`). When both state and web-data are supplied, also checks
    that the full web-data payload matches the exact projection rebuilt from
    the verified state records.
    """
    report: dict[str, Any] = {
        "ok": True,
        "tree_checks": [],
        "week_checks": [],
        "web_checks": [],
        "invariant_errors": [],
        "web_data_errors": [],
    }
    records: list[dict[str, Any]] | None = None
    web_data: dict[str, Any] | None = None

    if state_path is not None:
        records, err = load_state_file(state_path)
        if err is not None:
            report["ok"] = False
            report["state_error"] = err
            return report

    if web_data_path is not None:
        try:
            web_data = json.loads(web_data_path.read_text(encoding="utf-8"))
        except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
            report["ok"] = False
            report["web_data_errors"].append(f"failed to load web_data: {exc}")
            return report
        inv_errors = validate_web_data_invariants(web_data)
        report["invariant_errors"] = inv_errors
        if inv_errors:
            report["ok"] = False

    by_sha: dict[str, dict[str, Any]] | None = (
        {r["sha"]: r for r in records} if records is not None else None
    )
    tree_cache: dict[str, dict[CellKey, list[int]]] = {}
    proj_cache: dict[str, dict[str, dict[str, dict[str, int]]]] = {}
    meta_cache: dict[str, tuple[int, str]] = {}
    tree_check_records: dict[str, dict[str, Any]] = {}

    def _get_tree(sha: str) -> tuple[dict[CellKey, list[int]], dict[str, dict[str, dict[str, int]]]]:
        agg = tree_cache.get(sha)
        if agg is None:
            agg = independent_tree_agg(repo, sha)
            proj = _project_commit_views(agg)
            tree_cache[sha] = agg
            proj_cache[sha] = proj
            state_match: bool | None = None
            if by_sha is not None:
                rec = by_sha.get(sha)
                if rec is None:
                    state_match = False
                    report["web_data_errors"].append(f"commit {sha} referenced in web_data is missing from state")
                else:
                    state_match = rec["agg"] == agg
                if not state_match:
                    report["ok"] = False
            tree_check_records[sha] = {
                "commit": sha,
                "cells": len(agg),
                "state_match": state_match,
                "web_match": None,
                "match": state_match is not False,
            }
        return agg, proj_cache[sha]

    def _record_web_tree_match(sha: str, matched: bool) -> None:
        entry = tree_check_records.get(sha)
        if entry is not None:
            if entry["web_match"] is None:
                entry["web_match"] = matched
            else:
                entry["web_match"] = entry["web_match"] and matched
            entry["match"] = (entry["state_match"] is not False) and (entry["web_match"] is not False)
        if not matched:
            report["ok"] = False

    def _get_commit_meta(sha: str) -> tuple[int, str]:
        meta = meta_cache.get(sha)
        if meta is None:
            raw = run_git(repo, "show", "-s", "--format=%ct%x01%s", sha)
            parts = raw.rstrip(b"\r\n").split(b"\x01", 1)
            ct = int(parts[0].decode("ascii"))
            subject = parts[1].decode("utf-8", "replace") if len(parts) > 1 else ""
            meta = (ct, subject)
            meta_cache[sha] = meta
        return meta

    def _check_bucket_against_tree(tl_name: str, tl: dict[str, Any], idx: int) -> None:
        sha = tl["commit"][idx]
        bkey = tl["bucket_start"][idx]
        gran = tl["granularity"]
        bucket_errs: list[str] = []
        try:
            _agg, actual_proj = _get_tree(sha)
            ct, _subj = _get_commit_meta(sha)
        except LocHistoryError as exc:
            err_msg = f"{tl_name}[{idx}] ({sha}): failed independent Git lookup: {exc}"
            report["web_data_errors"].append(err_msg)
            report["web_checks"].append({"target": f"{tl_name}[{idx}]", "bucket_start": bkey, "commit": sha, "match": False})
            report["ok"] = False
            return

        if tl["commit_short"][idx] != sha[:9]:
            bucket_errs.append(f"{tl_name}[{idx}].commit_short mismatch: got {tl['commit_short'][idx]!r}, expected {sha[:9]!r}")
        expected_at = _utc_iso(ct)
        if tl["commit_at"][idx] != expected_at:
            bucket_errs.append(f"{tl_name}[{idx}].commit_at mismatch: got {tl['commit_at'][idx]!r}, expected {expected_at!r}")

        views = tl["views"]
        for v_name in ("area", "lang", "srcdir"):
            view = views[v_name]
            exp_view = actual_proj[v_name]
            exp_totals = _view_totals(exp_view, v_name)
            for metric in ("sloc", "lines"):
                for s in SERIES_SPEC[v_name]:
                    k = s["key"]
                    got_val = view[metric][k][idx]
                    exp_val = exp_view[metric][k]
                    if got_val != exp_val:
                        bucket_errs.append(
                            f"{tl_name}[{idx}].{v_name}.{metric}.{k} ({sha[:9]}): got {got_val}, expected {exp_val}"
                        )
            if view["own_sloc"][idx] != exp_totals["own_sloc"]:
                bucket_errs.append(
                    f"{tl_name}[{idx}].{v_name}.own_sloc ({sha[:9]}): got {view['own_sloc'][idx]}, expected {exp_totals['own_sloc']}"
                )
            if view["own_lines"][idx] != exp_totals["own_lines"]:
                bucket_errs.append(
                    f"{tl_name}[{idx}].{v_name}.own_lines ({sha[:9]}): got {view['own_lines'][idx]}, expected {exp_totals['own_lines']}"
                )

        _record_web_tree_match(sha, len(bucket_errs) == 0)

        # Independently verify peak metadata for this bucket against its declared peak commit tree.
        peak_errs: list[str] = []
        for v_name in ("area", "lang", "srcdir"):
            view = views[v_name]
            for metric, at_field, commit_field, total_key in (
                ("peak_own_sloc", "peak_own_sloc_at", "peak_own_sloc_commit", "own_sloc"),
                ("peak_own_lines", "peak_own_lines_at", "peak_own_lines_commit", "own_lines"),
            ):
                p_sha = view[commit_field][idx]
                p_at = view[at_field][idx]
                p_val = view[metric][idx]
                try:
                    _p_agg, p_proj = _get_tree(p_sha)
                    p_ct, _p_subj = _get_commit_meta(p_sha)
                except LocHistoryError as exc:
                    peak_errs.append(f"{tl_name}[{idx}].{v_name}.{commit_field} ({p_sha}): Git lookup failed: {exc}")
                    continue
                exp_p_val = _view_totals(p_proj[v_name], v_name)[total_key]
                exp_p_at = _utc_iso(p_ct)
                this_peak_ok = True
                if p_val != exp_p_val:
                    peak_errs.append(
                        f"{tl_name}[{idx}].{v_name}.{metric} ({p_sha[:9]}): got {p_val}, expected {exp_p_val}"
                    )
                    this_peak_ok = False
                if p_at != exp_p_at:
                    peak_errs.append(
                        f"{tl_name}[{idx}].{v_name}.{at_field} ({p_sha[:9]}): got {p_at!r}, expected {exp_p_at!r}"
                    )
                    this_peak_ok = False
                if not _date_in_bucket(exp_p_at, bkey, gran):
                    peak_errs.append(
                        f"{tl_name}[{idx}].{v_name}.{commit_field} ({p_sha[:9]}, {exp_p_at}) outside bucket {bkey}"
                    )
                    this_peak_ok = False
                _record_web_tree_match(p_sha, this_peak_ok)

        all_errs = bucket_errs + peak_errs
        report["web_checks"].append({
            "target": f"{tl_name}[{idx}]",
            "bucket_start": bkey,
            "commit": sha,
            "match": len(all_errs) == 0,
        })
        if all_errs:
            report["web_data_errors"].extend(all_errs)
            report["ok"] = False

    if web_data is not None:
        try:
            prov = web_data["provenance"]
            tip_sha = prov["tip_commit"]
            if records is not None and tip_sha != records[-1]["sha"]:
                report["web_data_errors"].append(
                    f"provenance.tip_commit ({tip_sha}) != state tip_commit ({records[-1]['sha']})"
                )
                report["ok"] = False

            # 1. Sampled week timeline: independent rev-list + independent tree & per-series checks.
            week_tl = web_data["timelines"]["week"]
            n_w = len(week_tl["bucket_start"])
            for idx in _sample_indices(n_w, sample_weeks):
                sha = week_tl["commit"][idx]
                monday = dt.date.fromisoformat(week_tl["bucket_start"][idx])
                week_end_ts = (
                    dt.datetime(monday.year, monday.month, monday.day, tzinfo=UTC)
                    + dt.timedelta(days=7)
                    - dt.timedelta(seconds=1)
                )
                derived = run_git(
                    repo,
                    "rev-list",
                    "--first-parent",
                    "--max-count=1",
                    f"--before={week_end_ts.strftime('%Y-%m-%dT%H:%M:%SZ')}",
                    tip_sha,
                ).decode("ascii").strip()
                week_ok = derived == sha
                report["week_checks"].append({
                    "week_start": week_tl["bucket_start"][idx],
                    "expected": sha,
                    "git_derived": derived,
                    "match": week_ok,
                })
                if not week_ok:
                    report["ok"] = False
                _check_bucket_against_tree("week", week_tl, idx)

            # 2. Sampled month & recent_day timelines against independent Git trees.
            sub_samples = max(3, sample_weeks // 2)
            for tl_name in ("month", "recent_day"):
                tl = web_data["timelines"][tl_name]
                for idx in _sample_indices(len(tl["bucket_start"]), sub_samples):
                    _check_bucket_against_tree(tl_name, tl, idx)

            # 3. Validate recent_day.anchor against its independent Git tree.
            anchor = web_data["timelines"]["recent_day"].get("anchor")
            if anchor is not None:
                a_sha = anchor["commit"]
                _a_agg, a_proj = _get_tree(a_sha)
                a_ct, _a_subj = _get_commit_meta(a_sha)
                a_errs: list[str] = []
                if anchor.get("commit_short") != a_sha[:9]:
                    a_errs.append("recent_day.anchor.commit_short mismatch")
                if anchor.get("commit_at") != _utc_iso(a_ct):
                    a_errs.append("recent_day.anchor.commit_at mismatch")
                if anchor.get("date") != _utc_date(a_ct).isoformat():
                    a_errs.append("recent_day.anchor.date mismatch")
                for v_name in ("area", "lang", "srcdir"):
                    exp_av = {
                        "sloc": dict(a_proj[v_name]["sloc"]),
                        "lines": dict(a_proj[v_name]["lines"]),
                        **_view_totals(a_proj[v_name], v_name),
                    }
                    if anchor.get("views", {}).get(v_name) != exp_av:
                        a_errs.append(f"recent_day.anchor.views.{v_name} mismatch against independent tree {a_sha[:9]}")
                _record_web_tree_match(a_sha, len(a_errs) == 0)
                report["web_checks"].append({"target": "recent_day.anchor", "commit": a_sha, "match": len(a_errs) == 0})
                if a_errs:
                    report["web_data_errors"].extend(a_errs)
                    report["ok"] = False

            # 4. Validate baselines.end_of_2025 against its independent Git tree.
            b25 = web_data.get("baselines", {}).get("end_of_2025")
            if b25 is not None:
                b_sha = b25["commit"]
                _b_agg, b_proj = _get_tree(b_sha)
                b_ct, _b_subj = _get_commit_meta(b_sha)
                b_errs: list[str] = []
                if b25.get("commit_short") != b_sha[:9]:
                    b_errs.append("baselines.end_of_2025.commit_short mismatch")
                if b25.get("commit_at") != _utc_iso(b_ct):
                    b_errs.append("baselines.end_of_2025.commit_at mismatch")
                if b25.get("date") != _utc_date(b_ct).isoformat():
                    b_errs.append("baselines.end_of_2025.date mismatch")
                for v_name in ("area", "lang", "srcdir"):
                    exp_bv = _view_totals(b_proj[v_name], v_name)
                    if b25.get("views", {}).get(v_name) != exp_bv:
                        b_errs.append(f"baselines.end_of_2025.views.{v_name} mismatch against independent tree {b_sha[:9]}")
                _record_web_tree_match(b_sha, len(b_errs) == 0)
                report["web_checks"].append({"target": "baselines.end_of_2025", "commit": b_sha, "match": len(b_errs) == 0})
                if b_errs:
                    report["web_data_errors"].extend(b_errs)
                    report["ok"] = False

            # 5. Validate latest breakdown directly against independent tip tree.
            tip_agg, _tip_proj = _get_tree(tip_sha)
            tip_ct, tip_subj = _get_commit_meta(tip_sha)
            tip_unclassified = inspect_tip_unclassified(repo, tip_sha)
            expected_latest = _build_latest_breakdown(
                {"sha": tip_sha, "ct": tip_ct, "subject": tip_subj, "agg": tip_agg},
                tip_unclassified,
            )
            latest_errs: list[str] = []
            act_latest = web_data.get("latest", {})
            for k in sorted(set(act_latest.keys()) | set(expected_latest.keys())):
                if act_latest.get(k) != expected_latest.get(k):
                    latest_errs.append(f"latest.{k} mismatch against independent tip tree {tip_sha[:9]}")
            _record_web_tree_match(tip_sha, len(latest_errs) == 0)
            report["web_checks"].append({"target": "latest", "commit": tip_sha, "match": len(latest_errs) == 0})
            if latest_errs:
                report["web_data_errors"].extend(latest_errs)
                report["ok"] = False

            # 6. When state is also supplied, verify exact end-to-end projection consistency
            # across every point of every timeline, peak, baseline, anchor, and latest breakdown.
            if records is not None:
                tl_cfg = web_data.get("timeline_config", {})
                era_split = tl_cfg.get("era_split_date", DEFAULT_ERA_SPLIT_DATE)
                recent_days = tl_cfg.get("recent_window_days", DEFAULT_RECENT_WINDOW_DAYS)
                ref_label = prov.get("ref", "")
                if not isinstance(recent_days, int) or isinstance(recent_days, bool) or recent_days < 1:
                    diff_errs = [f"invalid timeline_config.recent_window_days: {recent_days!r}"]
                else:
                    expected_web = build_web_data(
                        records,
                        ref_label=ref_label if isinstance(ref_label, str) else "",
                        unclassified_files=tip_unclassified,
                        era_split_date=era_split if isinstance(era_split, str) else DEFAULT_ERA_SPLIT_DATE,
                        recent_window_days=recent_days,
                    )
                    diff_errs = _diff_web_data_against_expected(web_data, expected_web)
                report["web_checks"].append({"target": "state_web_exact", "match": len(diff_errs) == 0})
                if diff_errs:
                    report["web_data_errors"].extend(diff_errs)
                    report["ok"] = False
        except (KeyError, TypeError, ValueError, IndexError, LocHistoryError) as exc:
            report["web_data_errors"].append(f"web_data verification error: {exc}")
            report["ok"] = False
    elif records is not None:
        n_c = len(records)
        for idx in _sample_indices(n_c, sample_weeks):
            _get_tree(records[idx]["sha"])

    report["tree_checks"] = list(tree_check_records.values())
    return report


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def _cmd_build(args: argparse.Namespace) -> int:
    repo = Path(args.repo).resolve()
    state_path = Path(args.state).resolve() if args.state else None
    out_path = Path(args.out).resolve() if args.out else None
    csv_dir = Path(args.csv_dir).resolve() if args.csv_dir else None
    run_report_path = Path(args.run_report).resolve() if args.run_report else None

    _state, web_data, report = build_or_update(
        repo,
        rev=args.rev,
        ref_label=args.ref_label,
        state_path=state_path,
        out_path=out_path,
        csv_dir=csv_dir,
        force_rebuild=args.force_rebuild,
        era_split_date=args.era_split_date,
        recent_window_days=args.recent_days,
        pretty=args.pretty,
    )
    if run_report_path is not None:
        _atomic_write_json(run_report_path, report, compact=False)

    latest_own = web_data["latest"]["own"]
    print(
        f"[loc_history] mode={report['mode']} tip={report['tip_commit'][:9]} "
        f"commits={report['commits_total']} scanned={report['commits_scanned']} "
        f"blobs_read={report['blobs_read']} own_sloc={latest_own['sloc']} "
        f"own_lines={latest_own['lines']} elapsed={report['elapsed_seconds']}s",
        file=sys.stderr,
    )
    if report["rebuild_reason"]:
        print(f"[loc_history] rebuild_reason: {report['rebuild_reason']}", file=sys.stderr)
    return 0


def _cmd_verify(args: argparse.Namespace) -> int:
    repo = Path(args.repo).resolve()
    ok = True
    summary: dict[str, Any] = {"reconcile": [], "chain_verify": None}

    revs = args.rev if args.rev else ["HEAD"]
    for rev in revs:
        res = reconcile_c_family_commit(repo, rev)
        summary["reconcile"].append(res)
        status = "OK" if res["mismatch_count"] == 0 else "MISMATCH"
        print(
            f"[verify:c-family] {rev} ({res['commit'][:9]}): "
            f"{res['files_checked']} files, mine={res['mine_total']}, "
            f"proj={res['proj_total']}, mismatches={res['mismatch_count']} [{status}]",
            file=sys.stderr,
        )
        if res["mismatch_count"] > 0:
            ok = False
            for m in res["mismatches"][:10]:
                print(
                    f"  MISMATCH {m['path']}: mine={m['mine_code']} proj={m['proj_code']} "
                    f"delta={m['delta']:+d} lines={m['diff_lines']}",
                    file=sys.stderr,
                )

    if args.state or args.web_data:
        chain_res = verify_state_and_web_data(
            repo,
            state_path=Path(args.state).resolve() if args.state else None,
            web_data_path=Path(args.web_data).resolve() if args.web_data else None,
            sample_weeks=args.sample_weeks,
        )
        summary["chain_verify"] = chain_res
        if not chain_res["ok"]:
            ok = False
        print(
            f"[verify:chains] ok={chain_res['ok']} "
            f"trees={len(chain_res['tree_checks'])} "
            f"weeks={len(chain_res['week_checks'])} "
            f"web_checks={len(chain_res['web_checks'])} "
            f"invariant_errors={len(chain_res['invariant_errors'])} "
            f"web_data_errors={len(chain_res['web_data_errors'])}",
            file=sys.stderr,
        )
        for err in chain_res["invariant_errors"][:10]:
            print(f"  INVARIANT ERROR: {err}", file=sys.stderr)
        for err in chain_res["web_data_errors"][:10]:
            print(f"  WEB DATA ERROR: {err}", file=sys.stderr)

    if args.json_out:
        _atomic_write_json(Path(args.json_out).resolve(), summary, compact=False)
    return 0 if ok else 1


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Incremental first-parent LOC history collector, web-data builder, and verifier."
    )
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_build = sub.add_parser("build", help="Bootstrap or incrementally update state and web-data JSON.")
    p_build.add_argument("--repo", default=".", help="Path to Git repository (default: .)")
    p_build.add_argument("--rev", default="HEAD", help="Target Git revision, including detached HEAD (default: HEAD)")
    p_build.add_argument("--ref-label", default=None, help="Display label for provenance.ref (defaults to --rev)")
    p_build.add_argument("--state", required=True, help="Path to JSON incremental state file")
    p_build.add_argument("--out", required=True, help="Path to output web-data JSON file")
    p_build.add_argument("--csv-dir", default=None, help="Optional directory to also export CSV tables")
    p_build.add_argument("--run-report", default=None, help="Optional path to write JSON run telemetry")
    p_build.add_argument("--force-rebuild", action="store_true", help="Ignore existing state and rebuild from root")
    p_build.add_argument("--era-split-date", default=DEFAULT_ERA_SPLIT_DATE, help="Historical era split YYYY-MM-DD")
    p_build.add_argument("--recent-days", type=int, default=DEFAULT_RECENT_WINDOW_DAYS, help="Rolling daily recent window in days")
    p_build.add_argument("--pretty", action="store_true", help="Pretty-print JSON outputs")
    p_build.set_defaults(func=_cmd_build)

    p_verify = sub.add_parser("verify", help="Run independent C-family reconciliation and chain checks.")
    p_verify.add_argument("--repo", default=".", help="Path to Git repository (default: .)")
    p_verify.add_argument("--rev", action="append", help="Revision(s) for per-file C-family reconciliation (repeatable; default HEAD)")
    p_verify.add_argument("--state", default=None, help="State JSON file to cross-check against independent ls-tree")
    p_verify.add_argument("--web-data", default=None, help="Web-data JSON file to verify invariants and weekly commits")
    p_verify.add_argument("--sample-weeks", type=int, default=8, help="Number of active weeks/commits to sample")
    p_verify.add_argument("--json-out", default=None, help="Optional path to write verification report JSON")
    p_verify.set_defaults(func=_cmd_verify)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except LocHistoryError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
