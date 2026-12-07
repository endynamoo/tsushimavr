"""Finds the Controls page's clips in a test session's recordings by the mod's log, and cuts them.

    python tools/auto_control_clips.py CLIPS_FOLDER 160-167 [--force] [--dry-run] [--out DIR]
    python tools/auto_control_clips.py --selftest

Each test bout is three files in CLIPS_FOLDER: boutN.mp4 (the desktop recording, 60 fps, made
with eye_tag.txt in the game folder), boutN_start.txt (the epoch seconds when the recording
started) and boutN_log.txt (the mod's log, lines "[HH:MM:SS.mmm] ...", local time, the same day).

1. Every bout's log is scanned for the actions in RULES below (the real log lines: draw,
   sheathe, Mushin, the tanto, the blade wipe, blocks, hits, finishers, climbing, the horse,
   the bow, the gadgets, the motion guide, the cutscene skip). Each event is one control's clip
   name (ControlsTable.h's `clip`), with a pre-roll and a length.
2. A log time is a video offset: the log's local time minus the recording's start
   (datetime.fromtimestamp of boutN_start.txt, local time).
3. Per clip, the best take: one where the action completed cleanly (the Mushin strike
   followed, the tanto came FREE, the wipe FINISHED, ...), then the later bout, then the later
   time. A take whose recording has no eye tag there is passed over for the next.
4. It is cut with tools/cut_control_clip.py's one-eye cut into OUT/<clip>.gif, and the same
   frames into OUT/<clip>.mp4. An existing clip is kept unless --force.
5. OUT/REPORT.md lists what was cut (bout, log time, offset), what was kept, and every
   control whose clip is still missing with what to record for it (docs/CONTROL-CLIPS.md).

OUT defaults to build/clips_controls in this checkout. Never commit the clips: they are game
footage. Needs numpy and ffmpeg (as cut_control_clip.py finds it).
"""

import argparse
import datetime
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import cut_control_clip as ccc  # noqa: E402

LINE = re.compile(r"^\[(\d\d):(\d\d):(\d\d)\.(\d{3})\] (.*)$")


# --- Reading a bout -------------------------------------------------------------------------

def read_log(path):
    """[(seconds since local midnight, text)]; times that run past midnight keep counting."""
    out = []
    last = None
    day = 0.0
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = LINE.match(line.rstrip("\n"))
            if not m:
                continue
            t = int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) + int(m[4]) / 1000.0
            if last is not None and t + day < last - 12 * 3600:
                day += 86400.0
            last = t + day
            out.append((t + day, m[5]))
    return out


def start_of_day_seconds(epoch):
    """The recording's start as seconds since local midnight (datetime.fromtimestamp)."""
    start = datetime.datetime.fromtimestamp(epoch)
    return start.hour * 3600 + start.minute * 60 + start.second + start.microsecond / 1e6


# --- The rules ------------------------------------------------------------------------------
# An event: (clip, log seconds, pre-roll, length, clean, note). The length covers the action; a
# take never starts before the recording.

def at(lines, i, pattern, within, stop=None):
    """The time of the first line after lines[i] matching pattern within `within` seconds
    (None when a `stop` line comes first)."""
    t0 = lines[i][0]
    for t, text in lines[i + 1:]:
        if t - t0 > within:
            return None
        if stop and re.search(stop, text):
            return None
        if re.search(pattern, text):
            return t
    return None


DRAW = re.compile(r"^draw: (SHEATHED|SLIDING \(in\)|SLIDING|HELD) .*grips=(\d)/(\d)")


def scan(lines):
    events = []
    add = lambda *e: events.append(e)
    last_draw = None       # the draw state, (state, both grips)
    last_riding = -1e9     # the last "reins: riding;" line
    last_horse = -1e9      # the last line about riding (a climb then is the saddle, not a wall)
    on_foot = None         # the last "reins: on foot by his horse" line (for mounting)
    slide_out = None       # when the last SLIDING (out) began
    slide_in = None
    for i, (t, text) in enumerate(lines):
        m = DRAW.match(text)
        if m:
            state, both = m[1], m[2] == "1" and m[3] == "1"
            prev = last_draw
            if state == "SLIDING" and (prev is None or prev[0] == "SHEATHED"):
                slide_out = t
            if state == "HELD" and prev and prev[0] == "SLIDING" and slide_out is not None:
                took = t - slide_out
                add("draw-sword", slide_out, 1.0, 3.0, 0.1 <= took <= 1.5, f"out in {took:.1f} s")
                slide_out = None
            if state == "SLIDING (in)" and (prev is None or prev[0] != "SLIDING (in)"):
                slide_in = t
            if state == "SHEATHED" and prev and prev[0] == "SLIDING (in)" and slide_in is not None:
                took = t - slide_in
                add("sheathe", slide_in, 1.0, 3.0, took <= 2.5, f"in in {took:.1f} s")
                slide_in = None
            if state == "HELD" and both and prev and prev[0] == "HELD" and not prev[1]:
                add("two-hands", t, 1.2, 2.5, True, "the left hand joins")
            last_draw = (state, both)
            continue
        if text.startswith(("ride: ", "horse: ", "reins: riding;")):
            last_horse = t
        if text.startswith("reins: riding;"):
            if on_foot is not None and t - on_foot < 8.0 and t - last_riding > 8.0:
                add("mount", t, 3.0, 4.0, True, "on foot, then in the saddle")
            last_riding = t
        if text.startswith("reins: on foot by his horse"):
            if t - last_riding < 3.0 and (on_foot is None or on_foot < last_riding):
                add("dismount", t, 2.0, 3.5, True, "from the saddle to the ground")
            on_foot = t
        if text.startswith("Mushin: BEGINS"):
            strike = at(lines, i, r"^Mushin: STRIKE", 8.0, r"^Mushin: ENDS")
            add("mushin", t, 0.8, min(4.0, (strike - t) + 2.0) if strike else 4.0, strike is not None,
                "the strike followed" if strike else "no strike")
        elif text.startswith("tanto: TAKEN"):
            free = at(lines, i, r"^tanto: FREE", 5.0)
            add("draw-tanto", t, 0.8, 3.0, free is not None, "came FREE" if free else "not FREE")
        elif text.startswith("wipe: STARTED"):
            done = at(lines, i, r"^wipe: FINISHED", 4.0, r"^wipe: CANCELLED")
            add("wipe-blade", t, 1.5, 3.5, done is not None, "FINISHED" if done else "not finished")
        # Old logs only: since the hand signs the clap no longer opens the menu.
        elif text.startswith("vr menu: OPEN") and "prayer clap" in text:
            add("motion-guide", t, 2.0, 3.5, True, "prayer clap")
        elif text.startswith("skip: A held") and "skipping the cutscene" in text:
            add("skip-cutscene", t, 2.5, 4.0, True, "skipped")
        elif text.startswith("block: an attack by") and ": block (" in text:
            add("block", t, 1.2, 2.5, True, "blocked")
        elif text.startswith("parry: LB for") and ": parry" in text:
            add("parry", t, 1.2, 2.5, True, "parried")
        elif text.startswith("finisher: START"):
            end = at(lines, i, r"^finisher: END", 10.0)
            add("finisher", t, 1.0, 4.0, end is not None, "ended" if end else "no END")
        elif text.startswith("real hit: swing ") and " id " in text:
            m = re.search(r"amount (\d+), (cut|thrust)", text)
            if m and int(m[1]) > 0:
                if m[2] == "thrust":
                    add("stab", t, 1.2, 2.5, True, "thrust")
                elif last_draw and last_draw[1]:
                    add("heavy-attack", t, 1.2, 2.5, True, "two-hand cut")
                else:
                    add("light-attack", t, 1.2, 2.5, True, "cut")
        elif text.startswith("climb: START") and t - last_horse > 3.0:
            end = at(lines, i, r"^climb: END", 10.0)
            add("jump-climb", t, 1.5, 3.5, end is not None, "climbed" if end else "no END")
        elif text.startswith("horse: right thumb on the rest at the mouth") or                 text.startswith("horse: left thumb on the rest at the mouth"):
            add("call-horse", t, 0.8, 4.0, True, "the call")
        elif re.match(r"^reins: (NOW )?TURN (LEFT|RIGHT);", text):
            add("steer", t, 0.8, 3.0, True, "turn")
        elif re.match(r"^reins: NOW (SLOW|STOP);", text):
            add("slow-stop", t, 0.8, 3.0, "STOP" in text[:16], text[11:15].strip(";"))
        elif re.match(r"^reins: NOW BACK UP;", text):
            add("back-up", t, 0.8, 3.0, True, "back up")
        elif re.match(r"^horse: (WALKING|MOVES)", text):
            off = at(lines, i, r"^(reins: on foot|climb: START)", 4.0)
            add("ride-on", t, 0.8, 3.0, off is None, "walks on" if off is None else "got off soon after")
        elif text.startswith("bow: RG took an arrow"):
            add("take-arrow", t, 1.2, 2.5, True, "an arrow")
        elif "ReticleBow" in text and "OPENED" in text:
            add("draw", t, 1.5, 3.0, True, "the bow drawn")
        elif m := re.match(r"^gadgets: RG took the (gourd|kunai|sticky bomb|smoke bomb)", text):
            clip = {"gourd": "take-gourd", "kunai": "kunai", "sticky bomb": "sticky-bomb",
                    "smoke bomb": "smoke-bomb"}[m[1]]
            add(clip, t, 1.0, 3.0, True, f"took the {m[1]}")
        elif text.startswith("standoff: START"):
            add("start-standoff", t, 1.0, 3.5, True, "started")
    # One take per action: a repeat of the same clip within 2 s is the same action.
    events.sort(key=lambda e: (e[0], e[1]))
    out = []
    for e in events:
        if out and out[-1][0] == e[0] and e[1] - out[-1][1] < 2.0:
            continue
        out.append(e)
    return out


# --- Cutting --------------------------------------------------------------------------------

def duration(ff, src):
    probe = os.path.join(os.path.dirname(ff), "ffprobe.exe" if ff.lower().endswith(".exe") else "ffprobe")
    try:
        run = subprocess.run([probe, "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", src],
                             capture_output=True, text=True)
        return float(run.stdout.strip())
    except (OSError, ValueError):
        return None


def cut_both(ff, src, start, dur, gif, mp4, args):
    """The one-eye cut (cut_control_clip.py) to a GIF and the same frames to an MP4. None when
    the recording has no eye tag there (or no frames)."""
    import numpy as np
    try:
        rgb = ccc.read_frames(ff, src, start, dur, True)
    except SystemExit as e:
        return f"no frames ({e})"
    corner = rgb[:, 0:3, 0:3, :].astype(np.float32).mean(axis=(1, 2, 3))
    labels, tagged = ccc.tag_labels([float(c) for c in corner])
    if not tagged:
        return "no eye tag"
    step = ccc.SOURCE_FPS // args.fps
    picks = ccc.pick_frames(labels, 1, len(rgb) // step, step)
    frames = np.stack([rgb[i] for i in picks]).copy()
    frames[:, 0:6, 0:6, :] = frames[:, 6:7, 6:7, :]  # the tag hidden
    w, colours, size = ccc.write_gif(ff, frames, gif, args.fps, args.width, args.max_kb * 1024)
    run = subprocess.run([ff, "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{ccc.W}x{ccc.H}",
                          "-r", str(args.fps), "-i", "-", "-vf", f"scale={w}:-2:flags=lanczos",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "23", "-movflags", "+faststart",
                          "-an", "-y", mp4], input=frames.tobytes(), capture_output=True)
    if run.returncode != 0:
        print(f"  mp4 failed: {run.stderr.decode(errors='replace').strip()[:200]}")
    return (w, colours, size)


# --- The report -----------------------------------------------------------------------------

def what_to_record():
    """{clip: (tab heading, control, what to record)} from docs/CONTROL-CLIPS.md."""
    out = {}
    heading = ""
    try:
        lines = open(os.path.join(ROOT, "docs", "CONTROL-CLIPS.md"), encoding="utf-8").read().splitlines()
    except OSError:
        return out
    for line in lines:
        if line.startswith("### "):
            heading = line[4:].strip()
        m = re.match(r"^\| ([^|]+) \| [^|]+ \| `([a-z0-9-]+)\.gif` \| ([^|]+) \|", line)
        if m:
            out[m[2]] = (heading, m[1].strip(), m[3].strip())
    return out


def bout_numbers(spec):
    out = []
    for part in spec:
        for piece in part.split(","):
            if "-" in piece:
                a, b = piece.split("-")
                out += list(range(int(a), int(b) + 1))
            elif piece:
                out.append(int(piece))
    return out


def clock(seconds):
    s = seconds % 86400
    return f"{int(s // 3600):02}:{int(s % 3600 // 60):02}:{s % 60:06.3f}"


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("folder", nargs="?", help="the folder with boutN.mp4, boutN_start.txt, boutN_log.txt")
    parser.add_argument("bouts", nargs="*", help="bout numbers: 160-167, 170,172")
    parser.add_argument("--out", default=os.path.join(ROOT, "build", "clips_controls"))
    parser.add_argument("--force", action="store_true", help="replace clips that are there")
    parser.add_argument("--dry-run", action="store_true", help="list the events and the takes, cut nothing")
    parser.add_argument("--width", type=int, default=240)
    parser.add_argument("--fps", type=int, default=15)
    parser.add_argument("--max-kb", type=int, default=400)
    parser.add_argument("--ffmpeg")
    parser.add_argument("--selftest", action="store_true")
    args = parser.parse_args()
    if args.selftest:
        sys.exit(0 if selftest() else 1)
    if not args.folder or not args.bouts:
        parser.error("give the clips folder and the bout numbers")
    ff = ccc.find_ffmpeg(args.ffmpeg)

    takes = {}  # clip -> [(clean, bout, log t, offset, length, note, src)]
    for n in bout_numbers(args.bouts):
        base = os.path.join(args.folder, f"bout{n}")
        src, log, start = base + ".mp4", base + "_log.txt", base + "_start.txt"
        if not all(os.path.isfile(p) for p in (src, log, start)):
            print(f"bout {n}: missing files, skipped")
            continue
        origin = start_of_day_seconds(float(open(start).read().split()[0]))
        length = duration(ff, src)
        events = scan(read_log(log))
        print(f"bout {n}: {len(events)} events, recording from {clock(origin)}"
              + (f", {length:.0f} s" if length else ""))
        for clip, t, pre, dur, clean, note in events:
            offset = t - origin
            begin = max(0.0, offset - pre)
            if offset < 0 or (length and begin + dur > length):
                continue
            takes.setdefault(clip, []).append((clean, n, t, begin, dur, note, src))

    os.makedirs(args.out, exist_ok=True)
    known = sorted(c[:-4] for c in ccc.table_clips())
    done, kept, failed = {}, {}, {}
    for clip in sorted(takes):
        ranked = sorted(takes[clip], key=lambda x: (x[0], x[1], x[2]), reverse=True)
        gif, mp4 = os.path.join(args.out, clip + ".gif"), os.path.join(args.out, clip + ".mp4")
        if os.path.isfile(gif) and not args.force:
            kept[clip] = ranked[0]
            print(f"{clip}: kept (there; --force replaces it); {len(ranked)} take(s)")
            continue
        if args.dry_run:
            clean, n, t, begin, dur, note, _ = ranked[0]
            print(f"{clip}: bout {n} {clock(t)} -> {begin:.2f} s +{dur:.1f} ({note}{'' if clean else ', not clean'}); "
                  f"{len(ranked)} take(s)")
            continue
        for take in ranked[:4]:
            clean, n, t, begin, dur, note, src = take
            result = cut_both(ff, src, f"{begin:.3f}", f"{dur:.2f}", gif, mp4, args)
            if isinstance(result, tuple):
                done[clip] = take + result
                print(f"{clip}: bout {n} at {clock(t)} ({begin:.2f} s, {dur:.1f} s, {note}): "
                      f"{result[0]} px, {result[2] // 1024} KB")
                break
            print(f"{clip}: bout {n} at {clock(t)}: {result}, trying the next take")
            failed[clip] = result
    if not args.dry_run:
        write_report(args, known, takes, done, kept, failed)


def write_report(args, known, takes, done, kept, failed):
    guide = what_to_record()
    there = {f[:-4] for f in os.listdir(args.out) if f.endswith(".gif")}
    lines = ["# Control clips: report", "",
             f"Made by `tools/auto_control_clips.py` on {datetime.datetime.now():%Y-%m-%d %H:%M} "
             f"from bouts {' '.join(args.bouts)} in `{args.folder}`. The clips are game footage: "
             "look at each before it ships, never commit them.", ""]
    lines += ["## Cut this run", "", "| Clip | Bout | Log time | Video at | Length | Take | Size |", "|---|---|---|---|---|---|---|"]
    for clip in sorted(done):
        clean, n, t, begin, dur, note, _src, w, _c, size = done[clip]
        extra = "" if clip in known else " (no card in ControlsTable.h)"
        lines.append(f"| `{clip}`{extra} | {n} | {clock(t)} | {begin:.2f} s | {dur:.1f} s | "
                     f"{note}{'' if clean else ' (not clean)'}, best of {len(takes[clip])} | {w} px, {size // 1024} KB |")
    if not done:
        lines.append("| (none) | | | | | | |")
    if kept:
        lines += ["", "## Kept (there already; `--force` replaces them with the take named)", ""]
        for clip in sorted(kept):
            clean, n, t, begin, dur, note, _ = kept[clip]
            lines.append(f"- `{clip}`: bout {n} at {clock(t)} ({begin:.2f} s), {note}")
    if failed:
        bad = sorted(c for c in failed if c not in done)
        if bad:
            lines += ["", "## Found but not cut", ""]
            lines += [f"- `{c}`: {failed[c]}" for c in bad]
    missing = [c for c in known if c not in there]
    lines += ["", f"## Still missing ({len(missing)} of {len(known)}): record these next session", "",
              "| Tab | Control | Clip | What to record |", "|---|---|---|---|"]
    for clip in missing:
        tab, control, what = guide.get(clip, ("", clip, ""))
        lines.append(f"| {tab} | {control} | `{clip}` | {what} |")
    lines += ["", f"Clips there now: {len(there & set(known))} of {len(known)} cards"
              + (f", and {len(there - set(known))} without a card ({', '.join(sorted(there - set(known)))})."
                 if there - set(known) else "."), ""]
    path = os.path.join(args.out, "REPORT.md")
    open(path, "w", encoding="utf-8").write("\n".join(lines))
    print(f"{path}: {len(done)} cut, {len(missing)} missing")


# --- Self-test ------------------------------------------------------------------------------

def selftest():
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"{'ok  ' if cond else 'FAIL'} {name}")
        ok = ok and cond

    log = [
        (100.0, "draw: SHEATHED hold=0/0 pull=0 (was 0) out=0 back=0 cm, axis (0 0 0), game=0, grips=0/0 L at (0 0 0) R at (0 0 0)"),
        (101.0, "draw: SLIDING hold=0/1 pull=0 (was 0) out=0 back=0 cm, axis (0 0 0), game=0, grips=0/1 L at (0 0 0) R at (0 0 0)"),
        (101.4, "draw: HELD hold=0/0 pull=0 (was 0) out=0 back=0 cm, axis (0 0 0), game=0, grips=0/1 L at (0 0 0) R at (0 0 0)"),
        (102.0, "real hit: swing 3 id 0 target 1 (50.00 health) point 5 at 300 cm/s, amount 25, cut (1 cm swept)"),
        (103.0, "Mushin: BEGINS by L3: the world x0.2"),
        (104.5, "Mushin: STRIKE (the draw-cut's dash) on 1"),
        (106.0, "tanto: TAKEN (standing)"),
        (107.0, "tanto: FREE, in the hand"),
        (110.0, "tanto: TAKEN (standing)"),
        (120.0, "draw: SLIDING (in) hold=0/0 pull=0 (was 0) out=0 back=0 cm, axis (0 0 0), game=0, grips=0/1 L at (0 0 0) R at (0 0 0)"),
        (121.0, "draw: SHEATHED hold=0/0 pull=0 (was 0) out=0 back=0 cm, axis (0 0 0), game=0, grips=0/0 L at (0 0 0) R at (0 0 0)"),
        (128.0, "reins: on foot by his horse; LG 77 cm and RG 92 cm from its reins"),
        (131.0, "reins: riding; LG 10 cm and RG 12 cm from the reins"),
    ]
    events = scan(log)
    clips = [e[0] for e in events]
    check("draw found", "draw-sword" in clips and next(e for e in events if e[0] == "draw-sword")[4])
    check("light attack", "light-attack" in clips)
    check("mushin clean", next(e for e in events if e[0] == "mushin")[4])
    tanto = [e for e in events if e[0] == "draw-tanto"]
    check("tanto: one clean, one not", len(tanto) == 2 and tanto[0][4] and not tanto[1][4])
    check("sheathe found", "sheathe" in clips)
    check("mount on foot", "mount" in clips)
    check("time: local", abs(start_of_day_seconds(datetime.datetime(2026, 12, 4, 19, 50, 45, 500000).timestamp())
                             - (19 * 3600 + 50 * 60 + 45.5)) < 1e-3)
    check("bouts", bout_numbers(["160-162,165"]) == [160, 161, 162, 165])
    return ok


if __name__ == "__main__":
    main()
