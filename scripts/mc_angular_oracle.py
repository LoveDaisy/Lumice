#!/usr/bin/env python3
"""Offline world-angular moments and independent regular-prism support checks.

compare accepts two NPZ files with directions [replicates,roots,3] and weights
[replicates,roots]. Misses have zero weight; every launched root is included.
The 15 observables are E, x/y/z, x^2/y^2/z^2 and eight world-space octants.
support probes float proposal bounds through liblumice_testapi against double
nearest-plane geometry. Exit 0: checked observables pass; 1: discrepancy/support
loss; 2: invalid input. A finite scan cannot prove exact support.
"""

import argparse
import json
from pathlib import Path
import sys

import numpy as np


APOTHEM = np.sqrt(3) / 4
NORMALS = np.array([[np.cos(j*np.pi/3), np.sin(j*np.pi/3), 0] for j in range(6)]
                   + [[0, 0, 1], [0, 0, -1]])
OBSERVABLES = ["energy", "x", "y", "z", "xx", "yy", "zz"] + [f"octant_{i}" for i in range(8)]


def observe(world, weight):
    """Weighted observables divided by launched roots, never successful roots.

    Zero-weight rows may contain zero directions. Positive-weight directions
    must be unit propagation vectors in one fixed world frame. No color or
    exposure normalization is fitted here.
    """
    world, weight = np.asarray(world, dtype=float), np.asarray(weight, dtype=float)
    if weight.ndim != 1 or len(weight) == 0 or world.shape != (len(weight), 3):
        raise ValueError("directions [roots,3] and weights [roots], roots>0 required")
    if not np.isfinite(world).all() or not np.isfinite(weight).all() or np.any(weight < 0):
        raise ValueError("finite directions and nonnegative finite weights required")
    if np.any(abs(np.linalg.norm(world[weight > 0], axis=1)-1) > 1e-6):
        raise ValueError("positive-weight world directions must be unit vectors")
    sector = ((world[:, 0] > 0).astype(int) + 2*(world[:, 1] > 0) + 4*(world[:, 2] > 0))
    return np.r_[weight.mean(), np.mean(weight[:, None]*world, axis=0),
                 np.mean(weight[:, None]*world**2, axis=0),
                 np.bincount(sector, weights=weight, minlength=8)/len(weight)]


def compare_moments(before, after, paired=False, sigma=6.0):
    """Exploratory SE sentinel, not a simultaneous-confidence theorem.

    Pairing is opt-in and requires matched independent replicate seeds. Seeds
    reused within a method are not independent replicates. Zero SE plus nonzero
    difference is a failure, never a silently zero standardized score.
    """
    before, after = np.asarray(before, dtype=float), np.asarray(after, dtype=float)
    for values in (before, after):
        if values.ndim != 2 or values.shape[1] != 15 or len(values) < 2 or not np.isfinite(values).all():
            raise ValueError("at least two finite replicate vectors of length 15 required")
    if not np.isfinite(sigma) or sigma <= 0:
        raise ValueError("positive finite sigma required")
    delta = after.mean(axis=0)-before.mean(axis=0)
    if paired:
        if before.shape != after.shape:
            raise ValueError("paired inputs need the same replicate count")
        se = (after-before).std(axis=0, ddof=1)/np.sqrt(len(before))
    else:
        se = np.sqrt(before.var(axis=0, ddof=1)/len(before) + after.var(axis=0, ddof=1)/len(after))
    rejected = abs(delta) > sigma*se
    return {"observables": OBSERVABLES, "difference": delta.tolist(), "standard_error": se.tolist(),
            "rejected": [name for name, bad in zip(OBSERVABLES, rejected) if bad],
            "paired": paired, "sigma": sigma}


def trace_prism(direction, position, entry, target, index, height):
    """Independent lossless two-hit Snell/Fresnel trace in eight convex half-spaces.

    Side normals are numbered 0..5, bases 6..7 (product polygons 3..8,1,2).
    Entry points must be on the declared entry plane. Both basal planes take
    part in the nearest crossing. Reflected/longer paths are outside this
    positive transmitted literal. No proposal bounds enter this calculation.
    """
    d, p = np.asarray(direction, dtype=float), np.asarray(position, dtype=float)
    if d.ndim != 2 or d.shape[1] != 3 or p.shape != d.shape:
        raise ValueError("direction and position must have shape [roots,3]")
    if (not np.isfinite(d).all() or not np.isfinite(p).all() or
            np.any(abs(np.linalg.norm(d, axis=1)-1) > 1e-12)):
        raise ValueError("finite positions and unit directions required")
    if not np.isfinite(index) or index <= 1 or not np.isfinite(height) or height <= 0:
        raise ValueError("finite index>1 and height>0 required")
    entry, target = np.broadcast_to(entry, (len(d),)), np.broadcast_to(target, (len(d),))
    if (not np.issubdtype(entry.dtype, np.integer) or not np.issubdtype(target.dtype, np.integer) or
            np.any((entry < 0) | (entry > 7) | (target < 0) | (target > 7))):
        raise ValueError("integer plane ids 0..7 required")
    offsets = np.array([APOTHEM]*6 + [height/2]*2)
    n0 = NORMALS[entry]
    # Dot-product rounding allowance in each plane's own length scale. A fixed
    # absolute epsilon would admit points outside extremely thin basal slabs.
    roundoff = 8*np.finfo(float).eps
    entry_margin = roundoff*(np.sum(abs(p*n0), axis=1) + abs(offsets[entry]))
    if np.any(abs(np.sum(p*n0, axis=1)-offsets[entry]) > entry_margin):
        raise ValueError("position must lie on its entry plane")
    cos0 = -np.sum(d*n0, axis=1)
    tang = d + cos0[:, None]*n0
    inward = np.sqrt(index**2-np.sum(tang*tang, axis=1))
    q = tang-inward[:, None]*n0
    dots = q @ NORMALS.T
    distances = np.full(dots.shape, np.inf)
    np.divide(offsets-p @ NORMALS.T, dots, out=distances, where=dots > 0)
    hit = np.argmin(distances, axis=1)
    ne = NORMALS[target]
    k = np.sum(q*ne, axis=1)
    disc = 1-index**2+k*k
    valid = (cos0 > 0) & (hit == target) & (k > 0) & (disc > 0)
    margin = roundoff*(abs(p) @ abs(NORMALS).T + abs(offsets))
    valid &= np.all(p @ NORMALS.T <= offsets+margin, axis=1)
    e = np.sqrt(np.maximum(disc, 0))
    outgoing = q + (e-k)[:, None]*ne
    transmission = np.zeros(len(d))

    def fresnel(air, ice):
        return 1-.5*((air-index*ice)/(air+index*ice))**2-.5*((index*air-ice)/(index*air+ice))**2

    transmission[valid] = (fresnel(cos0[valid], inward[valid]/index) * fresnel(e[valid], k[valid]/index))
    return outgoing, transmission, hit


def support_scan(api, index=1.31, height=.35, points=10001):
    """Seek real-support witnesses outside the shared float 3->5 air cap.

    z is kept in double for the physical target and converted to float by the
    proposal hook. This explicitly tests the continuous/double target against
    a float proposal; it is not evidence of an existing engine rendering bug.
    Only three positive witnesses are retained, not a large raw-data campaign.
    """
    if points < 2:
        raise ValueError("at least two scan points required")
    axial = np.linspace(-.59, .59, points)
    zeros = np.zeros(points)
    bounds = api.prism35_ranges(index, height, axial, zeros, zeros)
    radii = np.sqrt((1-axial)*(1+axial))
    deficits = radii-bounds[:, 1]
    witnesses = []
    for i in np.flatnonzero(deficits > 0):
        z, t = axial[i], (radii[i]+bounds[i, 1])/2
        x = -np.sqrt((radii[i]-t)*(radii[i]+t))
        qx = np.sqrt(index**2-z*z-t*t)
        lo, hi = max(-.25, .25-2*APOTHEM*t/qx), min(.25, .5-APOTHEM*t/qx)
        if lo >= hi:
            continue
        y = (lo+hi)/2
        length = (1.5*APOTHEM-np.sqrt(3)/2*y)/(.5*qx+np.sqrt(3)/2*t)
        h = -z*length/2
        _, transmission, hit = trace_prism([[x, t, z]], [[APOTHEM, y, h]], 0, 2, index, height)
        if transmission[0] > 0:
            witnesses.append(dict(z=float(z), t=float(t), t_hi=float(bounds[i, 1]),
                                  lost_width=float(deficits[i]), y=float(y), h=float(h),
                                  transmission=float(transmission[0]), hit=int(hit[0])))
            if len(witnesses) == 3:
                break
    return {"scan_points": points, "inward_cap_count": int(np.sum(deficits > 0)),
            "max_inward_width": float(max(0, deficits.max())), "witnesses": witnesses,
            "support_loss_detected": bool(witnesses), "exact_support_proven": False}


def audit_prism35_support(api, direction, position, index=1.31, height=.35):
    """Check independently accepted body-frame rays against the float proposal.

    The entry is side 3 (+x); target side 5. Height-band misses are diagnostics,
    not support loss: the full-face branch keeps positive height density there.
    """
    d, p = np.asarray(direction, dtype=float), np.asarray(position, dtype=float)
    _, weight, _ = trace_prism(d, p, 0, 2, index, height)
    accepted = np.flatnonzero(weight > 0)
    if not len(accepted):
        raise ValueError("no positive 3->5 transmission in the supplied support samples")
    z, t, y = d[accepted, 2], d[accepted, 1], p[accepted, 1]
    h = np.where(z < 0, -p[accepted, 2], p[accepted, 2])
    bounds = api.prism35_ranges(index, height, z, t, y)
    outside_t = (t < bounds[:, 0]) | (t > bounds[:, 1])
    outside_y = (y < bounds[:, 2]) | (y > bounds[:, 3])
    outside_band = (h < bounds[:, 4]) | (h > bounds[:, 5])
    witnesses = [dict(root=int(accepted[i]), z=float(z[i]), t=float(t[i]), y=float(y[i]), h=float(h[i]),
                      bounds=bounds[i, :6].tolist(), transmission=float(weight[accepted[i]]))
                 for i in np.flatnonzero(outside_t | outside_y)[:3]]
    return {"accepted": len(accepted), "outside_t": int(outside_t.sum()), "outside_y": int(outside_y.sum()),
            "outside_height_band": int(outside_band.sum()), "witnesses": witnesses,
            "support_loss_detected": bool(witnesses), "exact_support_proven": False}


def load_moments(path):
    with np.load(path, allow_pickle=False) as data:
        d, w = data["directions"], data["weights"]
        if w.ndim != 2 or d.shape != (*w.shape, 3):
            raise ValueError("NPZ requires directions [replicates,roots,3], weights [replicates,roots]")
        return np.array([observe(a, b) for a, b in zip(d, w)])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    angular = commands.add_parser("compare", help="compare weighted world-space root samples")
    angular.add_argument("before", type=Path)
    angular.add_argument("after", type=Path)
    angular.add_argument("--paired", action="store_true")
    angular.add_argument("--sigma", type=float, default=6)
    support = commands.add_parser("support", help="seek float corridor support counterexamples")
    support.add_argument("--library", type=Path, required=True, help="liblumice_testapi path")
    support.add_argument("--points", type=int, default=10001)
    support.add_argument("--samples", type=Path, help="instead audit NPZ body directions [roots,3], positions [roots,3]")
    support.add_argument("--index", type=float, default=1.31)
    support.add_argument("--height", type=float, default=.35)
    args = parser.parse_args(argv)
    try:
        if args.command == "compare":
            report = compare_moments(load_moments(args.before), load_moments(args.after), args.paired, args.sigma)
            failed = bool(report["rejected"])
        else:
            # Only this command needs the engine. No compilation or logging callbacks.
            sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
            from test.support.mc_verification import VerificationApi
            api = VerificationApi(args.library.resolve())
            if args.samples:
                with np.load(args.samples, allow_pickle=False) as data:
                    report = audit_prism35_support(api, data["directions"], data["positions"], args.index, args.height)
            else:
                report = support_scan(api, args.index, args.height, args.points)
            failed = report["support_loss_detected"]
        print(json.dumps(report, indent=2, allow_nan=False))
        return int(failed)
    except (OSError, ValueError, KeyError, AttributeError, TypeError, OverflowError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
