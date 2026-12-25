# MC sampling numerical boundaries

These boundaries constrain proposals for changing an estimator. They do not
change Lumice's sampling defaults, weights, RNG or supported paths. The
[verification tools](../testing/mc-verification.md) provide separate display,
angular, support and CUDA code-generation checks; passing one cannot replace
the others.

## Wavelength proposals must price scalar energy as well as color

Let bin i have illuminant value S_i and CMF vector c_i=(xbar,ybar,zbar).
For a wavelength-independent transfer, sampling with probability q_i gives
scalar contribution S_i/q_i and XYZ contribution S_i c_i/q_i (up to common
normalization). Their second moments are respectively

```
M_scalar = sum_i S_i^2 / q_i
M_XYZ    = sum_i S_i^2 ||c_i||^2 / q_i.
```

Minimizing M_scalar + a M_XYZ subject to sum q_i=1, by a Lagrange multiplier,
gives `q_i ∝ S_i sqrt(1 + a ||c_i||^2)`, a>=0. The scalar term's coefficient
cannot be dropped when `snapshot_intensity` carries unweighted spectral energy.
Means are independent of q under exact support/correction, so the same
derivation minimizes the corresponding weighted sum of variances. At a=0 it
minimizes scalar variance; increasing a trades scalar stability for color.
Wavelength-dependent Fresnel, filtering and continuation require the relevant
conditional second moments instead of assuming this simplified transfer.

The naive Lamp-style mixture
`q_i = 1/(16N) + (15/16) S_i ||c_i|| / sum_j S_j ||c_j||`
protects wavelength support but can amplify scalar weights near faint CMF tails
to almost 16 times their uniform-bin values. Those weights are small only
**after** multiplying by the CMFs; the scalar ledger does not do that.

A D65 discrete screen with 64 midpoint wavelengths in [380,780] nm, nearest-nm
CMFs, wavelength-independent transfer and actual rounded 24-bit ticket widths
found the following ratios relative to uniform wavelength bins. The scalar SD
ratio also gives the CV ratio because the expected scalar energy is fixed.

| Proposal | Scalar second moment | Scalar SD/CV | sqrt(XYZ second-moment ratio) |
|---|---:|---:|---:|
| 1/16 uniform mixture | 3.25436 | 7.53418 | 0.72441 |
| scalar-aware a=0 | 0.959573 | about 0.00001 | 0.92189 |
| scalar-aware a=0.787488 | 1.000000 | 1.00000 | 0.83751 |

The naive correction range was [0.3124,15.9863]; the last row's range was
[0.5031,2.2339]. These are a controlled discrete moment calculation, not
rendered-image CV or an equal-time quality prediction. They explain why
unfiltered Sun can suffer severe scalar noise despite improved XYZ moments.
They do not select a product value of a. Exposure anchors, relative-display
variation, weak features and independent seeds still need measurement.
Corrections must use realized integer ticket widths, not ideal q alone.

## Real prism support and float corridors differ

For a regular unit-circumdiameter prism, side 3 is `x=a`, `y∈[-1/4,1/4]`,
where `a=sqrt(3)/4`. Face 5's endpoints relative to that plane are
`(-2a,1/4)` and `(-a,1/2)`. With signed axial incident component z and lateral
tangent t, horizontal normal optical momentum is `sqrt(n^2-z^2-t^2)`.
Intersecting the projected exit segment with the entry segment gives

```
ylo = max(-1/4, 1/4 - 2a t / sqrt(n^2-z^2-t^2))
yhi = min( 1/4, 1/2 -  a t / sqrt(n^2-z^2-t^2))
0 <= t <= min(sqrt(1-z^2), sqrt(3)/2 sqrt(n^2-z^2)).
```

Outward slope/intercept padding does not make the float air-disk cap
`sqrtf(max(0,1-z*z))` outward-conservative. Rounding z and subtracting z*z can
round that cap inward relative to the continuous/double target. Near |z|=1 it
can erase nonzero transverse measure entirely. A 10001-point scan over
z∈[-0.59,0.59], n=1.31 found 4974 inward caps with maximum deficit about
5.77193e-8. One positive-transmission witness at prism height 0.35 is:

```
z = -0.5520039999999999
float proposal upper t = 0.8338414430618286
physical t = 0.8338414526009823
entry y = -0.08833753856671597
entry h = 0.17497046883042977
entry * exit Fresnel transmission = 0.0007918109228415893
```

Nearest-plane tracing exits face 5 before either base, yet t exceeds the proposal
bound. It is a positive-width lost interval, not a measure-zero endpoint. The
count/deficit depend on the precise float arithmetic; the oracle recomputes
witnesses instead of using the historical count as an acceptance threshold.
This falsifies direct reuse against that real-valued support criterion. It does
not establish that this double-geometry witness survives all float operations
in the existing engine or diagnose a current Lamp rendering bug.

The full-face/height-band mixture pays the sum of its two marginal densities:
`q_h = 1/(32H) + indicator(in band)*31/(32Δh)` when Δh exceeds the guard;
otherwise it draws the full face. This can protect height support but cannot
restore a missing t interval. Future proposals need conservative arithmetic
against their actual builder and ray conventions, including near-axial, grazing
and TIR endpoints; finite Monte Carlo agreement is insufficient.

## Open midpoints do not prove a finite ticket law

The ideal real map `(k+1/2)/2^24` is an open stratification only if k has the
claimed discrete law and the implemented arithmetic preserves it. Two separate
checks are necessary:

1. The actual seed/stream/slot mapping need not visit every ticket. Enumerating
   2^24 seeds of `PcgStream{seed,7301,0}` through the first `pcg_uniform` call
   produced only 10,620,191 distinct 24-bit tickets. Ticket 1 had no preimage;
   seeds 5,236,001 and 10,216,306 both yielded ticket 9. This is a counterexample
   for that finite seed experiment, not a claim that full PCG streams cannot
   reach ticket 1 or that PCG's long-run law is characterized by this seed set.
2. Adding half a 24-bit cell in float32 is itself rounded. Above 1/2, spacing is
   already 2^-24, so half-cell additions can tie and merge adjacent values;
   endpoint clipping merges further values. Keeping the result in (0,1) proves
   neither surjectivity nor equal cell probability.

A continuous Jacobian or an open-interval assertion cannot justify a nominal
`2^-24` density correction for such an implementation. Inspect the complete
integer-ticket mapping and its multiplicities under the intended stream law.
The finite-law failure and the inward float cap are independent defects in a
proposed proof; fixing one leaves the other. Neither result authorizes changing
the existing RNG or Lamp estimator.

## Scaling before continuation meets float32 subnormals

Real arithmetic would allow `w*f` to be replaced by `(w/q)*f` followed by a
selection probability q. Float32 continuation does not obey that homogeneity at
underflow. Normal float32 values stop at 2^-126; subnormals have spacing 2^-149.
Round-to-nearest quantizes tiny products, and device/compiler modes that flush
subnormal operands or results to zero introduce another discontinuity. A
float64 readback or compensation after continuation cannot recover a flushed
value, and scaling before continuation can move a product across that boundary.

For example, a product 2^-130 is subnormal. Multiplying its input weight by
2^20 before continuation makes the intermediate product 2^-110, normal; a later
double compensation can retain a contribution that a flush-to-zero path would
lose. The reverse movement can also discard a positive contribution. This is
an arithmetic control, not a claim about the active flush mode on every GPU.
Even with gradual underflow, quantization alone breaks exact linearity.

A reachable long-hit CUDA control (550 nm, max_hits=64, two layers, one root)
had a last accepted weight `0x1.4p-147`, entry factor `0x1.ffb742p-3`, and next
root `0x1p-149`. A proposed selection with q=`0x1p-24` raised the selected
weight to `0x1.4p-123`; after continuation its conditional expected contribution
was `0x1.3fd28ap-149`, different from the parent rounded value. This demonstrates
the unrestricted proposal's finite-weight boundary; it does not demonstrate
visible D65 bias or rule out a narrower max_hits domain. Future scaling or
selection proofs must cover reachable tiny weights, actual device flush modes,
intermediate rounding and the joint selection/continuation stream law.

## Multi-layer GPU accumulation has its own repeatability floor

Pixel atomics add float32 contributions in a scheduling-dependent order.
Floating addition is not associative. Continuation compaction can also change
which root slot receives a survivor, affecting subsequent slot-indexed random
draws. A fixed nominal seed does not impose a unique multi-layer execution
order or pixel image. Folding a completed float plane into double retains the
float accumulation's existing error; it does not undo it.

Single-layer, fixed-stream bitwise or near-bitwise controls therefore cannot
be reused as multi-layer GPU acceptance gates. Measure repeated runs of the
same build/configuration first, then compare cross-build differences against
that floor using normalized XYZ, integrated energy, angular distributions,
weak-region/pixel errors, anchors and actual product display. Keep independent
seed replicates separate from same-stream repetitions, verify actual backend
routing and continuation counts, and retain individual differences. A loose
global correlation can hide an angular shift or a weak feature's loss. Atomic
noise explains a measured floor only after controls establish it; it does not
excuse a reproducible physical discrepancy.
