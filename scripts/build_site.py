#!/usr/bin/env python3
"""Reproducible static site builder and local preview server for the Lumice web site.

Builds the unified bilingual site (`/`, `/bench/`, `/loc/`) from `site/`, stages
selected scientific images from `doc/figs/` and `resources/` verbatim, optionally
places a generated LOC web-data JSON (`schema_version == 1`) at
`loc/data/loc_history.json`, and strictly preserves any existing `bench/data.js`
(byte-for-byte identical) so `benchmark-action/github-action-benchmark@v1`
history on `gh-pages` is never altered.

Subcommands
-----------
  build    Stage site-owned files into an output directory.
  preview  Serve a built site strictly mounted under `--base-path` (default `/Lumice/`).
"""

from __future__ import annotations

import argparse
import functools
import hashlib
import http.server
import json
import mimetypes
import os
import posixpath
import shutil
import socketserver
import subprocess
import sys
import urllib.parse
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent

# Curated scientific visuals staged verbatim from repository sources.
# Each tuple is (repo-relative source path, site-relative destination under assets/).
STAGED_MEDIA: tuple[tuple[str, str], ...] = (
    ("resources/lumice_icon.png", "assets/lumice_icon.png"),
    ("doc/figs/example_img_01.jpg", "assets/figs/example_img_01.jpg"),
    ("doc/figs/example_img_02.jpg", "assets/figs/example_img_02.jpg"),
    ("doc/figs/sim05E_50M.jpg", "assets/figs/sim05E_50M.jpg"),
    ("doc/figs/44-degree parhelia.jpg", "assets/figs/44-degree-parhelia.jpg"),
    ("doc/figs/gui_screenshot_example_01.jpg", "assets/figs/gui_screenshot_example_01.jpg"),
    ("doc/figs/gui_screenshot_example_06.jpg", "assets/figs/gui_screenshot_example_06.jpg"),
    ("doc/figs/gui_screenshot_example_07.jpg", "assets/figs/gui_screenshot_example_07.jpg"),
    ("doc/figs/gui_edit_modal_combined.jpg", "assets/figs/gui_edit_modal_combined.jpg"),
    ("doc/figs/gui_crystal_styles_combined.jpg", "assets/figs/gui_crystal_styles_combined.jpg"),
    ("doc/figs/gui_lens_projections_combined.jpg", "assets/figs/gui_lens_projections_combined.jpg"),
    ("doc/figs/gui_scattering_combined.jpg", "assets/figs/gui_scattering_combined.jpg"),
)

# Route templates under site/pages/ mapped to (output relpath, asset prefix, root prefix).
PAGE_ROUTES: tuple[tuple[str, str, str, str], ...] = (
    ("home.html", "index.html", "./assets", "."),
    ("bench.html", "bench/index.html", "../assets", ".."),
    ("loc.html", "loc/index.html", "../assets", ".."),
)

# Files/prefixes owned by other pipelines on gh-pages that build_site must never modify.
PROTECTED_PATHS: tuple[str, ...] = ("bench/data.js",)


class SiteBuildError(RuntimeError):
    """Raised on invalid build inputs, contract violations, or integrity errors."""


def normalize_base_path(raw: str) -> str:
    """Normalize a URL base path to start and end with `/` (e.g. `/Lumice/` or `/`)."""
    cleaned = raw.strip()
    if not cleaned or cleaned == "/":
        return "/"
    if not cleaned.startswith("/"):
        cleaned = "/" + cleaned
    if not cleaned.endswith("/"):
        cleaned = cleaned + "/"
    # Collapse accidental repeated slashes.
    while "//" in cleaned:
        cleaned = cleaned.replace("//", "/")
    return cleaned


def sha256_file(path: Path) -> str:
    """Return lowercase hex SHA-256 digest of a file."""
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def atomic_write_bytes(dst: Path, data: bytes) -> None:
    """Atomically write raw bytes to `dst`, creating parent directories as needed."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_name(f".{dst.name}.tmp.{os.getpid()}")
    try:
        tmp.write_bytes(data)
        os.replace(tmp, dst)
    finally:
        if tmp.exists():
            try:
                tmp.unlink()
            except OSError:
                pass


def copy_verbatim(src: Path, dst: Path) -> None:
    """Copy a file's raw bytes atomically without decoding or reformatting."""
    if not src.is_file():
        raise SiteBuildError(f"Required source file not found: {src}")
    atomic_write_bytes(dst, src.read_bytes())


def validate_loc_data(path: Path) -> dict[str, Any]:
    """Validate that a LOC history JSON file adheres to schema_version == 1."""
    if not path.is_file():
        raise SiteBuildError(f"LOC web-data file not found: {path}")
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise SiteBuildError(f"Invalid LOC web-data JSON at {path}: {exc}") from exc
    if not isinstance(payload, dict):
        raise SiteBuildError(f"LOC web-data root must be a JSON object: {path}")
    if payload.get("schema_version") != 1:
        raise SiteBuildError(
            f"Unsupported LOC web-data schema_version={payload.get('schema_version')!r} "
            f"(expected 1) in {path}"
        )
    for key in ("provenance", "series", "latest", "timelines"):
        if key not in payload:
            raise SiteBuildError(f"LOC web-data missing required field {key!r}: {path}")
    return payload


def render_page_template(
    template_text: str,
    *,
    base_path: str,
    asset_prefix: str,
    root_prefix: str,
) -> str:
    """Render deterministic placeholder tokens in an HTML page template."""
    replacements = {
        "{{BASE_PATH}}": base_path,
        "{{ASSET_PREFIX}}": asset_prefix,
        "{{ROOT_PREFIX}}": root_prefix,
        "{{HOME_HREF}}": "./" if root_prefix == "." else f"{root_prefix}/",
        "{{BENCH_HREF}}": "./bench/" if root_prefix == "." else f"{root_prefix}/bench/",
        "{{LOC_HREF}}": "./loc/" if root_prefix == "." else f"{root_prefix}/loc/",
    }
    rendered = template_text
    for token, value in replacements.items():
        rendered = rendered.replace(token, value)
    if "{{" in rendered or "}}" in rendered:
        raise SiteBuildError("Unresolved template placeholder remained after HTML rendering.")
    return rendered


def build_site(
    *,
    repo_root: Path,
    out_dir: Path,
    base_path: str = "/Lumice/",
    loc_data: Path | None = None,
    generate_loc: bool = False,
    loc_state: Path | None = None,
    loc_rev: str = "HEAD",
    loc_ref_label: str = "main",
    bench_data_src: Path | None = None,
    write_manifest: bool = True,
) -> dict[str, Any]:
    """Build all site-owned artifacts into `out_dir` without touching `bench/data.js`."""
    norm_base = normalize_base_path(base_path)
    site_src = repo_root / "site"
    pages_dir = site_src / "pages"
    assets_dir = site_src / "assets"
    if not pages_dir.is_dir() or not assets_dir.is_dir():
        raise SiteBuildError(f"Site source directories missing under {site_src}")

    if loc_data is not None and generate_loc:
        raise SiteBuildError("Pass either --loc-data or --generate-loc, not both.")

    out_dir.mkdir(parents=True, exist_ok=True)

    # Record pre-existing protected files (notably bench/data.js) before any writes.
    protected_before: dict[str, tuple[int, str]] = {}
    for rel in PROTECTED_PATHS:
        target = out_dir / rel
        if target.exists():
            protected_before[rel] = (target.stat().st_size, sha256_file(target))

    owned_files: list[str] = []

    # 1. Stage .nojekyll so GitHub Pages serves static files directly.
    atomic_write_bytes(out_dir / ".nojekyll", b"")
    owned_files.append(".nojekyll")

    # 2. Render HTML templates for /, /bench/, /loc/.
    for tpl_name, out_rel, asset_prefix, root_prefix in PAGE_ROUTES:
        tpl_path = pages_dir / tpl_name
        if not tpl_path.is_file():
            raise SiteBuildError(f"Missing page template: {tpl_path}")
        html = render_page_template(
            tpl_path.read_text(encoding="utf-8"),
            base_path=norm_base,
            asset_prefix=asset_prefix,
            root_prefix=root_prefix,
        )
        atomic_write_bytes(out_dir / out_rel, html.encode("utf-8"))
        owned_files.append(out_rel)

    # 3. Stage static assets from site/assets/ deterministically.
    for src_file in sorted(assets_dir.rglob("*")):
        if not src_file.is_file():
            continue
        rel_inside = src_file.relative_to(assets_dir).as_posix()
        out_rel = f"assets/{rel_inside}"
        copy_verbatim(src_file, out_dir / out_rel)
        owned_files.append(out_rel)

    # 4. Stage curated scientific figures and icon verbatim from repo sources.
    for repo_rel, out_rel in STAGED_MEDIA:
        copy_verbatim(repo_root / repo_rel, out_dir / out_rel)
        owned_files.append(out_rel)

    # 5. Stage LOC web-data JSON when requested.
    loc_target = out_dir / "loc" / "data" / "loc_history.json"
    loc_staged = False
    if loc_data is not None:
        validate_loc_data(loc_data)
        copy_verbatim(loc_data, loc_target)
        owned_files.append("loc/data/loc_history.json")
        loc_staged = True
    elif generate_loc:
        loc_script = repo_root / "scripts" / "loc_history.py"
        if not loc_script.is_file():
            raise SiteBuildError(f"LOC generator script not found: {loc_script}")
        loc_target.parent.mkdir(parents=True, exist_ok=True)
        cmd = [
            sys.executable,
            str(loc_script),
            "build",
            "--repo",
            str(repo_root),
            "--rev",
            loc_rev,
            "--ref-label",
            loc_ref_label,
            "--out",
            str(loc_target),
        ]
        if loc_state is not None:
            cmd.extend(["--state", str(loc_state)])
        else:
            # Put ephemeral state beside target outside git tree, then remove it.
            tmp_state = loc_target.with_name(".loc_state.tmp.json")
            cmd.extend(["--state", str(tmp_state)])
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True)
            if proc.returncode != 0:
                raise SiteBuildError(
                    f"loc_history.py build failed (exit {proc.returncode}):\n"
                    f"{proc.stderr.strip()}"
                )
        finally:
            if loc_state is None:
                tmp_state = loc_target.with_name(".loc_state.tmp.json")
                if tmp_state.exists():
                    tmp_state.unlink()
        validate_loc_data(loc_target)
        owned_files.append("loc/data/loc_history.json")
        loc_staged = True

    # 6. Optional local-staging copy of external bench/data.js (never overwrites existing).
    bench_copied = False
    if bench_data_src is not None:
        bench_dst = out_dir / "bench" / "data.js"
        if "bench/data.js" in protected_before:
            raise SiteBuildError(
                f"Refusing to overwrite existing protected file: {bench_dst}. "
                "Omit --bench-data-src when staging into a directory that already holds bench/data.js."
            )
        copy_verbatim(bench_data_src, bench_dst)
        if sha256_file(bench_data_src) != sha256_file(bench_dst):
            raise SiteBuildError("Byte-identity check failed after staging bench/data.js.")
        bench_copied = True

    # 7. Verify no protected file was altered or listed as site-owned.
    for rel in PROTECTED_PATHS:
        if rel in owned_files:
            raise SiteBuildError(f"Protected path {rel!r} must never be in site-owned manifest.")
        if rel in protected_before:
            target = out_dir / rel
            if not target.is_file():
                raise SiteBuildError(f"Protected file disappeared during build: {target}")
            after = (target.stat().st_size, sha256_file(target))
            if after != protected_before[rel]:
                raise SiteBuildError(
                    f"Protected file {target} was modified during build! "
                    f"before={protected_before[rel]} after={after}"
                )

    owned_files = sorted(set(owned_files))
    manifest: dict[str, Any] = {
        "schema_version": 1,
        "base_path": norm_base,
        "loc_data_staged": loc_staged,
        "protected_preserved": sorted(protected_before.keys()),
        "files": [
            {
                "path": rel,
                "bytes": (out_dir / rel).stat().st_size,
                "sha256": sha256_file(out_dir / rel),
            }
            for rel in owned_files
        ],
    }

    if write_manifest:
        manifest_bytes = (json.dumps(manifest, indent=2, sort_keys=False) + "\n").encode("utf-8")
        atomic_write_bytes(out_dir / "site-manifest.json", manifest_bytes)

    return {
        "base_path": norm_base,
        "out_dir": str(out_dir),
        "owned_file_count": len(owned_files),
        "loc_data_staged": loc_staged,
        "bench_data_copied_verbatim": bench_copied,
        "protected_preserved": {
            rel: {"bytes": info[0], "sha256": info[1]}
            for rel, info in sorted(protected_before.items())
        },
    }


class MountedSiteHandler(http.server.BaseHTTPRequestHandler):
    """HTTP handler serving a staged static site strictly under `base_path`."""

    server_version = "LumiceSitePreview/1.0"

    def __init__(
        self,
        *args: Any,
        site_dir: Path,
        base_path: str,
        bench_data_file: Path | None = None,
        quiet: bool = False,
        **kwargs: Any,
    ) -> None:
        self._site_dir = site_dir.resolve()
        self._base_path = normalize_base_path(base_path)
        self._bench_data_file = bench_data_file.resolve() if bench_data_file else None
        self._quiet = quiet
        super().__init__(*args, **kwargs)

    def log_message(self, format: str, *args: Any) -> None:  # noqa: A002
        if not self._quiet:
            super().log_message(format, *args)

    def _resolve_request(self) -> tuple[int, Path | None, str | None]:
        parsed = urllib.parse.urlsplit(self.path)
        req_path = urllib.parse.unquote(parsed.path)

        # Redirect exact base path without trailing slash (e.g. /Lumice -> /Lumice/).
        if self._base_path != "/" and req_path == self._base_path.rstrip("/"):
            target = self._base_path + (f"?{parsed.query}" if parsed.query else "")
            return 301, None, target

        if not req_path.startswith(self._base_path):
            return 404, None, None

        rel_raw = req_path[len(self._base_path):]
        rel_norm = posixpath.normpath("/" + rel_raw).lstrip("/")
        if rel_norm == ".":
            rel_norm = ""

        # Guard against directory traversal.
        if rel_norm.startswith("..") or "/../" in f"/{rel_norm}/":
            return 403, None, None

        # External mounted bench/data.js overlay (never writes into site_dir).
        if rel_norm == "bench/data.js" and self._bench_data_file is not None:
            if self._bench_data_file.is_file():
                return 200, self._bench_data_file, None
            return 404, None, None

        candidate = (self._site_dir / rel_norm).resolve()
        try:
            candidate.relative_to(self._site_dir)
        except ValueError:
            return 403, None, None

        if candidate.is_dir():
            if not req_path.endswith("/"):
                target = req_path + "/" + (f"?{parsed.query}" if parsed.query else "")
                return 301, None, target
            index_file = candidate / "index.html"
            if index_file.is_file():
                return 200, index_file, None
            return 404, None, None

        if candidate.is_file():
            return 200, candidate, None
        return 404, None, None

    def _handle(self, send_body: bool) -> None:
        status, file_path, redirect_to = self._resolve_request()
        if status == 301 and redirect_to is not None:
            self.send_response(301)
            self.send_header("Location", redirect_to)
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            return
        if status != 200 or file_path is None:
            self.send_response(status)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            body = f"{status} Not Found: {self.path}\n".encode("utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            if send_body:
                self.wfile.write(body)
            return

        mime, _ = mimetypes.guess_type(str(file_path))
        if file_path.suffix == ".js":
            content_type = "application/javascript; charset=utf-8"
        elif file_path.suffix == ".css":
            content_type = "text/css; charset=utf-8"
        elif file_path.suffix == ".json":
            content_type = "application/json; charset=utf-8"
        elif file_path.suffix == ".html":
            content_type = "text/html; charset=utf-8"
        elif file_path.suffix == ".svg":
            content_type = "image/svg+xml"
        else:
            content_type = mime or "application/octet-stream"

        data = file_path.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        if send_body:
            self.wfile.write(data)

    def do_GET(self) -> None:  # noqa: N802
        self._handle(send_body=True)

    def do_HEAD(self) -> None:  # noqa: N802
        self._handle(send_body=False)


class ReusableTCPServer(socketserver.ThreadingMixIn, socketserver.TCPServer):
    allow_reuse_address = True
    daemon_threads = True


def create_preview_server(
    site_dir: Path,
    *,
    base_path: str = "/Lumice/",
    host: str = "127.0.0.1",
    port: int = 8765,
    bench_data_file: Path | None = None,
    quiet: bool = False,
) -> ReusableTCPServer:
    """Create a threaded HTTP preview server mounted strictly under `base_path`."""
    handler = functools.partial(
        MountedSiteHandler,
        site_dir=site_dir,
        base_path=base_path,
        bench_data_file=bench_data_file,
        quiet=quiet,
    )
    return ReusableTCPServer((host, port), handler)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Build and preview the Lumice static site (/ , /bench/ , /loc/)."
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p_build = sub.add_parser("build", help="Build site-owned static files into --out.")
    p_build.add_argument("--repo", type=Path, default=REPO_ROOT, help="Repository root.")
    p_build.add_argument("--out", type=Path, required=True, help="Output directory.")
    p_build.add_argument(
        "--base-path",
        default="/Lumice/",
        help="Deployment base path (default: /Lumice/).",
    )
    p_build.add_argument(
        "--loc-data",
        type=Path,
        default=None,
        help="Path to generated loc_history.json (schema_version == 1) to stage at loc/data/loc_history.json.",
    )
    p_build.add_argument(
        "--generate-loc",
        action="store_true",
        help="Invoke scripts/loc_history.py build to generate loc/data/loc_history.json.",
    )
    p_build.add_argument(
        "--loc-state",
        type=Path,
        default=None,
        help="Optional state JSON path when using --generate-loc.",
    )
    p_build.add_argument("--loc-rev", default="HEAD", help="Git revision for --generate-loc.")
    p_build.add_argument(
        "--loc-ref-label", default="main", help="Display branch label for --generate-loc."
    )
    p_build.add_argument(
        "--bench-data-src",
        type=Path,
        default=None,
        help=(
            "Optional local-staging-only path to an external bench/data.js to copy verbatim. "
            "Refuses to overwrite an existing bench/data.js in --out."
        ),
    )
    p_build.add_argument(
        "--no-manifest",
        action="store_true",
        help="Do not write site-manifest.json into --out.",
    )

    p_prev = sub.add_parser(
        "preview", help="Serve a built site strictly under --base-path."
    )
    p_prev.add_argument("--dir", type=Path, required=True, help="Built site directory.")
    p_prev.add_argument(
        "--base-path",
        default="/Lumice/",
        help="Mount base path (default: /Lumice/).",
    )
    p_prev.add_argument("--host", default="127.0.0.1", help="Bind host (default: 127.0.0.1).")
    p_prev.add_argument("--port", type=int, default=8765, help="Bind port (default: 8765).")
    p_prev.add_argument(
        "--bench-data-file",
        type=Path,
        default=None,
        help="Optional external bench/data.js served verbatim at <base-path>bench/data.js.",
    )
    p_prev.add_argument("--quiet", action="store_true", help="Suppress per-request logs.")

    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.command == "build":
        try:
            summary = build_site(
                repo_root=args.repo.resolve(),
                out_dir=args.out.resolve(),
                base_path=args.base_path,
                loc_data=args.loc_data.resolve() if args.loc_data else None,
                generate_loc=args.generate_loc,
                loc_state=args.loc_state.resolve() if args.loc_state else None,
                loc_rev=args.loc_rev,
                loc_ref_label=args.loc_ref_label,
                bench_data_src=args.bench_data_src.resolve() if args.bench_data_src else None,
                write_manifest=not args.no_manifest,
            )
        except SiteBuildError as exc:
            print(f"[build_site] ERROR: {exc}", file=sys.stderr)
            return 1
        print(json.dumps(summary, indent=2))
        return 0

    if args.command == "preview":
        site_dir = args.dir.resolve()
        if not site_dir.is_dir():
            print(f"[build_site] ERROR: site directory not found: {site_dir}", file=sys.stderr)
            return 1
        base = normalize_base_path(args.base_path)
        server = create_preview_server(
            site_dir,
            base_path=base,
            host=args.host,
            port=args.port,
            bench_data_file=args.bench_data_file,
            quiet=args.quiet,
        )
        bound_host, bound_port = server.server_address[:2]
        print(
            f"[build_site] Serving {site_dir} at http://{bound_host}:{bound_port}{base}",
            flush=True,
        )
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            server.server_close()
        return 0

    return 2


if __name__ == "__main__":
    raise SystemExit(main())
