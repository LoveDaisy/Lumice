#!/usr/bin/env python3
"""Compare per-kernel SASS bytes in uncompressed embedded CUDA ELF64 cubins.

No CUDA runtime, GPU or disassembler is needed. Accepts a shared library,
executable or extracted cubin. Compressed fatbins must first be extracted with
cuobjdump --extract-elf all FILE. Exit 0: identical selected sections; 1: drift;
2: missing architecture/kernels, malformed input or IO error. See
doc/testing/mc-verification.md for the scope of this evidence.
"""

import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import struct
import sys


class CubinError(ValueError):
    pass


def kernel_sections(data, arch, normalize=False):
    """Map kernel names to sorted (size, SHA256) instances across target cubins.

    Multiple modules can instantiate the same kernel. Preserve multiplicity;
    never silently overwrite a section with the same name.
    """
    kernels = defaultdict(list)
    for match in re.finditer(b"\x7fELF", data):
        base = match.start()
        if len(data) - base < 20:
            continue
        # ELF64 little endian, EM_CUDA = 190; host ELF containers are skipped.
        if data[base + 4:base + 6] != b"\x02\x01":
            continue
        if struct.unpack_from("<H", data, base + 18)[0] != 190:
            continue

        def read(fmt, offset):
            size = struct.calcsize(fmt)
            if offset < 0 or base + offset + size > len(data):
                raise CubinError(f"truncated CUDA ELF at offset {base}")
            return struct.unpack_from(fmt, data, base + offset)

        header = read("<16sHHIQQQIHHHHHH", 0)
        flags, shoff, shsize, count, strindex = header[7], header[6], header[11], header[12], header[13]
        osabi = header[0][7]  # EI_OSABI selects the CUDA e_flags layout.
        if osabi == 51:  # ELFOSABI_CUDA: EF_CUDA_SM occupies bits 0..7.
            sm = flags & 0xff
        # Emitted CUDA cubins use 0x41; LLVM's ELFOSABI_CUDA_V2 constant is 41.
        elif osabi in (0x41, 41):  # EF_CUDA_SM_MASK occupies bits 8..15.
            sm = (flags >> 8) & 0xff
        else:
            raise CubinError(f"unsupported CUDA ELF OS ABI {osabi} at offset {base}")
        if sm != arch:
            continue
        if header[8] != 64 or shsize != 64 or not count or not 0 < strindex < count:
            raise CubinError("unsupported CUDA ELF section table (ELF64 required; no extended numbering)")
        sections = [read("<IIQQQQIIQQ", shoff + i * shsize) for i in range(count)]

        def payload(section):
            start, length = section[4:6]
            if base + start + length > len(data):
                raise CubinError("CUDA ELF section extends past input")
            return data[base + start:base + start + length]

        strings = payload(sections[strindex])
        seen = set()
        for section in sections:
            offset = section[0]
            end = strings.find(b"\0", offset)
            if offset >= len(strings) or end < 0:
                raise CubinError("invalid CUDA ELF section name")
            try:
                name = strings[offset:end].decode("ascii")
            except UnicodeDecodeError as error:
                raise CubinError("non-ASCII CUDA section name") from error
            if not name.startswith(".text."):
                continue
            if section[1] != 1:
                raise CubinError(f"non-PROGBITS kernel section {name}")
            if normalize:
                name = re.sub(r"cuda_trace_backend_cu_[a-z0-9]{8}", "cuda_trace_backend_cu_HASH", name)
            if name in seen:
                raise CubinError(f"duplicate/normalized name collision inside a cubin: {name}")
            seen.add(name)
            code = payload(section)
            kernels[name].append((len(code), hashlib.sha256(code).hexdigest()))
    if not kernels:
        raise CubinError(f"no uncompressed sm_{arch} .text kernels; extract compressed cubins with cuobjdump")
    return {key: sorted(values) for key, values in sorted(kernels.items())}


def compare(before, after, pattern=None):
    selected = re.compile(pattern or ".*")
    left = {k: v for k, v in before.items() if selected.search(k)}
    right = {k: v for k, v in after.items() if selected.search(k)}
    if not left or not right:
        raise CubinError("kernel filter must select at least one kernel in each input")
    return {
        "selected_before": len(left), "selected_after": len(right),
        "removed": sorted(left.keys() - right.keys()),
        "added": sorted(right.keys() - left.keys()),
        "changed": {k: {"before": left[k], "after": right[k]} for k in sorted(left.keys() & right.keys())
                    if left[k] != right[k]},
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--arch", type=int, default=120, help="SM number (default: 120)")
    parser.add_argument("--kernel", help="regex selecting section names; unmatched selection is an error")
    parser.add_argument("--normalize-generated-names", action="store_true",
                        help="normalize only cuda_trace_backend_cu_XXXXXXXX compiler hash tokens")
    args = parser.parse_args(argv)
    if not 1 <= args.arch <= 255:
        parser.error("--arch must fit the CUDA ELF SM byte (1..255)")
    try:
        data = [path.read_bytes() for path in (args.before, args.after)]
        sections = [kernel_sections(blob, args.arch, args.normalize_generated_names) for blob in data]
        report = compare(*sections, args.kernel)
        report.update(arch=args.arch, normalized_generated_names=args.normalize_generated_names,
                      input_sha256=[hashlib.sha256(blob).hexdigest() for blob in data])
    except (OSError, CubinError, re.error) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2))
    return int(bool(report["removed"] or report["added"] or report["changed"]))


if __name__ == "__main__":
    sys.exit(main())
