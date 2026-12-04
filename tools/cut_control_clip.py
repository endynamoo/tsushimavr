"""Cuts a clip for the launcher's Controls page from a desktop recording of the game.

    python tools/cut_control_clip.py SRC.mp4 START DUR OUT.gif
    python tools/cut_control_clip.py --batch tools/control_clips.txt [--out build/clips_controls]
    python tools/cut_control_clip.py --selftest

The recording must be made with eye_tag.txt in the game folder (docs/CONTROL-CLIPS.md): the
mod draws the left and right eye on alternate frames, and with eye_tag.txt each frame has a
16 px square in its top left corner, black for the left eye and white for the right. This
tool keeps ONE eye by that tag (the right by default), so the eyes never mix: at each 1/15 s
the newest frame of that eye, never a blend of two frames. The tag is painted over.

The clip: about 240 px wide, 15 fps, looping forever, under about 400 KB (fewer colours, then
a narrower picture, until it fits). START and DUR are seconds ("12.5") or "mm:ss.xx".

The batch file has one clip a line: `clipname src.mp4 start dur` (# starts a comment; a
path with spaces in quotes; a relative path is from the batch file's folder). The clip name
is ControlsTable.h's `clip` ("draw-sword", ".gif" optional); a name that is not in the table
is cut all the same, with a warning.

ffmpeg: --ffmpeg, else $FFMPEG, else the owner's copy, else ffmpeg on the PATH. Needs numpy.
"""

import argparse
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OWNER_FFMPEG = r"C:\Users\corte\AppData\Local\hermes\tools\ffmpeg-9.0.1-win32-x64\bin\ffmpeg.exe"

# The analysis size (the tag is about 5 px at this size from a 1920 px wide window).
W, H = 640, 360
SOURCE_FPS = 60
# The look of the README's clips: the game's dark scenes brightened a little.
CURVE = "curves=interp=pchip:m='0/0 0.02/0.035 0.08/0.2 0.18/0.37 0.35/0.57 0.6/0.8 1/1'"
SAT = ("colorchannelmixer=rr=1.0701:rg=-0.0587:rb=-0.0114:gr=-0.0299:gg=1.0413:gb=-0.0114:"
       "br=-0.0299:bg=-0.0587:bb=1.0886")


def find_ffmpeg(given=None):
    for candidate in (given, os.environ.get("FFMPEG"), OWNER_FFMPEG):
        if candidate and os.path.isfile(candidate):
            return candidate
    found = shutil.which("ffmpeg")
    if found:
        return found
    sys.exit("ffmpeg not found: pass --ffmpeg or set FFMPEG")


def seconds(text):
    """'12.5', '1:02.5' or '0:01:02.5' in seconds."""
    parts = str(text).split(":")
    total = 0.0
    for p in parts:
        total = total * 60 + float(p)
    return total


# --- The eye tag ---------------------------------------------------------------------------

def tag_labels(corners):
    """Each frame's eye from its corner's brightness (0..255): 1 right (white), 0 left (black),
    -1 neither. Returns (labels, tagged): tagged when nearly every frame has a clear tag and
    both eyes are there."""
    labels = [1 if c > 200 else 0 if c < 30 else -1 for c in corners]
    clear = sum(1 for x in labels if x >= 0)
    tagged = bool(corners) and clear >= 0.95 * len(corners) and 1 in labels and 0 in labels
    return labels, tagged


def pick_frames(labels, eye, out_count, step):
    """The source frame for each output frame: at the end of each output slot (`step` source
    frames long), the newest frame of `eye`; before the first one, the first one. Never a
    frame of the other eye, never a blend."""
    picks = [i for i, x in enumerate(labels) if x == eye]
    if not picks:
        return []
    out = []
    j = 0
    for k in range(out_count):
        t = min(len(labels) - 1, (k + 1) * step - 1)
        while j + 1 < len(picks) and picks[j + 1] <= t:
            j += 1
        out.append(picks[j] if picks[j] <= t else picks[0])
    return out


# --- Cutting --------------------------------------------------------------------------------

def read_frames(ff, src, start, dur, brighten):
    import numpy as np
    vf = f"scale={W}:{H}:flags=lanczos"
    if brighten:
        vf += f":in_color_matrix=bt601:in_range=full,format=gbrp,{CURVE},{SAT}"
    vf += ",format=rgb24"
    run = subprocess.run([ff, "-v", "error", "-ss", str(seconds(start)), "-i", src, "-t", str(seconds(dur)),
                          "-vf", vf, "-r", str(SOURCE_FPS), "-f", "rawvideo", "-"], capture_output=True)
    if run.returncode != 0:
        sys.exit(f"ffmpeg could not read {src}: {run.stderr.decode(errors='replace').strip()}")
    rgb = np.frombuffer(run.stdout, np.uint8)
    if rgb.size < W * H * 3:
        sys.exit(f"no frames in {src} from {start} for {dur} s")
    return rgb[: rgb.size // (W * H * 3) * W * H * 3].reshape(-1, H, W, 3)


def write_gif(ff, frames, out, fps, width, max_bytes):
    """The GIF, as large as fits under max_bytes: fewer colours first, then narrower."""
    os.makedirs(os.path.dirname(os.path.abspath(out)) or ".", exist_ok=True)
    tries = [(width, c) for c in (128, 96, 64, 48, 32)]
    for w in (width * 7 // 8, width * 3 // 4):
        tries += [(w, 64), (w, 48), (w, 32)]
    size = 0
    for w, colours in tries:
        w -= w % 2
        graph = (f"scale={w}:-2:flags=lanczos,split[a][b];[a]palettegen=max_colors={colours}:stats_mode=full[p];"
                 f"[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle")
        run = subprocess.run([ff, "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
                              "-r", str(fps), "-i", "-", "-filter_complex", graph, "-loop", "0", "-y", out],
                             input=frames.tobytes(), capture_output=True)
        if run.returncode != 0:
            sys.exit(f"ffmpeg could not write {out}: {run.stderr.decode(errors='replace').strip()}")
        size = os.path.getsize(out)
        if size <= max_bytes:
            return w, colours, size
    return w, colours, size


def cut(ff, src, start, dur, out, eye="right", width=240, fps=15, max_kb=400, brighten=True, quiet=False):
    import numpy as np
    rgb = read_frames(ff, src, start, dur, brighten)
    corner = rgb[:, 0:3, 0:3, :].astype(np.float32).mean(axis=(1, 2, 3))
    labels, tagged = tag_labels([float(c) for c in corner])
    if not tagged:
        sys.exit(f"{src} at {start}: no eye tag in the corner. Record with eye_tag.txt in the game folder "
                 f"(docs/CONTROL-CLIPS.md); guessing the eye from the picture mixes them.")
    want = 1 if eye == "right" else 0
    step = SOURCE_FPS // fps
    picks = pick_frames(labels, want, len(rgb) // step, step)
    frames = np.stack([rgb[i] for i in picks]).copy()
    frames[:, 0:6, 0:6, :] = frames[:, 6:7, 6:7, :]  # the tag hidden
    w, colours, size = write_gif(ff, frames, out, fps, width, max_kb * 1024)
    if not quiet:
        note = "" if size <= max_kb * 1024 else f" (over {max_kb} KB: cut it shorter)"
        print(f"{os.path.basename(out)}: {len(frames)} frames at {fps} fps, {eye} eye "
              f"({len(set(picks))} distinct of {sum(1 for x in labels if x == want)}), {w} px, "
              f"{colours} colours, {size // 1024} KB{note}")
    return picks, labels


# --- The batch ------------------------------------------------------------------------------

def table_clips():
    """The clip names in ControlsTable.h."""
    path = os.path.join(ROOT, "src", "launcher", "ControlsTable.h")
    try:
        text = open(path, encoding="utf-8").read()
    except OSError:
        return set()
    return set(re.findall(r'L"([a-z0-9-]+\.gif)"', text))


def parse_batch(path):
    """[(clip, src, start, dur, line)] from the batch file."""
    base = os.path.dirname(os.path.abspath(path))
    out = []
    for number, line in enumerate(open(path, encoding="utf-8"), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        parts = shlex.split(line, posix=True)
        if len(parts) != 4:
            sys.exit(f"{path}:{number}: want `clipname src.mp4 start dur`, got: {line}")
        clip, src, start, dur = parts
        if not clip.endswith(".gif"):
            clip += ".gif"
        if not os.path.isabs(src):
            src = os.path.join(base, src)
        out.append((clip, src, start, dur, number))
    return out


def run_batch(ff, path, folder, args):
    known = table_clips()
    rows = parse_batch(path)
    if not rows:
        print(f"{path}: no clips listed yet")
        return
    for clip, src, start, dur, number in rows:
        if known and clip not in known:
            print(f"warning: {path}:{number}: {clip} is not a clip in ControlsTable.h")
        if not os.path.isfile(src):
            print(f"skip: {path}:{number}: no file {src}")
            continue
        cut(ff, src, start, dur, os.path.join(folder, clip), args.eye, args.width, args.fps, args.max_kb,
            not args.no_brighten)


# --- Self-test ------------------------------------------------------------------------------

def selftest(ff):
    """A fake tagged recording (left eye red, right eye blue, alternating; a dropped frame and a
    doubled one), cut: every frame of the clip must be the right eye's, and in order."""
    import numpy as np
    failures = 0

    def check(name, ok):
        nonlocal failures
        if not ok:
            failures += 1
            print("FAIL", name)

    # The pure parts.
    labels, tagged = tag_labels([255, 0, 250, 3, 255, 0])
    check("tag: labels", labels == [1, 0, 1, 0, 1, 0] and tagged)
    check("tag: none", not tag_labels([120] * 10)[1])
    check("tag: one eye only is not a tag", not tag_labels([255] * 10)[1])
    check("pick: newest of the eye", pick_frames([0, 1, 0, 1, 0, 1, 0, 1], 1, 2, 4) == [3, 7])
    check("pick: never the other eye", all(x % 2 == 1 for x in pick_frames([0, 1] * 30, 1, 15, 4)))
    check("pick: a doubled eye", pick_frames([0, 1, 1, 0, 0, 1, 0, 1], 1, 2, 4) == [2, 7])
    check("pick: before the first", pick_frames([0, 0, 0, 0, 0, 1, 0, 1], 1, 2, 4) == [5, 7])
    check("pick: no such eye", pick_frames([0, 0, 0], 1, 1, 4) == [])
    check("seconds", seconds("12.5") == 12.5 and seconds("1:02.5") == 62.5 and seconds("0:01:00") == 60)

    with tempfile.TemporaryDirectory() as tmp:
        n = 120
        eyes = [i % 2 for i in range(n)]
        eyes[40], eyes[41] = 1, 1  # a doubled right eye, as a hitch in the recording does
        frames = np.zeros((n, H, W, 3), np.uint8)
        for i, e in enumerate(eyes):
            frames[i, :, :] = (40, 40, 200) if e else (200, 40, 40)
            frames[i, 100:140, (i * 4) % (W - 40):(i * 4) % (W - 40) + 40] = 255  # moves on
            frames[i, 0:6, 0:6] = 255 if e else 0
        src = os.path.join(tmp, "fake.mkv")
        subprocess.run([ff, "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", "60",
                        "-i", "-", "-c:v", "ffv1", "-y", src], input=frames.tobytes(), check=True)
        out = os.path.join(tmp, "fake.gif")
        picks, labels = cut(ff, src, "0", "2", out, brighten=False, quiet=True)
        check("cut: the tag read", labels == eyes)
        check("cut: right eye only", all(eyes[i] == 1 for i in picks))
        check("cut: 15 fps", len(picks) == 30)
        check("cut: in order", picks == sorted(picks))
        check("cut: under 400 KB", os.path.getsize(out) <= 400 * 1024)
        raw = subprocess.run([ff, "-v", "error", "-i", out, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                             capture_output=True, check=True).stdout
        probe = subprocess.run([ff, "-v", "error", "-i", out, "-frames:v", "1", "-f", "null", "-"],
                               capture_output=True, text=True)
        check("cut: a GIF ffmpeg reads", probe.returncode == 0 and len(raw) > 0)
        width = 240
        height = len(raw) // 3 // width // 30 if raw else 0
        if height:
            gif = np.frombuffer(raw, np.uint8).reshape(-1, height, width, 3)
            body = gif[:, height - 10:, :, :].reshape(len(gif), -1, 3).mean(axis=1)
            check("cut: every frame blue (the right eye)", bool((body[:, 2] > body[:, 0] + 60).all()))
            check("cut: 240 px wide", True)
        else:
            check("cut: 240 px wide", False)
        # The batch file.
        batch = os.path.join(tmp, "clips.txt")
        with open(batch, "w", encoding="utf-8") as f:
            f.write("# clipname src start dur\n\ndraw-sword fake.mkv 0 1  # a note\n\"kunai.gif\" \"fake.mkv\" 0:00.5 1\n")
        rows = parse_batch(batch)
        check("batch: two rows", len(rows) == 2)
        check("batch: names", [r[0] for r in rows] == ["draw-sword.gif", "kunai.gif"])
        check("batch: paths from the file's folder", rows and rows[0][1] == os.path.join(tmp, "fake.mkv"))
        check("batch: times", rows and rows[1][2] == "0:00.5")
    names = table_clips()
    check("table: clip names read", "draw-sword.gif" in names)
    print(f"cut_control_clip selftest: {failures} failures")
    return failures == 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("src", nargs="?")
    parser.add_argument("start", nargs="?")
    parser.add_argument("dur", nargs="?")
    parser.add_argument("out", nargs="?")
    parser.add_argument("--batch", help="tools/control_clips.txt")
    parser.add_argument("--out", dest="folder", default=os.path.join(ROOT, "build", "clips_controls"),
                        help="the batch's clips folder (build/clips_controls)")
    parser.add_argument("--eye", choices=("right", "left"), default="right")
    parser.add_argument("--width", type=int, default=240)
    parser.add_argument("--fps", type=int, default=15, choices=(10, 12, 15, 20, 30, 60))
    parser.add_argument("--max-kb", type=int, default=400)
    parser.add_argument("--no-brighten", action="store_true")
    parser.add_argument("--ffmpeg")
    parser.add_argument("--selftest", action="store_true")
    args = parser.parse_args()
    ff = find_ffmpeg(args.ffmpeg)
    if args.selftest:
        sys.exit(0 if selftest(ff) else 1)
    if args.batch:
        run_batch(ff, args.batch, args.folder, args)
        return
    if not all((args.src, args.start, args.dur, args.out)):
        parser.error("give SRC START DUR OUT, or --batch FILE, or --selftest")
    cut(ff, args.src, args.start, args.dur, args.out, args.eye, args.width, args.fps, args.max_kb,
        not args.no_brighten)


if __name__ == "__main__":
    main()
