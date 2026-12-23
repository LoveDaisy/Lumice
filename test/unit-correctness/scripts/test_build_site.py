"""Unit and integration tests for scripts/build_site.py and the Lumice static site."""
from __future__ import annotations

import hashlib
import json
import re
import subprocess
import sys
import threading
import urllib.error
import urllib.request
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import build_site  # noqa: E402


def _minimal_loc_payload() -> dict:
    return {
        "schema_version": 1,
        "provenance": {
            "ref": "main",
            "root_commit": "0" * 40,
            "tip_commit": "a" * 40,
            "tip_short": "aaaaaaaaa",
            "tip_subject": "Test commit",
            "first_commit_at": "2026-01-01T00:00:00Z",
            "last_commit_at": "2026-06-01T00:00:00Z",
            "first_date": "2026-01-01",
            "last_date": "2026-06-01",
            "first_parent_commits": 2,
            "merge_commits": 0,
            "ruler_version": "v3",
            "ruler_fingerprint": "deadbeef",
            "timezone": "UTC",
        },
        "timeline_config": {
            "era_split_date": "2026-02-20",
            "recent_window_days": 180,
            "code_families": ["cpp", "script", "config"],
        },
        "series": {
            "area": [{"key": "src", "label": "src/", "short": "src/", "own": True, "role": "primary"}],
            "lang": [{"key": "cpp", "label": "C++", "short": "C++", "own": True, "role": "primary"}],
            "srcdir": [{"key": "presenter", "label": "src/presenter", "short": "presenter", "own": True, "role": "primary"}],
        },
        "baselines": {"end_of_2025": None},
        "latest": {
            "commit": "a" * 40,
            "commit_short": "aaaaaaaaa",
            "commit_at": "2026-06-01T00:00:00Z",
            "date": "2026-06-01",
            "subject": "Test commit",
            "own": {"files": 1, "lines": 120, "blank": 10, "comment": 10, "sloc": 100, "bytes": 4000},
            "vendored": {"files": 0, "lines": 0, "blank": 0, "comment": 0, "sloc": 0, "bytes": 0},
            "non_code": {
                "doc": {"files": 0, "lines": 0, "blank": 0, "comment": 0, "code": 0, "bytes": 0},
                "data": {"files": 0, "lines": 0, "blank": 0, "comment": 0, "code": 0, "bytes": 0},
                "text": {"files": 0, "lines": 0, "blank": 0, "comment": 0, "code": 0, "bytes": 0},
                "binary": {"files": 0, "bytes": 0},
            },
            "by_area": {"src": {"files": 1, "lines": 120, "sloc": 100}},
            "by_lang": {"cpp": {"files": 1, "lines": 120, "sloc": 100}},
            "by_srcdir": {"presenter": {"files": 1, "lines": 120, "sloc": 100}},
            "by_src_bucket": {"src/presenter": {"files": 1, "lines": 120, "sloc": 100}},
            "unclassified_files": [],
        },
        "timelines": {
            "month": {
                "granularity": "month",
                "bucket_start": ["2026-06-01"],
                "commit": ["a" * 40],
                "commit_short": ["aaaaaaaaa"],
                "commit_at": ["2026-06-01T00:00:00Z"],
                "commit_count": [1],
                "views": {
                    "area": {"sloc": {"src": [100]}, "lines": {"src": [120]}, "own_sloc": [100], "own_lines": [120],
                             "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                             "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                    "lang": {"sloc": {"cpp": [100]}, "lines": {"cpp": [120]}, "own_sloc": [100], "own_lines": [120],
                             "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                             "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                    "srcdir": {"sloc": {"presenter": [100]}, "lines": {"presenter": [120]}, "own_sloc": [100], "own_lines": [120],
                               "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                               "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                },
            },
            "week": {
                "granularity": "week",
                "bucket_start": ["2026-06-01"],
                "commit": ["a" * 40],
                "commit_short": ["aaaaaaaaa"],
                "commit_at": ["2026-06-01T00:00:00Z"],
                "commit_count": [1],
                "views": {
                    "area": {"sloc": {"src": [100]}, "lines": {"src": [120]}, "own_sloc": [100], "own_lines": [120],
                             "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                             "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                    "lang": {"sloc": {"cpp": [100]}, "lines": {"cpp": [120]}, "own_sloc": [100], "own_lines": [120],
                             "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                             "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                    "srcdir": {"sloc": {"presenter": [100]}, "lines": {"presenter": [120]}, "own_sloc": [100], "own_lines": [120],
                               "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                               "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                },
            },
            "recent_day": {
                "granularity": "day",
                "window_days": 180,
                "window_start": "2025-12-04",
                "window_end": "2026-06-01",
                "anchor": None,
                "bucket_start": ["2026-06-01"],
                "commit": ["a" * 40],
                "commit_short": ["aaaaaaaaa"],
                "commit_at": ["2026-06-01T00:00:00Z"],
                "commit_count": [1],
                "views": {
                    "area": {"sloc": {"src": [100]}, "lines": {"src": [120]}, "own_sloc": [100], "own_lines": [120],
                             "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                             "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                    "lang": {"sloc": {"cpp": [100]}, "lines": {"cpp": [120]}, "own_sloc": [100], "own_lines": [120],
                             "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                             "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                    "srcdir": {"sloc": {"presenter": [100]}, "lines": {"presenter": [120]}, "own_sloc": [100], "own_lines": [120],
                               "peak_own_sloc": [100], "peak_own_sloc_at": ["2026-06-01T00:00:00Z"], "peak_own_sloc_commit": ["a" * 40],
                               "peak_own_lines": [120], "peak_own_lines_at": ["2026-06-01T00:00:00Z"], "peak_own_lines_commit": ["a" * 40]},
                },
            },
        },
    }


@pytest.mark.parametrize(
    "raw,expected",
    [
        ("/Lumice/", "/Lumice/"),
        ("Lumice", "/Lumice/"),
        ("/Lumice", "/Lumice/"),
        ("//Lumice//sub", "/Lumice/sub/"),
        ("/", "/"),
        ("", "/"),
    ],
)
def test_normalize_base_path(raw: str, expected: str) -> None:
    assert build_site.normalize_base_path(raw) == expected


def test_build_stages_routes_assets_and_preserves_bench_data_byte_identical(tmp_path: Path) -> None:
    out_dir = tmp_path / "gh-pages"
    bench_file = out_dir / "bench" / "data.js"
    bench_file.parent.mkdir(parents=True)
    # Deliberately preserve non-standard whitespace/formatting and trailing bytes
    original_bench_bytes = b'window.BENCHMARK_DATA = {\r\n  "lastUpdate": 12345,\n  "entries": {}  };\n'
    bench_file.write_bytes(original_bench_bytes)
    original_sha = hashlib.sha256(original_bench_bytes).hexdigest()

    headroom_file = out_dir / "headroom" / "state.json"
    headroom_file.parent.mkdir(parents=True)
    headroom_file.write_text('{"keep": true}\n', encoding="utf-8")

    loc_src = tmp_path / "loc_history.json"
    loc_src.write_text(json.dumps(_minimal_loc_payload()), encoding="utf-8")

    summary = build_site.build_site(
        repo_root=REPO_ROOT,
        out_dir=out_dir,
        base_path="/Lumice/",
        loc_data=loc_src,
    )

    # Protected bench/data.js and headroom/* must remain byte-for-byte identical.
    assert bench_file.read_bytes() == original_bench_bytes
    assert hashlib.sha256(bench_file.read_bytes()).hexdigest() == original_sha
    assert summary["protected_preserved"]["bench/data.js"]["sha256"] == original_sha
    assert headroom_file.read_text(encoding="utf-8") == '{"keep": true}\n'

    # Required site routes and manifest exist.
    assert (out_dir / ".nojekyll").is_file()
    assert (out_dir / "index.html").is_file()
    assert (out_dir / "bench" / "index.html").is_file()
    assert (out_dir / "loc" / "index.html").is_file()
    assert (out_dir / "loc" / "data" / "loc_history.json").read_bytes() == loc_src.read_bytes()

    manifest = json.loads((out_dir / "site-manifest.json").read_text(encoding="utf-8"))
    manifest_paths = {item["path"] for item in manifest["files"]}
    assert "bench/data.js" not in manifest_paths
    assert "index.html" in manifest_paths
    assert "bench/index.html" in manifest_paths
    assert "loc/index.html" in manifest_paths
    assert "loc/data/loc_history.json" in manifest_paths

    # Every staged scientific image is byte-identical to its repo source.
    for repo_rel, out_rel in build_site.STAGED_MEDIA:
        assert (out_dir / out_rel).read_bytes() == (REPO_ROOT / repo_rel).read_bytes()

    # Built HTML must have zero unresolved placeholders and zero root-absolute internal links.
    for html_rel in ("index.html", "bench/index.html", "loc/index.html"):
        html = (out_dir / html_rel).read_text(encoding="utf-8")
        assert "{{" not in html and "}}" not in html
        assert '<meta name="lumice-base" content="/Lumice/">' in html
        assert not re.search(r'(?:href|src)="/(?:assets|bench|loc)/', html)


def test_build_refuses_to_overwrite_existing_bench_data(tmp_path: Path) -> None:
    out_dir = tmp_path / "site"
    existing = out_dir / "bench" / "data.js"
    existing.parent.mkdir(parents=True)
    existing.write_bytes(b"window.BENCHMARK_DATA = { existing: 1 };\n")

    external = tmp_path / "external_data.js"
    external.write_bytes(b"window.BENCHMARK_DATA = { other: 2 };\n")

    with pytest.raises(build_site.SiteBuildError, match="Refusing to overwrite existing protected file"):
        build_site.build_site(
            repo_root=REPO_ROOT,
            out_dir=out_dir,
            base_path="/Lumice/",
            bench_data_src=external,
        )
    assert existing.read_bytes() == b"window.BENCHMARK_DATA = { existing: 1 };\n"


def test_build_validates_loc_schema_version(tmp_path: Path) -> None:
    bad_loc = tmp_path / "bad_loc.json"
    bad_loc.write_text(json.dumps({"schema_version": 99}), encoding="utf-8")

    with pytest.raises(build_site.SiteBuildError, match="schema_version=99"):
        build_site.build_site(
            repo_root=REPO_ROOT,
            out_dir=tmp_path / "out",
            loc_data=bad_loc,
        )


def test_preview_server_enforces_base_path_and_serves_external_bench_data(tmp_path: Path) -> None:
    out_dir = tmp_path / "built"
    loc_src = tmp_path / "loc.json"
    loc_src.write_text(json.dumps(_minimal_loc_payload()), encoding="utf-8")
    build_site.build_site(
        repo_root=REPO_ROOT,
        out_dir=out_dir,
        base_path="/Lumice/",
        loc_data=loc_src,
    )

    ext_bench = tmp_path / "ext_bench_data.js"
    ext_bytes = b'window.BENCHMARK_DATA = {"lastUpdate": 1, "entries": {}};\n'
    ext_bench.write_bytes(ext_bytes)

    server = build_site.create_preview_server(
        out_dir,
        base_path="/Lumice/",
        host="127.0.0.1",
        port=0,
        bench_data_file=ext_bench,
        quiet=True,
    )
    port = server.server_address[1]
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        base = f"http://127.0.0.1:{port}"
        for route in ("/Lumice/", "/Lumice/bench/", "/Lumice/loc/", "/Lumice/assets/tokens.css"):
            with urllib.request.urlopen(base + route, timeout=5) as resp:
                assert resp.status == 200
                assert len(resp.read()) > 0

        # External bench/data.js served verbatim without copying into out_dir.
        with urllib.request.urlopen(base + "/Lumice/bench/data.js", timeout=5) as resp:
            assert resp.status == 200
            assert resp.read() == ext_bytes
        assert not (out_dir / "bench" / "data.js").exists()

        # Requests outside /Lumice/ must 404 to catch broken root-relative links.
        for wrong in ("/assets/tokens.css", "/bench/", "/loc/"):
            with pytest.raises(urllib.error.HTTPError) as exc_info:
                urllib.request.urlopen(base + wrong, timeout=5)
            assert exc_info.value.code == 404
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=5)


def test_bilingual_i18n_dictionary_key_parity() -> None:
    """Verify site/assets/i18n.js defines the exact same key set for en and zh."""
    i18n_path = REPO_ROOT / "site" / "assets" / "i18n.js"
    node_script = (
        f"import({json.dumps(i18n_path.as_uri())}).then(m => {{"
        "const en = Object.keys(m.STRINGS.en).sort();"
        "const zh = Object.keys(m.STRINGS.zh).sort();"
        "const missingZh = en.filter(k => !zh.includes(k));"
        "const missingEn = zh.filter(k => !en.includes(k));"
        "console.log(JSON.stringify({enCount: en.length, zhCount: zh.length, missingZh, missingEn}));"
        "});"
    )
    try:
        proc = subprocess.run(["node", "-e", node_script], capture_output=True, text=True, check=True)
    except FileNotFoundError:
        pytest.skip("node not available in this environment")
    result = json.loads(proc.stdout)
    assert result["enCount"] > 100
    assert result["missingZh"] == []
    assert result["missingEn"] == []
