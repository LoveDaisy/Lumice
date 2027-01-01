# Rank-one collapsed curves and their fibers

## Objects and measure

For a two-coordinate pose domain `Q`, let `F(q)` be the world-sky direction of a
literal path, defined on its optical domain `U`. On a regular rank-one patch,
`dF` has a one-dimensional kernel. The collapsed curve represents the local
factorization `Q -> B -> S²`: a base point `t` identifies its local level fiber
`pi⁻¹(t)`, contained in the same-sky preimage `F⁻¹(x(t))`, not a privileged
crystal orientation. Distinct base sheets may share a sky direction; position
alone does not identify those sheets. Rank-zero point images are not rank-one
fibers; rank changes and chart boundaries require explicit status.

Axis-aligned fibers vary the null Euler coordinate at fixed varying coordinate.
At an exact Euler pole the base coordinate is `t = azimuth + sign * roll`
(`sign = +1` at the north pole, `-1` at the south pole), not a pinned Euler slice.
The fiber coordinate is azimuth when roll is periodic, otherwise roll; this
linear chart has absolute determinant one. Nonperiodic fibers are clipped by
the original rectangle in both coordinates. General fibers use a selected
transverse coordinate and a Newton-corrected local level fiber following
`ker dF`. Affine kernels use the quotient `t = q_b + c q_f`, verified against a
domain lattice, with the exact projected rectangle as base domain. For a curved
graph `q_b = a(t,f)`, the transported chart factor is
`J = |partial_t a| = |x_t| / |F_qb|`; the derivative and density integral must
both use this factor. A zero transverse derivative or an uncorrected sky
residual is an unresolved chart, never an accepted fiber member. Bounds apply
to both original free coordinates; a periodic seam is not a physical wall.
Multiple resolved connected components of one
level set belong to the same fiber integral, not to competing smooth sections.

Let `f` denote the declared fiber coordinate. Write `J=1` for the axis/pole/affine
quotients and use the transported factor above on curved graph charts. The full
fiber measure is `L(t) = integral J(t,f) df`. Optically invalid points contribute
zero throughput. With finite-crystal projected entry area `A`, literal-chain
Fresnel product `T`, and `w = A T`, the summary reports

```
I(t)       = integral w(t,f) J(t,f) df
average(t) = I(t) / L(t)
I_A(t)     = integral A(t,f) J(t,f) df
<A>(t)     = I_A(t) / L(t)
T_bar_A(t) = I(t) / I_A(t)  (NaN when I_A = 0)
I_rho(t)   = integral rho(t,f) w(t,f) J(t,f) df
lambda(t)  = I_rho(t) / |dx/dt|
```

`area_integral`, `area_average` and `effective_transmission` report `I_A`, `<A>`
and `T_bar_A`. They reuse the throughput quadrature's corridor evaluations;
`average = area_average * effective_transmission` for positive area. This is an
area-weighted Fresnel factor, not an unweighted mean of `T`.

Thus on a non-axis graph, `lambda = integral rho w / |F_qb| df`: the
coarea denominator is pointwise, never the speed at an arbitrarily chosen peak.

`average` is over the whole declared fiber, including closed/invalid portions,
not just the positive-area intervals. These quantities have different units;
a mean must not be presented as an integral. `rho` is the raw value returned by
`AxisPoseDensity`, used as a coefficient relative to the free-coordinate `dq`
measure of the curve kernel. It is **not** silently converted to normalized
Haar probability or conditioned on the fiber. A probability-measure pushforward
would require the appropriate support-sheet/Haar marginal factors and chart
Jacobian separately. Changing fiber coordinates requires changing the measure,
not merely relabeling samples. Undefined pole density, nonfinite coefficients,
and stationary `|dx/dt| = 0` remain unavailable/flagged, never capped or replaced
with a finite line density. The unweighted integral can remain available when
the density-weighted quantities are not.

## Witnesses, closure, and derivatives

A dominant witness maximizes `w` among resolved optically valid fiber members.
Peak refinement is derivative-free: polygon-clipping ridges and internal-TIR
critical points can be nonsmooth maxima. Refine competing brackets, not just a
Newton root of `dw/df`. A positive integral requires an open witness with
positive area and a recoverable finite raypath. Its pose, `u`, and per-interface
readings describe that crystal instance, not every crystal on the fiber.

On exact/near ties, prefer the previous witness; initially prefer canonical
roll zero when admitted. A constant full-circle positive plateau is one lobe,
with no invented isolated peak. A change of dominant lobe may jump the witness:
there is no global smooth-section requirement. Plateau selection and hysteresis
do not change the integral or permit keeping a closed witness over an open one.

`corridor_open` means that some resolved open interval exists anywhere on the
fiber; it is not the area test of an arbitrary representative pose.
`open_lobe_count` counts connected positive-area intervals, identifying periodic
seam partners. A completely closed fiber has zero throughput and no open
witness. Preserve its optically valid base segment and clearly mark any fallback
pose as non-open; do not fabricate or retain a previous raypath.
`kCorridorCutoff` marks a whole-fiber open/closed transition. Optical endpoints
still delimit `U`, independently of finite-corridor closure. Internal-TIR
readings/events must distinguish witness-dependent from fiber-invariant data.

The node tangent is the **transverse base tangent**, not the derivative of a
possibly jumping witness. Node arclength and sky speed use that same base
parameterization (spin radians at the exact pole, not Euclidean length along a
chosen Euler section). Smooth sky/base geometry does not imply smooth witness pose,
body direction, or single-crystal area. Integral continuity follows on regular
patches from bounded throughput and a continuously varying integration domain;
no differentiability is promised at clipping/TIR corners or rank changes.

## On-demand evaluation and evidence limits

`EvaluateCollapsedFiber` uses the same kernel as base-node summaries and returns
owned samples, per-sample optics/density, open intervals, and a witness index.
Comparison wavelengths describe their own discrete optics at those poses;
they do not silently retrace a different sky fiber. A nonempty comparison list
replaces the default main-only list in exactly the requested order; unavailable
sample contexts retain unavailable comparison values, not an implicit main entry.
On-demand samples carry fresh transverse jets. Expansion uses default continuation
wall-bisection and speed tolerances, independently of custom trace settings.
Generated nonperiodic chart endpoints are repaired only within arithmetic roundoff
of the admitted rectangle; genuinely outside parameters are not projected into it.
Cooperative cancellation or
exhausted evaluation/refinement budgets must retain incomplete status rather
than certify a closed fiber or a complete integral.

Both the fiber scanner and the outer base-coordinate cache cap their retained
evaluations at 16,384 entries each. Tiny legal continuation steps cannot grow
the outer cache without bound even when each fiber scan is cheap. A
chart's aggregate scans are capped at 33,554,432 new evaluations, including discovery,
quadrature, wall refinement and representative recovery. These are work/storage
ceilings, independent of a caller's cancellation token and the quadrature depth
limit. At exact pole/grazing inputs, throughput can be roundoff-sized while a
relative quadrature target keeps subdividing; a depth cap alone still permits
millions of retained records. Budget exhaustion retains traced curves and nodes with `budget_truncated`
and an unresolved singularity. If the pre-scan exhausts the budget before a
fragment is assembled, the actual optical seed remains as an incomplete curve.
On-demand fiber evaluation preserves completed channels, the requested wavelength
layout and a diagnostic seed sample; uncomputed channels are unavailable,
truncated data with NaN integrals. Neither outcome certifies
zero light. The C ABI is unchanged; callers must inspect availability and coverage.

A finite scan with wall/peak refinement and adaptive quadrature is numerical
evidence, **not a completeness proof for arbitrarily narrow windows or hidden
level-set components**. Evaluation counts and truncation flags expose that limit.
Verification uses independent dense midpoint `EvaluatePath` plus `Corridor`
quadrature, not a second call to the same integrator. Single-basal external
reflection (`{1}` or `{2}` on Column) also supplies a closed-form constant-T
anchor: on a horizontal column, the basal normal is roll-invariant, so
`w = S cos(i) (Rs + Rp)/2` is constant and `I = 2 pi w`. On `{3,1,6}` only the
internal basal reflection factor is roll-invariant; the full-chain `T` still
varies with the entry/exit side-face incidence angles.
The regular unit-distance hexagon has `S = 3 sqrt(3)/8` in the engine's length
convention. Whole-fiber reopening, multiple lobes, TIR/clip maxima, and exact-pole
bounds need their own physical checks; smooth representative motion is not a
substitute for any of them.

Related: the Analyze v2 object chain, image-dimension taxonomy, and numerical contracts around
this document are consolidated in
[Analyze v2: mathematical theory and architecture](analyze-v2-theory-and-architecture.md).

For external reflection the projected entry area is evaluated as
`|area_vector dot incident|` from the original finite polygon, with the same
area threshold. This avoids projection-plane shoelace cancellation at grazing
incidence: a roll-invariant basal face must not alternate between zero and
positive area merely as its projection basis rotates.
