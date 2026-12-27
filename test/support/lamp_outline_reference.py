"""Independent fold reference: direct vector Snell, numerical sky Jacobian, scalar bisections.
No kernel, K formula, quadratic distance solver, engine or fork reference values.
Observer-to-lamp distance=1, prism normals from 60-degree side spacing.
"""

import math
import numpy as np

n = 1.31
h = math.sin(math.radians(10))
entry = np.array([1.0, 0.0, 0.0])
exit = np.array([-0.5, math.sqrt(3) / 2, 0.0])


def optical(theta, z):
    u = np.array(
        [
            math.sqrt(1 - z * z) * math.cos(theta),
            math.sqrt(1 - z * z) * math.sin(theta),
            z,
        ]
    )
    d = -u
    ci = -float(d @ entry)
    if ci <= 0:
        raise ValueError()
    d = d / n + (ci / n - math.sqrt(1 - (1 - ci * ci) / (n * n))) * entry
    co = float(d @ exit)
    disc = 1 - n * n * (1 - co * co)
    if co <= 0 or disc <= 0:
        raise ValueError()
    d = n * d + (math.sqrt(disc) - n * co) * exit
    return u, -d


def bisect(f, a, b):
    fa = f(a)
    fb = f(b)
    if fa * fb > 0:
        raise ValueError()
    for _ in range(70):
        x = (a + b) / 2
        fx = f(x)
        if fx == 0:
            return x
        if (fx > 0) == (fa > 0):
            a = x
            fa = fx
        else:
            b = x
    return (a + b) / 2


def image(theta, z, root):
    u, v = optical(theta, z)

    def height(k):
        p = u + k * v
        return p[2] / np.linalg.norm(p) - h

    k = bisect(height, 0, 1) if root == 0 else bisect(height, 1, 1e6)
    p = u + k * v
    az = -math.atan2(p[1], p[0])
    cs = math.cos(az)
    sn = math.sin(az)
    sky = np.array([cs * v[0] - sn * v[1], sn * v[0] + cs * v[1], v[2]])
    return sky, k / np.linalg.norm(p)


def jac(theta, z, root, step=1e-5):
    sky, b = image(theta, z, root)
    t = (image(theta + step, z, root)[0] - image(theta - step, z, root)[0]) / (2 * step)
    r = (image(theta, z + step, root)[0] - image(theta, z - step, root)[0]) / (2 * step)
    return float(sky @ np.cross(t, r))


for z in [0.171, 0.172]:
    for root in [0, 1]:
        bracket = None
        prev = None
        for theta in np.linspace(-1.4, 1.4, 1200):
            try:
                val = jac(theta, z, root)
            except ValueError:
                prev = None
                continue
            if prev and val * prev[1] < 0:
                bracket = (prev[0], theta)
                break
            prev = (theta, val)
        assert bracket
        theta = bisect(lambda t: jac(t, z, root), *bracket)
        sky, b = image(theta, z, root)
        print(
            f"z={z:.17g} root={root} theta={theta:.17g} alt_deg={math.degrees(math.asin(sky[2])):.17g} az_deg={math.degrees(math.atan2(sky[1], sky[0])):.17g} distance={b:.17g} det_1e-5={jac(theta, z, root):.17g} det_2e-6={jac(theta, z, root, 2e-6):.17g}",
            flush=True,
        )
