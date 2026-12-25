#!/usr/bin/env python3
"""Isolated-process MC campaign/replay with explicit library and routing identity.

A manifest owns configurations, seeds, windows, references and arm order. No
shipping sampler switch is introduced. Raw data belongs in the caller's output
directory. Each worker loads one engine and explicitly installs the test log
capture before creating its server. Timed snapshots retain completed work only;
window and frame-acquisition time are reported separately from teardown.
"""
from __future__ import annotations

import argparse
import ctypes as ct
import hashlib
import importlib.util
import contextlib
import shutil
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import time

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def relative_target():
    library = ct.CDLL("ucrtbase.dll") if os.name == "nt" else ct.CDLL(None)
    library.powf.argtypes = [ct.c_float, ct.c_float]
    library.powf.restype = ct.c_float
    t = np.float32(135)/np.float32(255)
    return library.powf(np.float32((t+np.float32(.055))/np.float32(1.055)), np.float32(2.4))


def render_mask(config):
    # Reuse the existing wrapper onto the product's exact drawable predicate.
    # It loads the same explicitly selected engine path, never a second engine.
    path = ROOT/"test/e2e-correctness/test_ev_mode_relative_gui_parity.py"
    spec = importlib.util.spec_from_file_location("mc_render_domain", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module._render_domain_mask(config)


def checked(error, operation):
    if error:
        raise RuntimeError(f"{operation}: error {error}")


def worker(manifest, job, output):
    from test.e2e import capi_runner as capi
    from test.support.mc_verification import VerificationApi

    library = Path(manifest["libraries"][job["arm"]]).resolve()
    os.environ["LUMICE_LIB"] = str(library)
    for knob in ("LUMICE_TRACE_BACKEND", "LUMICE_DISABLE_DEVICE_GEN", "LUMICE_DISPATCH_RAY_NUM"):
        os.environ.pop(knob, None)
    backend = job["backend"]
    if backend == "cpu_backend":
        os.environ["LUMICE_TRACE_BACKEND"] = backend
    output.mkdir(parents=True, exist_ok=False)
    config = json.loads(Path(job["config"]).read_text())
    config["scene"]["ray_num"] = job.get("rays", "infinite")
    main = config["render"][0]
    main.update(ev_mode="relative", intensity_factor=1., visible="full", background=[0., 0., 0.])
    main["id"] = 1
    config["render"] = [main, {
        "id": 2, "ev_mode": "absolute", "intensity_factor": 1.,
        "lens": {"type": "dual_fisheye_equal_area", "fov": 180},
        "resolution": [2048, 1024], "overlap": 0., "visible": "full",
        "view": {"azimuth": 0., "elevation": 0., "roll": 0.},
        "background": [0., 0., 0.],
    }]
    config_path = output / "config.json"
    config_path.write_text(json.dumps(config, indent=2) + "\n")
    lib = capi._load_lib()
    capi._ensure_log_callback_registered(lib)
    api = VerificationApi(lib)
    seed = job["seed"]
    preferred = {"legacy": 0, "cpu_backend": 0, "metal": 1, "cuda": 2}[backend]
    cfg = capi.LUMICE_ServerConfig(num_workers=0, sim_seed=seed, preferred_backend=preferred)
    expected = manifest.get("sha256", {}).get(job["arm"])
    if expected and digest(library) != expected:
        raise RuntimeError("library changed after campaign registration")
    metadata = {**job, "library": str(library), "library_sha256": digest(library),
                "config_sha256": digest(config_path), "platform": platform.platform()}
    started = time.perf_counter()
    with capi._LogCapture() as logs:
        server = lib.LUMICE_CreateServerEx(ct.byref(cfg))
        if not server:
            raise RuntimeError("CreateServerEx returned NULL")
        try:
            committed = time.perf_counter()
            capi._commit_config(lib, server, str(config_path))
            commit_end = time.perf_counter()
            if "seconds" in job:
                deadline = committed + job["seconds"]
                while time.perf_counter() < deadline:
                    time.sleep(min(.002, max(0., deadline-time.perf_counter())))
            else:
                capi._wait_drained(lib, server, job.get("timeout", 600))
            acquisition_start = time.perf_counter()
            with capi._result_frame(lib, server) as frame:
                acquired = time.perf_counter()
                rows = (capi.LUMICE_RawXyzResult * 2)()
                rgb = (capi.LUMICE_RenderResult * 2)()
                stats = capi.LUMICE_StatsResult()
                checked(lib.LUMICE_FrameGetRawXyz(frame, rows, 2), "raw frame")
                checked(lib.LUMICE_FrameGetRender(frame, rgb, 2), "render frame")
                checked(lib.LUMICE_FrameGetStats(frame, ct.byref(stats)), "stats frame")
                if not all(r.has_valid_data and r.emitted_energy > 0 for r in rows):
                    raise RuntimeError("window ended without a valid positive-emission frame")
                xyz = capi._copy_xyz_plane(rows[0], 0, str(config_path))
                anchor_xyz = capi._copy_xyz_plane(rows[1], 1, str(config_path))
                actual_rgb = capi._copy_rgb_image(rgb[0], 0, str(config_path))
                row = rows[0]
                pixels = row.img_width*row.img_height
                norm = float(np.float32(.08))*pixels/row.emitted_energy
                mask = render_mask(config)
                fixed = api.display(xyz, np.float32(norm))
                fixed[~mask] = 0
                target = relative_target()
                relative_gain = np.float32(target/np.float32(row.axis_solid_angle*row.anchor_l99_sky)) if row.anchor_l99_sky > 0 and row.axis_solid_angle > 0 else np.float32(0)
                replay = api.display(xyz, relative_gain)
                replay[~mask] = 0
                if not np.array_equal(replay, actual_rgb):
                    np.savez_compressed(output/"replay-diff.npz", xyz=xyz, rgb=actual_rgb, gain=relative_gain,
                                        anchor=row.anchor_l99_sky, omega=row.axis_solid_angle, target=target)
                    raise RuntimeError(f"relative product byte replay differs in {np.count_nonzero(replay!=actual_rgb)} channels")
                anchor = anchor_xyz[:, :, 1]
                recomputed = api.anchor(anchor)
                if not np.isclose(recomputed, row.anchor_l99_sky, rtol=2e-5, atol=1e-12):
                    raise RuntimeError(f"anchor renderer disagrees: {recomputed} vs {row.anchor_l99_sky}")
                fixed_plus3 = api.display(xyz, np.float32(norm*8))
                fixed_plus3[~mask] = 0
                np.savez_compressed(output/"frame.npz", raw_xyz=xyz, anchor_y=anchor, mask=mask,
                                    xyz=xyz*norm, relative_rgb=actual_rgb, fixed_rgb=fixed, fixed_rgb_plus3=fixed_plus3)
                routed, fallback = capi._read_backend_routing(lib, server, logs)
                if routed != backend or fallback:
                    raise RuntimeError(f"requested {backend}, actual {routed}, fallback={fallback}")
                metadata.update(emitted_energy=row.emitted_energy, anchor=row.anchor_l99_sky,
                                axis_solid_angle=row.axis_solid_angle, rays=int(stats.sim_ray_num),
                                snapshot_intensity=row.snapshot_intensity, routed_backend=routed,
                                fell_back=fallback, commit_seconds=commit_end-committed,
                                window_seconds=acquisition_start-committed,
                                acquisition_seconds=acquired-acquisition_start,
                                completed_window_seconds=acquired-committed,
                                xyz_sha256=hashlib.sha256(xyz.tobytes()).hexdigest(),
                                relative_gain=float(relative_gain), fixed_gain=float(np.float32(norm)),
                                rgb_replay_equal=True)
        finally:
            lib.LUMICE_DestroyServer(server)
    metadata["process_seconds"] = time.perf_counter()-started
    metadata["logs"] = logs
    (output/"metadata.json").write_text(json.dumps(metadata, indent=2)+"\n")
    print(json.dumps({k: metadata[k] for k in ("id", "routed_backend", "rays", "completed_window_seconds")}))


def analyze(manifest, output):
    from test.support.mc_verification import VerificationApi
    from PIL import Image, ImageDraw

    api = VerificationApi(manifest["libraries"]["candidate"])
    report = []
    output.mkdir(parents=True, exist_ok=True)
    for group in manifest["groups"]:
        refs = [Path(x) for x in group["references"]]
        reference_rows = [json.loads((p/"metadata.json").read_text()) for p in refs]
        files = [np.load(p/"frame.npz") for p in refs]
        mask = files[0]["mask"]

        def truth(indices):
            energy = sum(reference_rows[i]["emitted_energy"] for i in indices)
            raw = sum(files[i]["raw_xyz"].astype(float) for i in indices).astype(np.float32)
            anchor_plane = sum(files[i]["anchor_y"].astype(float) for i in indices).astype(np.float32)
            norm = float(np.float32(.08))*raw.shape[0]*raw.shape[1]/energy
            anchor = api.anchor(anchor_plane)
            relative_gain = np.float32(relative_target()/np.float32(reference_rows[0]["axis_solid_angle"]*anchor)) if anchor > 0 else np.float32(0)
            result = {"xyz": raw*norm, "relative_rgb": api.display(raw, relative_gain),
                      "fixed_rgb": api.display(raw, np.float32(norm)),
                      "fixed_rgb_plus3": api.display(raw, np.float32(norm*8))}
            for key in ("relative_rgb", "fixed_rgb", "fixed_rgb_plus3"):
                result[key][~mask] = 0
            return result, energy, anchor

        reference, energy, anchor = truth(range(len(files)))
        luminance = reference["xyz"][:, :, 1]
        masks = {"full": mask, "weak": mask & (luminance > luminance.max()*1e-4) & (luminance < luminance.max()*.02)}
        generator = np.random.default_rng(832714)
        bootstrap = generator.integers(0, len(group["pairs"]), (8192, len(group["pairs"])))

        def errors_against(reference):
            per_pair = []
            for stock, candidate in group["pairs"]:
                rows = []
                for directory in (stock, candidate):
                    p = Path(directory)
                    with np.load(p/"frame.npz") as f:
                        m = json.loads((p/"metadata.json").read_text())
                        errors = {}
                        for name, region in masks.items():
                            for key, target in reference.items():
                                errors[f"{name}/{key}"] = float(np.mean((f[key][region].astype(float)-target[region])**2)) if region.any() else None
                        sum_xyz = f["xyz"].sum(axis=(0, 1), dtype=float).tolist()
                    rows.append({"errors": errors, "sum_xyz": sum_xyz, "time": m["completed_window_seconds"], "rays": m["rays"],
                                 "energy": m["emitted_energy"], "anchor": m["anchor"],
                                 "acquisition_seconds": m["acquisition_seconds"]})
                per_pair.append(rows)
            ratios = {}
            for key in per_pair[0][0]["errors"]:
                a = np.array([p[0]["errors"][key] for p in per_pair], float)
                b = np.array([p[1]["errors"][key] for p in per_pair], float)
                if not np.isfinite(a).all() or a.mean() <= 0:
                    ratios[key] = {"rms_ratio": None, "ci95": None, "uninformative": True}
                    continue
                with np.errstate(divide="ignore", invalid="ignore"):
                    samples = np.sqrt(b[bootstrap].mean(axis=1)/a[bootstrap].mean(axis=1))
                samples = samples[np.isfinite(samples)]
                ratios[key] = {"rms_ratio": float(np.sqrt(b.mean()/a.mean())),
                               "ci95": np.percentile(samples, [2.5, 97.5]).tolist() if len(samples) else None}
            return per_pair, ratios

        per_pair, ratios = errors_against(reference)
        sensitivity = {}
        if len(files) >= 2:
            subsets = {"first_half": list(range(len(files)//2)), "second_half": list(range(len(files)//2, len(files)))}
            subsets.update({f"omit_{i}": [j for j in range(len(files)) if j != i] for i in range(len(files))})
            for name, indices in subsets.items():
                _, sensitivity[name] = errors_against(truth(indices)[0])
        report.append({"name": group["name"], "ratios": ratios, "pairs": per_pair,
                       "reference_energy": energy, "reference_anchor": anchor, "reference_sum_xyz": reference["xyz"].sum(axis=(0, 1), dtype=float).tolist(), "reference_sensitivity": sensitivity,
                       "reference_half_xyz_rms": float(np.sqrt(np.mean((truth(range(len(files)//2))[0]["xyz"]-truth(range(len(files)//2,len(files)))[0]["xyz"])**2))) if len(files)>1 else None})
        # Persist comparable product pixels for human review; no fitted gain.
        with np.load(Path(group["pairs"][0][0])/"frame.npz") as a, np.load(Path(group["pairs"][0][1])/"frame.npz") as b:
            width, height = a["relative_rgb"].shape[1], a["relative_rgb"].shape[0]
            panel = Image.new("RGB", (width*3, (height+24)*3))
            draw = ImageDraw.Draw(panel)
            for row, key in enumerate(("relative_rgb", "fixed_rgb", "fixed_rgb_plus3")):
                for col, (label, pixels) in enumerate((("stock",a[key]),("candidate",b[key]),("reference",reference[key]))):
                    panel.paste(Image.fromarray(pixels), (col*width,row*(height+24)+24))
                    draw.text((col*width+4,row*(height+24)+4), f"{label} {key}", fill="white")
            panel.save(output/(group["name"]+".png"))
        for f in files:
            f.close()
    (output/"analysis.json").write_text(json.dumps(report, indent=2, allow_nan=False)+"\n")
    print(json.dumps([{r["name"]: r["ratios"]} for r in report], indent=2))


@contextlib.contextmanager
def measurement_lock(manifest):
    lock = manifest.get("lock")
    if not lock:
        raise RuntimeError("measurement manifest requires an exclusive machine lock")
    import fcntl
    path = Path(lock)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a+") as fd:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--phase", choices=["preflight", "correctness", "references", "pilot", "campaign", "analyze", "worker"], required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--job")
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text())
    if args.phase == "worker":
        job = next(j for j in manifest["jobs"] if j["id"] == args.job)
        worker(manifest, job, args.out)
    elif args.phase == "preflight":
        identities = {arm: {"path": str(Path(p).resolve()), "sha256": digest(p)} for arm, p in manifest["libraries"].items()}
        if len({v["sha256"] for v in identities.values()}) < 2:
            raise RuntimeError("stock and candidate libraries are identical")
        args.out.mkdir(parents=True, exist_ok=True)
        (args.out/"identities.json").write_text(json.dumps(identities, indent=2)+"\n")
    elif args.phase == "analyze":
        analyze(manifest, args.out)
    else:
        args.out.mkdir(parents=True, exist_ok=True)
        with measurement_lock(manifest):
            run_jobs(args, manifest)


def run_jobs(args, manifest):
    if shutil.disk_usage(args.out).free < manifest.get("minimum_free_bytes", 2**30):
        raise RuntimeError("insufficient free space for campaign artifacts")
    (args.out/"manifest.json").write_text(json.dumps(manifest, indent=2)+"\n")
    for job in manifest["jobs"]:
        if job["phase"] != args.phase:
            continue
        result = args.out/job["id"]
        if result.exists():
            raise RuntimeError(f"refusing to overwrite existing evidence: {result}")
        command = [sys.executable, str(Path(__file__).resolve()), "--phase", "worker", "--manifest", str(args.manifest.resolve()), "--out", str(result.resolve()), "--job", job["id"]]
        with (args.out/(job["id"]+".log")).open("w") as log:
            subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=job.get("timeout", 600)+60)
        print(job["id"], "PASS", flush=True)

if __name__ == "__main__":
    main()
