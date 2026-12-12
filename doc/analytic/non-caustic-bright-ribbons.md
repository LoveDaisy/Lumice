# Two-dimensional non-caustic bright ribbons

## Image dimension is not visual width

For a literal path on a pose manifold, let `F: Q -> S²` map a pose to its
world-sky direction. Analyze v2 represents three analytic arc mechanisms through
`PoseCurveKind` in `src/analytic/pose_curve.hpp`:

- `kFamily1D`: a one-coordinate family, `Q¹ -> S²`.
- `kCollapsed2D`: a rank-one two-coordinate family, locally `Q² -> B¹ -> S²`;
  see [collapsed fibrations](collapsed-fibration.md).
- `kCaustic2D`: a two-coordinate fold locus `J = 0` with nonzero sky speed
  along the locus. A stationary image is instead a `kPointImage` segment.

A fourth **visual** mechanism is a thin bright ribbon in a generic rank-two
image, without a one-dimensional fold caustic. Internal total-internal-reflection
(TIR) weight-kink curves and finite-crystal corridor walls can bound a bright
region; small but nonzero `|J|` near point-image singularities can amplify it.
The ribbon has nonzero transverse width: its edge or centerline is a descriptor
of a two-dimensional measure, not proof of a one-dimensional image. A TIR curve
marks a critical-angle transition, not necessarily an edge or peak of that measure.

On a regular patch, with pose density `rho` relative to `dq`, projected entry
area `A`, and literal-chain Fresnel product `T`, the sky density is
`sum_{q in F⁻¹(x)} rho(q) A(q) T(q) / |J(q)|`. Here
`J = F · (F_q1 × F_q2)` uses angular coordinates in radians. Changing coordinates
also changes the density coefficient. At a regular preimage, `rho A T / |J|`
is only the current local sheet's contribution per steradian; total density
requires the preimage sum. This formula is not a finite value at `J = 0`, nor a
license to turn point-image singularities into arcs.

## Column, sun altitude 20°, path 3-5-1-7

Use a regular hexagonal prism, `c_hat = (0,0,1)`, and outward unit normals

```
n_3 = (1, 0, 0)                 n_5 = (-1/2, sqrt(3)/2, 0)
n_1 = (0, 0, 1)                 n_7 = (-1/2, -sqrt(3)/2, 0)
```

Let `S_n = I - 2 n nᵀ`. The internal fold product is
`M = S_n1 S_n5 = 2 a_hat a_hatᵀ - I`, where
`a_hat = (sqrt(3)/2, 1/2, 0)` is perpendicular to `c_hat`.
Thus `det M = +1`, `tr M = -1`: it is a 180° rotation, not a reflection.
The unfolded exit normal is `Mᵀ n_7 = -n_3`. Entry and exit form a parallel
slab (`wedge_angle = 0`); their refractions cancel on the optical domain `U_P`.

Take the sun at azimuth zero, `s_sun = (cos 20°, 0, sin 20°)`, and incident
propagation direction `d_in = -s_sun`. The sky convention is minus outgoing.
With the production `EulerPose` of `src/analytic/euler_pose.hpp`,
`R(az, zenith, roll) = Rz(az - pi) Ry(-zenith) Rz(roll)`, the Column image is

```
v = R(az, pi/2, roll) a_hat
F(az, roll) = 2 (v · s_sun) v - s_sun
```

Writing `t = roll + pi/6` gives
`v = (sin(az) sin(t), -cos(az) sin(t), cos(t))`.
On the full Column torus `(az, roll) in T²`, `v` covers `S²`; optical and
finite-corridor gates subsequently restrict the admitted poses. The area
Jacobians of `q -> v` and `v -> F` are `-sin(t)` and `4(v · s_sun)`, so exactly

```
J(az, roll) = 4 (v · d_in) sin(roll + 30°)
```

The image is generically rank two, not a collapsed fibration. Both zero factors
have constant images, given here as `(altitude, azimuth)`:

- `sin(roll + 30°) = 0`: `v = ±c_world_vertical`, giving the Anthelion
  `(+20°, 180°)`.
- `v · d_in = 0`: `F = -s_sun`, giving the Antisolar point `(-20°, 180°)`.

Sky speed along either critical branch is identically zero, including their
intersections by continuity. There is **no one-dimensional fold caustic anywhere
on this Column manifold**. `TraceCausticLocus`, declared in
`src/analytic/caustic_continuation.hpp`, classifies the resolved `J = 0` segments
as `CurveSegmentKind::kPointImage`, not moving arcs. This geometric conclusion
does not assert completeness of a finite numerical trace.

Nevertheless, MC / BandSum density shows a curved bright ribbon near sky azimuth
180°, mirrored by the chiral twin `3-7-1-5`. Representative widths are about
1.6°–7°; these are empirical, not universal width bounds. Three effects act
together: the double-TIR window at physical faces 5 and 1, finite-crystal
pinching of the open corridor `A > 0`, and small but strictly nonzero `|J|`
between the Anthelion and Antisolar point images. Across the bright window,
representative `T` rises from about 0.05 to 0.80–0.96 (roughly twentyfold).
This is a sharp finite-window contrast, **not a discontinuity at the critical
angle**: Fresnel reflection reaches one continuously, with a singular derivative
on the partial-reflection side. Crystal dimensions, refractive index, pose
weighting and density resolution affect the visible ribbon.

## Candidate descriptors: existing foundation and gaps

The A/B/C distinction below separates physical mechanism references from visual
shape descriptors. Product selection follows the
[physical-insight principle](analyze-v2-theory-and-architecture.md#14-feature-selection-physical-insight).
A and B are the planned mechanism-reference direction; C records retained numerical
research, not a current product deliverable.

### A. Pushed-forward internal TIR edges

For internal step `k`, let `d_k` be its TIR discriminant and `C_k = {d_k = 0}`.
`WeightKinks` in `src/analytic/dp_weight_kink.hpp` and
`src/analytic/dp_weight_kink.cpp` computes `C_k ∩ closure(U_P)` on the body
sun-direction sphere `u = Rᵀ s_sun`. Its closed-form small circles are the
local authority where applicable; the marched fallback is explicitly
uncertified for completeness. These are weight kinks inside optical support,
not necessarily boundaries of `U_P`.

For Column, the kinematic inverse `u -> Q²` is closed form: with
`c = R c_hat`, `u_z = c · s_sun = cos(20°) cos(az)`. Interior attainable values
give two azimuth branches, with roll recovered from the transverse components;
the branches coalesce at the range endpoints, and unattainable values give none.
This inverse is a geometric foundation, not an existing end-to-end TIR-edge API.

Missing are pullback to `Q²`, pushforward through `F`, and corridor clipping by
`A > 0`; a general manifold can instead continue `d_k(q) = 0` directly. The
planned reference is an internal-TIR arc distinguished by reflection step, with
physical factors inspected along the locus at its known poses. Fresnel reflectance
at that step reaches one continuously; neither an unequal limiting `T` across
the curve nor a brightness peak follows. The locus and its along-curve factors
alone establish neither a transverse cause of the ribbon nor total sky brightness.
Fixed-offset high/low-side brightness comparisons are not a prerequisite. No
particular curve kind or API is prescribed here.

### B. Finite-crystal corridor boundaries

`Corridor::Evaluate` in `src/analytic/entry_measure.hpp` and
`src/analytic/entry_measure.cpp` computes the common projected convex-polygon
intersection area, subject to its numerical area threshold. `Corridor::OverlapMargin`
provides the continuous signed **common Chebyshev inradius** on optically admitted
poses: the deterministic LP `max r` subject to every unit-normal edge half-plane
`a_i.p + r <= b_i`. It is the sole geometric-boundary authority: positive exactly
for positive raw common area, zero at degenerate contact, negative for empty
intersection; optical refusal gives NaN. Its analytic gradient uses active
constraints and dual envelope weights, independently of the projection-basis
helper axis. Its argument is the incident propagation direction in the body frame,
`-u` in the convention above. `Evaluate` retains the area and intersection-polygon
authority and its unchanged LI-parity threshold; the distinction at the area gate
is documented in `entry_measure.hpp`.

`BoundaryWalker`, `WalkZeroSet` and `WalkBoundary` in
`src/analytic/dp_boundary.hpp` and `src/analytic/dp_boundary.cpp` supply
piecewise-smooth zero-set walking and corner handling for `∂U_P`, not for
finite-corridor walls. No current solver traces complete `OverlapMargin = 0`
loops on the `u`-sphere or `Q²` and pushes them to the sky. Such a solver must
handle vertex-edge corners and validate its relation to the actual target
`∂{A > 0}`, rather than equating every `A = 0` pose with a support boundary.
The planned `Q²` corridor walls describe geometric opening/closing. Their sky
images need not be the outer envelope: another sheet of the same literal path
can cover the image of a wall. Strict outer-envelope classification is not a
prerequisite for this mechanism reference.

### C. Sky-radiance ridges

`src/analytic/path_feature_discovery.hpp` and
`src/analytic/path_feature_discovery.cpp` already supply local numerics on
vMF-smoothed weighted sky measures: covariant spherical gradient/Hessian
(`EvaluateSphericalField`), log-luminance ridge correction
(`FieldEquation::kLogYRidge`, `CorrectSphericalField`), ridge walking
(`TraceSphericalField`), and transverse level-band extraction for chromaticity
X/Y equations (`CorrectSphericalFieldBand`), not a radiance-ridge width estimator.
`src/analytic/band_sum.hpp` and `src/analytic/band_sum.cpp` provide weighted
pushforward sampling infrastructure, but are not connected to these field
correctors. Their `AxisPoseDensity` overload rejects pinned axes: the BandSum
map uses a finite-width pose distribution, not the exact Column torus above.
A ridge centerline depends on weighting and smoothing scale; it is not an
optical singular locus.

These local numerics do not provide global ridge seeding, deduplication, branch
merging or thin-ridge versus broad-patch discrimination. Visual ridge, width and
branch extraction are outside current product scope. Were ridge points to be
linked back to 3D Crystal and u-Sphere, they would need restricted-manifold
inversion `F⁻¹(x) ∩ Q²`: discrete poses on regular rank-two patches, often one or
two admitted poses, not a continuous fiber. The existing `IceDiscovery` in
`src/analytic/discovery.hpp` searches full `SO(3)`, not this restricted inverse;
collapsed-fiber evaluation solves a different, rank-one problem. This inverse
is not a prerequisite for the A/B mechanism references, whose traced poses are
already known. Field discovery is currently wired through
`src/analytic/diagnostic_capi.cpp`, not exposed as a ridge product through
`src/include/lumice_analyze.h`, `src/presenter/`, or the GUI.

## Current product posture

Analyze v2 treats these paths as two-dimensional images: point-image markers,
BandSum density, and direct sky-point Fiber inspection, not an invented
one-dimensional caustic. That Fiber inspection uses the existing full-`SO(3)`
query; it does not supply the missing restricted-`Q²` inverse. The planned
direction is corridor walls and step-specific internal-TIR arcs, with physical
factors inspected along the TIR locus and MC / BandSum density as the combined
result reference. These are mechanism references, not a new one-dimensional
image class or a claim to extract the visible ridge. End-to-end product
integration remains planned; the existing primitives above are foundations,
not a delivered fourth descriptor. No new curve kind or API is introduced by
this reference.

Related: the Analyze v2 object chain, image-dimension taxonomy, and numerical contracts around
this document are consolidated in
[Analyze v2: mathematical theory and architecture](analyze-v2-theory-and-architecture.md).
