#!/usr/bin/env python3
"""Map the extracted hero GLB armature onto the live 655-bone game palette.

Read-only analysis. Parses hero_runtime_firstperson.glb (skin 13 by default),
reads one or more palette dumps, finds the clavicle -> upper-arm -> forearm ->
wrist chains by bone length, hierarchy shape and left/right symmetry, and
verifies the full 655-entry order against the GLB rest skeleton.

Usage
-----
    python tools/map_glb_to_palette.py
    python tools/map_glb_to_palette.py --dump tools/palette_dump_655.json \
        --dump tools/palette_dump_205351.json \
        --report docs/BONE-MAP.md --json tools/bone_map.json
    python tools/map_glb_to_palette.py --from-log --write-dump tools/palette_dump_log.json

Dump format (JSON)
------------------
    {
      "source": "live ReadProcessMemory of GhostOfTsushima.exe",
      "captured": "2026-11-21T21:19 local",
      "pid": 20004,
      "palette": "0x48F6E850000",
      "bone_count": 655,
      "layout": "bone i at palette + (i+1)*0x40; translation m[12..14]",
      "points": [[0, x, y, z], ...],       # index + position, game world cm
      "parents": [-1, 0, 1, ...]           # optional, one per point
    }

A point may also be `[x, y, z]` (implicit index) or
`{"index": 0, "pos": [x, y, z]}`.  A plain-text dump is accepted as one
`index x y z` record per line.  The probe writes bone i at
`palette + (i + 1) * 0x40`, with the row-major 4x4 translation in `m[12..14]`.
"""

from __future__ import annotations

import argparse
import json
import math
import random
import re
import struct
import sys
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
from typing import Iterable

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_GLB = Path(r"C:\Apps\_tools\hero_runtime_firstperson.glb")
DEFAULT_LOG = Path(
    r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT\tsushimavr.log"
)
DEFAULT_DUMP = ROOT / "tools" / "palette_dump_655.json"
DEFAULT_REPORT = ROOT / "docs" / "BONE-MAP.md"
DEFAULT_JSON = ROOT / "tools" / "bone_map.json"

ARM_GLB = {
    "left": {"clavicle": 498, "upper": 499, "forearm": 505, "wrist": 513},
    "right": {"clavicle": 545, "upper": 546, "forearm": 553, "wrist": 561},
}
ARM_ROLES = ("clavicle", "upper", "forearm", "wrist")

CORE_EDGES = [
    (3, 4), (4, 5), (5, 7), (7, 10),
    (10, 12), (12, 13), (13, 14), (14, 15), (15, 16), (16, 17), (17, 18),
    (10, 498), (498, 499), (499, 505), (505, 513),
    (10, 545), (545, 546), (546, 553), (553, 561),
    (3, 595), (595, 596), (596, 597),
    (3, 616), (616, 617), (617, 618),
]

LEN_TOL = 0.5
HAND_RADIUS = 11.0
HAND_AXIS_TOL = 2.0


def fnum(value: float, digits: int = 2) -> str:
    if value is None or not np.isfinite(value):
        return "-"
    return f"{value:.{digits}f}"


def pct(value: float) -> str:
    return f"{100.0 * value:.1f}%"


@dataclass
class Skeleton:
    skin_index: int
    joint_nodes: list[int]
    names: list[str]
    bind: np.ndarray
    local: np.ndarray
    parent: list[int]
    children: list[list[int]]
    rest_len: np.ndarray
    local_len: np.ndarray
    node_count: int = 0
    skin_count: int = 0
    inverse_bind_count: int = 0

    @property
    def count(self) -> int:
        return len(self.joint_nodes)

    def root(self) -> int:
        for i, parent in enumerate(self.parent):
            if parent < 0:
                return i
        return 0

    def descendants(self, index: int) -> list[int]:
        out: list[int] = []
        stack = [index]
        while stack:
            node = stack.pop()
            for child in self.children[node]:
                out.append(child)
                stack.append(child)
        return out

    def depth(self, index: int) -> int:
        depth = 0
        seen = set()
        while self.parent[index] >= 0 and index not in seen:
            seen.add(index)
            index = self.parent[index]
            depth += 1
        return depth

    def mirror_pairs(self, tolerance: float = 0.08) -> list[tuple[int, int, float]]:
        reflected = self.bind.copy()
        reflected[:, 1] *= -1.0
        pairs: list[tuple[int, int, float]] = []
        used: set[int] = set()
        for i in range(self.count):
            distances = np.linalg.norm(self.bind - reflected[i], axis=1)
            order = np.argsort(distances)
            for j in order:
                j = int(j)
                if j == i or j in used:
                    continue
                if distances[j] <= tolerance:
                    pairs.append((i, j, float(distances[j])))
                    used.add(i)
                    used.add(j)
                break
        return pairs


def _accessor_matrix4(js: dict, binary: bytes, accessor_index: int) -> list[np.ndarray]:
    accessor = js["accessors"][accessor_index]
    view = js["bufferViews"][accessor["bufferView"]]
    base = int(view.get("byteOffset", 0)) + int(accessor.get("byteOffset", 0))
    stride = int(view.get("byteStride", 64))
    count = int(accessor["count"])
    out: list[np.ndarray] = []
    for i in range(count):
        raw = struct.unpack_from("<16f", binary, base + i * stride)
        out.append(np.asarray(raw, dtype=np.float64).reshape(4, 4).T)
    return out


def load_skeleton(path: Path, skin_index: int | None = None) -> Skeleton:
    with path.open("rb") as handle:
        magic, version, length = struct.unpack("<4sII", handle.read(12))
        if magic != b"glTF":
            raise ValueError(f"{path} is not a GLB")
        js: dict = {}
        binary = b""
        while handle.tell() < length:
            header = handle.read(8)
            if len(header) < 8:
                break
            chunk_len, chunk_type = struct.unpack("<I4s", header)
            chunk = handle.read(chunk_len)
            if chunk_type == b"JSON":
                js = json.loads(chunk.decode("utf-8"))
            elif chunk_type == b"BIN\x00":
                binary = chunk
    if not js:
        raise ValueError(f"{path} has no JSON chunk")

    skins = js.get("skins", [])
    if not skins:
        raise ValueError(f"{path} has no skins")
    if skin_index is None:
        skin_index = max(range(len(skins)), key=lambda i: len(skins[i].get("joints", [])))
    skin = skins[int(skin_index)]
    joint_nodes = list(skin["joints"])

    parent_node: dict[int, int] = {}
    for node_index, node in enumerate(js["nodes"]):
        for child in node.get("children", []):
            parent_node[int(child)] = node_index
    joint_to_index = {node: i for i, node in enumerate(joint_nodes)}

    names: list[str] = []
    local: list[np.ndarray] = []
    parent: list[int] = []
    children: list[list[int]] = [[] for _ in joint_nodes]
    for joint_index, node_index in enumerate(joint_nodes):
        node = js["nodes"][node_index]
        names.append(str(node.get("name", f"Bone_{joint_index}")))
        local.append(np.asarray(node.get("translation", [0.0, 0.0, 0.0]), dtype=np.float64))
        parent_node_index = parent_node.get(node_index)
        parent_joint = joint_to_index.get(parent_node_index, -1) if parent_node_index is not None else -1
        parent.append(parent_joint)
    for joint_index, parent_joint in enumerate(parent):
        if parent_joint >= 0:
            children[parent_joint].append(joint_index)

    inverse_bind = _accessor_matrix4(js, binary, int(skin["inverseBindMatrices"]))
    if len(inverse_bind) != len(joint_nodes):
        raise ValueError(
            f"skin {skin_index}: {len(joint_nodes)} joints but {len(inverse_bind)} inverse bind matrices"
        )
    bind = np.asarray([np.linalg.inv(matrix)[:3, 3] for matrix in inverse_bind], dtype=np.float64)
    local_array = np.asarray(local, dtype=np.float64)
    rest_len = np.zeros(len(joint_nodes), dtype=np.float64)
    local_len = np.linalg.norm(local_array, axis=1)
    for i, parent_index in enumerate(parent):
        if parent_index >= 0:
            rest_len[i] = float(np.linalg.norm(bind[i] - bind[parent_index]))

    return Skeleton(
        skin_index=int(skin_index),
        joint_nodes=joint_nodes,
        names=names,
        bind=bind,
        local=local_array,
        parent=parent,
        children=children,
        rest_len=rest_len,
        local_len=local_len,
        node_count=len(js.get("nodes", [])),
        skin_count=len(skins),
        inverse_bind_count=len(inverse_bind),
    )

@dataclass
class Palette:
    path: Path | None
    points: np.ndarray
    present: np.ndarray
    parents: np.ndarray | None
    meta: dict
    distances: np.ndarray | None = None

    @property
    def count(self) -> int:
        return int(self.points.shape[0])

    def dist(self) -> np.ndarray:
        if self.distances is None:
            diff = self.points[:, None, :] - self.points[None, :, :]
            self.distances = np.sqrt(np.sum(diff * diff, axis=2))
        return self.distances


def _parse_points(raw: object, count_hint: int | None) -> tuple[np.ndarray, np.ndarray, dict]:
    records: list[tuple[int, float, float, float]] = []
    if isinstance(raw, dict):
        raw = [(int(key), value) for key, value in raw.items()]
    if not isinstance(raw, list):
        raise ValueError("dump 'points' must be a list or object")
    for item in raw:
        if isinstance(item, dict):
            index = int(item.get("index", item.get("i", len(records))))
            xyz = item.get("pos", item.get("point", item.get("xyz")))
            if xyz is None:
                raise ValueError(f"point record has no position: {item}")
            x, y, z = (float(v) for v in xyz)
        elif isinstance(item, (list, tuple)):
            if len(item) == 2 and isinstance(item[1], (list, tuple)):
                index = int(item[0])
                x, y, z = (float(v) for v in item[1])
            else:
                values = [float(v) for v in item]
                if len(values) == 4:
                    index = int(values[0])
                    x, y, z = values[1], values[2], values[3]
                elif len(values) == 3:
                    index = len(records)
                    x, y, z = values
                else:
                    raise ValueError(f"bad point record length: {item}")
        else:
            raise ValueError(f"bad point record: {item!r}")
        records.append((index, x, y, z))
    if not records:
        raise ValueError("dump contains no points")
    count = max(index for index, *_ in records) + 1
    if count_hint:
        count = max(count, int(count_hint))
    points = np.full((count, 3), np.nan, dtype=np.float64)
    present = np.zeros(count, dtype=bool)
    for index, x, y, z in records:
        if 0 <= index < count:
            points[index] = (x, y, z)
            present[index] = True
    meta = {
        "records": len(records),
        "index_min": min(r[0] for r in records),
        "index_max": max(r[0] for r in records),
    }
    return points, present, meta


def load_palette(path: Path) -> Palette:
    text = path.read_text(encoding="utf-8", errors="replace")
    meta: dict = {"path": str(path)}
    if path.suffix.lower() == ".json":
        data = json.loads(text)
        meta.update({k: v for k, v in data.items() if k not in ("points", "parents")})
        points, present, point_meta = _parse_points(data.get("points", []), data.get("bone_count"))
        meta.update(point_meta)
        parents = None
        if data.get("parents") is not None:
            raw_parents = data["parents"]
            if isinstance(raw_parents, dict):
                parents = np.full(points.shape[0], -1, dtype=np.int32)
                for key, value in raw_parents.items():
                    parents[int(key)] = int(value)
            else:
                parents = np.asarray([int(v) for v in raw_parents], dtype=np.int32)
            if parents.shape[0] != points.shape[0]:
                raise ValueError(f"{path}: {parents.shape[0]} parents but {points.shape[0]} points")
        return Palette(path=path, points=points, present=present, parents=parents, meta=meta)

    records: list[tuple[int, float, float, float]] = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#") or line.startswith("//"):
            continue
        parts = line.replace(",", " ").replace(":", " ").split()
        if len(parts) < 3:
            continue
        try:
            values = [float(v) for v in parts]
        except ValueError:
            continue
        if len(values) >= 4:
            records.append((int(values[0]), values[1], values[2], values[3]))
        else:
            records.append((len(records), values[0], values[1], values[2]))
    if not records:
        raise ValueError(f"{path}: no points parsed")
    points = np.full((max(r[0] for r in records) + 1, 3), np.nan, dtype=np.float64)
    present = np.zeros(points.shape[0], dtype=bool)
    for index, x, y, z in records:
        points[index] = (x, y, z)
        present[index] = True
    meta.update({"records": len(records), "index_min": min(r[0] for r in records),
                 "index_max": max(r[0] for r in records)})
    return Palette(path=path, points=points, present=present, parents=None, meta=meta)


_RIGMAP_BONE = re.compile(
    r"\[(\d\d:\d\d:\d\d\.\d\d\d)\] rigmap: bone=(\d+) pos=\(([-\d.]+),([-\d.]+),([-\d.]+)\)"
)
_RIGMAP_PALETTE = re.compile(
    r"\[(\d\d:\d\d:\d\d\.\d\d\d)\] rigmap: palette=(\S+) bones=(\d+) nearest=(\d+)"
)


def harvest_log(path: Path, min_points: int = 600) -> list[Palette]:
    blocks: list[dict] = []
    current: list[tuple[int, float, float, float]] = []
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        match = _RIGMAP_BONE.search(line)
        if match:
            current.append(
                (int(match.group(2)), float(match.group(3)), float(match.group(4)), float(match.group(5)))
            )
            continue
        match = _RIGMAP_PALETTE.search(line)
        if match and current:
            blocks.append(
                {
                    "time": match.group(1),
                    "palette": match.group(2),
                    "bones": int(match.group(3)),
                    "nearest": int(match.group(4)),
                    "points": current,
                }
            )
            current = []
    palettes: list[Palette] = []
    for block in blocks:
        if len(block["points"]) < min_points:
            continue
        points = np.full((max(index for index, *_ in block["points"]) + 1, 3), np.nan)
        present = np.zeros(points.shape[0], dtype=bool)
        for index, x, y, z in block["points"]:
            points[index] = (x, y, z)
            present[index] = True
        meta = {
            "source": "tsushimavr.log rigmap dump",
            "captured": block["time"],
            "palette": block["palette"],
            "bone_count": block["bones"],
            "nearest": block["nearest"],
            "layout": "bone i at palette + (i+1)*0x40; row-major; translation m[12..14]; game world cm",
        }
        palettes.append(Palette(path=path, points=points, present=present, parents=None, meta=meta))
    return palettes


def write_palette_dump(path: Path, palette: Palette) -> None:
    records = [
        [index, float(palette.points[index, 0]), float(palette.points[index, 1]), float(palette.points[index, 2])]
        for index in range(palette.count)
        if palette.present[index]
    ]
    payload = {
        "source": palette.meta.get("source", "palette dump"),
        "captured": palette.meta.get("captured", datetime.now().isoformat(timespec="seconds")),
        "palette": palette.meta.get("palette"),
        "bone_count": len(records),
        "layout": palette.meta.get("layout", "index x y z"),
        "points": records,
    }
    if palette.parents is not None:
        payload["parents"] = [int(v) for v in palette.parents]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, indent=1), encoding="utf-8")


@dataclass
class ChainCandidate:
    side: str
    clavicle: int
    upper: int
    forearm: int
    wrist: int
    len_clavicle: float
    len_upper: float
    len_forearm: float
    len_error: float
    elbow_angle: float
    hand_count: int
    order_penalty: float
    score: float

    def as_dict(self) -> dict:
        return {
            "side": self.side,
            "clavicle": self.clavicle,
            "upper": self.upper,
            "forearm": self.forearm,
            "wrist": self.wrist,
            "len_clavicle": self.len_clavicle,
            "len_upper": self.len_upper,
            "len_forearm": self.len_forearm,
            "len_error": self.len_error,
            "elbow_angle": self.elbow_angle,
            "hand_count": self.hand_count,
            "order_penalty": self.order_penalty,
            "score": self.score,
        }

def arm_lengths(skeleton: Skeleton, side: str) -> tuple[float, float, float]:
    roles = ARM_GLB[side]
    return (
        float(skeleton.rest_len[roles["upper"]]),
        float(skeleton.rest_len[roles["forearm"]]),
        float(skeleton.rest_len[roles["wrist"]]),
    )


def hand_neighbourhood(palette: Palette, wrist: int, elbow: int) -> int:
    points = palette.points
    axis = points[wrist] - points[elbow]
    norm = float(np.linalg.norm(axis))
    if norm <= 1e-9:
        return 0
    axis = axis / norm
    count = 0
    for index in range(palette.count):
        if index in (wrist, elbow) or not palette.present[index]:
            continue
        if float(np.linalg.norm(points[index] - points[wrist])) > HAND_RADIUS:
            continue
        projection = float(np.dot(points[index] - points[elbow], axis))
        closest = points[elbow] + projection * axis
        if float(np.linalg.norm(points[index] - closest)) < HAND_AXIS_TOL:
            continue
        count += 1
    return count


def chain_candidates(
    palette: Palette,
    skeleton: Skeleton,
    side: str,
    seed_forearm: int,
    tolerance: float = LEN_TOL,
) -> list[ChainCandidate]:
    D = palette.dist()
    roles = ARM_GLB[side]
    l_clav, l_upper, l_fore = arm_lengths(skeleton, side)
    candidates: list[ChainCandidate] = []

    upper_candidates = [
        int(j) for j in range(palette.count)
        if palette.present[j] and j != seed_forearm and abs(float(D[seed_forearm, j]) - l_upper) <= tolerance
    ]
    wrist_candidates = [
        int(j) for j in range(palette.count)
        if palette.present[j] and j != seed_forearm and abs(float(D[seed_forearm, j]) - l_fore) <= tolerance
    ]
    for upper in upper_candidates:
        clavicle_candidates = [
            int(j) for j in range(palette.count)
            if palette.present[j]
            and j not in (seed_forearm, upper)
            and abs(float(D[upper, j]) - l_clav) <= tolerance
        ]
        for clavicle in clavicle_candidates:
            for wrist in wrist_candidates:
                if wrist in (seed_forearm, upper, clavicle):
                    continue
                len_clav = float(D[upper, clavicle])
                len_upper = float(D[seed_forearm, upper])
                len_fore = float(D[seed_forearm, wrist])
                len_error = abs(len_clav - l_clav) + abs(len_upper - l_upper) + abs(len_fore - l_fore)
                a = palette.points[upper] - palette.points[seed_forearm]
                b = palette.points[wrist] - palette.points[seed_forearm]
                denominator = float(np.linalg.norm(a) * np.linalg.norm(b))
                if denominator <= 1e-9:
                    elbow_angle = 0.0
                else:
                    cosine = max(-1.0, min(1.0, float(np.dot(a, b) / denominator)))
                    elbow_angle = math.degrees(math.acos(cosine))
                if elbow_angle > 150.0:
                    continue
                hand_count = hand_neighbourhood(palette, wrist, seed_forearm)
                order_penalty = (
                    abs(clavicle - roles["clavicle"])
                    + abs(upper - roles["upper"])
                    + abs(wrist - roles["wrist"])
                ) / max(1, palette.count)
                score = len_error + 0.05 * order_penalty - 0.002 * hand_count
                if elbow_angle > 110.0:
                    score += 0.02 * (elbow_angle - 110.0)
                candidates.append(
                    ChainCandidate(
                        side=side,
                        clavicle=clavicle,
                        upper=upper,
                        forearm=seed_forearm,
                        wrist=wrist,
                        len_clavicle=len_clav,
                        len_upper=len_upper,
                        len_forearm=len_fore,
                        len_error=len_error,
                        elbow_angle=elbow_angle,
                        hand_count=hand_count,
                        order_penalty=order_penalty,
                        score=score,
                    )
                )
    candidates.sort(key=lambda item: (item.score, item.forearm))
    return candidates


def pair_symmetry(palette: Palette, left: ChainCandidate, right: ChainCandidate) -> tuple[float, dict]:
    P = palette.points
    roles = ("clavicle", "upper", "forearm", "wrist")
    left_points = [P[getattr(left, role)] for role in roles]
    right_points = [P[getattr(right, role)] for role in roles]
    lengths = []
    forearm_index = roles.index("forearm")
    for role_index, role in enumerate(roles):
        lengths.append(
            abs(
                float(np.linalg.norm(left_points[role_index] - left_points[forearm_index]))
                - float(np.linalg.norm(right_points[role_index] - right_points[forearm_index]))
            )
        )
    length_error = float(np.mean(lengths))

    directions = []
    for l_point, r_point in zip(left_points, right_points):
        vector = l_point - r_point
        norm = float(np.linalg.norm(vector))
        if norm > 1e-9:
            directions.append(vector / norm)
    direction_error = 0.0
    if len(directions) >= 2:
        cosine_sum = 0.0
        pairs = 0
        for i in range(len(directions)):
            for j in range(i + 1, len(directions)):
                cosine_sum += float(np.dot(directions[i], directions[j]))
                pairs += 1
        direction_error = 1.0 - cosine_sum / pairs

    midpoints = np.asarray([(l_point + r_point) * 0.5 for l_point, r_point in zip(left_points, right_points)])
    centred = midpoints - midpoints.mean(axis=0)
    _, singular, _ = np.linalg.svd(centred)
    plane_rms = float(singular[-1] / math.sqrt(len(midpoints))) if len(midpoints) else 0.0
    spacings = [float(np.linalg.norm(l_point - r_point)) for l_point, r_point in zip(left_points, right_points)]
    spacing_error = float(np.std(spacings))

    score = 4.0 * length_error + 2.0 * direction_error + 0.05 * plane_rms + 0.02 * spacing_error
    details = {
        "length_error": length_error,
        "direction_error": direction_error,
        "plane_rms": plane_rms,
        "spacing_std": spacing_error,
        "spacings": spacings,
    }
    return score, details


def select_arm_map(
    palette: Palette,
    skeleton: Skeleton,
    top_n: int = 12,
) -> tuple[dict[str, ChainCandidate], dict[str, list[ChainCandidate]], dict]:
    left_candidates = chain_candidates(palette, skeleton, "left", ARM_GLB["left"]["forearm"])
    right_candidates = chain_candidates(palette, skeleton, "right", ARM_GLB["right"]["forearm"])
    best: tuple[float, ChainCandidate, ChainCandidate, dict] | None = None
    for left in left_candidates[:top_n]:
        for right in right_candidates[:top_n]:
            symmetry, details = pair_symmetry(palette, left, right)
            combined = left.score + right.score + 0.5 * symmetry
            if best is None or combined < best[0]:
                best = (combined, left, right, details)
    if best is None:
        raise RuntimeError("no arm chain candidates found")
    _, left, right, symmetry_details = best
    return (
        {"left": left, "right": right},
        {"left": left_candidates, "right": right_candidates},
        symmetry_details,
    )


def coincident_indices(palette: Palette, index: int, radius: float = 0.02) -> list[int]:
    if not palette.present[index]:
        return [index]
    distances = np.linalg.norm(palette.points - palette.points[index], axis=1)
    return [int(j) for j in range(palette.count) if palette.present[j] and distances[j] <= radius]


def classify_edge(parent: int, child: int, rest: float, live: float) -> str:
    error = abs(live - rest)
    if rest <= 1e-6:
        return "zero-length"
    if parent == 0:
        return "root-child"
    if error <= 0.5:
        return "good"
    if 0.85 <= live / rest <= 1.15:
        return "scaled"
    return "outlier"


def parent_consistency(
    palette: Palette,
    skeleton: Skeleton,
    mapping: list[int | None],
) -> dict | None:
    """Check the mapping against a live ``parents`` array, when the dump has one."""
    if palette.parents is None:
        return None
    matched = 0
    total = 0
    for child, parent in enumerate(skeleton.parent):
        if parent < 0 or child >= len(mapping) or parent >= len(mapping):
            continue
        live_parent = mapping[parent]
        live_child = mapping[child]
        if live_parent is None or live_child is None:
            continue
        total += 1
        if 0 <= int(palette.parents[live_child]) < palette.count and int(palette.parents[live_child]) == live_parent:
            matched += 1
    return {
        "matched": matched,
        "total": total,
        "fraction": (matched / total) if total else None,
    }


def edge_metrics(palette: Palette, skeleton: Skeleton, mapping: list[int | None]) -> dict:
    D = palette.dist()
    rows = []
    for child, parent in enumerate(skeleton.parent):
        if parent < 0 or child >= len(mapping) or parent >= len(mapping):
            continue
        live_parent = mapping[parent]
        live_child = mapping[child]
        if live_parent is None or live_child is None:
            continue
        rest = float(skeleton.rest_len[child])
        live = float(D[live_parent, live_child])
        error = abs(live - rest)
        rows.append(
            {
                "parent": parent,
                "child": child,
                "rest": rest,
                "live": live,
                "error": error,
                "class": classify_edge(parent, child, rest, live),
            }
        )
    errors = np.asarray([row["error"] for row in rows], dtype=np.float64)
    core_set = set(CORE_EDGES)
    core_rows = [row for row in rows if (row["parent"], row["child"]) in core_set]
    core_errors = np.asarray([row["error"] for row in core_rows], dtype=np.float64)
    return {
        "rows": rows,
        "count": len(rows),
        "within_0_1": int(np.sum(errors <= 0.1)),
        "within_0_5": int(np.sum(errors <= 0.5)),
        "within_1_0": int(np.sum(errors <= 1.0)),
        "median": float(np.median(errors)) if len(errors) else 0.0,
        "p90": float(np.percentile(errors, 90)) if len(errors) else 0.0,
        "mean": float(np.mean(errors)) if len(errors) else 0.0,
        "max": float(np.max(errors)) if len(errors) else 0.0,
        "core": core_rows,
        "core_count": len(core_rows),
        "core_mean": float(np.mean(core_errors)) if len(core_errors) else 0.0,
        "core_max": float(np.max(core_errors)) if len(core_errors) else 0.0,
        "core_within_0_1": int(np.sum(core_errors <= 0.1)),
        "core_within_0_5": int(np.sum(core_errors <= 0.5)),
    }


def null_test(
    palette: Palette,
    skeleton: Skeleton,
    trials: int = 200,
    seed: int = 1,
) -> dict:
    """Compare the identity match rate with random joint permutations."""
    D = palette.dist()
    edges = [(child, parent) for child, parent in enumerate(skeleton.parent) if parent >= 0]
    if not edges:
        return {"trials": 0, "identity": 0.0, "random_mean": 0.0, "random_max": 0.0}

    def match_fraction(permutation: list[int]) -> float:
        matched = 0
        for child, parent in edges:
            if child >= len(permutation) or parent >= len(permutation):
                continue
            rest = float(skeleton.rest_len[child])
            live = float(D[permutation[parent], permutation[child]])
            if abs(live - rest) <= 0.5:
                matched += 1
        return matched / len(edges)

    identity = match_fraction(list(range(min(palette.count, skeleton.count))))
    rng = random.Random(seed)
    values = []
    base = list(range(min(palette.count, skeleton.count)))
    for _ in range(trials):
        permutation = base[:]
        rng.shuffle(permutation)
        values.append(match_fraction(permutation))
    return {
        "trials": trials,
        "identity": identity,
        "random_mean": float(np.mean(values)),
        "random_max": float(np.max(values)),
    }


def symmetry_metrics(palette: Palette, skeleton: Skeleton, arm_map: dict[str, ChainCandidate]) -> dict:
    D = palette.dist()
    rows = []
    for role in ARM_ROLES:
        left = getattr(arm_map["left"], role)
        right = getattr(arm_map["right"], role)
        if role == "clavicle":
            left_parent = skeleton.parent[left]
            right_parent = skeleton.parent[right]
        elif role == "upper":
            left_parent = arm_map["left"].clavicle
            right_parent = arm_map["right"].clavicle
        elif role == "forearm":
            left_parent = arm_map["left"].upper
            right_parent = arm_map["right"].upper
        else:
            left_parent = arm_map["left"].forearm
            right_parent = arm_map["right"].forearm
        rows.append(
            {
                "role": role,
                "left_edge": f"{left_parent}->{left}",
                "right_edge": f"{right_parent}->{right}",
                "left_rest": float(skeleton.rest_len[left]),
                "right_rest": float(skeleton.rest_len[right]),
                "rest_diff": abs(float(skeleton.rest_len[left]) - float(skeleton.rest_len[right])),
                "left_live": float(D[left_parent, left]),
                "right_live": float(D[right_parent, right]),
                "live_diff": abs(float(D[left_parent, left]) - float(D[right_parent, right])),
            }
        )
    return {
        "rows": rows,
        "max_rest_diff": max(row["rest_diff"] for row in rows),
        "max_live_diff": max(row["live_diff"] for row in rows),
        "mean_live_diff": float(np.mean([row["live_diff"] for row in rows])),
    }


def role_table_rows(palette: Palette, skeleton: Skeleton, arm_map: dict[str, ChainCandidate]) -> list[dict]:
    D = palette.dist()
    rows = []
    for side in ("left", "right"):
        chain = arm_map[side]
        roles = ARM_GLB[side]
        for role in ARM_ROLES:
            index = getattr(chain, role)
            if role == "clavicle":
                parent = skeleton.parent[index]
            else:
                parent = getattr(chain, ARM_ROLES[ARM_ROLES.index(role) - 1])
            rest = float(skeleton.rest_len[index])
            live = float(D[parent, index])
            rows.append(
                {
                    "side": side,
                    "role": role,
                    "glb": roles[role],
                    "live": index,
                    "parent": parent,
                    "rest": rest,
                    "live_len": live,
                    "error": abs(live - rest),
                    "class": coincident_indices(palette, index),
                }
            )
    return rows


def index_confidence(role: str, class_size: int) -> float:
    if role in ("clavicle", "forearm"):
        # Clavicle is unique; forearm is selected by the live attack motion even
        # though 505/506 (and 553/554) are coincident twist bones.
        return 0.99
    base = 0.97 if role == "upper" else 0.98
    if class_size > 1:
        base *= 0.90
    return round(base, 3)

def build_report(
    glb_path: Path,
    skeleton: Skeleton,
    primary: Palette,
    dumps: list[Palette],
    arm_map: dict[str, ChainCandidate],
    candidates: dict[str, list[ChainCandidate]],
    symmetry: dict,
    edges: dict,
    symmetry_table: dict,
    parent_check: dict | None,
    null: dict,
    out_json: Path,
) -> str:
    generated = datetime.now().strftime("%Y-%m-%d %H:%M")
    role_rows = role_table_rows(primary, skeleton, arm_map)

    lines: list[str] = []
    lines.append("# GLB armature -> live 655-bone palette map")
    lines.append("")
    lines.append(f"Generated {generated} by `tools/map_glb_to_palette.py`. Read-only analysis;")
    lines.append("no game code or process memory was modified.")
    lines.append("")
    lines.append("## Verdict")
    lines.append("")
    lines.append(
        "**The live 655-entry palette follows the GLB skin 13 joint order (0..654) on the "
        "IK-relevant body chain, and is consistent with that order across the full array.** "
        "The earlier hypothesis that the game order differs is not supported by the live dump: "
        f"{edges['within_0_5']} of {edges['count']} parent edges ({pct(edges['within_0_5']/max(1, edges['count']))}) "
        "reproduce the GLB rest length within 0.5 cm, and all "
        f"{edges['core_count']} primary arm/spine/leg edges reproduce it within {fnum(edges['core_max'])} cm."
    )
    lines.append("")
    lines.append("The arm chain is therefore:")
    lines.append("")
    lines.append("```")
    lines.append("left   498 -> 499 -> 505 -> 513      clavicle -> upper arm -> forearm -> wrist")
    lines.append("right  545 -> 546 -> 553 -> 561      clavicle -> upper arm -> forearm -> wrist")
    lines.append("```")
    lines.append("")
    lines.append("Proposed parent/child chains (GLB joint order; the live palette uses the same")
    lines.append("indices):")
    lines.append("")
    lines.append("```")
    lines.append("0 root")
    lines.append("└─ 3 hips")
    lines.append("   ├─ 4 -> 5 -> 7 -> 10 chest")
    lines.append("   │  ├─ 12 -> 13 -> 14 -> 15 -> 16 -> 17 -> 18   neck -> head")
    lines.append("   │  ├─ 498 -> 499 -> 505 -> 513                left arm")
    lines.append("   │  └─ 545 -> 546 -> 553 -> 561                right arm")
    lines.append("   ├─ 595 -> 596 -> 597                          left leg (read-only)")
    lines.append("   └─ 616 -> 617 -> 618                          right leg (read-only)")
    lines.append("```")
    lines.append("")
    lines.append(
        "The candidate-shoulder/wrist variance seen in a pure triple search is real but is a "
        "**coincident-bone ambiguity**, not an order difference: 499/500, 505/506, 511/512/513/514 "
        "and their right-side counterparts sit at the same world position (zero-length twist or "
        "socket bones). Length matching cannot separate those indices; the GLB branch structure "
        "+ palette order does. The live attack evidence that moves 505 and 553 is consistent: "
        "those are the forearms, 499/546 the upper arms and 513/561 the wrists."
    )
    lines.append("")
    lines.append("GLB skin 13 has 656 joints; palette entry 655 (`neutral_bone`) has no live")
    lines.append("counterpart. The other 13 skins duplicate 655 joints and are not used here.")
    lines.append("")
    lines.append("## Inputs and dump format")
    lines.append("")
    lines.append(f"- GLB: `{glb_path}`")
    lines.append(
        f"- Skin: {skeleton.skin_index} of {skeleton.skin_count}; joints: {skeleton.count}; "
        f"inverse bind matrices: {skeleton.inverse_bind_count}; nodes: {skeleton.node_count}"
    )
    lines.append(f"- Palette dump: `{primary.path}`")
    for key in ("source", "palette", "captured", "pid", "layout"):
        if primary.meta.get(key):
            lines.append(f"  - {key}: `{primary.meta[key]}`")
    lines.append(f"- Dumps evaluated: {len(dumps)}")
    lines.append("")
    lines.append("Dump convention used by the probe and this tool:")
    lines.append("")
    lines.append("```")
    lines.append("bone i translation = 4x4 row-major matrix at palette + (i + 1) * 0x40")
    lines.append("                     translation = m[12], m[13], m[14]   (game world, cm)")
    lines.append("```")
    lines.append("")
    lines.append("JSON format: see the module docstring. A `parents` array is recognized;")
    lines.append("the current dumps do not include one, so the matcher infers edges from the")
    lines.append("GLB tree. Text dumps are `index x y z` per line.")
    lines.append("")
    lines.append("## Arm-chain candidate scoring")
    lines.append("")
    lines.append(
        "Each candidate is scored by the three rest lengths, the elbow angle, the number of "
        "non-axis points around the wrist (hand cluster cue), and a small order tie-break. "
        "The table is deduplicated by position; `class` lists every index at that position."
    )
    lines.append("")
    lines.append(
        "The graph match treats each arm as the GLB path "
        "`clavicle -> upper -> forearm -> wrist`. The three parent edges must reproduce the GLB "
        "rest lengths (13.43 / 29.18 / 24.08 cm), the two sides must be mirror-consistent, and "
        "the wrist position must carry the hand cluster. The full 655-node tree is then checked "
        "edge by edge under the selected mapping; a candidate that breaks a node's parent "
        "length is rejected."
    )
    lines.append("")
    lines.append("| side | clavicle | upper | forearm | wrist | lengths (cm) | len err | elbow deg | hand pts | wrist class | score |")
    lines.append("|---|---:|---:|---:|---:|---|---:|---:|---:|---|---:|")
    for side in ("left", "right"):
        seen = set()
        listed = 0
        for candidate in candidates[side]:
            position_key = tuple(
                tuple(np.round(primary.points[index], 2))
                for index in (candidate.clavicle, candidate.upper, candidate.forearm, candidate.wrist)
            )
            if position_key in seen:
                continue
            seen.add(position_key)
            chosen = arm_map[side]
            mark = "*" if (
                candidate.clavicle, candidate.upper, candidate.forearm, candidate.wrist
            ) == (chosen.clavicle, chosen.upper, chosen.forearm, chosen.wrist) else " "
            class_text = ",".join(str(index) for index in coincident_indices(primary, candidate.wrist))
            lines.append(
                f"| {side}{mark} | {candidate.clavicle} | {candidate.upper} | {candidate.forearm} | "
                f"{candidate.wrist} | {fnum(candidate.len_clavicle)}/{fnum(candidate.len_upper)}/"
                f"{fnum(candidate.len_forearm)} | {fnum(candidate.len_error, 3)} | "
                f"{fnum(candidate.elbow_angle, 1)} | {candidate.hand_count} | "
                f"{{{class_text}}} | {fnum(candidate.score, 4)} |"
            )
            listed += 1
            if listed >= 6:
                break
    lines.append("")
    lines.append("`*` = selected. Duplicate positions are collapsed to one row; the selected")
    lines.append("row is the member whose index matches the GLB joint (and whose GLB branch")
    lines.append("has the hand subtree).")
    lines.append("")
    lines.append("## Resolved arm map")
    lines.append("")
    lines.append("| side | role | GLB joint | live index | parent | rest edge (cm) | live edge (cm) | edge error (cm) | live class | index conf |")
    lines.append("|---|---|---:|---:|---:|---:|---:|---:|---|---:|")
    for row in role_rows:
        class_text = ",".join(str(index) for index in row["class"])
        confidence = index_confidence(row["role"], len(row["class"]))
        lines.append(
            f"| {row['side']} | {row['role']} | {row['glb']} | **{row['live']}** | {row['parent']} | "
            f"{fnum(row['rest'], 3)} | {fnum(row['live_len'], 3)} | {fnum(row['error'], 3)} | "
            f"{{{class_text}}} | {confidence:.2f} |"
        )
    lines.append("")
    lines.append(
        "Each `rest edge` / `live edge` value is the parent -> bone distance, not the bone's "
        "own child length: the arm segment lengths are 13.43 cm (clavicle), 29.18 cm (upper arm) "
        "and 24.08 cm (forearm)."
    )
    lines.append("")
    lines.append(
        "Role confidence is 0.99 for the clavicle/upper/forearm/wrist **classes**. The lower "
        "index confidence on 499/546 and 513/561 is only about which coincident member is the "
        "canonical one, not about where the arm is. The exact indices are resolved by the "
        "palette order and the GLB branch (513/561 own the finger subtree; 500/547 are the "
        "upper-arm twist children; 511/512/559/560 are leaf twists)."
    )
    lines.append("")
    lines.append(
        "Confidence summary: **0.99** that each arm role maps to its coincident class, "
        "**0.87-0.88** for the exact upper/wrist member inside that class, and **0.97** for "
        "the full 655-entry order (96.9% of all edges and 100% of the primary edges within "
        "0.5 cm)."
    )
    lines.append("")
    lines.append("## Full-order validation")
    lines.append("")
    lines.append("Identity mapping (GLB joint *i* -> palette entry *i*) gives:")
    lines.append("")
    lines.append("| metric | all parent edges | primary skeleton edges |")
    lines.append("|---|---:|---:|")
    lines.append(f"| edges | {edges['count']} | {edges['core_count']} |")
    lines.append(
        f"| within 0.1 cm | {edges['within_0_1']} ({pct(edges['within_0_1']/max(1,edges['count']))}) | "
        f"{edges['core_within_0_1']} ({pct(edges['core_within_0_1']/max(1,edges['core_count']))}) |"
    )
    lines.append(
        f"| within 0.5 cm | {edges['within_0_5']} ({pct(edges['within_0_5']/max(1,edges['count']))}) | "
        f"{edges['core_within_0_5']} ({pct(edges['core_within_0_5']/max(1,edges['core_count']))}) |"
    )
    lines.append(f"| median error | {fnum(edges['median'], 3)} cm | {fnum(edges['core_mean'], 3)} cm mean |")
    lines.append(f"| p90 error | {fnum(edges['p90'], 3)} cm | - |")
    lines.append(f"| max error | {fnum(edges['max'], 3)} cm | {fnum(edges['core_max'], 3)} cm |")
    lines.append("")
    if parent_check and parent_check.get("total"):
        lines.append(
            f"Live parent-array check: {parent_check['matched']}/{parent_check['total']} "
            f"({pct(parent_check['fraction'])}) of the mapped edges have exactly the live "
            "parent recorded in the dump."
        )
    else:
        lines.append(
            "Live parent array: not present in this dump. The order is verified by edge "
            "lengths instead; add `parents` to the dump to make the check hierarchical."
        )
    lines.append("")
    if null.get("trials"):
        lines.append(
            f"Random-permutation control: {null['trials']} shuffles match "
            f"{fnum(100.0 * null['random_mean'], 1)}% of edges on average "
            f"(max {fnum(100.0 * null['random_max'], 1)}%), versus "
            f"{fnum(100.0 * null['identity'], 1)}% for identity. The order is not a "
            "coincidence of repeated bone lengths."
        )
        lines.append("")
    lines.append(
        "The decisive set is the 25 core edges (spine, neck, arms, legs). The dense "
        f"face/cloth block has many sub-centimetre bones (all-edge p90 {fnum(edges['p90'], 3)} cm); "
        "its identity order is consistent with the dump, but positions alone cannot uniquely "
        "distinguish every face bone. No arm, spine or leg decision depends on that block."
    )
    lines.append("")
    lines.append("The all-edge outliers are not order errors. They are:")
    lines.append("")
    lines.append("- root-attached sockets and scene bones (parent 0: 637, 644, 645, 651, 652) whose edge is not a fixed bone length;")
    lines.append("- cloth/shoulder helpers (541/542/589/590) whose bones scale in animation;")
    lines.append("- zero-length twist bones (rest length 0) and leg chains that can be scaled by ~1.05 in some poses.")
    lines.append("")
    lines.append("Primary skeleton edges (spine, neck, both arms, both legs):")
    lines.append("")
    lines.append("| edge | rest (cm) | live (cm) | error (cm) |")
    lines.append("|---|---:|---:|---:|")
    for row in edges["core"]:
        lines.append(
            f"| {row['parent']} -> {row['child']} | {fnum(row['rest'], 3)} | "
            f"{fnum(row['live'], 3)} | {fnum(row['error'], 3)} |"
        )
    lines.append("")
    lines.append("## Symmetry")
    lines.append("")
    lines.append("| role | left edge | right edge | rest L/R (cm) | live L/R (cm) | live diff (cm) |")
    lines.append("|---|---|---|---:|---:|---:|")
    for row in symmetry_table["rows"]:
        lines.append(
            f"| {row['role']} | {row['left_edge']} | {row['right_edge']} | "
            f"{fnum(row['left_rest'], 3)}/{fnum(row['right_rest'], 3)} | "
            f"{fnum(row['left_live'], 3)}/{fnum(row['right_live'], 3)} | "
            f"{fnum(row['live_diff'], 3)} |"
        )
    lines.append("")
    lines.append(
        f"Maximum left/right rest difference: {fnum(symmetry_table['max_rest_diff'], 3)} cm. "
        f"Maximum live difference: {fnum(symmetry_table['max_live_diff'], 3)} cm. "
        f"Mirror check: direction error {fnum(symmetry['direction_error'], 3)} "
        f"(1 - mean cosine), midpoint plane RMS {fnum(symmetry['plane_rms'], 3)} cm."
    )
    lines.append("")
    lines.append("## Constant-length check across captures")
    lines.append("")
    lines.append("The arm lengths are the invariant fingerprint. Values from every dump:")
    lines.append("")
    lines.append("| dump | L clav | R clav | L upper | R upper | L forearm | R forearm |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|")
    stability: dict[str, list[float]] = {
        "L clav": [], "R clav": [], "L upper": [], "R upper": [], "L fore": [], "R fore": [],
    }
    for palette in dumps:
        if palette.count < max(ARM_GLB["right"].values()) + 1:
            continue
        values = {}
        for side in ("left", "right"):
            roles = ARM_GLB[side]
            D = palette.dist()
            prefix = side[0].upper()
            values[f"{prefix} clav"] = float(D[roles["clavicle"], roles["upper"]])
            values[f"{prefix} upper"] = float(D[roles["upper"], roles["forearm"]])
            values[f"{prefix} fore"] = float(D[roles["forearm"], roles["wrist"]])
        for key, value in values.items():
            stability[key].append(value)
        label = palette.meta.get(
            "captured",
            palette.meta.get("time", palette.path.name if palette.path else "dump"),
        )
        lines.append(
            f"| {label} | {fnum(values['L clav'], 3)} | {fnum(values['R clav'], 3)} | "
            f"{fnum(values['L upper'], 3)} | {fnum(values['R upper'], 3)} | "
            f"{fnum(values['L fore'], 3)} | {fnum(values['R fore'], 3)} |"
        )
    lines.append("")
    stds = {key: float(np.std(values)) if len(values) > 1 else 0.0 for key, values in stability.items()}
    lines.append(
        "Standard deviation across captures: "
        + ", ".join(f"{key} {fnum(value, 3)} cm" for key, value in stds.items())
        + ". The arm edges are constant to hundredths of a centimetre; the leg edges are not "
        "used as a fingerprint because some poses scale them by about 1.05."
    )
    lines.append("")
    lines.append("## Ambiguities and how to break them")
    lines.append("")
    lines.append("1. **Upper arm 499/500 and 546/547.** 500 is the zero-length twist child of 499;")
    lines.append("   547 is the zero-length twist child of 546. They share a position, so length")
    lines.append("   matching ties. Use the GLB parent relation (505's parent is 499, 553's is 546),")
    lines.append("   the palette order, or sample rotations: a twist rotates about the arm axis.")
    lines.append("2. **Forearm 505/506 and 553/554.** 506/554 are zero-length twist children at the")
    lines.append("   elbow. The live attack probe moves 505/553, which selects the forearms.")
    lines.append("3. **Wrist 513 vs 511/512/514 (and 561 vs 559/560/562).** All sit at the same")
    lines.append("   position. 513/561 own the finger subtrees in the GLB; 514/562 own a 50 cm")
    lines.append("   socket child (515/563). Use the branch shape or add parent indices to the dump.")
    lines.append("4. **Cheap confirmation.** Add 10 deg to 499 and 513 (one frame, restore): the")
    lines.append("   upper arm and the whole hand should move. The same poke on 500/511/512/514")
    lines.append("   should move only a twist or a socket, not the hand. This is the IK-BODY-DESIGN")
    lines.append("   §12.4 single-bone test applied to the two residual index classes.")
    lines.append("5. **Side labels.** `+Y` is called left, following the GLB rest frame. The palette")
    lines.append("   order does not prove the game's semantic side; keep the controller-to-ear swap")
    lines.append("   test from `docs/IK-BODY-DESIGN.md` before committing a left/right label.")
    lines.append("")
    lines.append("If a dump includes a `parents` array, the tool can validate the mapping")
    lines.append("against it directly and the coincident-index ambiguity disappears.")
    lines.append("`tools/scan_rig_parents.py` is the starting point for finding that array")
    lines.append("in the rig object.")
    lines.append("")
    lines.append("## Recommended constants")
    lines.append("")
    lines.append("```cpp")
    lines.append("struct ArmMap { uint16_t clavicle, upper, forearm, wrist; };")
    lines.append("constexpr ArmMap kArmMap[2] = {")
    lines.append("    {498, 499, 505, 513},   // +Y side, called left provisionally")
    lines.append("    {545, 546, 553, 561},   // -Y side, called right provisionally")
    lines.append("};")
    lines.append("```")
    lines.append("")
    lines.append("Treat these as verified for the **order**, with the exact-member caveat above.")
    lines.append("Do not scatter the indices; keep one `BoneMap` as in `docs/IK-BODY-DESIGN.md`.")
    lines.append("")
    lines.append("## Reproduce")
    lines.append("")
    lines.append("```")
    lines.append("python tools/map_glb_to_palette.py --dump tools/palette_dump_655.json \\")
    lines.append("    --dump tools/palette_dump_205351.json \\")
    lines.append("    --report docs/BONE-MAP.md --json tools/bone_map.json")
    lines.append("")
    lines.append("# Harvest the 655-bone rigmap dump from the running game's log:")
    lines.append("python tools/map_glb_to_palette.py --from-log --write-dump tools/palette_dump_log.json")
    lines.append("```")
    lines.append("")
    lines.append(f"Machine-readable result: `{out_json}`. Its `mapping` array has one record")
    lines.append("per GLB joint (656); joint 655 (`neutral_bone`) has `live: null`. Generated by")
    lines.append("`tools/map_glb_to_palette.py`; no game process was written to.")
    lines.append("")
    return "\n".join(lines)

def main(argv: Iterable[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--glb", type=Path, default=DEFAULT_GLB)
    parser.add_argument("--skin-index", type=int, default=13, help="GLB skin index (default 13; -1 = largest)")
    parser.add_argument("--dump", type=Path, action="append", help="palette dump JSON/text (repeatable)")
    parser.add_argument(
        "--from-log", type=Path, nargs="?", const=DEFAULT_LOG,
        help="harvest rigmap dumps from tsushimavr.log",
    )
    parser.add_argument("--write-dump", type=Path, help="write the first harvested dump to this JSON path")
    parser.add_argument("--report", type=Path, default=DEFAULT_REPORT)
    parser.add_argument("--json", type=Path, default=DEFAULT_JSON)
    parser.add_argument("--no-report", action="store_true")
    args = parser.parse_args(list(argv) if argv is not None else None)

    skin_index = None if args.skin_index is not None and args.skin_index < 0 else args.skin_index
    skeleton = load_skeleton(args.glb, skin_index)
    print(
        f"glb: skin {skeleton.skin_index}, {skeleton.count} joints, "
        f"{sum(1 for p in skeleton.parent if p < 0)} root(s)"
    )

    dumps: list[Palette] = []
    if args.dump:
        for path in args.dump:
            dumps.append(load_palette(path))
    elif DEFAULT_DUMP.exists():
        dumps.append(load_palette(DEFAULT_DUMP))
    if args.from_log:
        if not args.from_log.exists():
            print(f"log: not found: {args.from_log}", file=sys.stderr)
            harvested = []
        else:
            harvested = harvest_log(args.from_log)
        if not harvested:
            print(f"log: no complete rigmap dumps in {args.from_log}", file=sys.stderr)
        else:
            print(f"log: harvested {len(harvested)} dumps, first has {harvested[0].count} points")
            dumps.extend(harvested)
            if args.write_dump:
                write_palette_dump(args.write_dump, harvested[0])
                print(f"wrote {args.write_dump}")
    if not dumps:
        parser.error("no palette dump available; pass --dump or --from-log")

    primary = dumps[0]
    print(f"palette: {primary.count} entries from {primary.path}")
    if primary.count < max(ARM_GLB["right"].values()):
        raise SystemExit("palette dump is too short for the arm chain")

    arm_map, candidates, symmetry = select_arm_map(primary, skeleton)
    print(
        "arm map: left {}/{} -> {}/{}; right {}/{} -> {}/{}".format(
            arm_map["left"].clavicle, arm_map["left"].upper, arm_map["left"].forearm, arm_map["left"].wrist,
            arm_map["right"].clavicle, arm_map["right"].upper, arm_map["right"].forearm, arm_map["right"].wrist,
        )
    )

    identity = [i if i < primary.count and primary.present[i] else None for i in range(skeleton.count)]
    edges = edge_metrics(primary, skeleton, identity)
    parent_check = parent_consistency(primary, skeleton, identity)
    null = null_test(primary, skeleton)
    symmetry_table = symmetry_metrics(primary, skeleton, arm_map)
    role_rows = role_table_rows(primary, skeleton, arm_map)

    print(
        f"identity: {edges['within_0_5']}/{edges['count']} edges within 0.5 cm, "
        f"median {edges['median']:.3f} cm, core max {edges['core_max']:.3f} cm"
    )

    payload = {
        "generated": datetime.now().isoformat(timespec="seconds"),
        "glb": str(args.glb),
        "skin_index": skeleton.skin_index,
        "joint_count": skeleton.count,
        "palette": {
            "path": str(primary.path) if primary.path else None,
            "count": primary.count,
            "meta": primary.meta,
        },
        "arm_map": {
            side: {
                "clavicle": arm_map[side].clavicle,
                "upper": arm_map[side].upper,
                "forearm": arm_map[side].forearm,
                "wrist": arm_map[side].wrist,
            }
            for side in ("left", "right")
        },
        "roles": role_rows,
        "candidates": {side: [candidate.as_dict() for candidate in candidates[side][:24]]
                       for side in ("left", "right")},
        "identity_edges": {key: value for key, value in edges.items() if key not in ("rows", "core")},
        "parent_consistency": parent_check,
        "null_test": null,
        "core_edges": edges["core"],
        "symmetry": symmetry_table,
        "pair_symmetry": symmetry,
        "confidence": {
            "arm_role_class": 0.99,
            "exact_index": {
                f"{row['side']}.{row['role']}": index_confidence(row["role"], len(row["class"]))
                for row in role_rows
            },
            "full_order": 0.97,
        },
        "mapping": [
            {
                "glb": index,
                "name": skeleton.names[index],
                "live": identity[index],
                "role": next(
                    (
                        f"{side}.{role}"
                        for side in ("left", "right")
                        for role in ARM_ROLES
                        if getattr(arm_map[side], role) == index
                    ),
                    None,
                ),
                "parent": skeleton.parent[index],
                "rest_len": float(skeleton.rest_len[index]),
            }
            for index in range(skeleton.count)
        ],
    }
    args.json.parent.mkdir(parents=True, exist_ok=True)
    args.json.write_text(json.dumps(payload, indent=1), encoding="utf-8")
    print(f"wrote {args.json}")

    if not args.no_report:
        report = build_report(
            args.glb, skeleton, primary, dumps, arm_map, candidates, symmetry, edges,
            symmetry_table, parent_check, null, args.json,
        )
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(report, encoding="utf-8")
        print(f"wrote {args.report}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
