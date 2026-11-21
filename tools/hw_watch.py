#!/usr/bin/env python3
"""Arm the probe's hardware data breakpoints from a trigger file.

Usage:
  python tools/hw_watch.py                      # candidate look-at set, rbx=caller
  python tools/hw_watch.py --rbx prev           # the object before the newest one
  python tools/hw_watch.py --rbx 0x1F4A2B3C400  # a literal transform object
  python tools/hw_watch.py --expr "rbx+0x98:32" # custom watch set
  python tools/hw_watch.py --follow             # keep the watch on the live object
  python tools/hw_watch.py --stop               # disarm (writes hw.stop)

The probe reads ``hw.trigger`` next to tsushimavr.asi within 100 ms, resolves
the expressions with VirtualQuery (unmapped entries are skipped, nothing is
ever written) and logs the RIP, module offset, thread and registers of the
first unique access sites. Default watch set (docs/HW-WATCH.md):

  [rbx+0x98]        buffer of camera-like matrices the caller points at
  [rbx+0x98]+0xC0   the entry that crashed when written
  [rbx+0x20]        candidate look-at target pointer A
  [rbx+0x26]        candidate look-at target pointer B
"""

from __future__ import annotations

import argparse
from pathlib import Path

DEFAULT_EXPRESSIONS = [
    "[rbx+0x98]:8",
    "[rbx+0x98]+0xC0:8",
    "[rbx+0x20]:8",
    "[rbx+0x26]:8",
]


def main() -> int:
    repo = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--dir",
        type=Path,
        default=repo / "build" / "bin",
        help="folder holding tsushimavr.asi (default: build/bin)",
    )
    parser.add_argument(
        "--rbx",
        default="caller",
        help="caller, prev or a hex object pointer (default: caller)",
    )
    parser.add_argument(
        "--expr",
        action="append",
        metavar="EXPR",
        help="watch address expression; repeatable, replaces the default set",
    )
    parser.add_argument(
        "--follow",
        action="store_true",
        help="re-evaluate the expressions every 500 ms and re-arm when a pointer moves",
    )
    parser.add_argument("--stop", action="store_true", help="disarm and exit")
    args = parser.parse_args()

    folder: Path = args.dir
    if not folder.is_dir():
        parser.error(f"{folder} is not a folder")

    if args.stop:
        (folder / "hw.stop").write_text("stop\n", encoding="utf-8", newline="\n")
        print(f"wrote {folder / 'hw.stop'}")
        return 0

    expressions = args.expr or DEFAULT_EXPRESSIONS
    lines = ["# hw_watch.py", f"rbx={args.rbx}"]
    lines.extend(expressions)
    if args.follow:
        lines.append("follow=1")
    lines.append("")

    target = folder / "hw.trigger"
    target.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"wrote {target}")
    for line in lines[1:]:
        print(f"  {line}")
    print("watch tsushimavr.log for 'hw: armed' / 'hw: hit' lines")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
