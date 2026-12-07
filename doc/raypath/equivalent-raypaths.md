# Operator-equivalent raypaths

This is the mathematical and API contract for **Stage 3A**, the core/editor O(3)
queries added in ABI v4.78. GUI Filter chip clustering and a separate reverse-path
editing shortcut belong to Stage 3B; neither is implemented by these queries.
For the independent whole-crystal label actions see [P/B/D symmetry](raypath-symmetry.md)
and [filter matching](filter-architecture.md). For geometric/optical queries see
[Analyze v2 theory](../analytic/analyze-v2-theory-and-architecture.md).

## 1. Derive the directional map, not a face-swap catalogue

Work in crystal-local Cartesian coordinates, with column propagation directions,
one homogeneous isotropic refractive index inside and another outside (at a fixed
wavelength). Let `n_f` be a face's **outward unit normal**. Specular reflection is

\[
 H_f=I-2n_fn_f^T,\qquad H_f^T=H_f,\quad H_f^2=I,\quad\det H_f=-1.
\]

Indeed reflection preserves the tangential component and reverses the normal
component. Thus `H_f` is orthogonal, not generally a proper rotation. Parallel
opposite faces have `n_b=-n_a`, hence **the same** Householder operator. Face
positions do not enter this identity.

For a literal word `w=(f_0,...,f_{k-1})`, `k>=2`, entry and exit are transmissions;
all intermediate hits are reflections. In traversal order the internal direction
therefore becomes

\[
 q_{k-2}=M(w)q_0,\qquad
 M(w)=H_{f_{k-2}}\cdots H_{f_1}\in O(3).
\]

For `k=2`, the empty product is `I`. Its determinant is `(-1)^(k-2)`.
Writing `eta=n_outside/n_inside`, Snell entry on the inward branch is

\[
 q_0=\eta[d-(d\cdot n_{f_0})n_{f_0}]
       -\sqrt{1-\eta^2[1-(d\cdot n_{f_0})^2]}\,n_{f_0}.
\]

At exit, set `v=M(w)q_0` and `mu=1/eta`. The outward branch is

\[
 d_{out}=\mu[v-(v\cdot n_{f_{k-1}})n_{f_{k-1}}]
       +\sqrt{1-\mu^2[1-(v\cdot n_{f_{k-1}})^2]}\,n_{f_{k-1}}.
\]

Consequently **equal `(n_entry,M,n_exit)` implies equal outgoing direction for
every common admissible incident direction**, not just sampled directions or
one orientation ensemble. The same local identity holds after any common body
rotation. It is a sufficient directional-equivalence certificate, not a claim
that every coincident outgoing direction requires the same certificate.

The domain qualification matters: the incoming ray must enter the stated face,
meet each stated reflecting face in order, and reach an exit with a real Snell
root on the outward branch. Different words can have different admissible
apertures, encounter positions, intermediate Fresnel factors and energies.
**Equal operators do not imply equal visibility, throughput, or feasibility.**
In a convex crystal every physical word has `f_i != f_{i+1}`: a straight ray
leaving a planar boundary into the body cannot next intersect that same plane.
This necessary condition is checked now; it is not sufficient feasibility.

### Normal authority and numerical meaning

Core consumes the production `CrystalGeom` normal slots, re-normalized in double,
and forms the products in double. The config adapter builds a nondegenerate
reference body using the configured upper/lower wedge angles through the existing
production geometry factory. Heights, face distances and their random draws move
or remove faces but do not change a defined parametric plane's normal. Slots
with no area may still participate; a cone angle disabled by the production
geometry has no cone normal, and a word naming it is invalid. This is not a
random mesh preview, and it never infers normals from prism-only swap tables.

The theory uses exact real equalities. The implementation is **not symbolic exact
arithmetic**: the componentwise local rewrite tolerance is `16*epsilon_float`
(approximately `1.91e-6`), while every emitted word is checked against the original
product at `1e-5`. Production plane coefficients and stored unit normals both
undergo float rounding. Double renormalization cannot recover those bits: using
`2*epsilon_float` as a conservative unit-normal error budget, the bound
`||delta H||_2 <= 2||delta n||_2` and perturbing both product orders gives a
first-order commutator budget of `16*epsilon_float`. This recognizes non-45-degree
complementary wedges such as 28/62 without using angle-specific exceptions.
The final same-product gate remains independent and rejects accumulated drift.
These are dimensionless, unit-normal-based bounds, not length/area thresholds.
Grouping also compares product entries at
`1e-5`; it does not round products into hash cells. Thus grouping is the declared
numerical approximation to this exact certificate, including its tolerance band.

## 2. Nested L1 scope and orthogonal expansion flags

The closures below are nested *when all earlier moves are admitted*. Their API
flags are independently selectable, not successive enum values.

| Level | Allowed rewrite / certificate | Stage 3A |
|---|---|---|
| L1-a | Fixed endpoints/length/internal face multiset; adjacent commuting-generator rearrangements, always preserving `M` | Implemented: `COMMUTING=1u` |
| L1-b | L1-a plus internal substitutions with equal `H`, notably parallel opposite normals; still fixed endpoints/length | Implemented: `PARALLEL_SUB=2u`; standalone flag substitutes without rearranging |
| L1-c | All fixed-length words with the same `M`, including noncommuting Coxeter braid rewrites | Roadmap; grouping can already recognize a supplied same-`M` pair |
| L1-d | Same `M` across different lengths by identity insertions/cancellations, with an explicit extra-hit cap | Roadmap, excluded from current grouping |

For two normals `a,b`,

\[
 H_aH_b-H_bH_a=4(a\cdot b)(ab^T-ba^T).
\]

Thus the reflections commute exactly when their planes are perpendicular or
parallel. This one law accounts for basal `1/2` with every prism face `3..8`,
basal with basal, and opposite prism pairs `3/6`, `4/7`, `5/8`. It also detects
any actual pyramid perpendicularity (e.g. matching 45-degree upper/lower faces);
generic sloped pyramid faces do **not** commute. Examples:

- L1-a: `3-1-4-5 <-> 3-4-1-5`; `3-4-7-5 <-> 3-7-4-5`.
- L1-b: `3-1-5 <-> 3-2-5`; `13-1-3 <-> 13-2-3`.
- L1-c: the 60-degree reflection relation `3-4-3 <-> 4-3-4`
  inside any fixed entry/exit word. This changes the multiset, not just its order.
- L1-d: `3-5 <-> 3-1-2-5`, because `H_2 H_1=I`.

L1-a means the **commuting trace**, not arbitrary multiset permutations that happen
to have the same final matrix through other relations. Its enumeration uses
linear extensions of the noncommutation dependence order. L1-b enumerates that
same order with equal-operator label choices, allowing a final valid word even
when a hypothetical swap/substitution intermediate has adjacent duplicates.
It does not require physically realizable intermediate editing states.
The result cap alone does not bound dead-prefix search. A suffix is rejected if
its forced copies of any face exceed the gaps supplied by other remaining hits,
accounting for the fixed previous and exit faces. Combinatorially dead
`(used occurrences,last face)` states are memoized. Neither duplicate output
membership nor a failed numerical product check is cached as suffix infeasibility:
those depend on the full prefix. This pruning therefore does not truncate the
commuting closure or change when the 65th distinct output triggers overflow.

The original is always first in `commuting`, including with `flags=0` or only
`PARALLEL_SUB`. Remaining L1-a words follow deterministic occurrence-order
traversal; L1-b contains only novel words not already in `commuting`. Candidate
substitution labels are ascending. Endpoints are never substituted. At most
**64 distinct total words** are returned. `overflow=true` means a 65th distinct
valid word was actually discovered, not merely that capacity was reached.
Commuting results have priority over substitutions when the cap truncates the set.

## 3. P/B/D is an orthogonal quotient, not another fold rewrite

P/B/D relabels the **whole word**, including entry and exit. Its orbit need not
preserve this pointwise directional map. Conversely equal internal operators need
not be in the P/B/D orbit. Classify an expanded member as already covered iff
its canonical filter representative equals the original's representative under
the requested mask. Core delegates to `DeriveGeometricSymmetry`,
`DeriveSymmetryGating(kLabel,...)`, `DeriveDSymmetryParams`, and
`ReduceRaypathByPeriod`; there is no second face-action implementation.

The `kLabel` is essential: this answers what the **filter** matches. P/B act even
when the shape/pose lacks their physical symmetry; D retains its existing
azimuth/roll gate. It is not the Analyze physical quotient.

- `3-1-5 -> 3-2-5` is covered when B is active, not when B is off.
- `13-1-3 -> 13-2-3` is **not** a B image: B also changes entry `13` to `23`.
- The original is always covered, even with a zero mask.

The C JSON `covered_by_pbd` is a boolean array aligned with `commuting` followed
by `parallel_sub`. Covered members remain in the two expansion arrays; coverage
is metadata, not a lossy removal pass.

## 4. Metadata-free grouping

The stable key is **`(f_0,f_{k-1},length,M)`**. Literal endpoints are deliberately
stricter than merely parallel endpoint planes. Length is deliberate even when
an identity pair cancels. No GUI provenance, expansion flag, representative
history or saved cluster id is needed. A supplied L1-c braid pair can group,
but `3-5` and `3-1-2-5` remain separate, as do `1-3` and `3-1`.

The batch query returns the earliest compatible input representative's index;
invalid/null/short rows get `-1` without poisoning other rows. Pairwise matrix
comparison avoids quantization-boundary glitches. Approximate equality is not
transitive: input-order greedy representative comparison, rather than tolerance
chaining, makes a deterministic partition whose every member matches its own
representative. It is not a claim of exact equivalence classes at the band edge.

## 5. Why reversal is not equivalence

Optical reciprocity reverses **both** the word and its boundary conditions:
`(d_in,d_out)` becomes `(-d_out,-d_in)`. It does not assert that reversing a word
under the **same Sun and oriented ensemble** produces the same sky pattern.
Even though the reverse internal product is `M^-1=M^T`, its endpoints exchange
roles, and their Snell maps do not generally commute with that change.

A concrete counterexample is the plate circumzenithal arc (CZA), `1-3` versus
`3-1`. For a horizontal plate and low Sun in the CZA range, basal entry then
prism exit gives the high-sky arc. Side entry preserves the sign of the internal
vertical propagation component; the reversed word cannot instead reach the
upper basal exit for that illumination. Exchanging those words is not a harmless
filter expansion.

For a given pair of unequal propagation directions, a half-turn `C_2(b)` about
`b=(d_in-d_out)/|d_in-d_out|` maps the reciprocal pair back to the original pair:
`C_2(b)(-d_out)=d_in`, `C_2(b)(-d_in)=d_out`. In the equal-direction limit use any
perpendicular half-turn axis. This rotation is direction-dependent, not generally
a retained crystal/pose symmetry. An isotropic Random **Haar SO(3)** ensemble is
invariant under every such rotation, so reciprocity yields the exact rotated
reverse-path correspondence (including the reciprocal optical/aperture measure
for a reciprocal medium with the same exterior index). This is the general
ensemble guarantee; special oriented ensembles may retain individual required
rotations, but no such guarantee holds for arbitrary Plate/Column/Parry laws.
Neither new API generates reversal as a move or identifies words *because* they
are reverses; a coincident certificate is still judged by the ordinary key.

## 6. Analyze v2 feasibility roadmap

Keep the algebraic candidate generator independent of illumination and pose.
A future Analyze v2 adapter can test each candidate against the literal-path
geometric aperture, face existence, forward-hit ordering and Snell/TIR domain,
then attach throughput/measure information for a specified pose law and spectrum.
Those are extra filters/annotations, not reasons to mutate the O(3) certificate
or silently merge path energies. Extra-hit bounds for L1-d and feasibility-query
budgets must be explicit. The present APIs create no Analyze handles and change
no existing filter semantics, struct layouts, or saved-file format.
