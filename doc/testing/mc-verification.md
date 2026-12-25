# Offline MC verification primitives

Use complementary evidence for code generation, angular measure, physical
support, and displayed pixels. An energy integral cannot determine where light
went. Statistical agreement cannot prove coverage of every positive path.
Identical SASS cannot establish identical host inputs, random streams or timing.

## Product display and full-sky anchor

`test/support/lumice_test_api.h` is exported solely by `liblumice_testapi`,
through `LUMICE_TESTAPI_SURFACE_HEADERS` in `cmake/export_surfaces.cmake`.
It is a superset stand-in for the engine: load it once and pass that handle to
`test.support.mc_verification.VerificationApi`. Do not load another engine
beside it. The wrapper adds no logging callback and accepts either a CDLL or an
explicit library path.

```python
from test.support.mc_verification import VerificationApi

api = VerificationApi("/absolute/path/to/liblumice_testapi.so")
rgb = api.display(xyz, gain=1.0)  # float32 (...,3) -> uint8 (...,3)
shape = api.anchor_shape        # product dimensions, (height,width)
l99 = api.anchor(accumulated_y) # float64 full-sky plane -> float32 radiance
```

`LUMICE_TEST_DisplayXyzToSrgb` forwards to `LUMICE_XyzToSrgbUint8`: float32
gain, gamut mapping, XYZ matrix, clamp, sRGB transfer, then truncating uint8
conversion. Approximate color matrices, rounding to nearest, or omitting gamut
mapping change bytes. This matches `RenderConsumer::PostSnapshot` for natural
color, screen tone, no background, no annotations and no visibility clipping.
For a camera view, the caller must also reproduce its visibility mask. Print,
channel diagnostics and color-class compositing have their own display rules.
The gain is the renderer's exposure scale; this helper does not infer exposure
from a snapshot's total energy or fit brightness between two images.

`LUMICE_TEST_GetAnchorLayout` and `LUMICE_TEST_AnchorL99Sky` call the current
product constants and `AnchorL99Sky`. The plane holds accumulated **Y only**, in
row-major float64. It is not an interleaved XYZ image or a camera image. The
statistic box-sums the product coarse bins, takes P99, divides by the bin area,
then by the equal-area pixel solid angle. It returns radiance before emission
normalization. Keeping the dimensions and evaluation together prevents an
offline tool from silently using a different anchor resolution or percentile.

`test_mc_verification.cpp` checks full-buffer bytes against a separately driven
RenderConsumer with arbitrary/out-of-gamut XYZ, low light, black, saturation,
and several gains. It also checks anchor parity and a constant-radiance case.
`test/e2e-correctness/test_mc_verification.py` exercises the shared-library
wrapper against a real server frame, anchor layout and the height mixture.
The existing export-scope tests verify the added symbols are absent from the
product library. The slow/pr freshness gate watches the test bridge's header and
implementation plus the export-surface declaration, so a warm tree cannot load
old hooks merely because production sources did not change. Build and run with
the normal shared-library and slow-E2E workflow in [testing architecture](testing-architecture.md).

## CUDA per-kernel code generation

```sh
python3 scripts/compare_cuda_sass.py before.so after.so --arch 120
python3 scripts/compare_cuda_sass.py before.cubin after.cubin --arch 120 --kernel 'trace|fold'
```

The tool reads little-endian ELF64 CUDA objects embedded uncompressed in an
executable/shared library, or an extracted cubin. `EI_OSABI` selects the SM
field in `e_flags`: legacy `ELFOSABI_CUDA` (51, hex `0x33`) uses bits 0–7;
new-layout cubins (hex `0x41`, decimal 65) use bits 8–15. The tool also accepts
LLVM's `ELFOSABI_CUDA_V2` constant (decimal 41) for the new layout. Unknown CUDA
OS ABIs are errors. The tool compares each
`.text.*` PROGBITS section's size and SHA256, and
preserves multiplicity when multiple modules contain the same kernel. Added,
removed and changed selected kernels fail. A missing architecture or unmatched
kernel filter is an error, never an empty successful comparison. No GPU, driver,
CUDA toolkit or network access is used for uncompressed inputs.

For compressed fatbins, first use the installed CUDA toolkit's
`cuobjdump --extract-elf all FILE` and compare matching extracted cubins. Host
instruction sets and input filenames need not match. The JSON report binds both
input hashes, architecture and changed section hashes. Exit codes are 0 for
equality, 1 for drift, 2 for invalid/missing input.

Names are exact by default. `--normalize-generated-names` replaces only compiler
tokens of the form `cuda_trace_backend_cu_XXXXXXXX`; it rejects collisions
within a cubin. Use it only after confirming those tokens are compiler-generated
unit identifiers. It does not normalize arbitrary symbol differences or code
bytes. Selecting only hot kernels deliberately leaves all other kernels outside
the claim. Constants, relocations, metadata, compiler flags, launch arguments,
host orchestration and runtime behavior require separate evidence even when
every selected `.text` section is identical.

## World-angular and physical-support oracle

`scripts/mc_angular_oracle.py` provides importable `observe`, `compare_moments`
and `trace_prism` functions as well as two offline commands. NumPy is required.
For each replicate, collect all launched roots in one fixed world propagation
frame, including rejected roots with weight zero. Store `directions` with shape
`[replicates,roots,3]` and `weights` with shape `[replicates,roots]` in NPZ files.
Positive-weight directions must be unit vectors; no importance weights are
refitted. Split by wavelength externally when chromatic/angular agreement is
the subject. The vector contains energy, three first moments, three diagonal
second moments and eight octant contributions (bit 0: x>0, bit 1: y>0,
bit 2: z>0; zero coordinates use the nonpositive side).

```sh
python3 scripts/mc_angular_oracle.py compare baseline.npz candidate.npz
python3 scripts/mc_angular_oracle.py compare baseline.npz candidate.npz --paired --sigma 6
python3 scripts/mc_angular_oracle.py support --library /absolute/path/to/liblumice_testapi.so
```

The comparison reports every difference and standard error. The default combines
independent replicate variances; `--paired` requires matched replicate seeds and
uses the variance of paired differences. Reusing the same stream is a
reproducibility control, not an independent replicate. Six SE is an exploratory
rejection sentinel, not a simultaneous-confidence theorem or a guarantee for
fine pixels. Zero SE with a nonzero difference fails. Direction mutations that
reverse roll or erase signed axial motion can leave energy exactly unchanged;
the unit tests demonstrate their rejection by first moments and octants.

`trace_prism` independently intersects all eight double-precision half-spaces
of a regular unit-circumdiameter prism, applies Snell refraction and unpolarized
Fresnel transmission, and selects the nearest exit including the basal planes.
It verifies a positive two-hit transmitted literal, not reflected or longer
paths. The `support` command looks for positive 3->5 rays outside the host-float
air-cap range obtained through `LUMICE_TEST_Prism35Ranges`. That hook calls
`prism::TRange`, `YRange`, `HeightRange` and `DrawLampHeight`. Its unfolded
coefficients are the explicit face-5 endpoints relative to face 3; it does not
exercise `UnfoldPrismPath`, product plan eligibility or device execution.

Use `support --samples roots.npz --index 1.31 --height .35` to check an existing
set of body-frame `directions [roots,3]` and `positions [roots,3]` entering face 3.
It independently selects positive 3->5 transmissions, then checks t and y range
coverage and reports height-band misses separately. A height-band miss is not a
support failure because the full-face mixture branch still has positive density.

The scan returns at most three witnesses and counts/maximum deficit. A witness
makes the command exit **1**, even if an angular comparison passed. The current
unmodified float cap is expected to produce this result. Exit 0 means only that
this finite scan found no witness; `exact_support_proven` remains false. Invalid
input or an external sample set with no positive 3->5 transmission exits 2. The physical target uses double geometry while the proposal
converts z to float: this diagnoses reuse against a continuous target and does
not assert a rendering regression in the current Lamp implementation.

Do not commit NPZ samples, raw campaign dumps, generated binaries or image
galleries with the tools. Keep inputs and the JSON diagnostics in the caller's
external evidence directory. See [MC numerical boundaries](../geometry/mc-sampling-numerical-boundaries.md)
for the derivations and limits these checks enforce.


## Full-face Sun campaigns

`python scripts/verify_full_face_sun_entry.py --phase PHASE --manifest MANIFEST --out OUT`
runs isolated stock/candidate library processes. Phases are `preflight`,
`correctness`, `pilot`, `references`, `campaign` and `analyze`. The JSON manifest
provides absolute `libraries` paths, optional per-arm `sha256`, an exclusive
machine `lock` file, and `jobs` with `id`, `phase`, `backend`, `arm`, `seed`,
`config`, and either `rays` or `seconds`. Analysis `groups` contain `name`,
`references` directories and ordered stock/candidate `pairs` of directories.
The runner refuses to overwrite a job directory. Measurement locking uses
POSIX flock; when run on WSL, additionally hold the physical Windows/WSL lease
specified in the machine registry. Run no competing build or measurement on
the same physical machine. Binary hashes and completed-frame timing are
retained per job; acquire time and teardown are reported separately.

Use seed zero for the default CPU pool, and positive seeds for reproducible
single-worker CPU evidence; keep those results separate. Fix pair order,
windows, independent reference budgets and masks after pilot timing, before
inspecting quality differences. The runner verifies actual backend routing,
replays relative display byte for byte with the product drawable mask, and
saves raw XYZ, full-sky anchor luminance, emitted energy and actual RGB.
References pool raw planes and energy before computing exposure. Analysis
reports full-domain and reference-defined weak-signal linear XYZ, relative
RGB and fixed RGB at EV0/+3, paired bootstrap intervals, reference halves and
leave-one-out sensitivity, plus image panels for human inspection. Undefined
zero-error ratios are recorded as uninformative. Panels and measurements do
not substitute for the independent support/measure tests described in
[filtered Sun entry](../geometry/full-face-sun-entry.md).
