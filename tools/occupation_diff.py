"""Diff two occupation dumps (occupation_dump_N.csv, written by occupation_dump.txt).

Usage:
    python tools/occupation_diff.py OLD.csv NEW.csv
    python tools/occupation_diff.py --dir "<game folder>"      # the two newest dumps there

Rows are matched by their key (a location by its Occupied-kind task id, else its NotOccupied
task id, else its label and place; a roster by its owning task, numbered). Prints what came,
what went and what changed, then a summary: occupation tasks that changed state, locations
whose OCCUPIED_STATE changed, and rosters whose counts changed. Reads only the two CSVs.

For a roster row, the columns t_not_occupied/s_not_occupied hold its owning task and state,
and t_occupied/s_occupied its mission (see docs/CRUNCH-OCCUPATION-RESEARCH.md).
"""

import argparse
import csv
import glob
import os
import re
import sys

STATES = {"0": "Unavailable", "1": "Locked", "2": "Available", "3": "Active", "4": "Complete",
          "-": "-", "-1": "unread"}


def load(path):
    with open(path, newline="", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    return {r["key"]: r for r in rows}


def newest_two(folder):
    found = []
    for p in glob.glob(os.path.join(folder, "occupation_dump_*.csv")):
        m = re.search(r"occupation_dump_(\d+)\.csv$", p)
        if m:
            found.append((int(m.group(1)), p))
    found.sort()
    if len(found) < 2:
        sys.exit(f"fewer than two occupation_dump_N.csv in {folder}")
    return found[-2][1], found[-1][1]


def state(v):
    return f"{v}({STATES.get(v, '?')})"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("old", nargs="?")
    ap.add_argument("new", nargs="?")
    ap.add_argument("--dir", help="the game folder: diff its two newest dumps")
    ap.add_argument("--all", action="store_true", help="list every changed field, not only the summary's")
    args = ap.parse_args()
    if args.dir:
        old_path, new_path = newest_two(args.dir)
    elif args.old and args.new:
        old_path, new_path = args.old, args.new
    else:
        ap.error("give two CSVs, or --dir")
    old, new = load(old_path), load(new_path)
    print(f"old: {old_path} ({len(old)} rows)\nnew: {new_path} ({len(new)} rows)")

    gone = sorted(set(old) - set(new))
    came = sorted(set(new) - set(old))
    task_changes, occupied_changes, roster_changes, other = [], [], [], []
    for key in sorted(set(old) & set(new)):
        a, b = old[key], new[key]
        if a == b:
            continue
        if b["what"] == "roster":
            if any(a[f] != b[f] for f in ("total", "undefeated", "dead", "s_not_occupied", "s_occupied")):
                roster_changes.append((key, a, b))
            continue
        for slot in ("not_occupied", "occupied", "replay"):
            if a["s_" + slot] != b["s_" + slot]:
                task_changes.append((key, slot, a["t_" + slot], a["s_" + slot], b["s_" + slot], b))
        if a["occupied"] != b["occupied"]:
            occupied_changes.append((key, a["occupied"], b["occupied"], b))
        fields = [f for f in a if f not in ("x", "y", "z") and a[f] != b[f]]
        if fields:
            other.append((key, fields, a, b))

    print(f"\n{len(came)} rows came, {len(gone)} went")
    for key in came[:50]:
        print(f"  + {key}  kind {new[key]['kind']} occupied {new[key]['occupied']}")
    for key in gone[:50]:
        print(f"  - {key}  kind {old[key]['kind']} occupied {old[key]['occupied']}")

    print(f"\noccupation tasks that changed state: {len(task_changes)}")
    summary = {}
    for key, slot, task, s0, s1, row in task_changes:
        summary[(slot, s0, s1)] = summary.get((slot, s0, s1), 0) + 1
        print(f"  {key}  {slot} task {task}: {state(s0)} -> {state(s1)}  (kind {row['kind']}, "
              f"label {row['label']}, at {row['x']},{row['y']},{row['z']})")
    for (slot, s0, s1), n in sorted(summary.items()):
        print(f"    {slot}: {state(s0)} -> {state(s1)} x{n}")

    print(f"\nOCCUPIED_STATE changes (1 occupied, 0 free, -1 none): {len(occupied_changes)}")
    for key, o0, o1, row in occupied_changes:
        print(f"  {key}  {o0} -> {o1}  (kind {row['kind']}, label {row['label']})")

    print(f"\nrosters whose counts or tasks changed: {len(roster_changes)}")
    for key, a, b in roster_changes:
        print(f"  {key}  total {a['total']}->{b['total']} undefeated {a['undefeated']}->{b['undefeated']} "
              f"dead {a['dead']}->{b['dead']}  owner {state(a['s_not_occupied'])}->{state(b['s_not_occupied'])}"
              f"  mission {b['t_occupied']} {state(a['s_occupied'])}->{state(b['s_occupied'])}")

    if args.all and other:
        print(f"\nother changed fields: {len(other)} rows")
        for key, fields, a, b in other:
            print(f"  {key}: " + ", ".join(f"{f} {a[f]}->{b[f]}" for f in fields))


if __name__ == "__main__":
    main()
