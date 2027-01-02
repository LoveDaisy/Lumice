"""Inspect a Windows release ZIP with pefile, optionally run its CLI on Windows.

Both shells delay-import baseline. Their loader can substitute the v3 DLL, so
audit every packaged PE, including DLLs that have no incoming import edge.
OS libraries and the separately installed VC/UCRT are the package boundary.
"""

import argparse
import hashlib
import json
import os
import re
import subprocess
import tempfile
import zipfile
from pathlib import Path

import pefile

import check_export_surface


SHELLS = {"Lumice.exe", "LumiceGUI.exe"}
BASELINE = "lumice-engine.baseline.dll"
ENGINES = {BASELINE, "lumice-engine.x86-64-v3.dll"}
PE_SUFFIXES = (".exe", ".dll", ".com", ".scr", ".cpl", ".ocx", ".sys", ".drv", ".pyd", ".efi")
SCRIPT_SUFFIXES = (".bat", ".cmd", ".ps1", ".vbs", ".vbe", ".js", ".jse", ".wsf", ".wsh", ".msc", ".msi", ".msp")
ONBOARDING = {"QUICKSTART.md", "examples/quickstart.json"}
SYSTEM = {lib + ".dll" for lib in "kernel32 user32 gdi32 shell32 imm32 winmm advapi32 ole32 oleaut32".split()}
CRT = re.compile(r"(msvcp140(_[12])?|vcruntime140(_1)?|api-ms-win-crt-[a-z0-9-]+-l1-1-0)\.dll")


def check_imports(archive, win7):
    # ZIP writers may use Windows separators; keep the original names for reads.
    files = [(name.replace("\\", "/"), name) for name in archive.namelist()]
    files = [(name, original) for name, original in files if not name.endswith("/")]
    names = [name for name, _ in files]
    errors = []
    binaries = [name for name in names if name.lower().endswith(PE_SUFFIXES)]
    if sorted(binaries) != sorted(SHELLS | ENGINES):
        errors.append(f"expected exactly two shells and two engines, got {binaries}")
    for name in names:
        parts = name.split("/")
        if any(part in ("", ".", "..") or ":" in part or part.endswith((".", " ")) for part in parts):
            errors.append(f"unsafe archive path: {name}")
        elif name not in SHELLS | ENGINES | {"QUICKSTART.md"} and (
            not name.startswith("examples/") or name.lower().endswith(PE_SUFFIXES + SCRIPT_SUFFIXES)
        ):
            errors.append(f"unexpected package file: {name}")
    if ONBOARDING - set(names):
        errors.append(f"missing bundled onboarding assets: {sorted(ONBOARDING - set(names))}")
    if errors:
        raise SystemExit("\n".join(errors))
    required = set()
    exports = {}
    for name, original in files:
        if not name.lower().endswith((".exe", ".dll")):
            continue
        pe = pefile.PE(data=archive.read(original), fast_load=True)
        pe.parse_data_directories(
            directories=[
                pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_" + kind]
                for kind in ("IMPORT", "DELAY_IMPORT", "EXPORT")
            ]
        )
        errors.extend(f"{name}: {warning}" for warning in pe.get_warnings())
        if pe.FILE_HEADER.Machine != pefile.MACHINE_TYPE["IMAGE_FILE_MACHINE_AMD64"]:
            errors.append(f"{name}: expected AMD64")
        if name in ENGINES:
            symbols = pe.DIRECTORY_ENTRY_EXPORT.symbols
            exports[name] = {s.name for s in symbols if s.name}
            for symbol in symbols:
                if not symbol.name or symbol.forwarder:
                    errors.append(f"{name}: unnamed or forwarded export at ordinal {symbol.ordinal}")
                elif symbol.name == check_export_surface.CUDA_DATA_EXPORT.encode():
                    section = pe.get_section_by_rva(symbol.address)
                    if not section or section.Characteristics & pefile.SECTION_CHARACTERISTICS["IMAGE_SCN_MEM_EXECUTE"]:
                        errors.append(f"{name}: expected a CUDA data marker, not code")
        normal = getattr(pe, "DIRECTORY_ENTRY_IMPORT", [])
        delay = getattr(pe, "DIRECTORY_ENTRY_DELAY_IMPORT", [])
        if name in SHELLS | ENGINES and not any(m.dll.lower() == b"vcruntime140.dll" for m in normal):
            errors.append(f"{name}: expected the shared VC runtime")
        if name in SHELLS and [m.dll.lower() for m in delay] != [BASELINE.encode()]:
            errors.append(f"{name}: expected a delay import of {BASELINE}")
        for kind, modules in (("normal", normal), ("delay", delay)):
            for module in modules:
                dll = module.dll.decode("ascii").lower()
                edge = f"{name} -> {kind} -> {dll}"
                print(edge)
                if not module.imports:
                    errors.append(f"{edge}: empty import table")
                if name in SHELLS and kind == "delay" and dll == BASELINE:
                    required.update(i.name for i in module.imports)
                elif CRT.fullmatch(dll):
                    continue
                elif dll not in SYSTEM:
                    errors.append(f"{edge}: unexpected dependency")
                elif win7:
                    # WinExports nt61_x64. No inference about installed CRTs,
                    # forwarded calls, runtime probes or driver compatibility.
                    ref = json.loads((win7 / (dll + ".json")).read_text(encoding="utf-8"))
                    if ref["Machine"] != "AMD64":
                        errors.append(f"{dll}: wrong reference architecture")
                    available = {s.get("name") for s in ref["exports"]}
                    for symbol in module.imports:
                        if not symbol.name or symbol.name.decode("ascii") not in available:
                            errors.append(f"{edge}: unresolved {symbol.name or symbol.ordinal}")
    for name, provided in exports.items():
        if required - provided:
            errors.append(f"{name}: missing shell imports {required - provided}")
    if check_export_surface.check(
        "ENGINE", sorted(exports), read=lambda path: {s.decode("ascii") for s in exports[path.name]}, windows_cuda=True
    ):
        errors.append("engine export mismatch")
    if errors:
        raise SystemExit("\n".join(errors))


def smoke(archive, mode):
    """Use a fresh extraction and the measured backend of each benchmark pass."""
    config = Path(__file__).resolve().parents[1] / "examples" / "bench_config.json"
    env = {k: v for k, v in os.environ.items() if not k.startswith(("CUDA_", "LUMICE_"))}
    root = os.environ["SystemRoot"]
    folders = [Path(root) / "System32", Path(root)]
    env["PATH"] = os.pathsep.join(map(str, folders))
    if mode == "fallback":
        # Hide devices from the child only. Do not force a CPU route: the CLI
        # must probe CUDA, discover no eligible device and issue its warning.
        env["CUDA_VISIBLE_DEVICES"] = "-1"
    print(f"PATH={env['PATH']} CUDA_VISIBLE_DEVICES={env.get('CUDA_VISIBLE_DEVICES', '<unset>')}")
    for folder in folders:
        if any(folder.glob("cudart*.dll")):
            raise SystemExit(f"dynamic cudart in {folder}")
    with tempfile.TemporaryDirectory() as target:
        archive.extractall(target)
        exe = Path(target) / "Lumice.exe"
        # The reference host supports v3. Exercise both the override and CPUID dispatch.
        for tier, override in (("baseline", ["--isa=baseline"]), ("x86-64-v3", [])):
            for request in ("cpu", "cuda"):
                cmd = [exe, *override, "benchmark", "-f", config, "--backend", request]
                run = subprocess.run(
                    cmd,
                    cwd=target,
                    env=env,
                    timeout=180,
                    capture_output=True,
                    encoding="utf-8",
                    errors="replace",
                )
                print(run.stdout, run.stderr)
                run.check_returncode()
                fallback = request == "cuda" and mode == "fallback"
                if fallback and "no eligible CUDA device is available; using CPU" not in run.stderr:
                    raise SystemExit(f"{tier}: missing unavailable-device warning")
                expected = "cpu" if fallback else request
                reports = [
                    json.loads(line.split(" ", 1)[1])
                    for line in run.stdout.splitlines()
                    if line.startswith("[BENCHMARK] ")
                ]
                modes = ["multi"] if expected == "cuda" else ["single", "multi"]
                if [r["mode"] for r in reports] != modes:
                    raise SystemExit(f"{tier}: incomplete benchmark")
                for report in reports:
                    if (
                        report["isa"] != tier
                        or report["backend"] != expected
                        or report["rays"] <= 0
                        or report["fell_back"]
                    ):
                        raise SystemExit(f"{tier}: expected {expected}, got {report}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    parser.add_argument("--win7", type=Path, help="WinExports nt61_x64 directory for system imports")
    parser.add_argument(
        "--smoke",
        choices=("fallback", "cuda"),
        help="run both tiers on v3-capable Windows; fallback hides devices, cuda requires a working GPU",
    )
    args = parser.parse_args()
    print(args.zip, hashlib.sha256(args.zip.read_bytes()).hexdigest())
    with zipfile.ZipFile(args.zip) as archive:
        check_imports(archive, args.win7)
        if args.smoke:
            smoke(archive, args.smoke)


if __name__ == "__main__":
    main()
