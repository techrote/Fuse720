#!/usr/bin/env python3
"""Independent diagnostic for a three-link planar rigid-assembly rank boundary.

This deliberately does NOT invoke or replace the Rust solver. NumPy is needed
only for this optional research program. Run with python3; near-boundary
rounding may differ between platforms. The far controls are asserted.
"""
import numpy as np

TOL = 1e-10
WITNESS = 1.2492804555975904e-5


def rows(eps, free, size=1.0):
    # Four coincident hinge-frame pairs at the initial identity body poses.
    p = size * np.array([[0, 0, 0], [1, eps, 0], [2, -eps, 0], [3, 0, 0]], dtype=float)
    scale = max(1., np.linalg.norm(np.ptp(p, axis=0)))
    pos = {b: 6 * i for i, b in enumerate(free)}
    a = np.zeros((24, 6 * len(free) + 4))
    for j in range(4):
        for b, sign in [(j, 1), (j - 1, -1)]:
            if b not in pos:
                continue
            x, y, z = (p[j] - (p[b] + p[b + 1]) / 2) / scale
            c = pos[b]
            a[6*j:6*j+3, c:c+3] = sign * np.eye(3)
            a[6*j:6*j+3, c+3:c+6] = -sign * np.array(
                [[0, -z, y], [z, 0, -x], [-y, x, 0]])
            a[6*j+3:6*j+6, c+3:c+6] = sign * np.eye(3)
        # In the source, rotational rows scale with assembly size; inverse
        # rotational body weight=1/scale² and joint weight=100/scale².
        a[6*j+5, 6*len(free)+j] = -10
    norm = np.linalg.norm(a, axis=1)
    return a[norm > 0] / norm[norm > 0, None]


def compare(a):
    """Dense creation-order Gram LDL compared with direct twice-reorthogonalized MGS."""
    g = a @ a.T
    l = np.zeros(g.shape)
    d, chosen, pivots = [], [], []
    for j in range(len(a)):
        if len(chosen) == a.shape[1]:
            break
        for q, i in enumerate(chosen):
            l[j, i] = (g[j, i] - sum(l[j, p] * l[i, p] * d[r]
                                    for r, p in enumerate(chosen[:q]))) / d[q]
        v = g[j, j] - sum(l[j, p]**2 * d[r] for r, p in enumerate(chosen))
        pivots.append(v)
        if v > TOL:
            chosen.append(j)
            d.append(v)
    basis, direct, direct_pivots = [], [], []
    for j, r in enumerate(a):
        x = r.copy()
        for _ in range(2):
            for v in basis:
                x -= np.dot(x, v) * v
        v = np.dot(x, x)
        direct_pivots.append(v)
        if v > TOL:
            basis.append(x / np.sqrt(v))
            direct.append(j)
    return chosen, direct, pivots, direct_pivots


def queries(eps, size=1.0):
    def dof(free):
        a = rows(eps, free, size)
        g, q, _, _ = compare(a)
        return a.shape[1] - len(g), a.shape[1] - len(q)

    whole = dof([0, 1, 2])
    held = [dof([o for o in range(3) if o != b]) for b in range(3)]
    own = [dof([b]) for b in range(3)]
    mobile = [[own[b][k] > 0 or held[b][k] < whole[k] for b in range(3)]
              for k in range(2)]
    return whole, held, own, mobile


def main():
    print("NumPy", np.__version__)
    for size in (0.01, 1., 1000.):
        for eps in (0., 1e-7, 1e-6, 3e-6, 1e-5, 3e-5, 1e-4, 1e-3, .1):
            whole, held, own, mobile = queries(eps, size)
            assert whole[0] == whole[1]
            assert all(g == q for g, q in held + own)
            assert mobile[0] == mobile[1]
            if eps == 0:
                assert whole == (2, 2)
            if eps == .1:
                assert whole == (1, 1)
            print("control", size, eps, whole, held, own, mobile)
    a = rows(WITNESS, [0, 1, 2])
    gram, mgs, p, q = compare(a)
    print("witness", format(WITNESS, ".17g"), "ranks", len(gram), len(mgs))
    print("accepted Gram/MGS rows", gram, mgs)
    print("row18 pivots", p[18], q[18])
    print("whole, held, own DOFs and mobile Gram/MGS", queries(WITNESS))
    # SVD's numerical rank is an independent machine-precision geometry
    # control, not a replacement for the source's creation-order tolerance.
    print("SVD singular values", np.linalg.svd(a, compute_uv=False))
    lo, hi = 1e-5, 3e-5
    for _ in range(48):
        m = (lo + hi) / 2
        if len(compare(rows(m, [0, 1, 2]))[1]) == 20:
            lo = m
        else:
            hi = m
    print("direct transition bracket", lo, hi)
    different = []
    for eps in np.linspace(lo - 1e-10, hi + 1e-10, 101):
        g, q, _, _ = compare(rows(eps, [0, 1, 2]))
        if len(g) != len(q):
            different.append(float(eps))
    print("near-transition unequal-rank witnesses (platform dependent)", len(different))
    if different:
        print("first", format(different[0], ".17g"), queries(different[0]))
    else:
        print("No unequal rank on this BLAS/CPU; far controls remain valid.")


if __name__ == "__main__":
    main()
