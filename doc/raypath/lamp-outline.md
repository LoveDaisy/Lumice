# Finite-distance point-lamp outline

The engine Analyze capability traces geometric critical images for a literal path of
2–64 faces. The source is an ideal omnidirectional point lamp. These are reference
lines, without flux, density, beam, source-radius, medium-layer or range integration.
The standalone `liblumice_analytic` public ABI is unchanged.

Each crystal is placed as a spatial scattering point. Finite polygons determine
whether a locally parallel optical ray can follow the word; the lamp wavefront
variation across a physically extended crystal is not resolved. No absolute
crystal-size-to-lamp-distance parameter is supplied.

## Frames and finite-distance placement

Put the observer at O=0 and let the lamp be L times the supplied unit vector `lamp`.
R is the proper body-to-world rotation. In the body frame u points from crystal to
lamp, and v is opposite the outgoing propagation direction, toward the crystal as
seen by the observer. If a is lamp-to-crystal distance and b is observer-to-crystal
distance, then

```
X = b R v,       L lamp = R(a u + b v),       k = b/a > 0.
e = R^T (0,0,1), s = e.u, z = e.v, c = u.v, h = lamp.z.
(s + k z) / sqrt(1 + 2 k c + k^2) = h.
b/L = k / sqrt(1 + 2 k c + k^2).
```

Squaring gives `A k² + 2 B k + C = 0`, where A=z²−h²,
B=sz−h²c, C=s²−h². Its discriminant is evaluated as
`h² [s²+z²−2szc−h²(1−c²)]`, avoiding cancellation of two nearly equal
squares. Its square root is factored as |h| times the square root of the bracket,
so squaring a tiny nonzero lamp height does not erase root multiplicity.
The product-of-roots branch evaluates `(s-h)*((s+h)/q)` instead of
forming `(s*s-h*h)/q`, retaining representable roots when both height squares
underflow. At s=0 this reduces to `-h*(h/q)`.
The unsquared equation rejects roots with the wrong height sign. For quadratic
slots k=(-B +/- sqrt(discriminant))/A, the height sign is evaluated from
`[|h|(zc-s) +/- z sqrt(s²+z²-2szc-h²(1-c²))]/A` before rounding k;
forming s+kz afterwards can lose the physical branch through cancellation.
For **exactly h=0**, solve s+kz=0 once. Never merge roots by a distance or sky
tolerance: nearby nonzero heights may have two physically different distances.
A zero discriminant gives one root; A=0 gives a linear equation. An identically
zero height equation has a continuum of distances, reported as encountered
`placement_continua`, without inventing an isolated node. Exact Column laws retain a zero vertical
axis component. If an exact slab fixes every permitted vertical, s=z is applied
algebraically before solving; at h=0 it supplies no isolated positive distance.
Other equal-height placements with both height dot products at the float64 noise
floor are omitted and counted as unresolved.

The horizontal projection of u+kv fixes yaw against `lamp.xy`; the third row of
R is e. This right-handed construction preserves signed lamp altitude and
azimuth. Returned `distance` is b/L, never k or a/L. Scaling the entire scene
therefore only scales b and a, not the result. Nodes require 0 < b/L < 1000;
the far limit is a documented numerical cutoff, not physical absence of light.
Lamp directions with `hypot(lamp.x,lamp.y) < 1e-3` are unsupported.

As a/L approaches zero, reconstructing the incident direction by subtracting
world positions L−X loses O(epsilon L/a) relative precision. The stored body
direction u and pose retain the approaching optical ray. Use absolute spatial
closure there; the tests also reconstruct world-space directions where a/L is
at least 1e-3, and record the near-source counts and raw relative losses.

## Critical equations

The face chain is traced with propagation −u, signed forward incidence at every
face, Snell transmission at entry/exit and reflection at internal faces. Partial
internal reflection remains feasible. The finite-face corridor is an additional
gate, not a substitute for the optical chain.

Let G=dv/du between oriented sphere tangent planes and w=v−(u.v)u. Holding lamp
and sky fixed under a body angular displacement t eliminates the radial distance:

```
du = -t×u - (db/a) w,
0 = t×v - G(t×u) - (db/a) G w.
```

Taking the oriented determinant against Gw yields `t.K=0`, with
`K=G w−det(G) w`. Here det(G) uses positively oriented tangent bases at u and v;
it is not the determinant of the ambient 3×3 derivative.

A full-turn yaw-only law pins e. A two-angle law also permits spin about a
fixed body axis a, with e.a fixed. Thus a one-angle fold satisfies e.K=0;
a two-angle fold satisfies a.K=e.K=0. On a boundary b(u)=0 with tangent τ,
the envelope vertical lies in `span(a, K×Gτ)`. At a corner of two boundaries,
u is fixed and every permitted e is considered. Internal TIR is an optical
transition, not generally an end of support or a promise of a bright edge.

The six engine line kinds are fold, finite-aperture wall, internal TIR,
entry grazing, exit grazing and corner. A collapsed classification requires the algebraic slab operator: for one angle
`M^T e = det(M)e`; for two genuine angles `M=det(M)I`, at the float64
noise floor, plus a sampled open witness. A small sampled deviation alone never
sets collapsed. An exact unfolded slab suppresses its
duplicate exit-grazing feature using opposing normals at the float64 floor.
Grazing and wall images use small feasible-side insets (entry 1e-6 rad,
exit 1e-9 rad, wall 1e-7 rad). Nodes represent these approaching rays, not
positive-flux rays at an exact zero-area/grazing boundary. Corner nodes likewise
carry the approaching optical ray. A kernel-only infinite-face mode additionally
reports internal grazing; it is not exposed by the engine query.

## Intake, status and coverage

Supported manifolds have a full-turn periodic azimuth and either pinned zenith
and roll, full-turn periodic roll at pinned zenith, or full-turn periodic zenith
at pinned roll. Shifted full-turn charts are equivalent. A roll about a vertical
c-axis adds no independent angle; the inherited angular-resolution convention
treats |sin(zenith)|<=1e-9 as that pole law. Above this cutoff the sine is retained
independently, even when the cosine rounds to +/-1. Random/three-angle, partial arcs (even if marked
periodic), pinned azimuth, one-face paths and near-vertical lamps are refused.
No Gaussian distribution is silently replaced by its mean: callers explicitly
supply the ideal manifold they want analyzed.

In the GUI, the uniform 180° and 360° latitude reference domains both retain
Random's three free axes, as in the Sun skeleton recommendation. They cannot
become a fixed-tilt spin by pinning the mean. Such rows retain MC Path Preview
and Distance Profile; the unsupported analytic outline is identified explicitly.
Lamp selection prepares literal physical members directly. It does not trace
Sun caustic curves as a prerequisite to the independent Lamp outline query.

`LampOutlineOptions` defaults: grid 160, max step 0.25° on the body sphere,
max sky step 0.5°, budget 4,000,000. Angles in the API are radians; grid is
8–512, each step strictly between 1e-5 and 0.1 rad, budget positive.
The budget counts optical evaluations and distance placements, with a hard cap.
Continuation internally caps body steps at 0.01 rad for seed coverage, with a
20,000-node cap per walk and bounded refinement depth. Seed coverage measures
distance to minor spherical arcs. Every refined approaching ray must pass optical
and finite-aperture admission. A segment that cannot meet max_sky_step is split
and counted as unresolved; there is no wider fallback connection.
Cancellation is cooperative during scans, correction, coverage checks and drawing.
A stopped result owns its completed prefix; it is never relabeled as finished.

| Observation | Meaning |
|---|---|
| Invalid argument / no result | Unsupported context or invalid options |
| SAMPLED, collapsed=1 | Algebraic slab operator has a vanishing angular fold condition, with a sampled open witness. Straight-through slab paths return no lines |
| SAMPLED, collapsed=0, line_count=0 | No finite-distance line found in this sampled search; no infeasibility certificate |
| BUDGET / CANCELLED / DEADLINE | Incomplete search; any lines are a prefix |
| unresolved>0 | Abandoned/capped walks, or a known non-isolated fold set |
| placement_continua>0 | Encountered non-isolated distance equations omitted from lines; count is encounters, not physical branches |
| globally_complete=0 | Always: a finite seed grid can miss subcell loops, tangencies, close branches or simultaneous gates |

A nontrivial exact slab whose optical operator commutes with the free body spin
can have a higher-dimensional critical set. Its fold image is not isolated by
this scalar-sphere continuation: `unresolved` increases, `collapsed` stays false,
and other line kinds are still traced. This is partial geometry, not a claim
that the fold is absent. The straight operator remains a distinct collapsed case.

Lines are result-local ordered stretches. Identical projected skies do not justify
merging body directions, poses or distances. Seed coverage uses a finite angular
tolerance; it does not certify separation of arbitrarily close body curves.
No near-eye Sun curves or medium/range clipping edges are added. In a bounded
physical scene, callers must consider those additional boundaries separately.

## Provenance and validation

Selectively adapted from GalliumBoride/Lumice `feature/analyze-lines`, pinned at
`8b322c72d5042ffaea8622cdc8b5ef9bfcc9f0f5`: kernel commit
`25fc27f3452afa6b9f082dd5b9baf52b393c7ef7` and engine API commit
`c87744ad68255d503bac171384c9e0cee709eb32`, authored by GalliumBoride,
co-authored by Claude Opus 5.6. The upstream unverified numerical golden table is
not used as an oracle. Tests reconstruct Snell/reflection face by face, use an
independent forward polygon/half-space aperture calculation, differentiate the
physical image to test fold rank and envelope tangency, and sample feasible prism
and pyramid rays against support bounds including the separately sampled near-eye
limit and the degenerate lamp-location endpoint. For the two-face containment
fixtures, each air/ice interface turns the ray by at most acos(1/n). At n=1.31
the total is below 90 degrees, so every finite-distance image lies in the lamp
hemisphere. Support directions in the opposite hemisphere are therefore outside
the image, making their maxima boundary quantities. This argument is not applied
to multi-reflection words, whose support directions can lie inside the image.
Those support checks remain finite numerical evidence, not a global theorem.

Regenerate the independent prism fold reference calculations with
`python test/support/lamp_outline_reference.py` in the documented test environment.
It uses signed-height bisection and numerical sky derivatives, independently of the
kernel's K and quadratic formulas; the regression prints signed distance and
angular discrepancies against both finite-distance branches.

## Single-reflection slab conditioning

For a slab with exactly one internal reflection, let its unit normal be n and
M=I-2nn^T. Put t=n.u and c=u.Mu=1-2t^2. Since det(M)=-1,
K=(M+I)(Mu-cu)=4t^2(u-tn). The factor is positive for t!=0:
removing it preserves every fold zero and boundary envelope plane. At t=0
K is exactly zero and is represented as zero. The remaining direction is computed
as (n cross u) cross n, avoiding subtraction of two order-one determinants.
This applies only after the existing slab admission and only to one reflection.

For the basal reflection n=(0,0,1), both contracted and noncontracted arithmetic
produce (u.x,u.y,0) exactly (up to signed zero), independent of t and without
forming t^2. Thus the envelope cannot acquire a spurious vertical component or
lose its direction when t^2 rounds away. The generic derivative/area computation
previously had absolute roundoff of order epsilon in a covector of size t^2;
normalizing amplified it by epsilon/t^2 before distance placement and sky
subdivision. The factored direction removes this amplification algebraically,
including values of t whose square underflows. Generic sampled coverage limits
still apply; this identity is not a global completeness certificate.

The separate nonzero-height distance quadratic still has a limitation when a
vertical projection is exactly zero and normalized h^2 underflows. That branch
is distinct from the equal-height slab covector and is not changed here.

When the spin axis a equals +/-n, the boundary envelope has
its transverse vertical perpendicular to u's transverse part: K is parallel
to that part and projecting K cross (M tangent) transverse to a preserves
this perpendicularity. Therefore s=cosine*(a.u) and z=-s, without cancellation
of two order-one transverse products. Envelope placement uses these identities
only when the slab's eigenaxis residual is within its float64 arithmetic bound,
never for corners or resolved nonaxial matches. The same `SlabAxis` predicate
is used for the fold degeneracy, reflection identity and TIR degeneracy;
independently rounded side normals and Lowitz axes need not compare bitwise equal.
For h=0 and nonzero s the unique physical root is k=1 for either sign of s;
for s=0 the distance equation is a continuum. Both FMA paths now evaluate the
same small product, rather than independent noisy transverse dot products.
The existing unresolved floor still omits ill-conditioned tiny projections;
it no longer divides unrelated rounding residuals or recursively traces their sky jitter.

An additional structural degeneracy occurs when the entry normal is perpendicular
to this reflection/spin axis. Snell preserves the transverse component along n
up to 1/index, so the internal TIR discriminant is 1-index^2+(n.u)^2.
Its zero circle has n.tangent=0, hence M tangent=tangent and
K cross (M tangent) is parallel to n. Projecting this vector transverse to the
spin axis is identically zero. No isolated envelope vertical can be selected by
normalizing it. This TIR critical set is counted as unresolved and omitted from
isolated-line output, just as the non-isolated slab fold is. It is not reported
as physically absent or globally complete. Admission uses the shared slab
eigenaxis error bound and exact entry-normal perpendicularity. A remaining
envelope projection must exceed `64*epsilon*|K|*|M tangent|` before normalization
(use `|K|` for a fold). Smaller unresolved projections are omitted and counted.
Resolved transverse directions are formed with a double cross product to preserve
the pose law even near the projection's noise floor.

## Ownership of continuation intervals

Seed coverage alone does not prevent a new walk from re-entering a previously
traced arc after a gap or kink. For each feature, continuation intervals now
carry ownership before placement. Both endpoints and three interior body
positions must match one previous curve with the same field-oriented tangent
before that interval is suppressed. This tangent is independent of walking direction;
opposite domain sides remain distinct even when their arcs are nearby. The same spherical-arc distance ruler is
used for seed coverage and interval comparison, with conservative 1e-8 rad
position agreement for interval deletion versus 2e-4 rad seed capture. Seed
proximity alone cannot justify deleting a nearby, physically different contour.
Unmatched intervals, including
novel ends of a partially overlapping walk, remain. Drawing lifts the pen across
owned intervals, so it cannot bridge across the removed stretch. Vertical sides
and algebraic distance roots are expanded afterwards; neither sky proximity nor
one chosen placement can merge different physical branches. This is numerical
arc ownership at the documented finite angular resolution, not an exact
separation certificate for arbitrarily close curves or subsegment features.
