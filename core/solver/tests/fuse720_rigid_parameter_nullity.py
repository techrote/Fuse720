#!/usr/bin/env python3
"""Analytic diagnostic for rigid joint-parameter nulls vs physical mobility.

Not a call into Rust; uses the tangent Jacobian of satisfied, coincident
frames at identity body poses with local Rz·Ry·Rx motion and inverse
alignment. No tolerance or production behavior changes.
"""
import numpy as np
from fuse720_rigid_rank_oracle import compare

DEP_TOL = 1e-10
# In the source, weights give joint turns ten times the body-column
# scale, after the residual scale of the frame rotational equations.
ROT_WEIGHT = 10.0
EPS_LIST = [0.0, 1e-8, 1e-6, 1e-5, 1e-4, 1e-3, 0.1]


def euler_columns(beta, alpha=0.0, exact_axis=False):
    # Left-spatial axes of Rz(a) Ry(b) Rx(c) at a=c=0.
    c, s = np.cos(alpha), np.sin(alpha)
    cb, sb = np.cos(beta), np.sin(beta)
    if exact_axis and beta == np.pi/2:
        cb, sb = 0., 1.  # algebraic control; not a production proposal
    return np.array([[0., -s, c*cb],
                     [0., c, s*cb],
                     [1., 0., -sb]])


def rotation(a, b, c):
    ca, sa = np.cos(a), np.sin(a)
    cb, sb = np.cos(b), np.sin(b)
    cc, sc = np.cos(c), np.sin(c)
    rz = np.array([[ca, -sa, 0.], [sa, ca, 0.], [0., 0., 1.]])
    ry = np.array([[cb, 0., sb], [0., 1., 0.], [-sb, 0., cb]])
    rx = np.array([[1., 0., 0.], [0., cc, -sc], [0., sc, cc]])
    return rz @ ry @ rx


def finite_difference(beta, alpha):
    """Independent nonlinear skew-residual check at nondegenerate angles."""
    angles = np.array([alpha, beta, 0.])
    alignment = rotation(*angles).T

    def residual(v):
        e = (rotation(*v) @ alignment).T
        return 0.5*np.array([e[2, 1]-e[1, 2],
                            e[0, 2]-e[2, 0],
                            e[1, 0]-e[0, 1]])

    h = 1e-5
    d = np.column_stack([(residual(angles+h*v)-residual(angles-h*v))/(2*h)
                         for v in np.eye(3)])
    error = np.max(np.abs(d+euler_columns(beta, alpha)))
    assert error < 1e-9
    return float(error)


def system(beta, free, lock=True, other=True, alpha=0., exact_axis=False):
    """One Euler joint (body 0), optionally welded to world; separately
    weld body 1 to world. Columns are 6 per free body, 3 joint values.
    Body centres coincide with their respective joint frame origins.
    """
    offsets = {b: 6*i for i, b in enumerate(free)}
    n = 6*len(free)+3
    blocks = []
    a = np.zeros((6, n))
    if 0 in offsets:
        i = offsets[0]
        a[:, i:i+6] = np.eye(6)
    a[3:, -3:] = -ROT_WEIGHT * euler_columns(beta, alpha, exact_axis)
    blocks.append(a)

    def weld(body):
        a = np.zeros((6, n))
        if body in offsets:
            i = offsets[body]
            a[:, i:i+6] = np.eye(6)
        return a

    if lock:
        blocks.append(weld(0))
    if other:
        blocks.append(weld(1))
    a = np.concatenate(blocks)
    norm = np.linalg.norm(a, axis=1)
    return a[norm > 0]/norm[norm > 0, None]


def rank_pair(a):
    if not a.shape[0]:
        return (0, 0)
    g, q, _, _ = compare(a)
    return len(g), len(q)


def freedoms(beta, lock, other, alpha=0., exact_axis=False):
    bodies = [0, 1] if other else [0]
    whole = system(beta, bodies, lock, other, alpha, exact_axis)
    held_all = system(beta, [], lock, other, alpha, exact_axis)
    rank = rank_pair(whole)
    own = []
    held = []
    for b in bodies:
        a = system(beta, [b], lock, other, alpha, exact_axis)
        own.append(tuple(a.shape[1]-r for r in rank_pair(a)))
        a = system(beta, [o for o in bodies if o != b], lock, other, alpha, exact_axis)
        held.append(tuple(a.shape[1]-r for r in rank_pair(a)))
    d = tuple(whole.shape[1]-r for r in rank)
    fixed_params = tuple(held_all.shape[1]-r for r in rank_pair(held_all))
    # Source's asked_whole test includes joint parameter coordinates in
    # the unknown count even with every body held.
    mobile = (tuple(own[b][0] > 0 or held[b][0] < d[0] for b in bodies),
              tuple(own[b][1] > 0 or held[b][1] < d[1] for b in bodies))
    # Machine precision SVD is an independent check for actual tangent
    # body participation in exact null space; no substitution for DEP_TOL.
    _, s, vh = np.linalg.svd(whole, full_matrices=True)
    rank_exact = np.count_nonzero(s > 1e-12)
    z = vh[rank_exact:]
    phys = tuple(float(np.linalg.norm(z[:, 6*b:6*(b+1)])) for b in bodies)
    return d, fixed_params, own, held, mobile, phys


def main():
    checked = 0
    errors = [finite_difference(b, a) for a in [0., .3, np.pi/4]
              for b in [-.5, 0., .8, np.pi/2]]
    print("12 nonlinear differentiation controls, max error", max(errors))
    # Matched orientations: same physically locked body, fulfilled joint
    # via corresponding inverse alignment. Frame angle is representation,
    # not a released weld. Test true algebraic zero separately from trig.
    for alpha in [0., np.pi/4, np.pi/2]:
        for lock in [False, True]:
            for other in [False, True]:
                for delta in EPS_LIST:
                    x = freedoms(np.pi/2-delta, lock, other, alpha)
                    print("alpha", alpha, "lock", lock, "other", other,
                          "offset", delta, x)
                    assert x[0][0] == x[0][1]
                    assert x[1][0] == x[1][1]
                    assert all(g == q for g, q in x[2]+x[3])
                    if lock:
                        assert max(x[5]) < 1e-12
                    else:
                        assert x[0] == (3, 3)
                        assert x[5][0] > 0.1
                        if other:
                            assert x[5][1] < 1e-12
                    if delta >= 1e-3:
                        assert x[1] == (0, 0)
                        if lock:
                            assert x[0] == (0, 0)
                            assert not any(any(y) for y in x[4])
                    checked += 1

    for alpha in [0., np.pi/4, np.pi/2]:
        x = freedoms(np.pi/2, True, True, alpha, exact_axis=True)
        print("algebraic-zero", alpha, x)
        assert x[0] == x[1] == (1, 1)
        assert all(y == (1, 1) for y in x[2])
        assert all(all(y) for y in x[4])
        assert max(x[5]) < 1e-12
        checked += 1

    aligned = freedoms(np.pi/2, True, True, 0.)
    rotated = freedoms(np.pi/2, True, True, np.pi/4)
    print("matched aligned/rotated", aligned, rotated)
    # The floating trigonometric row can be the only remaining coefficient
    # in a held query. Unit normalization erases its tiny absolute size.
    # For this platform the 45-degree representation combines two rows
    # rather than isolating the small coefficient.
    assert aligned[0] == rotated[0] == (1, 1)
    assert max(aligned[5]+rotated[5]) < 1e-12
    print("held-query parameter nulls vary:", aligned[1], rotated[1])
    print(checked, "independent control configurations passed.")


if __name__ == "__main__":
    main()
