#!/usr/bin/env python3
"""Skinned-proxy prototype for the TsushimaVR fallback body.

Loads Jin's extracted GLB (no third-party glTF library), rebuilds the canonical
656-joint skeleton from skin 13, merges body part meshes from skins 0..12
(optionally the head from skin 13), applies a synthetic torso/head pose and
two-bone arm IK, skins the mesh on the CPU, and reports validation metrics.

The module is standalone: it never touches the game, never reads the game's
656-record bone palette, and uses the same two-bone solver documented in
docs/IK-BODY-DESIGN.md (tools/ik_prototype/two_bone_ik.py).

Typical use:

    python tools/ik_prototype/skinned_proxy.py --self-test
    python tools/ik_prototype/skinned_proxy.py --lod 2310 --part body --json out.json
    python tools/ik_prototype/skinned_proxy.py --lod 1536 --part all --export-obj out.obj
    python tools/ik_prototype/skinned_proxy.py --export-runtime out/proxy_body

Coordinate convention (same as the design document):

    body space: +X forward, +Y left, +Z up, centimetres, right-handed.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import struct
import sys
import time
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

try:
    import two_bone_ik as ik
except Exception as exc:  # pragma: no cover - packaging failure only
    raise SystemExit(
        f"skinned_proxy: cannot import two_bone_ik.py from {HERE}: {exc}"
    )

DEFAULT_GLB = r"C:\Apps\_tools\hero_runtime_firstperson.glb"
CANONICAL_SKIN = 13

PART_NAMES = {
    0: "torso",
    1: "torso_overlay",
    2: "lower_legs",
    3: "upper_legs",
    4: "arms_outer",
    5: "shoulders_neck",
    6: "left_upper_arm",
    7: "left_forearm",
    8: "left_hand",
    9: "right_upper_arm",
    10: "right_forearm",
    11: "right_hand",
    12: "feet",
    13: "head_face",
}

PART_ALIASES = {
    "body": list(range(0, 13)),
    "all": list(range(0, 14)),
    "head": [13],
    "left_arm": [6, 7, 8],
    "right_arm": [9, 10, 11],
    "arms": [4, 6, 7, 8, 9, 10, 11],
    "legs": [2, 3, 12],
    "torso": [0, 1, 5],
}

BONE_MAP = {
    "root": 0,
    "hips": 3,
    "spine": [4, 5, 7, 10],
    "chest": 10,
    "neck": [12, 13, 14, 15, 16, 17],
    "head": 18,
    "left": {"clavicle": 498, "upper": 499, "forearm": 505, "hand": 513},
    "right": {"clavicle": 545, "upper": 546, "forearm": 553, "hand": 561},
    "left_leg": {"thigh": 595, "shin": 596, "foot": 597},
    "right_leg": {"thigh": 616, "shin": 617, "foot": 618},
}

LOWER_BODY_JOINTS = set(range(0, 4)) | set(range(595, 635))

# LOD names are activation thresholds, not triangle counts: LOD1536 is the
# densest and LOD8209 the coarsest in this export.
LOD_ORDER = ["1536", "2310", "3337", "4365", "8209"]

COMPONENT_DTYPES = {
    5120: np.int8,
    5121: np.uint8,
    5122: np.int16,
    5123: np.uint16,
    5125: np.uint32,
    5126: np.float32,
}
TYPE_COMPONENTS = {
    "SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4,
    "MAT2": 4, "MAT3": 9, "MAT4": 16,
}


# ---------------------------------------------------------------------------
# Quaternion / vector helpers. Quaternions are (x, y, z, w).
# ---------------------------------------------------------------------------

def qmul_np(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return np.array([
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ], dtype=np.float64)


def qconj_np(q: np.ndarray) -> np.ndarray:
    return np.array([-q[0], -q[1], -q[2], q[3]], dtype=np.float64)


def qnorm_np(q: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(q))
    return q / n if n > 1e-15 else np.array([0.0, 0.0, 0.0, 1.0])


def qrot_np(q: np.ndarray, v: np.ndarray) -> np.ndarray:
    qv = q[:3]
    t = np.cross(qv, v) + q[3] * v
    return v + 2.0 * np.cross(qv, t)


def qmat_np(q: np.ndarray) -> np.ndarray:
    x, y, z, w = q
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ], dtype=np.float64)


def qmat_batch(q: np.ndarray) -> np.ndarray:
    """(N,4) quaternions -> (N,3,3) rotation matrices."""
    x, y, z, w = q[:, 0], q[:, 1], q[:, 2], q[:, 3]
    out = np.empty((q.shape[0], 3, 3), dtype=np.float64)
    out[:, 0, 0] = 1 - 2 * (y * y + z * z)
    out[:, 0, 1] = 2 * (x * y - z * w)
    out[:, 0, 2] = 2 * (x * z + y * w)
    out[:, 1, 0] = 2 * (x * y + z * w)
    out[:, 1, 1] = 1 - 2 * (x * x + z * z)
    out[:, 1, 2] = 2 * (y * z - x * w)
    out[:, 2, 0] = 2 * (x * z - y * w)
    out[:, 2, 1] = 2 * (y * z + x * w)
    out[:, 2, 2] = 1 - 2 * (x * x + y * y)
    return out


def qmul_batch(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    """Row-wise (N,4) quaternion product a*b, normalized."""
    ax, ay, az, aw = a[:, 0], a[:, 1], a[:, 2], a[:, 3]
    bx, by, bz, bw = b[:, 0], b[:, 1], b[:, 2], b[:, 3]
    out = np.stack([
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ], axis=1)
    n = np.linalg.norm(out, axis=1, keepdims=True)
    return np.divide(out, n, out=np.zeros_like(out), where=n > 1e-15)


def qaxis_np(axis: Sequence[float], angle: float) -> np.ndarray:
    return np.array(ik.qaxis(tuple(axis), angle), dtype=np.float64)


def qscaled(q: np.ndarray, factor: float) -> np.ndarray:
    angle = ik.qangle(tuple(float(x) for x in q))
    if angle < 1e-12:
        return np.array([0.0, 0.0, 0.0, 1.0])
    axis = np.array(q[:3], dtype=np.float64)
    n = float(np.linalg.norm(axis))
    if n < 1e-12:
        return np.array([0.0, 0.0, 0.0, 1.0])
    return qaxis_np(axis / n, angle * factor)


def normalize_vec(v: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(v))
    if n < 1e-12:
        raise ValueError("normalize of zero vector")
    return v / n


def angle_between_deg(a: np.ndarray, b: np.ndarray) -> float:
    na = float(np.linalg.norm(a))
    nb = float(np.linalg.norm(b))
    if na < 1e-12 or nb < 1e-12:
        return float("nan")
    c = float(np.dot(a, b) / (na * nb))
    return math.degrees(math.acos(max(-1.0, min(1.0, c))))


# ---------------------------------------------------------------------------
# Minimal GLB reader.
# ---------------------------------------------------------------------------

@dataclass
class Glb:
    path: str
    json: dict
    binary: bytes
    _accessor_cache: Dict[int, np.ndarray] = field(default_factory=dict, repr=False)

    @classmethod
    def load(cls, path: str) -> "Glb":
        with open(path, "rb") as f:
            data = f.read()
        if len(data) < 12:
            raise ValueError(f"{path}: too short to be a GLB")
        magic, version, length = struct.unpack_from("<III", data, 0)
        if magic != 0x46546C67:
            raise ValueError(f"{path}: not a GLB (magic 0x{magic:08X})")
        if version != 2:
            raise ValueError(f"{path}: unsupported glTF version {version}")
        if length != len(data):
            raise ValueError(f"{path}: header length {length} != file size {len(data)}")
        off = 12
        chunks: List[Tuple[int, int, int]] = []
        while off + 8 <= len(data):
            clen, ctype = struct.unpack_from("<II", data, off)
            off += 8
            chunks.append((ctype, off, clen))
            off += clen
            while off % 4:
                off += 1
        if not chunks or chunks[0][0] != 0x4E4F534A:
            raise ValueError(f"{path}: missing JSON chunk")
        doc = json.loads(data[chunks[0][1]:chunks[0][1] + chunks[0][2]].decode("utf-8"))
        binary = b""
        if len(chunks) > 1 and chunks[1][0] == 0x004E4942:
            binary = data[chunks[1][1]:chunks[1][1] + chunks[1][2]]
        return cls(path=path, json=doc, binary=binary)

    @property
    def nodes(self) -> List[dict]:
        return self.json.get("nodes", [])

    @property
    def accessors(self) -> List[dict]:
        return self.json.get("accessors", [])

    @property
    def buffer_views(self) -> List[dict]:
        return self.json.get("bufferViews", [])

    def accessor(self, index: int) -> np.ndarray:
        if index in self._accessor_cache:
            return self._accessor_cache[index]
        if index < 0 or index >= len(self.accessors):
            raise IndexError(f"accessor {index} out of range")
        acc = self.accessors[index]
        if "bufferView" not in acc:
            raise ValueError(f"accessor {index}: sparse/unbacked accessors unsupported")
        bv = self.buffer_views[acc["bufferView"]]
        start = int(bv.get("byteOffset", 0)) + int(acc.get("byteOffset", 0))
        count = int(acc["count"])
        ncomp = TYPE_COMPONENTS[acc["type"]]
        dtype = np.dtype(COMPONENT_DTYPES[acc["componentType"]])
        elem_size = ncomp * dtype.itemsize
        stride = int(bv.get("byteStride", 0)) or elem_size
        if start < 0 or start + stride * (count - 1) + elem_size > len(self.binary):
            raise ValueError(f"accessor {index}: data outside BIN chunk")
        if stride == elem_size:
            arr = np.frombuffer(self.binary, dtype=dtype, count=count * ncomp,
                                offset=start).reshape(count, ncomp)
        else:
            arr = np.empty((count, ncomp), dtype=dtype)
            for i in range(count):
                arr[i] = np.frombuffer(self.binary, dtype=dtype, count=ncomp,
                                       offset=start + i * stride)
        arr = np.array(arr, copy=True)
        arr.setflags(write=False)
        self._accessor_cache[index] = arr
        return arr

    def node_matrix(self, index: int) -> np.ndarray:
        n = self.nodes[index]
        if "matrix" in n:
            raise ValueError(
                f"node {index} uses a matrix instead of TRS; unsupported by this tool"
            )
        t = np.array(n.get("translation", [0.0, 0.0, 0.0]), dtype=np.float64)
        q = qnorm_np(np.array(n.get("rotation", [0.0, 0.0, 0.0, 1.0]), dtype=np.float64))
        s = np.array(n.get("scale", [1.0, 1.0, 1.0]), dtype=np.float64)
        m = np.eye(4, dtype=np.float64)
        m[:3, :3] = qmat_np(q) @ np.diag(s)
        m[:3, 3] = t
        return m


# ---------------------------------------------------------------------------
# Canonical skeleton.
# ---------------------------------------------------------------------------

@dataclass
class Skeleton:
    names: List[str]
    parent: np.ndarray
    rest_t: np.ndarray
    rest_q: np.ndarray
    rest_s: np.ndarray
    rest_world: np.ndarray
    rest_world_q: np.ndarray
    ibm: np.ndarray
    levels: List[np.ndarray]
    bone_count: int
    rest_bind_error_cm: float = 0.0
    rest_bind_error_rot: float = 0.0

    @classmethod
    def from_glb(cls, glb: Glb, skin_index: int = CANONICAL_SKIN) -> "Skeleton":
        skins = glb.json.get("skins", [])
        if skin_index >= len(skins):
            raise ValueError(f"skin {skin_index} missing; file has {len(skins)}")
        skin = skins[skin_index]
        joints = list(skin["joints"])
        count = len(joints)
        names = [glb.nodes[n].get("name", f"node_{n}") for n in joints]
        for k, name in enumerate(names):
            if name.startswith("Bone_"):
                suffix = int(name[5:])
                if suffix != k:
                    raise ValueError(
                        f"skin {skin_index}: joints[{k}] is {name}; "
                        "expected Bone_<index> palette order"
                    )
        node_to_pal = {n: k for k, n in enumerate(joints)}
        parent = np.full(count, -1, dtype=np.int32)
        for k, n in enumerate(joints):
            for c in glb.nodes[n].get("children", []):
                if c in node_to_pal:
                    parent[node_to_pal[c]] = k
        roots = list(np.where(parent < 0)[0])
        if not roots:
            raise ValueError("skeleton has no root")

        rest_t = np.zeros((count, 3), dtype=np.float64)
        rest_q = np.zeros((count, 4), dtype=np.float64)
        rest_s = np.zeros((count, 3), dtype=np.float64)
        for k, n in enumerate(joints):
            node = glb.nodes[n]
            if "matrix" in node:
                raise ValueError(
                    f"joint node {n} uses a matrix instead of TRS; unsupported"
                )
            rest_t[k] = node.get("translation", [0.0, 0.0, 0.0])
            rest_q[k] = qnorm_np(np.array(node.get("rotation", [0.0, 0.0, 0.0, 1.0]),
                                          dtype=np.float64))
            rest_s[k] = node.get("scale", [1.0, 1.0, 1.0])

        levels: List[np.ndarray] = []
        seen = np.zeros(count, dtype=bool)
        frontier = np.array(roots, dtype=np.int32)
        while len(frontier):
            levels.append(frontier)
            seen[frontier] = True
            nxt: List[int] = []
            for p in frontier:
                nxt.extend(np.where(parent == p)[0].tolist())
            frontier = np.array([n for n in nxt if not seen[n]], dtype=np.int32)
        if not np.all(seen):
            missing = np.where(~seen)[0][:10].tolist()
            raise ValueError(f"skeleton hierarchy is not connected; missing {missing}")

        skel = cls(
            names=names, parent=parent, rest_t=rest_t, rest_q=rest_q,
            rest_s=rest_s, rest_world=np.zeros((count, 4, 4), dtype=np.float64),
            rest_world_q=np.zeros((count, 4), dtype=np.float64),
            ibm=np.zeros((count, 4, 4), dtype=np.float64),
            levels=levels, bone_count=count,
        )

        ibm_index = skin.get("inverseBindMatrices")
        if ibm_index is None:
            raise ValueError(f"skin {skin_index} has no inverse bind matrices")
        raw = np.asarray(glb.accessor(ibm_index), dtype=np.float64)
        if raw.shape[0] < count:
            raise ValueError(f"IBM count {raw.shape[0]} < joint count {count}")
        skel.ibm = np.transpose(raw[:count].reshape(-1, 4, 4), (0, 2, 1))

        skel.compose_rest()
        bind = np.linalg.inv(skel.ibm)
        terr = np.linalg.norm(skel.rest_world[:, :3, 3] - bind[:, :3, 3], axis=1)
        rot_err = float(np.abs(skel.rest_world[:, :3, :3] - bind[:, :3, :3]).max())
        if float(terr.max()) > 0.05 or rot_err > 1e-3:
            raise ValueError(
                "skeleton rest pose does not match inverse bind matrices: "
                f"max T error {float(terr.max()):.5f} cm, max R error {rot_err:.2e}"
            )
        skel.rest_bind_error_cm = float(terr.max())
        skel.rest_bind_error_rot = rot_err
        return skel

    def compose_rest(self) -> None:
        world = self.rest_world
        world_q = self.rest_world_q
        for level in self.levels:
            roots = level[self.parent[level] < 0]
            if len(roots):
                for k in roots:
                    world[k] = np.eye(4)
                    world[k, :3, :3] = qmat_np(self.rest_q[k]) @ np.diag(self.rest_s[k])
                    world[k, :3, 3] = self.rest_t[k]
                    world_q[k] = self.rest_q[k]
            non_roots = level[self.parent[level] >= 0]
            if len(non_roots):
                local = np.zeros((len(non_roots), 4, 4), dtype=np.float64)
                local[:, :3, :3] = (
                    qmat_batch(self.rest_q[non_roots]) * self.rest_s[non_roots, None, :])
                local[:, :3, 3] = self.rest_t[non_roots]
                local[:, 3, 3] = 1.0
                world[non_roots] = world[self.parent[non_roots]] @ local
                world_q[non_roots] = qmul_batch(
                    world_q[self.parent[non_roots]], self.rest_q[non_roots])

    def bone_map_json(self) -> dict:
        return {
            "root": BONE_MAP["root"],
            "hips": BONE_MAP["hips"],
            "spine": BONE_MAP["spine"],
            "chest": BONE_MAP["chest"],
            "neck": BONE_MAP["neck"],
            "head": BONE_MAP["head"],
            "left": BONE_MAP["left"],
            "right": BONE_MAP["right"],
            "left_leg": BONE_MAP["left_leg"],
            "right_leg": BONE_MAP["right_leg"],
        }


# ---------------------------------------------------------------------------
# Posing.
# ---------------------------------------------------------------------------

@dataclass
class Pose:
    skel: Skeleton
    local_t: np.ndarray
    local_q: np.ndarray
    local_s: np.ndarray
    world: np.ndarray
    world_q: np.ndarray

    @classmethod
    def rest(cls, skel: Skeleton) -> "Pose":
        return cls(
            skel=skel,
            local_t=skel.rest_t.copy(),
            local_q=skel.rest_q.copy(),
            local_s=skel.rest_s.copy(),
            world=np.zeros_like(skel.rest_world),
            world_q=np.zeros_like(skel.rest_world_q),
        )

    def reset(self) -> None:
        self.local_t[:] = self.skel.rest_t
        self.local_q[:] = self.skel.rest_q
        self.local_s[:] = self.skel.rest_s
        self.compose()

    def set_local_quat(self, index: int, q: np.ndarray) -> None:
        self.local_q[index] = qnorm_np(q)

    def compose(self) -> None:
        world = self.world
        world_q = self.world_q
        for level in self.skel.levels:
            roots = level[self.skel.parent[level] < 0]
            if len(roots):
                for k in roots:
                    world[k] = np.eye(4)
                    world[k, :3, :3] = qmat_np(self.local_q[k]) @ np.diag(self.local_s[k])
                    world[k, :3, 3] = self.local_t[k]
                    world_q[k] = self.local_q[k]
            non_roots = level[self.skel.parent[level] >= 0]
            if len(non_roots):
                local = np.zeros((len(non_roots), 4, 4), dtype=np.float64)
                local[:, :3, :3] = (
                    qmat_batch(self.local_q[non_roots]) * self.local_s[non_roots, None, :])
                local[:, :3, 3] = self.local_t[non_roots]
                local[:, 3, 3] = 1.0
                world[non_roots] = world[self.skel.parent[non_roots]] @ local
                world_q[non_roots] = qmul_batch(
                    world_q[self.skel.parent[non_roots]], self.local_q[non_roots])

    def set_world_quat(self, index: int, q_world: np.ndarray,
                       parent_world_q: np.ndarray) -> np.ndarray:
        q_local = qnorm_np(qmul_np(qconj_np(parent_world_q), q_world))
        self.set_local_quat(index, q_local)
        return qnorm_np(q_world)


def apply_spine_yaw(pose: Pose, yaw_deg: float) -> dict:
    """Yaw the spine chain from the hips to the chest.

    Each controlled bone gets an absolute world rotation of
    ``Rz(fraction * yaw) * rest_world_rotation`` with cumulative fractions, so
    the chest receives the full yaw and the legs are untouched.
    """
    chain = [4, 5, 7, 10]
    fractions = [0.25, 0.50, 0.75, 1.00]
    parent_q = pose.world_q[BONE_MAP["hips"]]
    out = {}
    for bone, frac in zip(chain, fractions):
        q_yaw = qaxis_np((0.0, 0.0, 1.0), math.radians(yaw_deg * frac))
        q_des = qnorm_np(qmul_np(q_yaw, pose.skel.rest_world_q[bone]))
        pose.set_world_quat(bone, q_des, parent_q)
        parent_q = q_des
        out[bone] = frac
    pose.compose()
    return out


def apply_head(pose: Pose, yaw_deg: float, pitch_deg: float, roll_deg: float) -> dict:
    """Apply a synthetic HMD orientation to the neck ladder and head.

    Body axes: yaw around +Z, pitch around +Y, roll around +X. Neck bones take
    fractions of the HMD rotation; the head takes the full rotation.
    """
    q_hmd = qnorm_np(qmul_np(
        qaxis_np((0.0, 0.0, 1.0), math.radians(yaw_deg)),
        qmul_np(
            qaxis_np((0.0, 1.0, 0.0), math.radians(pitch_deg)),
            qaxis_np((1.0, 0.0, 0.0), math.radians(roll_deg)),
        ),
    ))
    chain = [12, 13, 14, 15, 16, 17, 18]
    fractions = [0.12, 0.24, 0.38, 0.52, 0.68, 0.84, 1.00]
    base_q = {b: pose.world_q[b].copy() for b in chain}
    parent_q = pose.world_q[BONE_MAP["chest"]]
    for bone, frac in zip(chain, fractions):
        q_des = qnorm_np(qmul_np(qscaled(q_hmd, frac), base_q[bone]))
        pose.set_world_quat(bone, q_des, parent_q)
        parent_q = q_des
    pose.compose()
    return {
        "yaw_deg": yaw_deg, "pitch_deg": pitch_deg, "roll_deg": roll_deg,
        "fractions": fractions,
    }


@dataclass
class ArmResult:
    side: int
    shoulder: np.ndarray
    target: np.ndarray
    clamped_target: np.ndarray
    elbow: np.ndarray
    hand_actual: np.ndarray
    l1: float
    l2: float
    l1_rest: float
    l2_rest: float
    d: float
    beta_deg: float
    clamp_cm: float
    hand_error_cm: float
    reach_error_cm: float
    upper_axis_error_deg: float
    forearm_axis_error_deg: float
    length_drift_l1_pct: float
    length_drift_l2_pct: float
    elbow_plane_error_deg: float


def apply_arm_ik(pose: Pose, side: int, target_world: np.ndarray,
                 pole_world: np.ndarray) -> ArmResult:
    """Solve and apply a two-bone arm IK in body/world centimetres.

    The reference solver from two_bone_ik.py is the authority. The bone's local
    +Y axis is the stable elbow-hinge hint in this export (world down for the
    left arm, world up for the right); frame matching preserves the plane.
    """
    arm = BONE_MAP["left"] if side == 0 else BONE_MAP["right"]
    upper, fore, hand, clav = arm["upper"], arm["forearm"], arm["hand"], arm["clavicle"]

    S = pose.world[upper, :3, 3].copy()
    E_cur = pose.world[fore, :3, 3].copy()
    W_cur = pose.world[hand, :3, 3].copy()
    l1 = float(np.linalg.norm(E_cur - S))
    l2 = float(np.linalg.norm(W_cur - E_cur))
    if l1 < 1e-6 or l2 < 1e-6:
        raise ValueError(f"arm side {side}: degenerate rest chain")

    rest_l1 = 29.18
    rest_l2 = 24.08
    if abs(l1 - rest_l1) / rest_l1 > 0.02 or abs(l2 - rest_l2) / rest_l2 > 0.02:
        raise ValueError(
            f"arm side {side}: bone lengths {l1:.3f}/{l2:.3f} cm differ from "
            f"{rest_l1:.2f}/{rest_l2:.2f} by more than 2%"
        )

    target = np.asarray(target_world, dtype=np.float64)
    pole = np.asarray(pole_world, dtype=np.float64)
    E, Tc, d, beta, clamp = ik.solve_two_bone(
        tuple(S), tuple(target), l1, l2, tuple(pole)
    )
    E = np.array(E)
    Tc = np.array(Tc)

    q_upper_cur = pose.world_q[upper].copy()
    q_fore_cur = pose.world_q[fore].copy()
    y_cur_upper = normalize_vec(E_cur - S)
    y_cur_fore = normalize_vec(W_cur - E_cur)
    y_des_upper = normalize_vec(E - S)
    y_des_fore = normalize_vec(Tc - E)

    n_cur_upper = normalize_vec(qrot_np(q_upper_cur, np.array([0.0, 1.0, 0.0])))
    n_cur_fore = normalize_vec(qrot_np(q_fore_cur, np.array([0.0, 1.0, 0.0])))
    plane = np.cross(y_des_upper, y_des_fore)
    if float(np.linalg.norm(plane)) < 1e-6:
        plane = n_cur_upper.copy()
    n_des = normalize_vec(plane)

    q_upper_des = qnorm_np(np.array(ik.match_arm_bone(
        tuple(float(x) for x in q_upper_cur),
        tuple(float(x) for x in y_cur_upper),
        tuple(float(x) for x in y_des_upper),
        tuple(float(x) for x in n_cur_upper),
        tuple(float(x) for x in n_des),
    )))
    parent_upper = pose.world_q[clav].copy()
    pose.set_world_quat(upper, q_upper_des, parent_upper)
    q_upper_new = qnorm_np(qmul_np(parent_upper, pose.local_q[upper]))

    q_fore_des = qnorm_np(np.array(ik.match_arm_bone(
        tuple(float(x) for x in q_fore_cur),
        tuple(float(x) for x in y_cur_fore),
        tuple(float(x) for x in y_des_fore),
        tuple(float(x) for x in n_cur_fore),
        tuple(float(x) for x in n_des),
    )))
    pose.set_world_quat(fore, q_fore_des, q_upper_new)

    # Leave the hand local rotation at rest so the hand follows the forearm.
    # A production pass replaces this with the grip orientation.
    pose.compose()

    S_after = pose.world[upper, :3, 3].copy()
    E_after = pose.world[fore, :3, 3].copy()
    W_after = pose.world[hand, :3, 3].copy()
    upper_dir = normalize_vec(E_after - S_after)
    fore_dir = normalize_vec(W_after - E_after)
    plane_after = np.cross(upper_dir, fore_dir)
    plane_error = angle_between_deg(plane_after, n_des)

    return ArmResult(
        side=side, shoulder=S_after, target=target, clamped_target=Tc,
        elbow=E_after, hand_actual=W_after, l1=l1, l2=l2,
        l1_rest=rest_l1, l2_rest=rest_l2, d=d, beta_deg=math.degrees(beta),
        clamp_cm=clamp, hand_error_cm=float(np.linalg.norm(W_after - target)),
        reach_error_cm=float(np.linalg.norm(W_after - Tc)),
        upper_axis_error_deg=angle_between_deg(upper_dir, y_des_upper),
        forearm_axis_error_deg=angle_between_deg(fore_dir, y_des_fore),
        length_drift_l1_pct=100.0 * abs(float(np.linalg.norm(E_after - S_after)) - l1) / l1,
        length_drift_l2_pct=100.0 * abs(float(np.linalg.norm(W_after - E_after)) - l2) / l2,
        elbow_plane_error_deg=plane_error,
    )


# ---------------------------------------------------------------------------
# Proxy mesh extraction.
# ---------------------------------------------------------------------------

@dataclass
class Part:
    skin: int
    name: str
    first_vertex: int
    vertex_count: int
    first_index: int
    index_count: int


@dataclass
class ProxyMesh:
    positions: np.ndarray
    normals: np.ndarray
    joints: np.ndarray
    weights: np.ndarray
    indices: np.ndarray
    parts: List[Part]
    lod: str
    source_meshes: List[int]
    weight_sum_min: float
    weight_sum_max: float
    normalized_weights: int

    @property
    def vertex_count(self) -> int:
        return int(self.positions.shape[0])

    @property
    def triangle_count(self) -> int:
        return int(self.indices.size // 3)


def _lod_of_mesh_name(name: str) -> str:
    for lod in LOD_ORDER:
        if name.startswith(f"LOD{lod}_"):
            return lod
    return ""


def _mesh_refs_by_skin(glb: Glb) -> Dict[int, List[Tuple[int, int, str]]]:
    refs: Dict[int, List[Tuple[int, int, str]]] = {}
    for node_index, node in enumerate(glb.nodes):
        if "mesh" not in node or "skin" not in node:
            continue
        mesh_index = int(node["mesh"])
        skin_index = int(node["skin"])
        name = glb.json["meshes"][mesh_index].get("name", f"mesh_{mesh_index}")
        refs.setdefault(skin_index, []).append((node_index, mesh_index, name))
    for skin_index in refs:
        refs[skin_index].sort(key=lambda x: x[2])
    return refs


def _skin_local_to_canonical(glb: Glb, skin_index: int) -> np.ndarray:
    skin = glb.json["skins"][skin_index]
    mapping = np.full(len(skin["joints"]), 0xFFFF, dtype=np.uint16)
    for k, node_index in enumerate(skin["joints"]):
        name = glb.nodes[node_index].get("name", "")
        if name == "neutral_bone":
            mapping[k] = 655
        elif name.startswith("Bone_"):
            mapping[k] = int(name[5:])
        else:
            raise ValueError(f"skin {skin_index}: unrecognised joint name {name!r}")
    return mapping


def load_proxy_mesh(glb: Glb, lod: str = "2310", parts: Sequence[int] = tuple(range(13)),
                    verbose: bool = True) -> ProxyMesh:
    if lod not in LOD_ORDER:
        raise ValueError(f"lod must be one of {LOD_ORDER}, got {lod!r}")
    part_set = set(int(p) for p in parts)
    refs = _mesh_refs_by_skin(glb)

    positions: List[np.ndarray] = []
    normals: List[np.ndarray] = []
    joints: List[np.ndarray] = []
    weights: List[np.ndarray] = []
    indices: List[np.ndarray] = []
    part_list: List[Part] = []
    source_meshes: List[int] = []
    vertex_offset = 0
    index_offset = 0
    weight_sum_min = 1e9
    weight_sum_max = -1e9
    normalized_weights = 0

    for skin_index in sorted(part_set):
        if skin_index not in refs:
            raise ValueError(f"skin {skin_index} has no skinned mesh nodes")
        mapping = _skin_local_to_canonical(glb, skin_index)
        for node_index, mesh_index, mesh_name in refs[skin_index]:
            if _lod_of_mesh_name(mesh_name) != lod:
                continue
            mesh = glb.json["meshes"][mesh_index]
            node_matrix = glb.node_matrix(node_index)
            if not np.allclose(node_matrix, np.eye(4), atol=1e-6):
                raise ValueError(
                    f"mesh node {node_index} has a non-identity transform; "
                    "update the skin-matrix formula before using this asset"
                )
            for primitive in mesh.get("primitives", []):
                attrs = primitive.get("attributes", {})
                if ("POSITION" not in attrs or "JOINTS_0" not in attrs
                        or "WEIGHTS_0" not in attrs):
                    continue
                P = np.asarray(glb.accessor(attrs["POSITION"]), dtype=np.float64)
                N = (np.asarray(glb.accessor(attrs["NORMAL"]), dtype=np.float64)
                     if "NORMAL" in attrs else np.zeros_like(P))
                Jloc = np.asarray(glb.accessor(attrs["JOINTS_0"]), dtype=np.int32)
                W = np.asarray(glb.accessor(attrs["WEIGHTS_0"]), dtype=np.float64)
                if Jloc.ndim != 2 or Jloc.shape[1] != 4 or W.shape != Jloc.shape:
                    raise ValueError(
                        f"mesh {mesh_index}: expected 4 joints/weights per vertex"
                    )
                J = mapping[Jloc]
                if np.any(J == 0xFFFF):
                    raise ValueError(
                        f"mesh {mesh_index}: joint index outside canonical palette"
                    )

                P = P @ node_matrix[:3, :3].T + node_matrix[:3, 3]
                if "NORMAL" in attrs:
                    R = node_matrix[:3, :3]
                    N = N @ np.linalg.inv(R)
                    nlen = np.linalg.norm(N, axis=1, keepdims=True)
                    N = np.divide(N, nlen, out=np.zeros_like(N), where=nlen > 1e-12)

                sums = W.sum(axis=1)
                weight_sum_min = min(weight_sum_min, float(sums.min()))
                weight_sum_max = max(weight_sum_max, float(sums.max()))
                bad = np.abs(sums - 1.0) > 1e-3
                if np.any(bad):
                    normalized_weights += int(bad.sum())
                    W = W.copy()
                    W[bad] /= sums[bad, None]

                if "indices" in primitive:
                    I = np.asarray(glb.accessor(primitive["indices"]),
                                   dtype=np.int64).reshape(-1)
                else:
                    I = np.arange(P.shape[0], dtype=np.int64)
                if I.size % 3 != 0:
                    raise ValueError(
                        f"mesh {mesh_index}: index count is not a multiple of 3"
                    )

                positions.append(P)
                normals.append(N)
                joints.append(J.astype(np.uint16))
                weights.append(W.astype(np.float64))
                indices.append(I.astype(np.uint32) + np.uint32(vertex_offset))
                part_list.append(Part(
                    skin=skin_index,
                    name=PART_NAMES.get(skin_index, f"skin_{skin_index}"),
                    first_vertex=vertex_offset,
                    vertex_count=int(P.shape[0]),
                    first_index=index_offset,
                    index_count=int(I.size),
                ))
                source_meshes.append(mesh_index)
                vertex_offset += int(P.shape[0])
                index_offset += int(I.size)

    if not positions:
        raise ValueError(f"no meshes found for LOD {lod} and parts {sorted(part_set)}")

    mesh = ProxyMesh(
        positions=np.concatenate(positions, axis=0),
        normals=np.concatenate(normals, axis=0),
        joints=np.concatenate(joints, axis=0),
        weights=np.concatenate(weights, axis=0),
        indices=np.concatenate(indices, axis=0),
        parts=part_list,
        lod=lod,
        source_meshes=source_meshes,
        weight_sum_min=weight_sum_min,
        weight_sum_max=weight_sum_max,
        normalized_weights=normalized_weights,
    )
    if verbose:
        print(
            f"proxy mesh: LOD{lod} parts={len(part_list)} "
            f"verts={mesh.vertex_count} tris={mesh.triangle_count} "
            f"weight_sum=[{weight_sum_min:.6f},{weight_sum_max:.6f}]"
        )
    return mesh


def skin_matrices(skel: Skeleton, pose: Pose) -> np.ndarray:
    return np.einsum("nij,njk->nik", pose.world, skel.ibm)


def skin_positions(mesh: ProxyMesh, M: np.ndarray) -> np.ndarray:
    out = np.zeros_like(mesh.positions)
    for c in range(4):
        j = mesh.joints[:, c].astype(np.int64)
        w = mesh.weights[:, c]
        out += w[:, None] * (
            np.einsum("nij,nj->ni", M[j, :3, :3], mesh.positions) + M[j, :3, 3]
        )
    return out


def skin_normals(mesh: ProxyMesh, M: np.ndarray) -> np.ndarray:
    # Invert only the skin matrices (one per joint), not once per vertex.
    Nmats = np.linalg.inv(M[:, :3, :3]).transpose(0, 2, 1)
    out = np.zeros_like(mesh.normals)
    for c in range(4):
        j = mesh.joints[:, c].astype(np.int64)
        w = mesh.weights[:, c]
        out += w[:, None] * np.einsum("nij,nj->ni", Nmats[j], mesh.normals)
    nlen = np.linalg.norm(out, axis=1, keepdims=True)
    return np.divide(out, nlen, out=np.zeros_like(out), where=nlen > 1e-12)


def triangle_areas(P: np.ndarray, indices: np.ndarray) -> np.ndarray:
    tri = P[indices.reshape(-1, 3)]
    a = tri[:, 1] - tri[:, 0]
    b = tri[:, 2] - tri[:, 0]
    return 0.5 * np.linalg.norm(np.cross(a, b), axis=1)


def vertex_delta_stats(rest: np.ndarray, posed: np.ndarray) -> dict:
    d = np.linalg.norm(posed - rest, axis=1)
    return {
        "max_cm": float(d.max()) if d.size else 0.0,
        "mean_cm": float(d.mean()) if d.size else 0.0,
        "p99_cm": float(np.percentile(d, 99)) if d.size else 0.0,
    }


def untouched_displacement(mesh: ProxyMesh, rest: np.ndarray, posed: np.ndarray) -> float:
    lower = np.ones(mesh.vertex_count, dtype=bool)
    for c in range(4):
        j = mesh.joints[:, c].astype(np.int64)
        w = mesh.weights[:, c]
        active = w > 1e-6
        outside = np.zeros(mesh.vertex_count, dtype=bool)
        for joint in np.unique(j[active]):
            if int(joint) not in LOWER_BODY_JOINTS:
                outside |= active & (j == joint)
        lower &= ~outside
    d = np.linalg.norm(posed - rest, axis=1)
    return float(d[lower].max()) if np.any(lower) else 0.0


def _part_of_vertex(mesh: ProxyMesh, vertex: int) -> int:
    for p in mesh.parts:
        if p.first_vertex <= vertex < p.first_vertex + p.vertex_count:
            return p.skin
    return -1


def seam_gap_stats(mesh: ProxyMesh, rest: np.ndarray, posed: np.ndarray,
                   tolerance_cm: float = 0.05) -> dict:
    """Distance after posing between vertices duplicated at part seams."""
    cell = max(tolerance_cm, 1e-4)
    buckets: Dict[Tuple[int, int, int], List[int]] = {}
    keys = np.floor(rest / cell).astype(np.int64)
    for i, key in enumerate(map(tuple, keys)):
        buckets.setdefault(key, []).append(i)
    pairs: List[Tuple[int, int]] = []
    seen = set()
    for i, key in enumerate(map(tuple, keys)):
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for j in buckets.get((key[0] + dx, key[1] + dy, key[2] + dz), []):
                        if j <= i:
                            continue
                        if float(np.linalg.norm(rest[i] - rest[j])) > tolerance_cm:
                            continue
                        p = (i, j)
                        if p in seen:
                            continue
                        seen.add(p)
                        if _part_of_vertex(mesh, i) != _part_of_vertex(mesh, j):
                            pairs.append(p)
    if not pairs:
        return {"pairs": 0, "max_cm": 0.0, "mean_cm": 0.0, "p99_cm": 0.0}
    d = np.array([float(np.linalg.norm(posed[i] - posed[j])) for i, j in pairs])
    return {
        "pairs": int(d.size),
        "max_cm": float(d.max()),
        "mean_cm": float(d.mean()),
        "p99_cm": float(np.percentile(d, 99)),
    }


# ---------------------------------------------------------------------------
# Scenario and validation metrics.
# ---------------------------------------------------------------------------

TARGET_CASES = {
    "neutral": {"left": (30.0, -12.0, 2.0), "right": (30.0, 12.0, 0.0)},
    "reach": {"left": (50.0, -3.0, 0.0), "right": (50.0, 3.0, 0.0)},
    "fold": {"left": (12.0, -14.0, -4.0), "right": (12.0, 14.0, -6.0)},
    # Target at the shoulder: exercises the minimum-reach clamp.
    "crush": {"left": (3.0, 2.0, -1.0), "right": (3.0, -2.0, -1.0)},
}


def synthetic_targets(pose: Pose, yaw_deg: float, case: str) -> Dict[int, np.ndarray]:
    if case not in TARGET_CASES:
        raise ValueError(f"unknown target case {case!r}; choose {sorted(TARGET_CASES)}")
    q_yaw = qaxis_np((0.0, 0.0, 1.0), math.radians(yaw_deg))
    out = {}
    for side, key in ((0, "left"), (1, "right")):
        arm = BONE_MAP[key]
        S = pose.world[arm["upper"], :3, 3]
        offset = np.array(TARGET_CASES[case][key], dtype=np.float64)
        out[side] = S + qrot_np(q_yaw, offset)
    return out


def synthetic_pole(pose: Pose, yaw_deg: float, side: int) -> np.ndarray:
    q_yaw = qaxis_np((0.0, 0.0, 1.0), math.radians(yaw_deg))
    sign = 1.0 if side == 0 else -1.0
    pole = np.array([0.10 * sign, 0.55 * sign, -1.0], dtype=np.float64)
    return normalize_vec(qrot_np(q_yaw, pole))


def head_forward_from_pose(pose: Pose) -> np.ndarray:
    # In this export the head bone's local +X is world +X (forward).
    return normalize_vec(qrot_np(pose.world_q[BONE_MAP["head"]], np.array([1.0, 0.0, 0.0])))


def expected_head_forward(yaw_deg: float, pitch_deg: float, roll_deg: float,
                          spine_yaw_deg: float = 0.0) -> np.ndarray:
    q_hmd = qnorm_np(qmul_np(
        qaxis_np((0.0, 0.0, 1.0), math.radians(yaw_deg)),
        qmul_np(
            qaxis_np((0.0, 1.0, 0.0), math.radians(pitch_deg)),
            qaxis_np((1.0, 0.0, 0.0), math.radians(roll_deg)),
        ),
    ))
    q_spine = qaxis_np((0.0, 0.0, 1.0), math.radians(spine_yaw_deg))
    return normalize_vec(qrot_np(qnorm_np(qmul_np(q_hmd, q_spine)),
                                 np.array([1.0, 0.0, 0.0])))


def run_case(skel: Skeleton, mesh: ProxyMesh, case: str,
             yaw_deg: float, head_yaw: float, head_pitch: float, head_roll: float,
             measure_skin: bool = True) -> dict:
    pose = Pose.rest(skel)
    pose.compose()
    spine = apply_spine_yaw(pose, yaw_deg)
    head = apply_head(pose, head_yaw, head_pitch, head_roll)

    targets = synthetic_targets(pose, yaw_deg, case)
    arm_results = []
    for side in (0, 1):
        arm_results.append(apply_arm_ik(pose, side, targets[side],
                                        synthetic_pole(pose, yaw_deg, side)))
    pose.compose()

    M = skin_matrices(skel, pose) if measure_skin else None
    posed = skin_positions(mesh, M) if measure_skin else None
    posed_normals = skin_normals(mesh, M) if measure_skin else None

    out = {
        "case": case,
        "yaw_deg": yaw_deg,
        "head": head,
        "spine": spine,
        "arms": [],
        "head_forward_error_deg": angle_between_deg(
            head_forward_from_pose(pose),
            expected_head_forward(head_yaw, head_pitch, head_roll, yaw_deg),
        ),
    }
    for r in arm_results:
        out["arms"].append({
            "side": "left" if r.side == 0 else "right",
            "shoulder_cm": r.shoulder.tolist(),
            "target_cm": r.target.tolist(),
            "clamped_target_cm": r.clamped_target.tolist(),
            "elbow_cm": r.elbow.tolist(),
            "hand_cm": r.hand_actual.tolist(),
            "l1_cm": r.l1, "l2_cm": r.l2,
            "reach_distance_cm": r.d,
            "elbow_interior_deg": r.beta_deg,
            "elbow_bend_deg": 180.0 - r.beta_deg,
            "clamp_cm": r.clamp_cm,
            "hand_error_cm": r.hand_error_cm,
            "reach_error_cm": r.reach_error_cm,
            "upper_axis_error_deg": r.upper_axis_error_deg,
            "forearm_axis_error_deg": r.forearm_axis_error_deg,
            "elbow_plane_error_deg": r.elbow_plane_error_deg,
            "length_drift_l1_pct": r.length_drift_l1_pct,
            "length_drift_l2_pct": r.length_drift_l2_pct,
        })

    if measure_skin:
        areas_rest = triangle_areas(mesh.positions, mesh.indices)
        areas_posed = triangle_areas(posed, mesh.indices)
        good = areas_rest > 1e-9
        ratios = areas_posed[good] / areas_rest[good]
        out["skin"] = {
            "vertex_count": mesh.vertex_count,
            "triangle_count": mesh.triangle_count,
            "nan_positions": int(np.size(posed) - np.isfinite(posed).sum()),
            "nan_normals": int(np.size(posed_normals) - np.isfinite(posed_normals).sum()),
            "normal_length_min": float(np.linalg.norm(posed_normals, axis=1).min()),
            "normal_length_max": float(np.linalg.norm(posed_normals, axis=1).max()),
            "displacement": vertex_delta_stats(mesh.positions, posed),
            "untouched_lower_body_max_cm": untouched_displacement(
                mesh, mesh.positions, posed),
            "area_ratio_min": float(ratios.min()) if ratios.size else 1.0,
            "area_ratio_p01": float(np.percentile(ratios, 1)) if ratios.size else 1.0,
            "area_ratio_p99": float(np.percentile(ratios, 99)) if ratios.size else 1.0,
            "area_ratio_max": float(ratios.max()) if ratios.size else 1.0,
            "degenerate_triangles": int(
                ((areas_posed < 1e-10) & (areas_rest > 1e-9)).sum()),
            "degenerate_triangles_rest": int((areas_rest <= 1e-9).sum()),
            "seam_gap": seam_gap_stats(mesh, mesh.positions, posed),
        }
        out["_posed"] = posed
        out["_posed_normals"] = posed_normals
        out["_M"] = M
    return out


def rest_skin_metrics(skel: Skeleton, mesh: ProxyMesh) -> dict:
    pose = Pose.rest(skel)
    pose.compose()
    M = skin_matrices(skel, pose)
    skinned = skin_positions(mesh, M)
    d = np.linalg.norm(skinned - mesh.positions, axis=1)
    return {
        "max_cm": float(d.max()) if d.size else 0.0,
        "mean_cm": float(d.mean()) if d.size else 0.0,
        "p99_cm": float(np.percentile(d, 99)) if d.size else 0.0,
        "nan": int(np.size(skinned) - np.isfinite(skinned).sum()),
    }


def time_frame(skel: Skeleton, mesh: ProxyMesh, repetitions: int = 5) -> dict:
    pose = Pose.rest(skel)
    pose.compose()

    def one() -> Tuple[float, float, float]:
        t0 = time.perf_counter()
        pose.reset()
        apply_spine_yaw(pose, 20.0)
        apply_head(pose, 25.0, 8.0, 3.0)
        targets = synthetic_targets(pose, 20.0, "neutral")
        t1 = time.perf_counter()
        for side in (0, 1):
            apply_arm_ik(pose, side, targets[side], synthetic_pole(pose, 20.0, side))
        pose.compose()
        t2 = time.perf_counter()
        M = skin_matrices(skel, pose)
        _ = skin_positions(mesh, M)
        _ = skin_normals(mesh, M)
        t3 = time.perf_counter()
        return (t1 - t0) * 1000.0, (t2 - t1) * 1000.0, (t3 - t2) * 1000.0

    samples = [one() for _ in range(max(1, repetitions))]
    med = np.median(np.array(samples, dtype=np.float64), axis=0)
    return {
        "repetitions": repetitions,
        "compose_head_spine_ms": float(med[0]),
        "ik_ms": float(med[1]),
        "skin_ms": float(med[2]),
        "total_ms": float(med.sum()),
        "note": "Python/numpy overhead; C++ should be well below this",
    }


def mesh_summary(mesh: ProxyMesh) -> dict:
    parts = []
    for p in mesh.parts:
        P = mesh.positions[p.first_vertex:p.first_vertex + p.vertex_count]
        parts.append({
            "skin": p.skin,
            "name": p.name,
            "vertices": p.vertex_count,
            "triangles": p.index_count // 3,
            "bbox_min": np.round(P.min(axis=0), 2).tolist() if len(P) else [],
            "bbox_max": np.round(P.max(axis=0), 2).tolist() if len(P) else [],
        })
    active = mesh.weights > 1e-6
    used = np.unique(mesh.joints[active]) if np.any(active) else np.array([], dtype=np.uint16)
    return {
        "lod": mesh.lod,
        "vertices": mesh.vertex_count,
        "triangles": mesh.triangle_count,
        "parts": parts,
        "joints_used": int(used.size),
        "weight_sum_min": mesh.weight_sum_min,
        "weight_sum_max": mesh.weight_sum_max,
        "normalized_weights": mesh.normalized_weights,
    }


# ---------------------------------------------------------------------------
# Runtime binary export.
# ---------------------------------------------------------------------------

MAGIC = b"JINPROXY"
VERSION = 1
HEADER_SIZE = 64
BONE_BYTES = 128
PART_BYTES = 16
VERTEX_BYTES = 48


def export_runtime(path_stem: str, skel: Skeleton, mesh: ProxyMesh, metrics: dict) -> dict:
    """Write the compact CPU proxy asset plus a JSON manifest.

    Layout (little-endian):
        header 64 bytes:
            char magic[8] = "JINPROXY"
            u32 version, u32 header_bytes
            u32 joint_count, u32 vertex_count, u32 index_count, u32 part_count
            u32 flags (1: u16 indices, 2: normals present, 4: headless body)
            u32 lod_numeric, u32 index_bytes, u32 reserved (16 zero bytes follow)
        joints[joint_count] 128 bytes each:
            i32 parent, i32 pad[3]
            f32 rest_t[3], f32 pad
            f32 rest_q[4]
            f32 rest_s[3], f32 pad
            f32 inverse_bind[16]  (row-major, DirectXMath row-vector convention:
                                   translation in row 3, v' = v * M)
        parts[part_count] 16 bytes each:
            u32 first_index, u32 index_count, u32 skin, u32 name_hash
        vertices[vertex_count] 48 bytes each:
            f32 pos[3], f32 normal[3], u16 joints[4], f32 weights[4]
        indices[index_count] u16 or u32
    """
    directory = os.path.dirname(os.path.abspath(path_stem))
    os.makedirs(directory, exist_ok=True)
    bin_path = path_stem + ".bin"
    json_path = path_stem + ".json"

    index_u16 = mesh.vertex_count < 65535
    idx = mesh.indices.astype(np.uint16 if index_u16 else np.uint32)
    index_bytes = idx.itemsize
    headless = all(p.skin != 13 for p in mesh.parts)
    flags = (1 if index_u16 else 0) | 2 | (4 if headless else 0)

    with open(bin_path, "wb") as f:
        header = bytearray(HEADER_SIZE)
        header[0:8] = MAGIC
        struct.pack_into("<IIIIIIIIII", header, 8,
                         VERSION, HEADER_SIZE, skel.bone_count,
                         mesh.vertex_count, int(mesh.indices.size),
                         len(mesh.parts), flags, int(mesh.lod), index_bytes, 0)
        f.write(header)

        for k in range(skel.bone_count):
            f.write(struct.pack("<iiii", int(skel.parent[k]), 0, 0, 0))
            f.write(struct.pack("<fff", *[float(x) for x in skel.rest_t[k]]))
            f.write(struct.pack("<f", 0.0))
            f.write(struct.pack("<ffff", *[float(x) for x in skel.rest_q[k]]))
            f.write(struct.pack("<fff", *[float(x) for x in skel.rest_s[k]]))
            f.write(struct.pack("<f", 0.0))
            # Store DirectXMath row-vector matrices: translation in row 3.
            f.write(struct.pack("<16f", *[float(x) for x in skel.ibm[k].T.reshape(-1)]))

        for p in mesh.parts:
            name_hash = int(hashlib.sha1(p.name.encode("utf-8")).hexdigest()[:8], 16)
            f.write(struct.pack("<IIII", p.first_index, p.index_count, p.skin, name_hash))

        for i in range(mesh.vertex_count):
            f.write(struct.pack("<ffffff", *[float(x) for x in mesh.positions[i]],
                                *[float(x) for x in mesh.normals[i]]))
            f.write(struct.pack("<4H", *[int(x) for x in mesh.joints[i]]))
            f.write(struct.pack("<4f", *[float(x) for x in mesh.weights[i]]))
        f.write(idx.tobytes(order="C"))

    with open(bin_path, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()

    manifest = {
        "format": "JINPROXY",
        "version": VERSION,
        "source_glb": os.path.basename(metrics.get("source_glb", "")),
        "lod": mesh.lod,
        "headless": headless,
        "joint_count": skel.bone_count,
        "vertex_count": mesh.vertex_count,
        "triangle_count": mesh.triangle_count,
        "index_count": int(mesh.indices.size),
        "index_bytes": index_bytes,
        "part_count": len(mesh.parts),
        "vertex_bytes": VERTEX_BYTES,
        "bone_bytes": BONE_BYTES,
        "matrix_convention": "row-vector (DirectXMath), translation row 3, v' = v * M",
        "binary_bytes": os.path.getsize(bin_path),
        "sha256": sha,
        "bone_map": skel.bone_map_json(),
        "rest_lengths_cm": {
            "left_upper_arm": float(np.linalg.norm(
                skel.rest_world[505, :3, 3] - skel.rest_world[499, :3, 3])),
            "left_forearm": float(np.linalg.norm(
                skel.rest_world[513, :3, 3] - skel.rest_world[505, :3, 3])),
            "right_upper_arm": float(np.linalg.norm(
                skel.rest_world[553, :3, 3] - skel.rest_world[546, :3, 3])),
            "right_forearm": float(np.linalg.norm(
                skel.rest_world[561, :3, 3] - skel.rest_world[553, :3, 3])),
        },
        "rest_bind_error_cm": metrics.get("skeleton", {}).get("rest_bind_error_cm"),
        "parts": mesh_summary(mesh)["parts"],
    }
    with open(json_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
    return {
        "bin": bin_path, "json": json_path, "bytes": os.path.getsize(bin_path),
        "sha256": sha, "index_u16": index_u16,
    }


def verify_runtime(path_stem: str, skel: Skeleton, mesh: ProxyMesh) -> dict:
    """Read the compact asset back and check counts/fields/file size."""
    bin_path = path_stem + ".bin"
    with open(bin_path, "rb") as f:
        data = f.read()
    if len(data) < HEADER_SIZE:
        raise ValueError("runtime asset shorter than header")
    magic = data[0:8]
    if magic != MAGIC:
        raise ValueError(f"bad magic {magic!r}")
    (version, header_bytes, joint_count, vertex_count, index_count,
     part_count, flags, lod, index_bytes, reserved) = struct.unpack_from(
        "<IIIIIIIIII", data, 8)
    if version != VERSION:
        raise ValueError(f"version {version} != {VERSION}")
    if header_bytes != HEADER_SIZE:
        raise ValueError(f"header_bytes {header_bytes} != {HEADER_SIZE}")
    if joint_count != skel.bone_count:
        raise ValueError(f"joint_count {joint_count} != {skel.bone_count}")
    if vertex_count != mesh.vertex_count or index_count != int(mesh.indices.size):
        raise ValueError("vertex/index count mismatch")
    if part_count != len(mesh.parts):
        raise ValueError("part count mismatch")
    expected = (HEADER_SIZE + joint_count * BONE_BYTES + part_count * PART_BYTES
                + vertex_count * VERTEX_BYTES + index_count * index_bytes)
    if len(data) != expected:
        raise ValueError(f"file size {len(data)} != expected {expected}")
    parent0 = struct.unpack_from("<i", data, HEADER_SIZE)[0]
    ibm0_offset = HEADER_SIZE + 16 + 16 + 16 + 16
    ibm0_row = np.array(struct.unpack_from("<16f", data, ibm0_offset),
                        dtype=np.float64).reshape(4, 4)
    ibm_err = float(np.abs(ibm0_row.T - skel.ibm[0]).max())
    # Row-vector composition: worldRow = localRow * parentRow, and
    # skinRow = ibmRow * worldRow (the transpose of world * ibm).
    # At rest this must be identity.
    skin0_row = ibm0_row @ skel.rest_world[0].T
    skin0_identity_err = float(np.abs(skin0_row - np.eye(4)).max())

    # Stronger check on a non-root joint: read its IBM from the binary, build
    # a deliberately posed world matrix, and compare the row-vector result with
    # the column-vector reference. This catches a swapped multiply order, which
    # the rest identity check cannot (world and IBM nearly commute at rest).
    test_joint = 505
    ibm_test_offset = HEADER_SIZE + test_joint * BONE_BYTES + 64
    ibm_test_row = np.array(struct.unpack_from("<16f", data, ibm_test_offset),
                            dtype=np.float64).reshape(4, 4)
    ibm_test_err = float(np.abs(ibm_test_row.T - skel.ibm[test_joint]).max())
    test = np.eye(4)
    test[:3, :3] = qmat_np(qaxis_np((0.0, 0.0, 1.0), math.radians(30.0)))
    test[:3, 3] = (10.0, 20.0, 30.0)
    world_test_col = test @ skel.rest_world[test_joint]
    expected_col = world_test_col @ skel.ibm[test_joint]
    got_row = ibm_test_row @ world_test_col.T
    skin_order_err = float(np.abs(got_row.T - expected_col).max())

    # Composition check: rebuild the left arm chain from the binary's local TRS
    # using row-vector order (localRow * parentRow) and compare with the GLB
    # rest world matrix. This catches a swapped local/parent multiply.
    chain = [0, 3, 4, 5, 7, 10, 498, 499, 505]
    chain_world: Dict[int, np.ndarray] = {}
    for k in chain:
        off = HEADER_SIZE + k * BONE_BYTES
        parent_k = struct.unpack_from("<i", data, off)[0]
        t = np.array(struct.unpack_from("<fff", data, off + 16), dtype=np.float64)
        q = np.array(struct.unpack_from("<ffff", data, off + 32), dtype=np.float64)
        s = np.array(struct.unpack_from("<fff", data, off + 48), dtype=np.float64)
        local = np.eye(4)
        local[:3, :3] = qmat_np(q) @ np.diag(s)
        local[:3, 3] = t
        local_row = local.T
        chain_world[k] = (local_row if parent_k < 0
                          else local_row @ chain_world[parent_k])
    compose_order_err = float(np.abs(chain_world[505] - skel.rest_world[505].T).max())
    v0_offset = HEADER_SIZE + joint_count * BONE_BYTES + part_count * PART_BYTES
    v0 = struct.unpack_from("<6f", data, v0_offset)
    pos_err = float(np.linalg.norm(np.array(v0[:3]) - mesh.positions[0]))
    return {
        "version": version,
        "joint_count": joint_count,
        "vertex_count": vertex_count,
        "index_count": index_count,
        "part_count": part_count,
        "flags": flags,
        "lod": lod,
        "index_bytes": index_bytes,
        "bytes": len(data),
        "parent_of_joint0": parent0,
        "ibm0_roundtrip_error": ibm_err,
        "skin_matrix0_identity_error": skin0_identity_err,
        "ibm505_roundtrip_error": ibm_test_err,
        "posed_skin_order_error": skin_order_err,
        "compose_order_error": compose_order_err,
        "vertex0_position_error_cm": pos_err,
        "verified": bool(ibm_err < 1e-4 and pos_err < 1e-4
                         and skin0_identity_err < 1e-4
                         and ibm_test_err < 1e-4 and skin_order_err < 1e-4
                         and compose_order_err < 1e-4),
    }


# ---------------------------------------------------------------------------
# OBJ export, reporting and CLI.
# ---------------------------------------------------------------------------

def export_obj(path: str, mesh: ProxyMesh, positions: np.ndarray,
               normals: Optional[np.ndarray] = None, comment: str = "") -> None:
    os.makedirs(os.path.dirname(os.path.abspath(path)) or ".", exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"# skinned_proxy.py {comment}\n")
        f.write("# body space: +X forward, +Y left, +Z up, centimetres\n")
        for p in positions:
            f.write(f"v {p[0]:.5f} {p[1]:.5f} {p[2]:.5f}\n")
        if normals is not None:
            for n in normals:
                f.write(f"vn {n[0]:.5f} {n[1]:.5f} {n[2]:.5f}\n")
        for t in mesh.indices.reshape(-1, 3):
            if normals is not None:
                f.write(f"f {t[0]+1}//{t[0]+1} {t[1]+1}//{t[1]+1} {t[2]+1}//{t[2]+1}\n")
            else:
                f.write(f"f {t[0]+1} {t[1]+1} {t[2]+1}\n")


def print_metrics(report: dict) -> None:
    print("\n== validation ==")
    print(f"source: {report['source_glb']}")
    print(f"mesh: LOD{report['mesh']['lod']} parts={len(report['mesh']['parts'])} "
          f"verts={report['mesh']['vertices']} tris={report['mesh']['triangles']} "
          f"joints_used={report['mesh']['joints_used']}")
    print(f"canonical skeleton: {report['skeleton']['joint_count']} joints, "
          f"rest/bind max err={report['skeleton']['rest_bind_error_cm']:.6f} cm")
    rs = report["rest_skin"]
    print(f"rest skin: max={rs['max_cm']:.6f} cm mean={rs['mean_cm']:.6f} cm "
          f"p99={rs['p99_cm']:.6f} cm nan={rs['nan']}")
    for case in report["cases"]:
        print(f"\n-- pose {case['case']} (spine yaw {case['yaw_deg']:.1f} deg) --")
        print(f"   head forward error: {case['head_forward_error_deg']:.3f} deg")
        for arm in case["arms"]:
            print(
                f"   {arm['side']:5s} reach={arm['reach_distance_cm']:5.2f} cm "
                f"elbow={arm['elbow_bend_deg']:5.1f} deg clamp={arm['clamp_cm']:.2f} cm "
                f"hand_err={arm['hand_error_cm']:.4f} cm "
                f"axis_err={max(arm['upper_axis_error_deg'], arm['forearm_axis_error_deg']):.3f} deg "
                f"drift=({arm['length_drift_l1_pct']:.4f},{arm['length_drift_l2_pct']:.4f})%"
            )
        s = case["skin"]
        print(f"   skin: disp max={s['displacement']['max_cm']:.2f} cm "
              f"p99={s['displacement']['p99_cm']:.2f} cm "
              f"area_ratio min/p01/p99/max="
              f"{s['area_ratio_min']:.3f}/{s['area_ratio_p01']:.3f}/"
              f"{s['area_ratio_p99']:.3f}/{s['area_ratio_max']:.3f}")
        print(f"         untouched lower body max={s['untouched_lower_body_max_cm']:.6f} cm "
              f"seam_gap max={s['seam_gap']['max_cm']:.4f} cm "
              f"(pairs {s['seam_gap']['pairs']}) "
              f"degenerate={s['degenerate_triangles']} nan={s['nan_positions']}")
    t = report["timing"]
    print(f"\ntiming (Python, {t['repetitions']} reps): "
          f"compose+head+spine={t['compose_head_spine_ms']:.2f} ms "
          f"ik={t['ik_ms']:.2f} ms skin+normals={t['skin_ms']:.2f} ms "
          f"total={t['total_ms']:.2f} ms")


def self_test(report: dict) -> List[str]:
    failures = []
    if report["rest_skin"]["max_cm"] > 0.01:
        failures.append(f"rest skin error {report['rest_skin']['max_cm']:.6f} > 0.01 cm")
    if report["rest_skin"]["nan"]:
        failures.append("rest skin produced NaN")
    for case in report["cases"]:
        if case["head_forward_error_deg"] > 0.5:
            failures.append(f"{case['case']}: head error "
                            f"{case['head_forward_error_deg']:.3f} deg")
        for arm in case["arms"]:
            if case["case"] == "crush":
                if arm["clamp_cm"] <= 0.0:
                    failures.append(f"{case['case']}/{arm['side']}: expected a reach clamp")
            elif arm["hand_error_cm"] > 0.05:
                failures.append(f"{case['case']}/{arm['side']}: hand error "
                                f"{arm['hand_error_cm']:.4f} cm")
            if max(arm["upper_axis_error_deg"], arm["forearm_axis_error_deg"]) > 0.5:
                failures.append(f"{case['case']}/{arm['side']}: axis error")
            if max(arm["length_drift_l1_pct"], arm["length_drift_l2_pct"]) > 0.1:
                failures.append(f"{case['case']}/{arm['side']}: length drift")
            if arm["clamp_cm"] < -1e-9:
                failures.append(f"{case['case']}/{arm['side']}: negative clamp")
            if arm["reach_error_cm"] > 0.01:
                failures.append(f"{case['case']}/{arm['side']}: clamped target "
                                f"error {arm['reach_error_cm']:.4f} cm")
        s = case["skin"]
        if s["nan_positions"] or s["nan_normals"]:
            failures.append(f"{case['case']}: NaN in skinning")
        if s["untouched_lower_body_max_cm"] > 1e-3:
            failures.append(f"{case['case']}: lower body moved "
                            f"{s['untouched_lower_body_max_cm']:.6f} cm")
        if s["degenerate_triangles"]:
            failures.append(f"{case['case']}: degenerate triangles")
        if not (0.2 <= s["area_ratio_p01"] and s["area_ratio_p99"] <= 5.0):
            failures.append(f"{case['case']}: area ratio out of range "
                            f"(p01 {s['area_ratio_p01']:.3f}, "
                            f"p99 {s['area_ratio_p99']:.3f})")
        if s["seam_gap"]["max_cm"] > 0.5:
            failures.append(f"{case['case']}: seam gap "
                            f"{s['seam_gap']['max_cm']:.3f} cm")
    return failures


def parse_parts(text: str) -> List[int]:
    if text in PART_ALIASES:
        return PART_ALIASES[text]
    out: List[int] = []
    for token in text.split(","):
        token = token.strip()
        if not token:
            continue
        if token in PART_ALIASES:
            out.extend(PART_ALIASES[token])
        elif token.isdigit():
            out.append(int(token))
        else:
            raise argparse.ArgumentTypeError(
                f"unknown part {token!r}; use one of {sorted(PART_ALIASES)} or a skin id"
            )
    return sorted(set(out))


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--glb", default=DEFAULT_GLB)
    parser.add_argument("--lod", default="2310", choices=LOD_ORDER)
    parser.add_argument("--part", default="body", type=parse_parts,
                        help="body|all|head|arms|legs|torso|left_arm|right_arm|skin ids")
    parser.add_argument("--case", default="neutral", choices=sorted(TARGET_CASES))
    parser.add_argument("--all-cases", action="store_true")
    parser.add_argument("--spine-yaw", type=float, default=20.0)
    parser.add_argument("--head-yaw", type=float, default=25.0)
    parser.add_argument("--head-pitch", type=float, default=8.0)
    parser.add_argument("--head-roll", type=float, default=3.0)
    parser.add_argument("--json", help="write the metrics report as JSON")
    parser.add_argument("--export-obj", help="write the posed mesh as OBJ")
    parser.add_argument("--export-runtime", help="write proxy_body.bin + manifest")
    parser.add_argument("--self-test", action="store_true",
                        help="fail on metric regressions")
    parser.add_argument("--list", action="store_true", help="list skins/LOD groups")
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args(argv)

    glb = Glb.load(args.glb)
    if args.list:
        refs = _mesh_refs_by_skin(glb)
        print("skins / parts:")
        for skin_index in range(len(glb.json.get("skins", []))):
            names = sorted({glb.json["meshes"][m].get("name", "")
                            for _, m, _ in refs.get(skin_index, [])})
            lods = sorted({_lod_of_mesh_name(n) for n in names})
            print(f"  skin {skin_index:2d} {PART_NAMES.get(skin_index, '?'):18s} "
                  f"meshes={len(names)} lods={lods}")
        return 0

    skel = Skeleton.from_glb(glb)
    mesh = load_proxy_mesh(glb, args.lod, args.part, verbose=not args.quiet)

    report: dict = {
        "source_glb": args.glb,
        "skeleton": {
            "joint_count": skel.bone_count,
            "rest_bind_error_cm": skel.rest_bind_error_cm,
            "rest_bind_error_rot": skel.rest_bind_error_rot,
            "bone_map": skel.bone_map_json(),
        },
        "mesh": mesh_summary(mesh),
        "rest_skin": rest_skin_metrics(skel, mesh),
        "cases": [],
        "timing": time_frame(skel, mesh, repetitions=5),
    }

    cases = ["neutral", "reach", "fold", "crush"] if args.all_cases else [args.case]
    for case in cases:
        result = run_case(skel, mesh, case, args.spine_yaw,
                          args.head_yaw, args.head_pitch, args.head_roll)
        posed = result.pop("_posed")
        posed_normals = result.pop("_posed_normals")
        result.pop("_M", None)
        report["cases"].append(result)
        if args.export_obj:
            path = args.export_obj
            if len(cases) > 1:
                root, ext = os.path.splitext(path)
                path = f"{root}_{case}{ext}"
            export_obj(path, mesh, posed, posed_normals, comment=f"case={case}")
            if not args.quiet:
                print(f"wrote {path}")

    if args.export_runtime:
        info = export_runtime(args.export_runtime, skel, mesh, report)
        info["readback"] = verify_runtime(args.export_runtime, skel, mesh)
        report["runtime_export"] = info
        if not args.quiet:
            print(f"runtime: {info['bin']} ({info['bytes']} bytes, "
                  f"sha256 {info['sha256'][:16]}...)")
            print(f"manifest: {info['json']}")
            print(f"readback: {info['readback']}")

    print_metrics(report)

    failures = self_test(report)
    report["self_test"] = {"passed": not failures, "failures": failures}
    if failures:
        print("\nSELF-TEST FAILED:")
        for failure in failures:
            print(f"  - {failure}")
    else:
        print("\nSELF-TEST PASSED")

    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=2)
        if not args.quiet:
            print(f"wrote {args.json}")

    return 1 if (args.self_test and failures) else 0


if __name__ == "__main__":
    raise SystemExit(main())
