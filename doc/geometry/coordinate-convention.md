[中文版](coordinate-convention_zh.md)

# Coordinate System and Rotation Convention

> **Breaking change (v3).** The rotation chain was reworked in the v3 release.
> Configurations carrying `crystal.axis.*` from earlier releases will render with
> different orientations and may need to be re-authored against the conventions
> below — including the `azimuth` sign convention and the `−180°` chain offset.
> `filter.raypath` and `light.*` / `view.*` are unaffected.

This document defines the coordinate systems, axis conventions, and rotation
chain that Lumice uses for crystal orientation, light source placement, and
camera viewing. All numeric examples use degrees unless explicitly noted as
radians.

## 1. Crystal Local Coordinate System

The crystal local frame is fixed to the hexagonal mesh and rotates with the
crystal. The convention is right-handed with:

- `N1` (face 1, top basal) outward normal → local `+z` (the c-axis)
- `N3` (face 3) outward normal → local `+x`
- `N1 × N3` → local `+y` (right-hand rule)

Other faces follow from hexagonal symmetry. The current face-slot and face-number
mapping is declared in `src/core/geo3d_closedform.hpp` and populated by
`ComputeClosedFormPrism` / `ComputeClosedFormPyramid`; `Crystal::PopulateFromCfGeom`
then carries those numbers into the tracing representation without reconstructing them
from normals.

`Nx` denotes the outward unit normal of face `x` (pointing from crystal interior
to exterior). The c-axis is identified with N1 throughout this document.

## 2. World Coordinate System

The world frame is fixed and right-handed:

- `+z` points to the zenith
- The `xy` plane is the local horizontal (the ground plane in halo simulations)
- `+x` is the reference azimuth direction (see §3)

The world frame is the reference for both crystal orientation sampling and
camera viewing.

## 3. Azimuth Convention

Lumice uses the **mathematical convention** for azimuth angles:

- Azimuth `az = 0°` corresponds to world `+x`
- Increasing azimuth rotates **counter-clockwise** when viewed from `+z`
  looking down toward the ground
- This is the opposite of the geographic convention (north = 0°, increasing
  toward east)

The same convention applies to all azimuth-typed fields: `crystal.axis.azimuth`,
`scene.light_source.azimuth`, and `render[].view.azimuth`.

## 4. Light Source Position

The sun direction is parameterized by `(altitude, azimuth)`:

- `altitude` (also called solar elevation) ∈ [0°, 90°]: 0° on the horizon,
  90° at the zenith
- `azimuth` follows the §3 convention; `azimuth = 0°` places the sun in the
  `+x` direction
- `diameter` controls the angular spread of the sun disc

`SampleRayDir` (in `src/core/simulator.cpp`) emits incoming photon directions
**toward** the observer (i.e. opposite to the sun position vector); this is a
sampling-side convention transparent to user-facing config.

## 5. Typical Crystal Poses (in world coordinates)

The following poses are characteristic of the four built-in axis presets.
Each description fixes the **mean** orientation; the actual sampled orientation
includes Gaussian / uniform perturbations as configured (see §7).

### 5.1 Plate

- `N1` points to world `+z` (c-axis vertical)
- The crystal rotates freely around `N1` (around world `+z`)

### 5.2 Column

- `N1` lies in the `xy` plane (c-axis horizontal)
- `N1` rotates around world `+z` (sampled by `azimuth`)
- The crystal rotates freely around its own `N1` (sampled by `roll`)

### 5.3 Parry

- `N3` points to world `+z`
- The crystal rotates freely around `N3` (around world `+z`, sampled by
  `azimuth`); `roll` is locked near 0° to keep `N3` stable upward

### 5.4 Lowitz

- `N3 × N1` lies in the `xy` plane
- `N3 × N1` rotates around world `+z` (sampled by `azimuth`)
- `zenith` carries a large Gaussian perturbation (σ ≈ 40° by default), so the
  c-axis swings widely around the zenith — this large σ is what gives Lowitz
  its visual signature, not a separate chain term

## 6. Rotation Chain

Lumice uses a single rotation chain, applied uniformly to all preset types
and all custom configurations. Given an orientation sample `(azimuth, zenith,
roll)` (in degrees), the local-to-world rotation is:

```
R(azimuth, zenith, roll) = Rz(azimuth − 180°) · Ry(−zenith) · Rz(roll)
```

The chain is applied **inner to outer** to a local-frame vector:

1. `Rz(roll)` around the local c-axis (which initially coincides with world `+z`)
2. `Ry(−zenith)` around world `−y`
3. `Rz(azimuth − 180°)` around world `+z`

`Rn(θ)` is the standard right-handed rotation matrix about axis `n` by angle `θ`.

The implementation is `lumice::BuildCrystalRotation(azimuth_rad, latitude_rad,
roll_rad)` (in `src/core/simulator.hpp`), where `latitude_rad = π/2 − zenith_rad`
to match the spherical sampling convention used internally.

## 7. Preset Default Sampling Parameters

| Preset | zenith              | azimuth                | roll                    |
|--------|---------------------|------------------------|-------------------------|
| Plate  | Gauss(μ=0°, σ)      | Uniform [0°, 360°)     | Uniform [0°, 360°)      |
| Column | Gauss(μ=90°, σ)     | Uniform [0°, 360°)     | Uniform [0°, 360°)      |
| Parry  | Gauss(μ=90°, σ)     | Uniform [0°, 360°)     | Gauss(μ=0°, σ) locked   |
| Lowitz | Gauss(μ=0°, σ_L)    | Uniform [0°, 360°)     | Gauss(μ=0°, σ) locked   |

"locked" means the GUI fixes the distribution type to Gaussian and only the σ
is user-adjustable. The default σ values follow `kAxisPresets` in
`src/gui/axis_presets.hpp` (currently σ = 1° for Plate / Column / Parry, σ_L =
40° for Lowitz).

The visual differences between presets at runtime come primarily from the
**distribution shape** (Uniform vs locked Gaussian, or large σ vs small σ),
not from differences in mean parameters; Column and Parry, in particular,
share the same `(μ_az, μ_zenith, μ_roll)` triple at default and differ only
in how `roll` is sampled.

## 8. The −180° Azimuth Offset

The offset of `−180°` on the azimuth term is required by the local-frame
choice `N3 = +x`. Without the offset, the Parry default
`(zenith = 90°, azimuth = 0°, roll = 0°)` would map `N3` to world `−x`
instead of `+z`, which would contradict §5.3.

Numerical verification at the Parry default:

```
R = Rz(−180°) · Ry(−90°) · Rz(0°)

N1_world = R · (0, 0, 1)
         = Rz(−180°) · Ry(−90°) · (0, 0, 1)
         = Rz(−180°) · (−1, 0, 0)
         = (+1, 0, 0)             → +x

N3_world = R · (1, 0, 0)
         = Rz(−180°) · Ry(−90°) · (1, 0, 0)
         = Rz(−180°) · (0, 0, 1)
         = (0, 0, +1)             → +z   ✓
```

Intuitively, the `−180°` offset aligns "azimuth = 0° in config" with "`N1` on
the `+x` side at the Parry pose", which is the natural reading for users
configuring crystals against a `+x = sun direction` reference.

## 9. Camera (View) Convention

The camera frame is independent of the crystal frame and is parameterized by
`(elevation, azimuth, roll)` under `render[].view`:

### 9.1 Forward Direction

The camera forward direction in world coordinates is:

```
forward = (cos(elevation) · cos(azimuth),
           cos(elevation) · sin(azimuth),
           sin(elevation))
```

Equivalently:

- `elevation = 0°, azimuth = 0°` → forward = `+x`
- `elevation = 90°` → forward = `+z` (looking up)
- `elevation = 0°, azimuth = 90°` → forward = `+y`

The implementation is `lumice::BuildViewMatrix` in
`src/gui/preview_renderer.cpp` and the equivalent core path.

### 9.2 Azimuth and Elevation Sign Conventions

`view.azimuth` follows the same mathematical convention as in §3
(counter-clockwise from `+x` when viewed from `+z`).

`view.elevation`: positive values look upward. `elevation = -10°` looks
slightly below the horizon.

### 9.3 Roll

`view.roll` rotates the camera around its forward axis. Positive `roll`
rotates the image counter-clockwise as seen by the viewer (i.e. the camera's
local `+x` axis rotates toward its local `+y`).

### 9.4 Relation to Light Source

The view azimuth and the light source azimuth use the **same** azimuth
convention but are independent parameters. With `light_source.azimuth = 0°`
(sun in the `+x` direction) and `view.azimuth = 0°`, the camera looks **toward**
the sun.

A common convention for halo screenshots is to set `view.azimuth = 180°` so
the camera looks **away** from the sun, with the sun behind the observer; this
is independent of the chain conventions in §6.

### 9.5 Summary of Field Semantics (No Behavior Change)

The `view.*` fields' values and semantics are not affected by the chain rework
in §6. Existing configs and `.lmc` files that set `view.*` continue to render
the same camera framing.

### 9.6 Modal Crystal Preview Camera (GUI-internal)

The modal-tab crystal preview and the entry-card thumbnail share an *internal*
camera convention that is separate from the simulator camera in §9.1–9.5.

- **Camera position (logical):** at world `(0, -dist, dist·tan(15°))` looking
  at the origin, with world `+z` as up. The 15° downward elevation is fixed
  via `kCameraTiltDeg` in `src/gui/gui_constants.hpp`.
- **Implementation:** because the GUI mesh undergoes a Y-Z swap during build
  (`crystal_preview.cpp::BuildCrystalMeshData`: core `+z` → mesh `+y`,
  core `+y` → mesh `-z`), the swap *implicitly* establishes the
  "camera at world `-y`, world `+z` up" view. `CrystalRenderer::ComputeMvp`
  appends a small `Rx(+kCameraTiltDeg)` rotation for the elevation. The
  positive sign tilts world `+z` (mesh `+y`) toward the camera so the
  crystal's top face is visible (looking down at the crystal from above).
- **Observation vs physical pose (Edit Entry):** `g_crystal_rotation` stores only
  the session observation rotation **O**, initially `Rx(+3°) Ry(−28°)` in mesh
  coordinates: a 3/4 oblique view with the renderer's unchanged 15° tilt giving
  an 18° total pitch. The mesh's representative pose **R** is derived every
  frame from the live Axis edit buffers, irrespective of the sticky preset
  label or classifier thresholds. The already-swapped mesh uses `S R Sᵀ`.
  Plate stays flat; locked-roll Parry stays flat-top. A broad near-zero Zenith
  swing with locked roll uses a display tilt up to `min(1σ, 45°)`, blending in
  smoothly above spread 3° (Uniform uses half its width). Its generator arc stays
  centered on the true mean, not the display tilt. Full Uniform roll uses a 22°
  display offset away from the poles, distinguishing Column from Parry even
  without axes. Only a fully isotropic triple (all three Uniform ranges 360°)
  uses an isometric sentinel: it has no distinguished orientation. These are
  illustrations, not sampled simulation poses; the parameters are never changed.
- **Composition:** mesh and face-number overlay both receive `O · (S R Sᵀ)`;
  the renderer then applies its fixed camera tilt. Equivalently, model is
  `S R Sᵀ` and view rotation is `tilt · O`. World references and generator axes
  receive only `O`, never `R` again. Inspector's explicit model/view interface,
  near plane and eye-space face/edge classification are unchanged.
- **Interaction:** drag left-multiplies O with a Rodrigues rotation. Right drag
  rotates around mesh `+y` (world `+z`); downward drag rotates around mesh `+x`.
  Wheel changes observation zoom. Reset View, a different crystal and an Axis
  label chip switch reset O to the default oblique view and zoom to default. Parameter edits
  and Reset All do not change O; R follows their resulting live parameters.
  Reopening the same crystal retains O. Neither O nor the derived portrait is
  serialized. Entry-card thumbnails retain their separate
  `DefaultPreviewRotation` convention; they do not own the modal's observation.
- **Continuous Euler generator portrait:** for `a = az − π`, the signed axes are
  `w_az = e_z`, `w_zen = Rz(a)(−e_y)`, and `w_roll = R e_z`, all converted by S
  to the same mesh/world frame. They are the angular velocities of the three
  Euler factors, not a family lookup. At `roll=0`, `w_zen` is collinear with the
  rotated local-y H3 long diagonal, automatically giving the Lowitz axis. At
  the poles both the duplicate roll ring and axis are suppressed until Roll is
  focused. Locked roll likewise has no resting ring.
- **Distribution and depth:** zero spread has no arc; Gaussian shows a softly
  fading ±1σ swing, capped at ±90° for readability. Uniform uses its actual total
  range; full spin (≥359°) is a 305° open arc with a single arrowhead. Bounded
  swings have two arrowheads; Zigzag uses ±amplitude, Laplacian ±scale, with
  the same readable cap, not a claim about finite probability support. Random
  draws no gizmo lines. A faint neutral horizon is drawn only for narrow
  Azimuth (<180°), never on top of a wide Azimuth ring. Zenith is coral,
  Azimuth teal and Roll amber, matched by small pips beside the Axis row labels.
  Resting axes are exterior stubs, starting 0.06 beyond each independent convex
  ray exit and extending 0.24, clipped to the viewport. Ray exits use the live
  mesh face planes: `min(n·p / n·a)` for each side with positive denominator.
  Arc radii use the maximum perpendicular vertex radius plus axis-specific
  margins (Zenith 0.14, Azimuth 0.18, Roll 0.15), clamped to [0.36, 0.88].
  Rear-hemisphere and crystal-occluded segments are continuously drawn at
  0.36× and 0.20× opacity instead of dashed gaps. Foreground strokes are 2 px,
  or 2.6 px when focused. Face labels are drawn last, using the shared
  `ProjectCrystalPointToImage` projection.
- **Focus:** hovering or editing a Zenith/Azimuth/Roll row emphasizes that
  generator, reveals a subtle interior axis segment at 0.35× opacity and dims
  its siblings to 0.14 opacity. **Axes** on the existing Style / Reset View row
  hides every gizmo even during focus, without changing document state or
  adding modal height. It defaults ON and is session-only. The preview precedes the controls in the
  immediate-mode layout, so it consumes the preceding frame's transient row
  focus; the signal expires when the row is no longer submitted. Focus, span,
  pose and segment-count witnesses are reset at GUI test case boundaries.

These conventions are *internal* to the GUI preview pipeline; they do not
affect serialization, simulation, or the export camera (§9.1–9.5).

### 9.7 Equirectangular (`rectangular`) Lens: Core Follows the Pose, the GUI Does Not

Owner decision, 2026-09-02. The two sides answer different questions about this
lens and are *both* right; this section exists so the next reader does not have
to re-derive that, and does not "fix" one of them into the other.

**Core.** The equirectangular map follows the **full** camera pose — azimuth
**and** elevation **and** roll — through the very same rotation every other lens
consumes. `BuildProjParams` fills `ProjParams::rot` with
`MakeCameraRotation(cfg)` for every lens type, and the `kProjRectangular` branch
of `ProjectExitToPixel` starts from the same camera-frame vector the single-lens
family uses:

```
c = R^T · (−w)              // ApplyRotTranspose, identical to linear/fisheye/globe
lon = atan2(−c.x, +c.z)     // RectangularForward(c.z, −c.x, −c.y)
lat = asin(−c.y)
```

The axis assignment is the part worth stating, because several permutations
would satisfy "follows the pose" and only this one keeps the degeneracy below:
`+c.z` is the optical axis, so the boresight lands at the centre of the map;
`−c.y` is the polar axis, because the camera's local `+y` points at the world
nadir under the `Rz(−90°+roll)·Ry(90°−el)` half of the chain; `−c.x` is the
remaining quadrature axis, and its sign is what makes the degeneracy exact.

Until 2026-09-02 core reduced the camera rotation to one scalar,
`az0 = atan2((R·ẑ)_y, (R·ẑ)_x)`, and subtracted it from the longitude. Since
`R·ẑ = (cos el·cos az, cos el·sin az, sin el)`, that scalar is identically `az`
— so a tilted or rolled camera produced a **bit-identical frame**, which is what
the change fixes. The `az0` field is gone from `ProjParams`; nothing reads it.

**Degeneracy at `el = roll = 0` (why nothing that shipped moved).** Substituting
`el = 0, roll = 0` into `R = Rz(az)·Ry(90°−el)·Rz(−90°+roll)` gives

```
R = [[ sin az, 0, cos az],
     [−cos az, 0, sin az],
     [      0, −1,     0]]
```

so with `g = −w`:

```
c.x =  sin az·g_x − cos az·g_y
c.y = −g_z
c.z =  cos az·g_x + sin az·g_y
```

Writing `g_x = ρ·cos φ`, `g_y = ρ·sin φ`:

```
lon = atan2(−c.x, c.z) = atan2(ρ·sin(φ−az), ρ·cos(φ−az)) = φ − az
lat = asin(−c.y)       = asin(g_z)
```

which is *exactly* the old form (`RectangularForward(−w)` giving
`lon₀ = atan2(g_y, g_x) = φ` and `lat₀ = asin(g_z)`, then `lon = lon₀ − az0`
with `az0 = az`). The pointwise equality is asserted by
`LmProj.RectangularAtZeroElevationAndRollReproducesTheAzimuthOnlyForm`
(`test/golden-analytic/core/test_projection.cpp`), which carries the old formula
verbatim so the identity survives the field's deletion.

The **one** exception is the two poles, `g = ±ẑ`: there both `atan2` arguments
vanish on both sides and the longitude is arbitrary by the nature of the map.
The old form put the pole at column `−az`, the new one at the boresight column.
The row — the half that carries meaning — is unchanged.

Two consequences follow from the degeneracy rather than from any extra work:
every shipped `rectangular` config renders identically (they all sit at
`el = roll = 0`), and the GUI↔CLI export comparison needs no new argument, since
the GUI only ever exports this lens at a zero pose (below).

**GUI.** The preview keeps a **fixed all-sky texture** and applies no view
transform to it at all: `LensIsFullSky` puts `rectangular` in the same class as
the four dual-fisheye types, `preview_renderer.cpp` sets
`needs_view_transform = false` for them, and `RenderPreviewPanel` pins
`elevation / azimuth / roll` to zero for that class on **every frame**. This is
the division of labour, not an omission — on the GUI side every camera-pose
transform is the front end's job, applied at display time by resampling the
texture, so pushing the pose into the projection would apply it twice.

Because that per-frame rule is the single enforcement point (the `.lmc` loader,
the CLI-JSON importer and the personal-defaults overlay are all plain
transcripts, and all four `renderer.*` keys are default-eligible), it is pinned
from both directions:
`view_display_controls/an_arriving_document_cannot_smuggle_a_full_sky_pose`
covers the three arrival paths and the exported config they produce, and
`view_display_controls/which_view_sliders_apply_depends_on_the_lens` covers the
widget path.

The two sides are compared against each other in
`VisibleMaskGuiParity.RectangularFollowsTheFullCameraPoseAndTheGuiIsAFixedTexture`
and `AnnotationOverlayGuiParity.RectangularFollowsTheCameraPoseAndTheGuiDeliberatelyDoesNot`:
they agree exactly at a zero pose, differ by a pure horizontal shift under an
azimuth, and differ with a vertical component under elevation or roll.

### 9.8 Raypath 3D Orbit Camera (GUI-internal)

> Historical v1 camera derivation. The `analyze_point_view` file anchors below are retired; they do not specify the v2 Inspector camera. Current host/view ownership is in [path-inspector.md](../gui/path-inspector.md).

The Analyze workspace's raypath 3D view (the point inspector's trace region)
uses a small orthographic orbit camera of its own. This section pins its
convention, and — because this is the third GUI camera to state one — the drag
metaphor all of them share.

**The basis.** `OrbitBasis` (`src/gui/analyze_point_view.hpp`) answers in the
display frame, which is z-up (the crystal's c-axis, `+z`, is up on screen):

```
fwd   = (cos p·cos y,  cos p·sin y,  sin p)   // view direction: viewer -> scene, z-up spherical
right = (sin y, −cos y, 0)                    // = fwd × ẑ, normalized
up    = right × fwd                           // right × up = −fwd (toward-viewer is −fwd)
```

`yaw` sweeps the horizontal plane (from `+x` toward `+y`), `pitch` rises from
that plane toward `+z` and is clamped to `±88°`. The clamp is what keeps the
`fwd × ẑ` singularity (fwd parallel to `+z` at pitch `±90°`) unreachable, and
it makes `right` a function of the yaw alone — a pure pitch drag cannot move
anything sideways on screen. The gui_test pin asserts that as an exact
invariant (`point_inspector_shows_the_point_fiber_and_the_path` reads the same
`OrbitBasis` the renderer draws with). Projection is orthographic: screen
`x = d·right`, screen `y = d·up` (y up on screen). Handedness: `right × up =
−fwd`, so the toward-viewer direction is `−fwd` and the visible near face
lies on the `−fwd` side (the gui_test pin's landmark `M = −fwd + 0.25·right`
is placed accordingly). Geometric meaning of the pitch sign: positive pitch
tilts the view direction UP from the horizon — the eye sits below the plane
looking up at the crystal (the default `22°` is an upward view).

**The drag mapping (grab).** Dragging the canvas follows the project's one
drag metaphor: *the near face follows the hand*. Right drag decreases yaw,
down drag decreases pitch:

```
orbit_yaw_deg   −= delta.x · 0.5°
orbit_pitch_deg −= delta.y · 0.5°    // clamped to [−88°, +88°]
```

The orbit state is session-level display state (`PointViewState`): nothing is
persisted, and adopting a new point document keeps the camera where the user
left it (a viewing preference, not scene data).

**The three GUI cameras agree — at the metaphor, not at the glyph.** Grab is
the invariant; the formulas differ legitimately because they parameterize
different things. Verbatim from source:

| Camera | What the parameters mean | Drag formulas (source) |
|---|---|---|
| Render main view, inside-out lenses | the **camera** inside a fixed scene | `azimuth −= dx·gain;  elevation += dy·gain` (`app_panels.cpp`) |
| Render main view, Globe lens | the camera, outside-in | `azimuth += dx·gain;  elevation −= dy·gain` — flipped from inside-out precisely so the sphere still follows the hand (`app_panels.cpp` comment) |
| Modal crystal preview trackball (§9.6) | observation **O** of the whole portrait (mesh + world references), never physical **R** | axis `(dy, dx, 0)/|d|` in world coords, angle `|d|·0.01`; right drag spins about world up, down drag tips the crystal top toward the viewer (`ApplyTrackballRotation`) |
| Raypath 3D orbit camera (this section) | the **object** under a fixed camera (orbit angles) | `yaw −= dx·0.5°;  pitch −= dy·0.5°` (`analyze_point_view.cpp`) |

Note the ray3D row and the inside-out Render row carry *opposite vertical
glyphs* (`pitch −= dy` vs `elevation += dy`) and both are grab: inside-out
lenses move the camera, so the content's apparent motion is the camera's
negation, while the orbit camera rotates the object directly. Reading the
table as an inconsistency to be "aligned" would break grab on one side — the
convention this section pins is the metaphor, and the per-camera formulas are
each correct for what they parameterize.

## 10. Persistence Compatibility

### 10.1 Fields with Changed Semantics (Breaking)

- `crystal.axis.{zenith, azimuth, roll}`: The chain change in §6 means the
  rendered orientation for the same numeric input changes. Old `.lmc` /
  `config.json` files will produce visually different results.

### 10.2 Fields with Preserved Semantics

- `filter.raypath`: Face indices remain physically anchored. The closed-form
  slot tables in `src/core/geo3d_closedform.hpp` and the `face_number`
  assignments in `ComputeClosedFormPrism` / `ComputeClosedFormPyramid` keep
  `raypath = [3, 5]` on the same physical face pair; `Crystal::PopulateFromCfGeom`
  copies those numbers directly into the tracing representation.
- `light.*`, `view.*`, `crystal.shape.*`, `filter.symmetry`: Unchanged.

### 10.3 Migration Strategy

There is no automatic migration script. Users with stored configurations
should re-author the `crystal.axis.*` fields against the new chain. The
typical pose descriptions in §5 are the canonical reference for what each
preset should look like.

For deterministic axis values (e.g. `axis.zenith = 90`), the migration is
usually a single sign or 180° swap, easily reproduced by visual inspection
of the rendered output. For probabilistic distributions (Gaussian / Uniform),
the distribution shape is unchanged — only the rendered orientation is
affected.

#### Quick orientation deltas (deterministic axes)

The following table compares N1 / N3 world directions for the same
`(azimuth, zenith, roll)` numeric input under the old and new chains. Use it
as a sanity check when re-authoring fixed orientations.

| (azimuth°, zenith°, roll°) | Old N1 → world | New N1 → world | Old N3 → world | New N3 → world |
|----------------------------|----------------|----------------|----------------|----------------|
| (0, 0, 0)                  | +z             | +z             | +x             | −x             |
| (0, 90, 0)                 | +x             | +x             | −z             | +z             |
| (180, 90, 0)               | −x             | −x             | −z             | +z             |
| (90, 0, 0)                 | +z             | +z             | +y             | −y             |

Notable patterns:
- For `zenith = 0` (Plate-like) and `roll = 0`, the N3 direction flips along
  `±x`; if the old config relied on N3 pointing to `+x`, change `azimuth` by
  180° in the new chain
- For `zenith = 90` (Column / Parry), N3 flips between `±z`; configurations
  that wanted "N3 facing the zenith" (Parry semantics) get this for free
  under the new chain at `azimuth = 0°`, whereas the old chain required
  ad-hoc adjustments
- Configurations using full `azimuth = Uniform[0°, 360°)` sampling are
  statistically invariant; no migration is needed for those

## 11. Verification

Implementation correctness is gated by three independent layers:

1. **Mathematical**: Unit tests in `test/unit-correctness/core/test_simulator.cpp`
   (`BuildCrystalRotation.CaseA_AzOffsetOnly` ... `CaseD_RollAroundCAxis`)
   assert the chain output for four distinguishable inputs that probe each
   chain term individually.
2. **Structural**: GUI thumbnails (`src/gui/thumbnail_cache.cpp`) display
   the canonical preset poses described in §5.
3. **Physical**: E2E reference images (`test/e2e-correctness/references/*.jpg`) and GUI
   reference images (`test/gui/references/*.png`) verify that rendered halo
   patterns are stable across chain changes; configurations with full-azimuth
   uniform sampling are statistically invariant under the chain rework, so
   their reference images remain valid without regeneration.

If any layer fails after a chain modification, investigate in this priority:

- Sign of the `azimuth − 180°` offset (§8)
- Sign convention of azimuth (§3)
- Sign of `Ry(−zenith)` in the middle term (§6)

## Appendix: Chain Output Quick Reference

The following four cases are mathematically distinguishable, probe each chain
term in isolation, and are exactly what
`test/unit-correctness/core/test_simulator.cpp` asserts.

| Case | (az°, zenith°, roll°) | N1_world (= R · ê_z) | N3_world (= R · ê_x) | Probes               |
|------|------------------------|----------------------|----------------------|----------------------|
| A    | (0, 0, 0)              | +z                   | −x                   | az − 180° offset     |
| B    | (0, 90, 0)             | +x                   | +z                   | Ry(−zenith) sign     |
| C    | (90, 90, 0)            | +y                   | +z                   | Rz(az − 180°) for az ≠ 0 |
| D    | (0, 0, 90)             | +z                   | −y                   | Rz(roll)             |

Tolerance: `Dot3(N_actual, N_expected) > 1 − 1e-5`.

Preset correspondences:

- Plate at default: zenith = 0° → reduces to Case A (modulo random roll/az)
- Parry at default: zenith = 90°, roll ≈ 0° → matches Case B (modulo random az)
- Column at default: zenith = 90°, roll uniform → same chain output as Parry
  at the means; presets differ in roll **distribution**, not in chain output
- Lowitz at default: zenith = 0° (mean) with large σ → behaves like Plate
  at the mean, with c-axis swinging widely due to σ

## 10. Screen Handedness (Render Projection Convention)

Sections §1–§9 fix the **world** coordinates, the azimuth math convention, and
the camera forward direction — but they deliberately do **not** mandate which
side of the screen an increasing azimuth maps to. That screen left/right mapping
is a **render presentation** choice, made once and applied consistently across
every render path (CLI direct-output image, the GPU Metal/CUDA backends, and the
GUI preview). The core simulator (world directions + rotation chain) is
unaffected and continues to follow §3.

**Convention: `right = +az`.** For an inside-out lens facing the sun, a sky
feature at increasing azimuth appears **further to the RIGHT** on screen. This is
the user-habit-natural direction and is identical for the CLI image and the GUI
preview (they must agree — that is the whole point of standardizing here).

- **Single-lens family** (linear + the four single fisheyes: equal-area,
  equidistant, stereographic, orthographic): `+az → screen RIGHT`.
- **Globe** (option-B outside-in spherical view): intentionally **OPPOSITE**,
  `+az → screen LEFT`. Viewing the celestial sphere from *outside* mirrors it
  horizontally relative to the inside-out (naked-eye) view, so globe being the
  opposite side of the inside-out family is correct, not a bug.
- **Rectangular / equirectangular**: `+az → screen RIGHT` (the conventional
  equirectangular longitude direction); consistent with the single-lens family.

**Implementation.** The screen-x handedness lives in the single-lens branch of
`lm_proj::ProjectExitToPixel` (`src/core/shared/projection_shared.h`, the single
source shared by legacy CPU / Metal / CUDA), so all backends inherit the same
convention. The GUI's independent forward implementations
(`ProjectWorldDirToScreen` in `preview_renderer.cpp`, `WorldDirToPixel` in
`overlay_labels.cpp`) already produce the same `right = +az` result.

**Regression guard.** Because a handedness flip is invisible to forward/inverse
round-trip tests (they close by construction under any self-consistent
convention), this convention is pinned with **absolute screen-side** assertions:
`test/golden-analytic/core/test_projection.cpp` (backend absolute-column pins)
and `test/unit-correctness/gui/test_render_handedness_guard.cpp` (cross-implementation
check across backend + both GUI forwards + the interaction read-back). See
scrum-321 (azimuth-handedness-alignment) for the audit and decision record.
## 11. Pixel Centre Convention (Forward Binning ↔ Mask ↔ Shader)

§10 fixes which *side* of the screen a direction lands on. This section fixes the
sub-pixel question underneath it: given a continuous image coordinate, **which
pixel is that, and where inside the pixel is its centre?** The two halves used to
answer differently, by exactly half a pixel.

**Convention: pixel `px` covers the continuous span `[px - res/2, px + 1 - res/2)`,
and its centre is at `px + 0.5 - res/2`.** The image is symmetric about the frame
centre, and the addressable span is `[-res/2, res/2)`.

Both directions of the mapping follow from that one statement, and each is owned
by exactly one place:

- **Forward** (sky direction → pixel index): `px = floor(v + res/2)` — the binning
  at the end of every branch of `lm_proj::ProjectExitToPixel`
  (`src/core/shared/projection_shared.h`). `LM_FLOOR` / `LM_FN` make that header
  compile into all three backends, so legacy CPU, Metal and CUDA cannot disagree
  about it.
- **Inverse** (pixel index → sky direction): sample at `px + 0.5 - res/2` — the
  render-domain mask (`src/core/lens_proj_build.hpp`, `mask_detail::PixelToWorld`
  and the per-family helpers) and, independently, the GUI preview shader, whose
  `pos = v_ndc * u_resolution * 0.5` is the same symmetric convention expressed in
  NDC.

They compose exactly: substituting a pixel centre into the forward gives
`floor(px + 0.5) == px` for every integer `px`, so a round trip returns the pixel
it started from with no slack.

**What this replaced.** Forward binning used to be `floor(v + res/2 + 0.5)`, which
put its addressable span at `[-res/2 - 0.5, res/2 - 0.5)` — not symmetric about the
frame centre, and half a pixel away from what the mask and the shader assumed. The
visible consequences were all sub-pixel and none of them was wrong-looking on its
own, which is why it survived so long: a round trip slid by a pixel; a direction on
an image-circle rim could bin inside on one side and outside on the other; and the
extreme rim of a dual-fisheye disc was squeezed into slivers a few thousandths of a
pixel wide.

**Consuming this convention.** Core answers a pixel INDEX, not a continuous
coordinate. Anything that compares core's answer against a continuous position — a
GUI forward, an un-projection, an overlay anchor — must convert first, by taking
that pixel's centre (`index + 0.5` in image space). Comparing the bare index
against a continuous coordinate measures the truncation rather than the projection;
under the old `+ 0.5` binning that category error was hidden, because the index
happened to be a *round* of the continuous coordinate and the residual was a
symmetric half pixel.

**A THIRD pairing: the GUI's source-texture gather.** The two bullets above are
the two directions of one mapping over the *render* domain — the frame being
produced. There is a third place the same convention is load-bearing, and it is
easy to miss because it is neither a forward nor an inverse of the target lens:
the GUI preview re-projects an all-sky **source texture** that core produced by
this same binning, so the shader must also read that texture in this convention.
That read is `dualFisheyeToUV` in `src/gui/preview_renderer.cpp`, and the rule
there is `uv = pixel / tex_res` — the plain division, with **no** `+ 0.5`.

The reason is that GL's own texture addressing is already stated in these terms:
a sample at `uv * tex_res == px + 0.5` lands on the centre of texel `px`, which
is the same sentence as the convention above. So handing GL a coordinate already
expressed in core's binning convention is all that is required, and adding half a
texel first applies the centring **twice**. The failure that produces is not
"reads the wrong texel" — it moves every fragment onto a texel corner, so every
sample comes back a 2×2 bilinear average. Whole-frame softening is invisible
without something to compare against, but a dual-fisheye source has one: the two
discs map `y_norm` to `fx` with opposite signs, so one shared pixel offset becomes
two *opposite* sky directions, and the ±5° equator overlap band blends two
different patches of sky into a smear along the horizon. Commit `4d9e3643` wrote
that `+ 0.5` correctly against the old `floor(v + 0.5)` binning; commit `f1bf1e9e`
changed the binning and updated the render-domain pair above without this third
one, which is how the two sides came to disagree.

**Regression guard.** Exact-equality round trips over the forward and the mask's
own inverse, in `test/golden-analytic/core/test_visible_mask.cpp`
(`GlobeInverse.RoundTripsAgainstTheForwardGlobeBranch` and
`RectangularInverse.RoundTripsAgainstTheForwardRectangularBranch`). They demand
the recovered pixel back, with no tolerance, which is what makes any reappearance
of a half-pixel offset a red rather than a slack absorbed silently.

The third pairing has its own guard, in
`test/gui/functional/test_preview_dual_fisheye_gather.cpp`. It cannot be a
round trip in C++ — the gather lives in GLSL, and a mirrored copy of the formula
in a test would only assert against itself. Instead it renders the real shader
with the source format's `r_scale` set to 1, which makes the display-side inverse
and the gather-side forward the same projection at the same scale and collapses
the chain to an identity: canvas pixel `(col, row)` must read source texel
`(col, row)`. A one-texel checkerboard then measures the convention directly —
sharp means each fragment read a single texel, and a collapse to flat mid-grey
means it averaged a 2×2 block. Note its scope: it detects a **systematic offset**
shared by every pixel, which is what a convention mismatch is. A projection error
that relocated content without softening it (a rotation, a mirrored disc) keeps
the checkerboard sharp and passes here; those are covered by the `lens_proj`
reference images and `test_visible_mask_gui_parity.cpp`.

## 12. Direction-Vector Semantics (Travel vs Position)

Sections §2–§3 fix the world frame for **position-like** quantities. This section is the
single authority for **direction vectors** — the unit 3-vectors that flow through the C API
(`cone_center`, `incident_direction`, `target_direction`, `outgoing_direction`,
`LUMICE_UnprojectPixel`'s result), and for how they relate to the sky-point labels users
write in configs and on the CLI (`--center`, `--target`, the GUI pick readout).

**Two kinds of unit vector, one frame.** Both live in the §2 world frame (+z the zenith,
azimuth per §3); they differ only by a negation:

- the **position** of a sky point `(alt, az)` — the vector pointing AT it:
  `pos = (cos alt · cos az, cos alt · sin az, +sin alt)`;
- the **travel direction** of light arriving FROM that point — the propagation an outgoing
  ray carries when it is displayed there: `AltAzToDir(alt, az) = −pos =
  (−cos alt · cos az, −cos alt · sin az, −sin alt)`.

This reconciles the two statements that read as a contradiction before this section existed:
"the zenith is z = −1" (`lumice_engine.h`'s direction contract) and "+z is the zenith" (§2).
The first speaks about travel directions — light arriving from the zenith travels straight
DOWN, `z = −1`; the second about position vectors. Same frame, two vector kinds, one
negation apart. Concretely: `LUMICE_UnprojectPixel` returns travel directions; a render's
`ProjectExitToPixel` consumes a ray's outgoing propagation `w` and lands it on the pixel whose
travel direction is `−w`.

**The display rule.** A ray that exits with propagation `w` is displayed at (and its energy
accumulates at) the sky point it comes from: `position(display) = −w`, i.e. the label
`DirToAltAz(w)` (`alt = asin(−z)`, `az = atan2(y, x) − 180` — the `−180` here only undoes the
negation between travel and position; it is a different −180° from §8's crystal-chain offset).
A halo ray deviated by `δ` from the sun's incoming direction therefore displays at label
distance `δ` from the sun's label — the user-visible geometry every oracle in the tests is
written against.

**What fills what.** `src/util/sky_direction.hpp` (`AltAzToDir` / `DirToAltAz`) is the one
implementation of the label ↔ travel-direction conversion. The fill rule for every
light-travel-convention consumer:

| field | correct fill | a negated fill would query |
|---|---|---|
| `LUMICE_RaypathAnalysisRequest.cone_center` (CLI `--center`, GUI Point mode) | `AltAzToDir(P)` | P's antipode |
| single-path `target_direction` (CLI `raypath --target`) | `AltAzToDir(P)` | P's antipode |
| `incident_direction` (`SunIncidentDirection`) | `AltAzToDir(sun)` | a source at the antisolar point |

Why the cone fill is the negated position and still selects P itself:
`ConeMembership` dots the centre against outgoing propagations, and a ray displayed at P
propagates along `AltAzToDir(P)` — so `dot(AltAzToDir(P), w) = cos(angle(P, display(w)))`.
The same identity makes `AltAzToDir(P)` the correct fiber target: the kernel seeks exits
whose propagation equals the vector handed in, and those are exactly the exits displayed at
P. The absolute-position tests that pin this (`test_cone_absolute_sky_position_at_non_zero_altitude`,
`test_cone_azimuth_is_not_mirrored_on_a_fixed_pose`,
`test_target_absolute_sky_position_at_non_zero_altitude`) use the 22° halo and hand geometry
as oracles, precisely because a self-consistency check passes under every one of these
conventions — including the wrong ones.

**External tools passing position vectors.** A consumer whose own API speaks in position
vectors (Lumice Integral's `sun_direction(alt, az)` is `pos`, not `−pos`) must negate before
filling an engine direction field, and must not read an engine travel direction as a bearing
without adding the 180° back. Most confusion to date has come from comparing a LI azimuth
(position bearing, LI's kernel targets are positions) with an engine CLI label (also a
position bearing) while forgetting that the two kernels' target FIELDS sit on opposite sides
of the travel/position negation: same labels, different vector kinds handed to the kernel.

## 13. Lens Landing Domain (Full-Sky Coverage per Family)

§10/§11 fix where a direction lands *on* the canvas. This section fixes the
question underneath every cross-check between an image and a direction-domain
statistic: **which directions a lens family lands on the canvas at all**, and
therefore what a per-frame energy share means before it may be compared with a
full-sky number (an analysis `total_energy`, a chain-table share, `mc_evidence`).

**Share-domain statement.** An analysis run (`Lumice analyze`, `--roi sky`)
accumulates every outgoing segment regardless of direction: its share of a chain
lives on the **whole-sky domain**. A render frame accumulates only segments the
lens deposits into a pixel: its share lives on the **lens landing domain**. The
two are different denominators **by design**; comparing them requires either a
same-domain cross-check (a cone ROI on both sides) or the explicit landing
fractions below.

**Landing domain per family** (uniform-sky landed fraction, lens-scale formulas
of `lm_proj::ProjectExitToPixel`):

- **Rectangular**: 1.0 — `lon` wraps by modulo, `lat` stays inside the canvas
  for every direction with `|polar| < 1`. The exact poles (`|polar| == 1.0f`)
  sit on an f32 blade of the map: `py = floor(-asinf(polar)·scale + H/2)`
  cancels catastrophically at `lat = ±π/2`, so the last ulp of the platform's
  `asinf(±1.0f)` decides between the last canvas row and one row past it
  (where the frame's bounds check drops the ray). Apple libm rounds π/2 down
  and lands in-canvas; glibc x86_64/aarch64 and MSVC round up and drop —
  measured on the same fixture across CI (run 38034154651: Ubuntu x86_64 /
  Ubuntu ARM64 / Windows MSVC red, macOS green), and reproduced on macOS by
  pushing `lat` one ulp in the glibc direction. A direction δ radians off the
  pole lands with margin δ·`scale` pixels, so the blade is a measure-zero set
  of input directions, not a neighbourhood effect (a uniform sphere set with
  `|z| ≤ 0.9999975` keeps a 0.023 px row margin). A rectangular full-sky
  frame and a full-sky analysis total agree to float summation noise (measured
  4e-8 relative; that residual is a per-pixel double running sum narrowed to
  float once at publish — `src/server/render.hpp`/`render.cpp` — the
  mechanism the energy-identity test's tolerance formalizes), which is what
  makes this family the calibration arm for energy-accounting audits.
- **Dual-fisheye**: 1.0 — each hemisphere folds onto one inscribed disk
  (`rho^2 = 1 - |z| <= 1` exactly), and the fold boundary's tangent set (where
  a disk meets the canvas edge) belongs to the last edge bin:
  `ProjectExitToPixel` clamps the dual branch's post-floor integer pixels into
  the canvas (the one family that clamps internally; every other family keeps
  caller-side bounds checks) — see the record below.
- **Single fisheye (fov 180) on a square canvas**: the inscribed disk covers the
  forward hemisphere (`rho^2 = 1 - cz <= 1`). Past 90° (`cz < 0`, `rho > 1`)
  `kFisheyeEqualAreaMinCz = -1 + 1e-3` (the antipode numerical floor) still
  admits directions down to theta ≈ 177.4° — but admission is not landing.
  The EAR forward map is azimuth-preserving (pixel radius `rho · short/2`),
  and the square canvas's bounds check clips azimuth a second time: of the
  admitted off-disk directions only the diagonal sectors
  (`max(|cos φ|, |sin φ|) ≤ 1/rho`) land inside the canvas; the rest project
  past the canvas edge and are dropped silently. The landing azimuth share
  shrinks from every azimuth at the rim (`rho = 1`) to zero at the
  half-diagonal (`rho = sqrt(2)`), so this family's uniform-sky landed
  fraction is strictly below 1.0 — a single-fisheye square frame is *not* a
  full-sky calibration arm. Near the rim (`rho ≈ 1`, most azimuths landing)
  the corners of one view are still the horizon band of the opposite view: an
  up-looking and a down-looking frame each deposit that band once, so their
  summed share exceeds 1 (measured 1.121 on the reference scene). This is the display-domain
  semantics — each frame is "what this view's canvas sees" — not an energy
  leak: no pixel receives energy twice within one frame, and the exposure
  anchor does not read frames.

**Fold-boundary loss (dual-fisheye): fixed — was a silent edge-bin drop.** A
segment whose travel direction rounds to `wx == -1.0f` in float32 — the
direct-through families of a horizon sun (parallel-face transmission and the
low-deviation side-entry chains; the 22° halo itself is 22° away and
unaffected) — projects to `sx = +1.0f`, `z_hemi = 0`, `x_norm = +1.0f`,
`fy = cy + r = 128.0f`, `py = 128`: the fold boundary meets the canvas edge,
and floor's half-open binning put that tangent set one row or column past the
canvas, where every caller's bounds check (`src/core/lens_proj_build.hpp` and
its kernel-side siblings) dropped it silently. On the reference scene this
deleted 5.98% of segments carrying 18.9% of the frame energy (historical
measurement, pre-fix: frame sum vs analysis total = 0.8107; uniform direction
sets measured exactly 1.0 — a generic synthetic direction set is structurally
blind to the defect, which is why the regression pin drives the collapsing
directions themselves). `analyze --roi frame` reproduced the same number
bit-for-bit, both paths sharing the projection predicate. Fixed by clamping
the dual branch's post-floor integer pixels into the last edge bin
(`lm_proj::ProjectExitToPixel` in `src/core/shared/projection_shared.h`,
commit `30ac22e8`): boundary-belongs-to-edge-bin, the same convention as the
rectangular family's `lon = +pi` modulo wrap. A dual-fisheye frame total and a
full-sky analysis total now agree to float summation noise, on the reference
scene at both 256x128 and 1024x512 (the identity pins in the raypath
histogram consumer suite and the cone cross-check tool both hold without an
escape flag). The `mc_evidence` caveat that inherited this under-count
against render-arm dual denominators is lifted for this item (see
the historical `doc/archive/raypath-cli-output.md` §7.5).

**Cross-check rule.** The only legal image↔analysis share comparison is
same-domain: a cone ROI computed on both sides (the analysis `--roi cone`, and
the image integrated over the cone's pixels through the inverse of the same
projection). The rectangular full-sky frame is the trivial same-domain case —
its landing domain *is* the whole sky (the Rectangular bullet above), which is
exactly what makes it the calibration arm. For a single-fisheye frame,
comparing a frame share against a full-sky analysis share is a category error —
the corner and azimuth-clipping semantics alone put that landing domain below
1.0 per view (and their two-view sum above). The dual-fisheye family, at
exactly 1.0, is the fisheye exception: since the fold-boundary fix its frame
total is a legal full-sky comparator, alongside the rectangular frame.
