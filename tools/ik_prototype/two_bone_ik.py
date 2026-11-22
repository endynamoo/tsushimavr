#!/usr/bin/env python3
"""Standalone two-bone IK reference for docs/IK-BODY-DESIGN.md.

No game code, no imports beyond the standard library. Run:

    python tools/ik_prototype/two_bone_ik.py

The constants below are Jin's measured rest lengths from the extracted GLB
(skin 13): upper arm 29.18 cm, forearm 24.08 cm. The solver is deliberately
small so the math in the design document can be checked line by line.
"""

import math

EPS = 1e-9
DEG = math.pi / 180.0


# ---------------------------------------------------------------- vec3

def vadd(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def vsub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def vmul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def vdot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def vcross(a, b):
    return (a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])


def vlen(a):
    return math.sqrt(vdot(a, a))


def vnorm(a):
    n = vlen(a)
    if n < EPS:
        raise ValueError("normalize of zero vector")
    return vmul(a, 1.0 / n)


def vdist(a, b):
    return vlen(vsub(a, b))


# ---------------------------------------------------------------- quat

def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def qconj(q):
    return (-q[0], -q[1], -q[2], q[3])


def qnorm(q):
    n = math.sqrt(sum(c * c for c in q))
    if n < EPS:
        raise ValueError("normalize of zero quat")
    return tuple(c / n for c in q)


def qaxis(axis, angle):
    axis = vnorm(axis)
    half = angle * 0.5
    s = math.sin(half)
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(half))


def qrot(q, v):
    # v + 2*qv x (qv x v + w*v)
    qv = (q[0], q[1], q[2])
    t = vadd(vcross(qv, v), vmul(v, q[3]))
    return vadd(v, vmul(vcross(qv, t), 2.0))


def qangle(q):
    # shortest angle, robust to q and -q
    return 2.0 * math.acos(max(-1.0, min(1.0, abs(q[3]))))


def qfrom_two_vectors(a, b):
    a = vnorm(a)
    b = vnorm(b)
    d = max(-1.0, min(1.0, vdot(a, b)))
    if d > 1.0 - 1e-9:
        return (0.0, 0.0, 0.0, 1.0)
    if d < -1.0 + 1e-9:
        # 180 degrees: pick any axis perpendicular to a.
        axis = vcross(a, (0.0, 0.0, 1.0))
        if vlen(axis) < 1e-6:
            axis = vcross(a, (0.0, 1.0, 0.0))
        return qaxis(axis, math.pi)
    axis = vcross(a, b)
    return qaxis(axis, math.acos(d))


def qmat(q):
    x, y, z, w = q
    return (
        (1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)),
        (2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)),
        (2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)),
    )


def mat3_mul(a, b):
    return tuple(tuple(sum(a[r][k] * b[k][c] for k in range(3)) for c in range(3))
                 for r in range(3))


def mat3_t(a):
    return tuple(tuple(a[c][r] for c in range(3)) for r in range(3))


def mat3_cols(x, y, z):
    return ((x[0], y[0], z[0]),
            (x[1], y[1], z[1]),
            (x[2], y[2], z[2]))


def mat3_vec(m, v):
    return tuple(sum(m[r][c] * v[c] for c in range(3)) for r in range(3))


def qfrom_mat3(m):
    tr = m[0][0] + m[1][1] + m[2][2]
    if tr > 0.0:
        s = math.sqrt(tr + 1.0) * 2.0
        q = ((m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s,
             (m[1][0] - m[0][1]) / s, 0.25 * s)
    elif m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        s = math.sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2.0
        q = (0.25 * s, (m[0][1] + m[1][0]) / s,
             (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s)
    elif m[1][1] > m[2][2]:
        s = math.sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2.0
        q = ((m[0][1] + m[1][0]) / s, 0.25 * s,
             (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s)
    else:
        s = math.sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2.0
        q = ((m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s,
             0.25 * s, (m[1][0] - m[0][1]) / s)
    return qnorm(q)


def fallback_perp(d):
    up = (0.0, 0.0, 1.0)
    p = vsub(up, vmul(d, vdot(up, d)))
    if vlen(p) < 1e-6:
        up = (0.0, 1.0, 0.0)
        p = vsub(up, vmul(d, vdot(up, d)))
    return vnorm(p)


# ---------------------------------------------------------------- IK

def d_at_beta(l1, l2, beta):
    return math.sqrt(max(0.0, l1 * l1 + l2 * l2 - 2.0 * l1 * l2 * math.cos(beta)))


def solve_two_bone(s, t, l1, l2, pole):
    """Return (elbow, clamped_target, d, beta, clamp_distance)."""
    d0 = vdist(t, s)
    if d0 < 1e-6:
        raise ValueError("target at shoulder")
    d_vec = vnorm(vsub(t, s))

    d_max = 0.995 * (l1 + l2)
    d_min = max(0.12 * (l1 + l2), abs(l1 - l2) + 0.5)
    d_min = max(d_min, d_at_beta(l1, l2, 8.0 * DEG))
    d_max = min(d_max, d_at_beta(l1, l2, 172.0 * DEG))
    d = max(d_min, min(d_max, d0))
    tc = vadd(s, vmul(d_vec, d))

    p = vsub(pole, vmul(d_vec, vdot(pole, d_vec)))
    if vlen(p) < 1e-6:
        p = fallback_perp(d_vec)
    p = vnorm(p)

    along = (l1 * l1 - l2 * l2 + d * d) / (2.0 * d)
    h = math.sqrt(max(0.0, l1 * l1 - along * along))
    elbow = vadd(s, vadd(vmul(d_vec, along), vmul(p, h)))

    cos_beta = (l1 * l1 + l2 * l2 - d * d) / (2.0 * l1 * l2)
    beta = math.acos(max(-1.0, min(1.0, cos_beta)))
    return elbow, tc, d, beta, abs(d0 - d)


def match_arm_bone(q_cur, y_cur, y_des, n_cur, n_des):
    y_cur = vnorm(y_cur)
    y_des = vnorm(y_des)
    if vdot(n_cur, n_des) < 0.0:
        n_des = vmul(n_des, -1.0)

    z_cur = vsub(n_cur, vmul(y_cur, vdot(n_cur, y_cur)))
    z_des = vsub(n_des, vmul(y_des, vdot(n_des, y_des)))
    if vlen(z_cur) < 1e-3 or vlen(z_des) < 1e-3:
        return qnorm(qmul(qfrom_two_vectors(y_cur, y_des), q_cur))
    z_cur = vnorm(z_cur)
    z_des = vnorm(z_des)

    x_cur = vcross(y_cur, z_cur)
    x_des = vcross(y_des, z_des)
    r_cur = mat3_cols(x_cur, y_cur, z_cur)
    r_des = mat3_cols(x_des, y_des, z_des)
    q_delta = qfrom_mat3(mat3_mul(r_des, mat3_t(r_cur)))
    return qnorm(qmul(q_delta, q_cur))


# ---------------------------------------------------------------- tests

def approx(a, b, tol=1e-6):
    return abs(a - b) <= tol


def check(name, cond, detail=""):
    if not cond:
        raise AssertionError(f"{name}: {detail}")
    print(f"  ok  {name}")


def test_known():
    s = (0.0, 0.0, 0.0)
    l1, l2 = 29.18, 24.08
    d0 = 50.0
    e, tc, d, beta, clamp = solve_two_bone(s, (0.0, d0, 0.0), l1, l2, (0, 0, -1))
    expected = math.acos((l1 * l1 + l2 * l2 - d0 * d0) / (2.0 * l1 * l2))
    check("upper length", approx(vdist(e, s), l1, 1e-9), vdist(e, s))
    check("forearm length", approx(vdist(tc, e), l2, 1e-9), vdist(tc, e))
    check("interior angle", approx(math.degrees(beta), math.degrees(expected), 1e-6),
          math.degrees(beta))
    check("no clamp", clamp == 0.0, clamp)


def test_reach():
    s = (0.0, 0.0, 0.0)
    l1, l2 = 29.18, 24.08
    e, tc, d, beta, clamp = solve_two_bone(s, (0.0, 80.0, 0.0), l1, l2, (0, 0, -1))
    check("reach clamp distance", approx(clamp, 80.0 - 0.995 * (l1 + l2), 1e-9), clamp)
    check("reach target clamped", approx(vdist(tc, s), 0.995 * (l1 + l2), 1e-9), vdist(tc, s))
    check("reach elbow near straight", math.degrees(beta) > 165.0, math.degrees(beta))


def test_min_reach():
    s = (0.0, 0.0, 0.0)
    l1, l2 = 29.18, 24.08
    e, tc, d, beta, clamp = solve_two_bone(s, (0.0, 1.0, 0.0), l1, l2, (0, 0, -1))
    check("min reach uses dMin", clamp > 0.0, clamp)
    check("min reach elbow finite", all(math.isfinite(c) for c in e), e)
    check("min reach interior > 0", math.degrees(beta) > 8.0, math.degrees(beta))


def test_pole_degenerate():
    s = (0.0, 0.0, 0.0)
    l1, l2 = 29.18, 24.08
    e, tc, d, beta, clamp = solve_two_bone(s, (0.0, 40.0, 0.0), l1, l2, (0, 1, 0))
    check("degenerate pole finite", all(math.isfinite(c) for c in e), e)
    check("degenerate pole keeps lengths", approx(vdist(e, s), l1, 1e-9), vdist(e, s))


def test_frame_match():
    # Current arm along +Y, elbow plane normal +Z. Desired arm along +X.
    y_cur = (0.0, 1.0, 0.0)
    y_des = (1.0, 0.0, 0.0)
    n_cur = (0.0, 0.0, 1.0)
    n_des = (0.0, 0.0, 1.0)
    q_cur = (0.0, 0.0, 0.0, 1.0)
    q_des = match_arm_bone(q_cur, y_cur, y_des, n_cur, n_des)
    got = qrot(q_des, y_cur)
    check("frame match direction", vdist(got, y_des) < 1e-6, got)
    check("frame match unit", approx(sum(c * c for c in q_des), 1.0, 1e-9), q_des)


def test_quat_roundtrip():
    q_parent = qaxis((0.3, 0.5, 0.8), 1.1)
    q_local = qaxis((-0.2, 0.9, 0.1), 0.7)
    q_world = qnorm(qmul(q_parent, q_local))
    q_back = qnorm(qmul(qconj(q_parent), q_world))
    # q and -q are the same rotation
    check("quat roundtrip", min(qangle(qmul(qconj(q_back), q_local)),
                                qangle(qmul(qconj(q_back), tuple(-c for c in q_local)))) < 1e-6)


def test_synthetic_rest():
    # Exact rest arm from the GLB: shoulder, elbow, wrist.
    s = (-1.572, 18.195, 147.017)
    e0 = (-4.118, 47.264, 147.016)
    w0 = (-1.922, 71.244, 147.085)
    l1 = vdist(e0, s)
    l2 = vdist(w0, e0)
    d_vec = vnorm(vsub(w0, s))
    pole = vnorm(vsub(vsub(e0, s), vmul(d_vec, vdot(vsub(e0, s), d_vec))))
    elbow, tc, d, beta, clamp = solve_two_bone(s, w0, l1, l2, pole)
    check("synthetic rest clamp small", clamp < 0.5, clamp)
    check("synthetic rest elbow", vdist(elbow, e0) < 1.0, vdist(elbow, e0))
    check("synthetic rest wrist", vdist(tc, w0) < 0.5, vdist(tc, w0))


def test_mirror():
    s = (-1.572, 18.195, 147.017)
    l1, l2 = 29.18, 24.08
    t = (20.0, 35.0, 155.0)
    e1, tc1, d1, b1, c1 = solve_two_bone(s, t, l1, l2, (0, 0, -1))
    sm = (s[0], -s[1], s[2])
    tm = (t[0], -t[1], t[2])
    e2, tc2, d2, b2, c2 = solve_two_bone(sm, tm, l1, l2, (0, 0, -1))
    check("mirror d", approx(d1, d2, 1e-9), (d1, d2))
    check("mirror beta", approx(b1, b2, 1e-9), (b1, b2))
    check("mirror elbow", approx(e1[0], e2[0], 1e-9) and approx(e1[1], -e2[1], 1e-9), (e1, e2))


def main():
    print("two_bone_ik: Jin rest lengths L1=29.18 L2=24.08")
    test_known()
    test_reach()
    test_min_reach()
    test_pole_degenerate()
    test_frame_match()
    test_quat_roundtrip()
    test_synthetic_rest()
    test_mirror()
    print("ALL TESTS PASSED")


if __name__ == "__main__":
    main()
