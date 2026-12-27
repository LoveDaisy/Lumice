# CUDA session storage and reuse

This audit evaluated GalliumBoride's
[`d89eb60e967d915d68627944553b09be2a165cff`](https://github.com/GalliumBoride/Lumice/commit/d89eb60e967d915d68627944553b09be2a165cff)
from `feature/analyze-lines` at
[`8b322c72d5042ffaea8622cdc8b5ef9bfcc9f0f5`](https://github.com/GalliumBoride/Lumice/commit/8b322c72d5042ffaea8622cdc8b5ef9bfcc9f0f5).
The delivered change validates complete capacity requirements before reuse.
The proposed memory optimization is deferred.

`EnsureSessionBuffers` retains the existing allocation policy: device roots and
rotations use `max(n, ComputeContCap(n, max_hits))`, both continuation payload
slots use the analytic fan-out bound, and the seven pinned root-upload arrays
use `n` records each. Normal `EndSession` retains these allocations. Identical
and smaller sessions reuse them when every capacity covers the new demand.

Checking only `n <= n_roots_` misses a changed hit budget. A reused two-layer
scene can move from 2 to 64 hits at the same root count; its old continuation
slots then cover only `8*n` records instead of the new `132*n` bound. The kernel
guards its writes, but the count readback clamps to the old capacity, discarding
real continuation rays. A thin plate under grazing point sunlight demonstrates
this loss. The regression compares reused and fresh instances with identical
device streams and also covers repeated, shrinking and growing sessions. RNG
and attempt probes are armed before the possible reallocation to check their
independent lifetime.

For an active continuation layer, both continuation capacities and the
root/rotation capacity must cover the new bound before the fast path returns.
The existing `ms_mode` selects this requirement; terminal Sun and Lamp traces
retain their reuse behavior when unused continuation demand would grow. Continuation layers retain their
separate growth path: preserve the input slot while growing roots and the
output slot, and shuffle direction, weight, wavelength and component arrays
together. Allocation failures keep the existing reset/fallback behavior.

The allocation audit distinguishes demand from the retained policy:

| Resource | Actual consumers | Current disposition |
| --- | --- | --- |
| Continuation payloads | Non-final Sun trace and subsequent transit/shuffle | Conservative slots retained |
| Root/rotation arrays | First-layer generation or upload, then per-entry transit | Existing conservative capacity retained |
| Seven pinned root arrays | Sun host-root fallback, reused per entry | Existing unconditional allocation retained |
| Exit tokens and scalar counters | Existing common allocation/reset/readback conventions | Unchanged |
| Optional RNG, attempt and capture probes | Existing test hooks and capture paths | Independent allocation/reset rules unchanged |

`TraceMsMode` makes Lamp terminal even when its saved configuration contains
inactive subsequent layers. Lamp roots remain device-generated under the
host-generation diagnostic knob. That knob is frozen per backend instance;
changing the environment later does not switch that instance. Host fallback
uses at most `n` staging records per entry and binds/uploads geometry before
reusing them. The test readback helpers use their own vectors, so they do not
require root-upload staging.

Omitting unused pools reduced requested allocation bytes in real CUDA probes,
but the reference host's intermittent load and unlocked clocks prevented a
reliable performance attribution: even a same-binary A/A long-window control
varied substantially despite idle endpoints. Memory savings alone do not
establish preserved responsiveness or a displayed-preview gain. Reconsider
the omission only with matched workloads and a qualified observation window,
following [the actual-hardware CUDA protocol](../testing/gpu-remote-cuda-build-testing.md).
