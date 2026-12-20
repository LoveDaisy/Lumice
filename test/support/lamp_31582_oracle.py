"""Independent FP64 integral for 31582. Closed-form y,h cuts, uniform ball,
distance ellipse solved in the ray plane. Only the spectral tables come from Lumice.
Unit hexagonal column with 90 ± 1 degree Gaussian zenith and uniform azimuth/roll.
The lamp is 20 m away at 12 degrees, radius 0.15 m, floor -1.6 m, extinction 1/km.
Run with NumPy 2 from the repository root. Pass an optional existing output
directory to save normalized XYZ in 16x8 equal-area image tiles per seed.
Zero nm selects the D65 pool. The midpoint grid integrates the continuous uniform
wavelength geometry count before Fresnel, orientation or spatial sampling."""

import pathlib
import re
import sys

import numpy as np
from numpy import sqrt, sin, cos, pi


def table(file, key):
    text = (
        pathlib.Path("src/util/" + file + ".hpp").read_text().split(key + "[")[1].split("{")[1].split("}")[0]
    )
    return np.array([float(x) for x in re.sub("//.*", "", text).replace("f", "").split(",") if x.strip()])


cmf = np.stack([table("color_data", "kCmf" + k) for k in "XYZ"], axis=1)
S = np.stack([table("illuminant_data", "kDaylightS" + str(k)) for k in range(3)])
T = 6504
x = 0.244063 + 99.11 / T + 2967800 / T**2 - 4607000000 / T**3
y = -3 * x * x + 2.87 * x - 0.275
M = 0.0241 + 0.2562 * x - 0.7341 * y
D = S[0] + ((-1.3515 - 1.7703 * x + 5.9114 * y) * S[1] + (0.03 - 31.4424 * x + 30.0717 * y) * S[2]) / M


def spd(w):
    return np.interp(w, np.arange(300, 831, 5), D)


mean = np.trapezoid(spd(np.arange(380, 781, 5)), dx=5) / 400


def batch(rng, N, nm):
    # For the geometric integral, use N^3 midpoints in wavelength, z and t.
    # Over this narrow band the height interval has constant length at fixed
    # z,t (the 5-to-8 crossing distance does not depend on the entry point).
    if nm is None:
        grid = (np.arange(N) + 0.5) / N
        w = 380 + 400 * grid[:, None, None]
        rz, rt = grid[None, :, None], grid
    else:
        w = 380 + (rng.integers(64, size=N) + 0.5) * 6.25 if nm == 0 else np.full(N, nm)
        rz, rt = rng.random(N), rng.random(N)
    a = sqrt(3) / 4
    b = 2 * a
    colors = cmf[np.floor(w + 0.5).astype(int) - 360]
    power = spd(w) / mean if nm == 0 else 1
    l2 = (w / 1000) ** 2
    n2 = 1 + 0.701777 / (1 - 0.008844 / l2) + 1.091144 / (1 - 79.695 / l2)
    n = sqrt(n2)
    z0 = sqrt(n2 - 1)
    dz = sqrt((4 - n2) / 3) - z0
    z = z0 + dz * rz
    t0 = 0.5 * sqrt(n2 - z * z)
    dt = sqrt(1 - z * z) - t0
    t = t0 + dt * rt
    X = -sqrt(n2 - z * z - t * t)
    u = -sqrt(1 - z * z - t * t)
    v = -sqrt(z * z + 1 - n2)
    p = -X / 2 + b * t
    q = -b * X - t / 2
    # l5(y)=c+X*y/p and l8=l5+2aq/p; order and finite face widths.
    c = -b * a + q * 1.5 * a / p
    lo = np.maximum(-0.25, (0.25 - c - 2 * a * q / p) * p / X)
    hi = np.minimum(0.25, (-0.25 - c) * p / X)
    dy = np.maximum(hi - lo, 0)
    if nm is None:
        # The original trace chooses the entry face in proportion to its
        # projected area. dt dz already contains the entry cosine.
        dh = np.maximum(0, 1 - 2 * a * z / p)
        projected = 1.5 * a * z
        for phi in np.arange(6) * pi / 3:
            projected = projected + 0.5 * np.maximum(0, -u * cos(phi) - t * sin(phi))
        return 2e8 * np.mean(24 * dz * dt * dy * dh / (4 * pi * projected))

    yy = lo + dy * rng.random(N)
    s5 = (1.5 * a - b * yy) / p
    s8 = s5 + 2 * a / p
    h0 = np.maximum(-0.5, 0.5 - z * s5)
    dh = np.maximum(0, np.minimum(0.5, 1.5 - z * s8) - h0)
    h = h0 + dh * rng.random(N)
    # actual 2 contact after cancelling the pair of parallel reflections
    s2 = (1.5 - h) / z
    fx = a + X * s2 + 2 * a
    fy = yy + t * s2 - 4 * a * b
    inside = (abs(fx) < a) & (0.5 * abs(fx) + b * abs(fy) < a)

    def R(ci, ratio):
        ct = sqrt(np.maximum(0, 1 - ratio * ratio * (1 - ci * ci)))
        return 0.5 * (
            ((ratio * ci - ct) / (ratio * ci + ct)) ** 2 + ((ci - ratio * ct) / (ci + ratio * ct)) ** 2
        )

    rb = R(z / n, n)
    rs = R(p / n, n)
    F = (1 - R(-u, 1 / n)) * rb * rs**2 * (1 - rb)
    weight = inside * power * F * 24 * dz * dt * dy * dh / (4 * pi * 1.5 * (a + 1))
    # uniform roll absorbs all six rotations. Sample B,D explicitly.
    B = np.where(rng.random(N) < 0.5, 1, -1)
    Dsign = np.where(rng.random(N) < 0.5, 1, -1)
    z *= B
    v *= B
    t *= Dsign
    roll = 2 * pi * rng.random(N)
    lat = rng.normal(size=N) * pi / 180
    weight *= cos(lat) / np.exp(-0.5 * (pi / 180) ** 2)
    ex, ey, ez = cos(lat) * cos(roll), -cos(lat) * sin(roll), sin(lat)
    uz = ex * u + ey * t + ez * z
    vz = ex * X + ey * t + ez * v
    dot = u * X + t * t + z * v
    sd = sqrt(1 - dot * dot)
    kz = (vz - dot * uz) / sd
    nz = (ex * t * (v - z) + ey * (z * X - u * v) + ez * t * (u - X)) / sd
    # Lamp point, sampled uniformly in volume. In orthonormal basis U,K=(V-dot U)/sd,
    # -L / |L| = Y U + Q K. Require Y^2+Q^2=1 and matching vertical component.
    rad = 0.15 * rng.random(N) ** (1 / 3)
    hdir = 2 * rng.random(N) - 1
    phi = 2 * pi * rng.random(N)
    rho = rad * sqrt(1 - hdir * hdir)
    lx = 20 * cos(pi / 15) + rho * cos(phi)
    ly = rho * sin(phi)
    lz = 20 * sin(pi / 15) + rad * hdir
    lh2 = lx * lx + ly * ly
    L = sqrt(lh2 + lz * lz)
    target = -lz / L
    w2 = uz * uz + kz * kz
    gap = w2 - target * target
    tr = sqrt(np.maximum(gap, 0))
    J = L * sd * tr
    hist = np.zeros((8, 16, 3))
    for side in [-1, 1]:
        Y = (target * uz - side * kz * tr) / w2
        Q = (target * kz + side * uz * tr) / w2
        bb = L * Q / sd
        aa = L * Y - dot * bb
        mask = (aa > 0) & (bb > 0) & (-bb * vz >= -1.6) & (gap > 0)
        wgt = weight[mask] * 2 / J[mask] * np.exp(-0.001 * (aa[mask] + bb[mask]))
        along = L * (Y * dot + Q * sd) + lz * vz
        across = L * (Y * sd - Q * dot) * nz
        sx = (along * lx - across * ly) / lh2
        sy = (along * ly + across * lx) / lh2
        r = 4 / sqrt(1 + abs(vz))
        col = np.where(vz <= 0, 4 - sy * r, 12 + sy * r)
        row = 4 + sx * r
        np.add.at(hist, (row[mask].astype(int), col[mask].astype(int)), wgt[:, None] * colors[mask])
    return hist / N


if __name__ == "__main__":
    print("D65 mean", mean, flush=True)
    for n in (16, 32, 64):
        print("Geometric hits per 200M", n, batch(None, n, None), flush=True)
    for nm in [555, 0, 450, 650]:
        data = []
        for seed in range(8):
            rng = np.random.default_rng(193901 + seed + nm * 100)
            data.append(np.mean([batch(rng, 100000, nm) for i in range(10 if nm == 0 else 4)], axis=0))
        if len(sys.argv) > 1:
            np.save(pathlib.Path(sys.argv[1]) / f"oracle{nm}.npy", data)
        f = np.array(data).sum((1, 2))
        print(nm, "mean", f.mean(0), "SE", f.std(0, ddof=1) / sqrt(len(f)), flush=True)
