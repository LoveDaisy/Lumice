# Analyze v2: mathematical theory and architecture

As-built reference for the literal-path Analyze v2 kernel (`src/analytic/`), its C surface
(`src/include/lumice_analyze.h`, bridged by `src/server/c_api_analyze.cpp`), and the presenter layer
(`src/presenter/`) that interprets kernel output. It consolidates five things: the object chain and
architecture boundary (§1), the taxonomy of images by sky dimension (§2), pose coordinates and
symmetry (§3), the numerical contracts for continuation, singularities, refinement and spectral TIR
(§4), and the known structural limits with the post-release roadmap (§5). Two specialist companions
carry depth this document only summarizes: [rank-one collapsed curves](collapsed-fibration.md) and
[two-dimensional non-caustic bright ribbons](non-caustic-bright-ribbons.md).

## 1. The first-principles object chain and the architecture boundary

### 1.1 The object chain

For one crystal shape, one literal face word `P` (e.g. `3-5-1-7`), and one refractive index, the
mathematics the kernel exposes is the chain

```
P  ->  (M, n_a, n~_b)  ->  Phi_P : U_P ⊂ S²_u -> S²  --R ∈ Q-->  F_P : Q -> S²_sky  ->  mu_sky
```

- `P -> (M, n_a, n~_b)`: `PathIntrinsic` (`src/analytic/path_intrinsic.hpp`) decomposes the word
  once, via `BuildFoldScreen`/`FoldMatrixOf`: the fold matrix `M` (product of the internal faces'
  reflectors `S_n = I − 2 n nᵀ`, row-major `fold_matrix`), the entry normal `n_a` (`entry_normal`),
  and the unfolded exit normal `n~_b = Mᵀ n_b` (`unfolded_exit_normal`), with `fold_dot`,
  `wedge_angle`, the slab/identity flags, and the fixed axis of improper `M`. This layer depends on
  the crystal and the word only — not on the sun, the wavelength set beyond `n`, or the pose
  distribution — and is cached per `(shape, faces, n)` value.
- `Phi_P : U_P ⊂ S²_u -> S²`: the u-sphere intrinsic map, evaluated through `PathIntrinsic`'s
  facades `EvaluateU`/`DifferentiateU` (full optics `FieldSample`/`FieldJet` of the forward
  `DeviationField`), `EvaluateAreaU` (finite-crystal projected entry area `A_P` via `Corridor`),
  `Boundary()` (the optical domain `∂U_P` via `BoundaryWalker`), and `Kinks()` (internal-TIR kink
  curves `C_k = {d_k(u) = 0} ∩ closure(U_P)` via `WeightKinks`). `RecoverRepresentativePath`
  restores 3D in-crystal contact points from the same corridor. `u` is the body-frame *source*
  direction, pointing toward the sun: the incident propagation is `−u` (`path_intrinsic.hpp`).
- `F_P : Q -> S²_sky`: the pose-to-sky map on a pose domain `Q ⊂ SO(3)`, always expressed in the
  production Euler chart (§3.1). Sky directions are the antipodes of propagation directions —
  `sky = −outgoing` (`ImageAltAzDeg`, `euler_pose.hpp`) — and throughout this document `s_sun` is
  the unit vector pointing toward the sun, so the incident propagation is `−s_sun`
  (`caustic_continuation.hpp`). `PoseManifold` declares `Q` axis-by-axis; `TracePathChain`
  (`src/analytic/path_chain.hpp`, driven through `Jet`/`Jet2` automatic differentiation,
  `src/analytic/jet.hpp`, `src/analytic/jet2.hpp`) evaluates the chain and its derivatives.
- `mu_sky`: the weighted sky measure — the pushforward of the pose distribution against the
  optical weight `w = A·T`, with the pose measure fixed per consuming contract. `AxisPoseDensity`
  (`src/analytic/axis_pose_density.hpp`) is the single density authority, and its two consumers
  attach two different reference measures to the same values: the band-sum contract normalizes
  against Haar probability on full `SO(3)` (density `rho_H` integrating to 1; in the Euler chart
  `dH = sin(zen)·daz·dzen·droll/(8·pi²)`), while the curve/fiber kernels keep the raw coefficient
  `rho_q` relative to the free-coordinate `dq` measure with no Haar conversion
  (see [collapsed fibrations](collapsed-fibration.md)). `BandSum` (`src/analytic/band_sum.hpp`) is
  the Haar-probability estimator on a pixel table (LI Phase I values);
  `PoseCurve`/`CurveProfile` carry the `dq`-referenced structure along one-dimensional loci.
  Independent `BoundaryTrace` contours (`corridor_boundary.hpp`) retain geometric corridor walls
  and step-specific internal-TIR onsets in Q²; they are not `PoseCurveKind` additions or caustics.
  On-demand `EvaluateTirProfile` reuses stored poses, profile optics and the density authority.
  Its signed two-free-axis J supplies only the current sheet's regular `rho_q*A*T/abs(J)`, not
  an arc density or a preimage sum. The [C consumer contract](../interfaces/c_api.md#q²-corridor-boundaries-and-tir-profiles-v502)
  specifies piece identity, independent side/rank/area availability and immutable nested ownership.

### 1.2 The four kernel objects

| Object | Header | Carries |
|---|---|---|
| `PathIntrinsic` | `src/analytic/path_intrinsic.hpp` | cached per-path algebra `(M, n_a, n~_b)`, the u-sphere field facades, `∂U_P`, TIR kinks, corridor |
| `PoseManifold` / `PoseCurve` | `src/analytic/pose_curve.hpp` | the pose domain `Q` (0D–3D axes) and the unified 1D output: nodes, segments, events, honest coverage |
| `CurveProfile` | `src/analytic/curve_profile.hpp` | per-node physics along any `PoseCurve`: `rho`/`log_rho`, main + comparison-wavelength optics, fold geometry |
| `BandSum` | `src/analytic/band_sum.hpp` | the LI band-sum estimator: pixel table values, rank-0 point masses, kept-sample counts |

Supporting assets are shared, not duplicated: `so3` (geodesic algebra), `axis_pose_density`
(all `AxisDistribution` types, pole-folding, `log_rho`), `curve_refinement` (§4.5),
`reflection_group`/`entry_measure`/`dp_*` (the retained LI-ported primitives), `discovery`
(fiber component discovery), and `fiber_continuation` (3D sky fibers, adapted into
`PoseCurveKind::kSkyFiber` by `PoseCurveFromFiber`). The layer landed across PRs #660, #661, #662,
#664 and #666; the Lowitz coordinates of §3.2 in #732.

### 1.3 The interpretation boundary

The kernel computes threshold-free mathematical structures: statuses, honest coverage flags
(`CurveCoverage`), `NaN`-carrying unavailability — never display thresholds, severity scores, or
diagnostic prose. The C ABI carries exactly those structures: `lumice_analyze.h` mirrors the kernel
enums one-for-one (`LUMICE_AnalyzeCurveKind`, `LUMICE_AnalyzeEventKind`) and adds no interpretation.
Interpretation lives above the ABI, in `src/presenter/`:

- pose-skeleton selection and symmetry expansion (`analyze_viewmodel.cpp` chooses the
  Plate/Column/Parry/Lowitz skeleton from the captured distribution and reuses mirror traces);
- display framing: the log10 plot factors and the peak-anchored axis range (`inspector_data.cpp`);
- the only prose the product shows about divergence — `"divergent (-> inf; sigma1 = 0)"` for a
  family arc, `"...; sigma1 = 0 or beta = 0)"` for a caustic, `"...; J = 0)"` for a collapsed
  curve or fiber — is a presenter string (`InspectorPoleContext`), rendered by
  `src/gui/views/inspector_profile.cpp` and `src/gui/views/inspector_readouts.cpp`.

No kernel or C-ABI code routes conclusions to card text; the retired v1 diagnostic router is gone.
A GUI change never touches the kernel, and a kernel change never silently moves a displayed
sentence.

### 1.4 Feature selection: physical insight

**What physical fact would this feature help someone understand that is hard to infer from the
simulated image alone?** Ask this before adding a mathematical object to Analyze, including in
future feature planning. MC and BandSum show how contributions combine on the sky. Analytic
structures complement that result: they help someone investigate which poses are allowed, where
an internal reflection reaches its critical angle, and how aperture, transmission and geometric
concentration affect brightness. A feature that restates a visible pattern needs a further reason
to earn a place, such as enabling a measurement the image alone cannot supply.

For example, a bright ribbon alone does not identify which internal reflection reaches TIR. A
step-specific critical-angle curve supplies that mechanism reference; inspecting physical factors
along it can help explain the ribbon without assuming that the curve is its brightness peak.
This is a question about explanatory value, not a scoring or approval procedure, nor a preference
against sampling: a numerically computed implicit curve can still explain a physical mechanism.

## 2. Taxonomy by sky-image dimension

Analyze v2 classifies every structure by the dimension of its sky image, not by its pose dimension.
`PoseCurveKind` is exactly this taxonomy: `kFamily1D`, `kCollapsed2D`, `kCaustic2D`, `kSkyFiber`;
segments additionally distinguish `CurveSegmentKind::kArc` (moving image) from
`CurveSegmentKind::kPointImage` (constant image along a finite arc).

### 2.1 Two-dimensional images: the regular pushforward and the band sum

On a rank-two patch of a two-coordinate pose domain `Q²`, with the raw density coefficient `rho_q`
relative to the Euler measure `dq`, the sky density is the pushforward

```
mu(dx) = [ sum over q ∈ F⁻¹(x) of  rho_q(q) · A(q) · T(q) / |J(q)| ] · dx,
J(q) = F · (F_q1 × F_q2)   (angular coordinates, radians)
```

Changing pose coordinates changes the density coefficient as well as `J` — the formula is not
coordinate-invariant term-by-term, only as a measure — and it is a finite preimage *sum* only
because pose domain and image dimensions agree (both 2). A three-coordinate domain such as full
`SO(3)` mapping to the sky has one-dimensional generic fibers, so its pushforward is a coarea
integral over those fibers, not this sum. The full-`SO(3)` estimator is `BandSum`, the LI
band-sum contract: the antipodal Fibonacci lattice of `u = Rᵀ s_sun` over all poses, events kept
iff `w = A·T > 0`, each pixel summing the kept events whose deviation falls in the pixel's corner
band under the Haar-probability density `rho_H` — the Phase I pixel value is power per steradian
sent along the path by one crystal of the ensemble, per unit incident irradiance. The
full-dimensional `AxisPoseDensity` entry refuses pinned coordinates before sampling
(`band_sum.hpp`), and a rank-0 word short-circuits to a point mass (§2.3). A fourth *visual*
mechanism on 2D images — bright ribbons without any one-dimensional
fold — is described in [non-caustic bright ribbons](non-caustic-bright-ribbons.md); it is a
weighted-measure effect (`rho·A·T` contrast), not a caustic, and Analyze v2 deliberately does not
invent a curve kind for it.

### 2.2 One-dimensional images: three mechanisms

| Mechanism | `PoseCurveKind` | Geometry | Sky density weight |
|---|---|---|---|
| 1D pose family | `kFamily1D` | `Q¹ -> S²`, 0D discrete fibers | `rho·A·T / sigma1` per image length |
| Rank-one collapse | `kCollapsed2D` | `Q² -> B¹ -> S²` fibration | fiber integrals (below) |
| Fold caustic | `kCaustic2D` | generic rank-2 `J = 0` locus, nonzero sky speed | lateral concentration `1/(sigma1·sqrt(|beta|))` |

`kFamily1D` — Plate, Parry, and any one-free-axis manifold. `TraceFamily1D`
(`src/analytic/caustic_continuation.hpp`) traces the image curve with exact margin/event bisection.
`CurveProfile`'s geometry block reports `sigma1` (the sky speed) and
`inverse_normal_jacobian = 1/sigma1`; a stationary point makes the weight integrably singular and is
classified `ProfileGeometryStatus::kDegenerate`, never inverted (§4.2).

`kCollapsed2D` — a two-coordinate pose family whose image is one-dimensional for a structural
reason (e.g. parallel-slab words on Column). The map factors locally as `Q² -> B¹ -> S²`; each base
point owns a whole level fiber `pi⁻¹(t)` in `ker dF`, and the arc's physics is the fiber integral:
`I(t)`, `<A>(t) = I_A(t)/L(t)`, `T_A_bar(t) = I(t)/I_A(t)`, with the identity
`<A·T>(t) = <A>(t) · T_A_bar(t)` implemented as `CollapsedFiberSummary`'s
`average = area_average · effective_transmission`. The dominant witness `f*(t) = argmax A·T` on the
fiber is display evidence, never the integrand. `ScanFiber`
(`src/analytic/collapsed_rank1_continuation.cpp`) and `EvaluateCollapsedFiber`
(`curve_profile.hpp`) produce the fiber samples, open intervals and witness; the full contract is
[rank-one collapsed curves](collapsed-fibration.md).

`kCaustic2D` — the fold locus `Sigma = {J = 0}` of a generic rank-two map, traced by
`TraceCausticLocus` with the Snell-desingularized defining function of §4.1. Two distinct
differential quantities matter along the locus: `sigma1`, the nonzero singular value of the *full*
map differential `dF` (`ProfileGeometry::sigma1`, computed from both image partials), and the
*restricted* speed `|dF·tau|` along the locus tangent `tau` — the node's `sky_speed` field. The
kernel stores them separately (`NodeFromEval2D`, `caustic_2d_continuation.cpp`), and they coincide
only where the tangent is the dominant singular direction. On the locus the two sheets push the
pose measure into a lateral concentration `1/(sigma1·sqrt(|beta|)·sqrt(eps))` at normal sky
distance `eps`, where `beta = nu · D²sky[k,k] / 2` is the transverse second derivative along the
kernel direction (`ProfileGeometry::lateral_beta`, `fold_concentration`). No cap is placed on the
coefficients; at a cusp `beta` tends to *zero* — the concentration diverges while `sigma1` may
stay finite — and the kernel classifies `|beta|` below numerical resolution as `kDegenerate`
rather than inverting it. When the restricted speed `|dF·tau|` vanishes identically over a
stretch, the stretch is a `kPointImage` segment, not a caustic (§2.3), and a speed zero-point is
a `CurveEventKind::kCusp` or `kStationaryPoint` event.

### 2.3 Zero-dimensional images: `kPointImage`

The 0D class covers every structure whose sky image collapses to points. The collapse has two
distinct mechanisms — global and restricted-family — and `IsRankZeroPath` sees only the first:

**Global rank-0 words.** `IsRankZeroPath` (`src/analytic/path_rank.hpp`) tests the geometry on
*all of `SO(3)`*, not on sampled poses: the fold matrix `M = I` within tolerance and
`n_a ∥ −Mᵀ n_b` (zero wedge), so the outgoing propagation equals the incident one at every valid
pose and the whole contribution is a Dirac mass at the sun image — the sky point `s_sun`.
`TraceCausticLocus` reports
`generic_rank = 0` and returns the collapse as a `kCollapsed2D` curve with a `kPointImage`
segment; `BandSum` marks the containing pixel `PixelStatus::kPointMass`. Verified anchors: the
Column basal slab `1-2` and the parallel prism pair `3-6` (each collapsing to the sun image;
`test_caustic_continuation.cpp` `ParallelPathsAndPoleSpinClassifyAsCollapsed2D`,
`test_band_sum.cpp` `RankZeroMassesOfThePrismsParallelPair`).

**Restricted-family collapse — the classical parhelia.** A word that is not globally rank zero
can still collapse to a single sky point once its pose family is fixed. The sufficient structure
has two parts, and both are needed. (i) *Unfolded parallel slab*: `n_a ∥ −Mᵀ n_b` —
`fold_dot = −1`, `wedge_angle = 0`, the `PathDecomposition::slab` degeneracy. The exit face then
unfolds onto a plane parallel to the entry one, and a refraction out through the antiparallel
face exactly inverts the entry refraction, so the outgoing propagation reduces to the folded
incident one and the *sky direction* reduces to the conjugated fold action
`F(R) = (R M Rᵀ)·s_sun` — with `s_sun` the toward-sun unit vector of §1.1, the outgoing
propagation is `−F(R)`. (ii) *Fold commutation*: `M` commutes with every pose of the restricted
family, so `R M Rᵀ = M` throughout
it and `F` is constant — a Dirac mass at the fixed sky point `M·s_sun`. Commutation alone is
vacuous without the slab: a word with no internal reflections has `M = I`, which commutes with
every rotation, yet its entry and exit refractions through nonparallel faces keep the image
moving with the pose (plain refracting prisms such as side-entry Plate `3-5`); outside the slab
class no criterion in terms of `M` alone exists — the full direction map `Phi_P` must be
consulted. The canonical positive case is the 120° parhelion, Plate `1-4-5-2`: the basal
entry/exit pair is a parallel slab (i), and the two internal side-face reflections compose to a
120° turn about the c-axis — a rotation that commutes with the Plate azimuth spin (ii) — so the
mass sits at the sky point `M·s_sun`: the sun direction carried by that 120° c-axis turn, same
altitude, 120° in azimuth.
The repository pins this family collapse twice: case C11 in
`doc/cases/raypath-analysis-cases.md` (whole-family pose collapse to one sky point) and
`doc/archive/raypath-cli-output.md` §3.10; the same class appears as constant-image Plate segments
in `test_curve_profile.cpp` (`PointImageFoldIsInapplicableAndCuspCurvatureIsNotInverted` traces
the PBD sibling `1-3-4-2`). Such a word is a Dirac mass on its restricted pose domain without
being `IsRankZeroPath` — both kinds are 0D images, and only the global kind is a sun-direction
mass. Plate words whose images genuinely sweep circles (e.g. reflection-type words with
latitude-invariant deviation contours, case C10 `3-6-4-8` in the census) sit one layer up: their
azimuthal brightness concentration comes from `rho·A·T` on a moving 1D family, not from a
geometric collapse.

**Local point-image segments inside moving images.** `CurveSegmentKind::kPointImage` marks a
finite arc along which the *restricted* speed `|dF·tau|` vanishes while the pose moves: the
constant-image mirror segments of 1D families (e.g. the upper-tangent-arc mirror branch), the
interior point fibers of Column `3-5-1-7` and `3-1-5-7`, the crossing point arms of Lowitz
`4-2-8-6`, and the boundary-grazing fragments of §4.3. Rank statement, split by the ambient map.
On a point-image locus embedded in a rank-two `Q²` map (the caustic and collapsed cases) the
*restricted* differential along the locus tangent vanishes while the ambient full `dF` generally
remains rank one (`sigma1 > 0`; a `Jet` probe on the Column `3-5-1-7` arm gives `|dF·tau|` at the
1e-15 scale with ambient `sigma1 ≈ 1.008`). On a constant-image `Q¹` family the restriction *is*
the whole map, and the differential of a constant vanishes identically — the restriction is
exactly rank zero. The restricted-family collapses are this case: `Jet<1>` sweeps over all valid
poses of the Plate `1-3-4-2` and `1-4-5-2` mirror segments show derivative norms at the 1e-15
scale, with `CurveProfile` refusing the geometry block as `kNotApplicable`. A point-image arm is
rank-deficient by definition; rank one versus rank zero is a property of the ambient map it is
embedded in, not of the segment kind.

**Fold descriptor is `kNotApplicable` there.** A constant-sky pose fiber has no one-dimensional
image whose transverse fold concentration could be defined, so `CurveProfile` assigns point-image
nodes `ProfileGeometryStatus::kNotApplicable` (`curve_profile.cpp`): `NaN` fold fields with valid
context and optics (`PointImageFoldIsInapplicableAndCuspCurvatureIsNotInverted`). Near-cusp
caustic arcs go through the adjacent small-`beta` `kDegenerate` rule of §2.2 instead.

**No `1/(J + eps)` regularization.** Replacing the singular weight with `1/(J + eps)` — or any
capped/floored substitute — would fabricate finite values whose magnitude is set by the artificial
shift, not by optics. The kernel's standing policy is the opposite: undefined pole density,
nonfinite coefficients, and stationary speeds stay flagged or `NaN` (`collapsed-fibration.md`;
`ProfileGeometry` contracts in `curve_profile.hpp`), and the one place a numerical carrier is
modified at all — the parallel-slab defining function of §4.1 — divides by a *physically strictly
positive* factor and adds no epsilon. Downstream, integrable singularities are framed, not hidden
(§4.2).

## 3. Pose submanifolds, coordinates, and symmetry

### 3.1 The production Euler chart and its generators

The single coordinate authority is `EulerPose` (`src/analytic/euler_pose.hpp`):

```
R(az, zen, roll) = Rz(az − pi) · Ry(−zen) · Rz(roll)    (body -> world, row-major, radians)
```

templated so scalar and automatic-differentiation callers share one expression. `PoseToEulerRad`
(`pose_curve.hpp`) is the inverse, with the exact pole behaviors spelled out; `ImageAltAzDeg` owns
the sky read. The three coordinate generators (as so(3) vectors) are what every Jacobian actually
uses; `GeneratorCrossNorm2D` (`src/analytic/caustic_events.cpp`) computes their pairwise cross
norms from the closed form, and two identities follow from it exactly:

- `||w_az × w_zen|| ≡ 1` and `||w_zen × w_roll|| ≡ 1` for *every* `(az, zen, roll)`;
- `||w_az × w_roll|| = |sin zen|` — the familiar polar area factor, i.e. the genuine chart
  degeneracy of the free-roll 2D families at `zen ∈ {0, pi}`.

These are algebra, not sampling observations: a rank gate that needs "independent generators at the
pole" reads the first identity, and the `|sin zen|` factor is why `TiltedSpin`/`Column` manifolds
reject a periodic free zenith in `PoseManifold::IsValid`.

### 3.2 The Lowitz full-circle zenith torus

`PoseManifold::Lowitz` (PR #732) fixes roll and frees `az ∈ [0, 2pi)` periodic and
`zen ∈ [−pi, pi)` periodic. Three properties, each anchored in code:

1. **No polar chart degeneracy.** With roll pinned the relevant generator pair is
   `(w_az, w_zen)`, and by §3.1 its cross norm is 1 everywhere — including `zen = 0` and
   `zen = ±pi`, where the free-roll chart would degenerate. `PoseManifold::IsValid`
   (`pose_curve.hpp`) admits a full periodic zenith circle in exactly this case, with the
   free-roll rejection left untouched.
2. **One-to-one into SO(3), no double cover.** The world c-axis image is
   `c_w = (sin zen·cos az, sin zen·sin az, cos zen)`, so `(az, zen)` and `(az + pi, −zen)` share a
   c-axis line; but with pinned roll the two corresponding rotations would have to satisfy
   `Ry(−zen) = Rz(pi)·Ry(zen)`, whose matrix entries already contradict each other (`1 = −1` on the
   (2,2) entry) for every `zen` — and an equal c-axis line is not an equal pose. The torus is
   therefore embedded, and no pose in the physical Lowitz family has two torus coordinates.
3. **Consistency with the density layer.** The pose chart and the density chart
   (`Rz(az − pi)·Ry(latitude − pi/2)·Rz(roll)`, `axis_pose_density.hpp`) relate by
   `latitude = pi/2 − zenith`; the torus's negative-zenith sheet is exactly the pole-folded sheet
   that `AxisPoseDensity`'s fold mixture `q1(phi) = Σ q(pi − phi + 2k·pi)` accounts for. The torus
   never clips the sheet, the mirror map wraps zenith back into `[−pi, pi)` during the exact affine
   map (`c_api_analyze.cpp`), and density evaluation retains only
   `AxisPoseDensity`'s own exact-pole flag (chart undefined at `sin(zenith) <= 64·eps`) — the two
   layers partition responsibility without either inventing values at the pole.

### 3.3 The symmetry hierarchy

Symmetry is applied above the kernel, as exact group facts over literal words — never as an
approximate gate inside a solver.

- **Exact true-rotation grouping.** `LUMICE_GroupRaypathSkyMembers` (`src/include/lumice_editor.h`,
  implemented in `src/server/c_api_editor.cpp`) partitions a supplied member list by their
  retained-rotation sky action (identity sky action merges members); only rotations preserving both
  the captured shape scalars and the pose density merge, and improper sky mirrors never do. The
  `xN` multiplicity of a class is the occurrence count of its lexicographically smallest
  representative; multiplicities sum to the member count.
- **Exact chiral mirror reuse.** `LUMICE_FindRaypathSkyMirrors` proposes, per member, the earliest
  prior member carried to it by an exact retained improper element: body matrices `G` with
  `det(G) = −1`, `GᵀG = I`, `G·n_source = n_member`. `LUMICE_AnalyzeMirrorResult`
  (`src/include/lumice_analyze.h`, `src/server/c_api_analyze.cpp`) turns that proposal into the
  mirror image's trace without retracing: with `S_sun` the world vertical-plane reflection through
  the sun azimuth, the pose action is

  ```
  R' = S_sun · R · gᵀ
  ```

  applied as an *exact affine map on the Euler coordinates* (slope/offset per axis, computed from
  `g`), which avoids the inverse chart's arbitrary roll gauge at poles, wraps a periodic zenith
  into `[−pi, pi)`, and is validated against rebuilt rotation matrices and whole-domain support
  mapping before any node is reused.
- **Single non-chiral arcs are traced whole.** A member with no improper partner in its row (or a
  mirror proposal the manifold rejects) has nothing to reuse and is traced from scratch by the
  presenter (`analyze_viewmodel.cpp`); the multiplicity bookkeeping is independent of whether the
  trace was reused. The kernel never merges two words by similarity — the label algebra
  (`PbdOrbit`, `reflection_group.hpp`) is deliberately context-free and the physical filter lives
  in the analysis list.

## 4. Numerical continuation, singularities, refinement, spectral TIR

### 4.1 Snell desingularization and the O(1) residual contract

The 2D caustic corrector works on the Snell-desingularized defining function

```
J_reg(q) = w(q) · J(q),   w = entry_disc · exit_disc   (slot_count >= 2; 1 for a 1-face reflection)
```

(`src/analytic/caustic_continuation.hpp`, `src/analytic/caustic_internal.hpp`). `J_reg` shares the
exact zero set of `J` on the valid domain while keeping `||∇J_reg|| = O(1)` all the way to grazing
Snell cliffs (`exit_disc -> 0`): at a cliff, `w·sigma1² = O(d)·O(1/d) = O(1)`, which keeps the
Newton floor at `O(eps)` where raw `J` machinery would stall. The gradient is closed-form through
`Jet2<2>` (no finite differences), the predictor tangent is `(−∂2 J_reg, ∂1 J_reg)/||∇J_reg||`, and
the *acceptance criterion is an O(1) normal parameter-space distance*:

```
|J_reg| / ||∇J_reg||  <=  residual_tol      (default 1e-12 rad)
```

`grad_tol` (default `1e-9`) is the `||∇J_reg||` floor below which a locus point is an honest
`kLocusSingularity` stop. An exhausted corrector or inability to preserve a regular tangent at the
minimum step remains a budget stop unless stage two certifies a nearby stationary zero; numerical
exhaustion alone never fabricates a geometric event. Regular marching never flips its normal
orientation to bridge a crossing. The separate topology pass in §5.1 resolves only certified
saddles; other stops remain visible in coverage.

Two structural cancellations are handled before Newton projection. For an **unfolded parallel
slab**, the entry normal and `−Mᵀ n_b` agree at the float64 floor (the fold product is owned by
`FoldMatrixOf`). The chain retains all entry/internal/exit incidence gates, but evaluates
`exit_disc = entry_cos²` and `outgoing = R M Rᵀ incident` directly: exit refraction exactly inverts
entry, so subtracting Snell square roots is unnecessary. The carrier omits the canceled exit
factor (`w = entry_disc`), preventing its quadratic zero from masquerading as an interior caustic.
The declared Snell clearance is unchanged; a positive optical boundary is not crossed.
On a single-internal-reflection parallel slab the sun image additionally sits *identically* on the
internal grazing boundary, so the carrier divides `w` by the strictly positive internal incidence
(full jet quotient), removing that boundary as a false Newton attractor. Raw `J`, singular values,
and the epsilon ban are unchanged (`caustic_2d_continuation.cpp`, `path_chain.hpp`).

### 4.2 Integrable singularities versus genuine refusals

The kernel distinguishes, by status, integrable singularities (real physics with divergent
coefficients) from refusals (quantities that do not exist):

- `ProfileGeometryStatus::kDegenerate` marks an integrable singularity: the reciprocal Jacobian
  stays `NaN` and is never inverted from numerical zero. Verified shapes: family-1D stationary
  points, including boundary-coincident stationary endpoints — Plate `3-4-5-7` at its start and
  `3-5-6-7` at its end are degenerate while regular neighbors stay available — in contrast with
  constant-speed odd-reflection slabs such as Plate `3-5-6-7-3`, whose `sigma1 = 2·cos(20°)` at 20°
  elevation everywhere (`test_curve_profile.cpp`,
  `BoundaryStationaryEndpointsAreNotInverted`); caustic cusps (`kCusp` events); and `J = 0`
  fiber crossings of collapsed fibers.
- `ProfileGeometryStatus::kUnavailable` (and `NaN` fields) mark genuine geometry refusals:
  nonfinite tensors, unmet quadrature preconditions. Density availability is *independent* of
  geometry availability: undefined pole density is a density-layer flag
  (`AxisDensityFlag::kUndefinedPole` carried on `rho`/`log_rho`), recorded by
  `EvaluateCurveProfile` without consulting or altering the geometry status — so a node can
  carry an unavailable pole density while keeping available inverse-speed geometry.

Interpretation is the presenter's: `InspectorLeftAxis` (`inspector_data.cpp`) anchors the log10
axis at the finite peak (`upper = ceil(peak + 0.3)` decades, span 3–10, or up to 16 on demand),
trims divergent-prone channels by 98% of arclength mass, and draws a divergent sample pinned to the
top edge of the plot (`divergent -> normalized height 1.0` in `inspector_profile.cpp`) with
`InspectorPoleContext`'s per-kind reason — peak-anchored framing that shows the divergence instead
of rescaling it away. The `T_blue / T_red` log ratio is clamped to `±log10(50)` for the same
reason: bounded display of an unbounded quantity.

### 4.3 Boundary-grazing point-image filtering

A wholly point-image fragment produced by continuation is dropped only under a structural
condition: every one of its nodes clings to one common non-Snell optical margin within corrector
uncertainty (the grazing signature), i.e. `margin = 0` contact along the fragment — the Lowitz
`1-4-2` grazing case. There is no minimum-length cutoff: genuine interior point fibers (Column
`3-5-1-7`, `3-1-5-7`) survive the same filter untouched, and a fragment that cannot prove the
common-margin condition is retained with its coverage flags. The companion slab-carrier division of
§4.1 exists precisely so this filter sees real grazing rather than a numerical zero of the carrier.

### 4.4 Multi-wavelength evaluation and the TIR C⁰ constraint

Fresnel transmission has a `C⁰` `sqrt(·)` cusp at internal-TIR onset — continuous to one, with a
singular derivative on the partial-reflection side — so no wavelength derivative can locate a TIR
event, and a single-wavelength profile cannot represent a blue band. The contracts that follow from
this:

- **Discrete per-wavelength evaluation.** `EvaluateCurveProfile` accepts comparison
  `PathIntrinsic` values (same shape, same literal faces, discrete `n`) and reports per-node
  `ProfileOptics` per wavelength, with per-internal-face `ProfileTirState` from the chain
  discriminant `d_k = 1 − n²(1 − cos² i)` (negative = total, zero = critical). Discriminants and
  angles, never reflectance derivatives, locate events; a grazing accuracy *note*
  (`grazing_discriminant`, default `1e-6`) attaches without ever clamping `T`.
- **Primary observables.** `T_blue / T_red` (the presenter's clamped log ratio, §4.2) plus
  decoupled TIR onset events are the primary chromatic observables. `ScanCurveTir`
  (`curve_profile.hpp`) sweeps a fixed reference curve per comparison wavelength, solving
  `d_k = 0` and classifying each event by direction (`kTotalToPartial`/`kPartialToTotal`) and
  attribution (`kCurvePose`, `kSharedFiber` — validated numerically across 129 fiber probes at
  `|d| <= 1e-8`, `kWitnessOnly`); collapsed-fiber scanning uses fixed sections with
  finite-discriminant intervals isolated to depth 12, and narrow hidden windows are confessed as
  such, not certified.
- **Same-seed discrete chromatic correctors.** `RetraceProfileSeed`/`ProfileChromaticShift` solve,
  from one seed, the wavelength-displaced position (`J_reg = 0` on the transverse section for
  `kCaustic2D`, the same free coordinate for `kFamily1D`) or the displaced TIR onset (`d_k = 0`);
  collapsed/fiber re-tracing is declared unsupported rather than approximated. The Newton stop is
  again the O(1) parameter correction in radians (`parameter_tolerance`, default `1e-11`).
- **Fiber-level validity.** Corridor/TIR corner splitting happens at fiber level
  (`ScanFiber`, §2.2): a corner event splits the collapsed fiber's open intervals so that
  fiber-integrated chromatic claims (`<A·T>_red` vs `<A·T>_blue`) remain integral claims over the
  declared fiber, never a witness pose extrapolated across a corner.

### 4.5 Adaptive refinement and discovery

- **Log-domain worst-first refinement.** `RefinePoseCurve` (`src/analytic/curve_refinement.hpp`)
  is a priority-queue (`std::priority_queue`) post-pass over the four nonnegative physical channels
  — corridor area `A`, transmission `T`, the geometry factor, and `rho` (the engine fills the
  fourth channel from the optional `AxisPoseDensity` when one is supplied) — with per-channel
  floors, an error tolerance in *decades* (default `0.025` above the
  per-channel peak-relative floor), hidden-pocket priority of at least one decade, and an adaptive
  node budget that resolved events do not consume. Non-fiber point-image edges are untouched.
- **Geodesic fiber refinement.** `RefineFiberPoseCurve` (`curve_profile.hpp`) rebuilds sky-fiber
  meshes on the true intrinsic distance: midpoint interpolation is the SO(3) geodesic
  (`so3::Log`/`so3::Exp` of the relative rotation, `curve_profile.cpp`), each coarse edge is split
  into 16 sections with two-sided peak searches, all arclengths become geodesic sums, and
  corridor/TIR events survive cutoff splits. Exact seeds and seams are preserved bit-for-bit.
- **Single-pass discovery.** `IceDiscovery` (`src/analytic/discovery.hpp`) is one normative pass:
  antipodal Fibonacci lattice -> deviation band (`w = A·T > 0`) -> greedy geodesic clustering ->
  Gauss-Newton -> admissibility gate -> dedup -> forward/backward trace -> classification.
  `completeness` is procedural, never a certificate: it means every admissible candidate of *this
  pool* closed or stitched, and densification is not monotone. `LinkProfileFiber` reuses the same
  authority for on-demand along-arc fiber linkage (global band plus hot seed).

## 5. Known structural limits and the post-release roadmap

Item 1 records the delivered topology and its refusal boundary; the remaining items are open
architectural limits, not regressions.

1. **Two-stage Hessian X-junction topology (implemented).** Stage one marches regular smooth
   segments to optical/domain boundaries or honest unresolved locus stops. It does not decide a
   crossing from sky speed or flip a moving arm's orientation. Stage two, `PairCausticJunctions`,
   solves `∇J_reg = 0` near candidate endpoints, checks the optical interior and the zero residual,
   and recognizes a nondegenerate transverse crossing algebraically:

   ```
   J_reg = c L1 L2
   H_{J_reg} = c (∇L1 ∇L2ᵀ + ∇L2 ∇L1ᵀ)
   det H_{J_reg} = −c² |∇L1 × ∇L2|² < 0
   ```

   A first-order dual tier over `Jet2<2>` differentiates the same scalar-typed path chain: the
   third sky derivatives supply the **exact AD Hessian of J**, rather than mistaking the sky
   Hessian for it or finite-differencing production geometry. Opposite-sign Hessian eigenvalues
   define two null-cone lines `vᵀ H v = 0`. Regular interior chords assign arms to the best-matching
   line; the other cone line is an explicit competing identity, not an angular bridge threshold.
   Opposite sides of the *same* line are paired, with periodic chart deltas, tangent orientation,
   arclengths, segments, events and coverage transported together. No undefined-gradient junction
   node is inserted. If the seed grid missed an opposite arm, a bounded predictor on that
   null-cone line seeds the same regular marcher; each missing side is attempted only once.
   Newton-stall provenance is carried separately from maximum-step/iteration budgets: only a
   stationary-zero certificate can promote a stalled endpoint, and unresolved stalls keep their
   budget flag. The search uses existing continuation step bounds and degeneracy floors.
   Unmatched or degenerate candidates and gaps with coincident corridor/TIR transitions retain
   their unresolved stops; this is not a completeness certificate for an arbitrary singularity.

   `kArc` and `kPointImage` arms take the same topology path: only sky speed vanishes on a point
   image, not its parameter tangent. Regressions cover Column `3-1-5` (including shifted periodic
   charts), both arms of Lowitz `4-2-8-6` near `(140.92°, −90°)` at 20° elevation, and the slab's
   simultaneous quadratic grazing endpoints. The moving-only reverse **seed coverage** witness
   remains separate from pairing, so a nearby stationary seed cannot be swallowed by a moving
   arc. Point-image reclassification and the boundary-grazing filter of §4.3 retain their own
   authority; neither is a junction detector.
2. **Q² corridor walls and step-specific internal-TIR arcs (planned).** Following the
   [physical-insight principle](#14-feature-selection-physical-insight), the near-term direction is
   mechanism references: geometric corridor opening/closing on `Q²`, internal critical-angle
   curves distinguished by reflection step, and inspection of physical factors along the TIR
   curves. Existing foundations include `WeightKinks`' closed-form TIR kink circles,
   `Corridor::OverlapMargin`'s common Chebyshev inradius and analytic dual gradient, and optical
   boundary walkers; these do not yet supply end-to-end `Q²` tracing and product integration.
   A corridor wall's sky image need not be the outer envelope: another sheet of the same literal
   path may cover it. TIR reflectance reaches one continuously; its curve alone proves neither a
   brightness peak nor transverse causation or total sky brightness. At regular points,
   `rho_q·A·T/|J|` is only the current local sheet's contribution per steradian (§2.1).
   Fixed-offset high/low-side brightness comparisons, restricted inverse mapping, and strict
   outer-envelope classification are not prerequisites. Visual ridge, width and branch extraction
   are outside current product scope; the derivation, numerical foundations and limitations are
   retained in [non-caustic bright ribbons](non-caustic-bright-ribbons.md).
3. **TIR-based blue-band screening in the MC discovery list.** The discovery list presents
   candidate words with their MC-measured weight; a word's blue-band promise (per-wavelength TIR
   onset structure, §4.4) is computed only after a full trace. Screening candidates by cheap
   discrete multi-wavelength TIR discriminants before tracing would surface blue-band members
   earlier without redefining the rank primitive.
4. **Finite sky-width line brightness.** Caustic concentration `1/(sigma1·sqrt(|beta|))` and fiber
   line densities are per-angle-length quantities. A total flux over a sky region requires an
   explicitly declared finite width (the annotation/overlay layer guesses one today); making the
   width a first-class query parameter is the roadmap item.
5. **W/M direction classes.** The full decomposition signature `(M, n_a, M⁻¹·n_b)` of a word
   determines its direction map on the common optical domain (the `Phi = M ∘ W` factoring);
   quotienting the analysis list by this signature — with a canonical representative rule such as
   "shortest literal member" — would let a researcher jump from a complex word to its simplest
   same-direction-class member. Slab commutation with the fold axis decides `ker dF` in this
   class algebraically.
6. **3D Random singularity catalog.** On full `SO(3)` manifolds, sky fibers, their singular-value
   degeneracies, and X-junction analogues of §5.1 in three parameters have no systematic catalog;
   the two-stage Hessian machinery above is the natural foundation for one.

## Related documents

- [Rank-one collapsed curves and their fibers](collapsed-fibration.md) — the `kCollapsed2D`
  measure, witness, and on-demand evaluation contracts in full.
- [Two-dimensional non-caustic bright ribbons](non-caustic-bright-ribbons.md) — the fourth visual
  mechanism, its Column `3-5-1-7` closed-form case study, and the descriptor gap analysis.
- [Analyze interaction contract](../gui/analyze-interaction-contract.md) and
  [Path Inspector](../gui/path-inspector.md) — the consumer-side boundary of §1.3.
