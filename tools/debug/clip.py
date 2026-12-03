"""Cuts a clip of a bout's video around a moment of its log, for review or Discord.

    python -I tools/debug/clip.py <video.mp4> --at HH:MM:SS[.mmm] --start HH:MM:SS[.mmm]
                                  [--before 3 --after 3] [--gif] [--bright] [-o out/prefix]

--at is a time from the log (a crash, a miss mark, a hand-over: bout_report.py lists them);
--start is the log's time at the video's first frame: HH:MM:SS[.mmm], or LOG=VIDEO (a moment seen
in both, 12:18:23.205=10:45.1), or 'auto' with --log (the 'recording.txt appeared' mark:
docs/DEBUG-TOOLS.md).
Writes <prefix>.mp4 (1920 wide, H.264, BT.709, under 9.5 MB), with --gif <prefix>.gif (640
wide, the highest frame rate and colours under 9.5 MB), and <prefix>-sheet.png: 24 frames of
the clip in a grid, the one at --at boxed in red. --bright lifts the dark recordings with the
curve of the clips of 2026-12-03 (gifwork/prod.sh). Needs ffmpeg and ffprobe on the PATH (or
--ffmpeg). The video is only read.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import botlog  # noqa: E402

LIMIT = 9_500_000  # bytes: under Discord's 10 MB
CURVE = "curves=interp=pchip:m='0/0 0.02/0.035 0.08/0.2 0.18/0.37 0.35/0.57 0.6/0.8 1/1'"
SAT = ('colorchannelmixer=rr=1.0701:rg=-0.0587:rb=-0.0114:gr=-0.0299:gg=1.0413:gb=-0.0114:'
       'br=-0.0299:bg=-0.0587:bb=1.0886')
GIF_TRIES = [(30, 256), (30, 192), (25, 256), (25, 192), (20, 256), (20, 192), (20, 160), (20, 128), (15, 256),
             (15, 128), (12, 128)]
SHEET_COLUMNS, SHEET_ROWS, SHEET_WIDTH = 6, 4, 384


def window(at_ms, start_ms, before, after):
    """(seek s, length s, the mark's place in the clip s) for a log time and the video's start."""
    offset = (at_ms - start_ms) / 1000.0
    if offset < 0:
        raise ValueError(f'--at is {-offset:.1f} s before the video starts')
    seek = max(0.0, offset - before)
    return seek, (offset + after) - seek, offset - seek


def color_in(args):
    return f'in_color_matrix={args.matrix}:in_range={args.range}'


def look(args):
    """The filters after scaling: the curve and saturation, or nothing."""
    return f',format=gbrp,{CURVE},{SAT}' if args.bright else ''


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f'{os.path.basename(cmd[0])} failed: {r.stderr.strip()[-600:]}')
    return r.stdout


def probe(ffprobe, path):
    out = run([ffprobe, '-v', 'error', '-select_streams', 'v:0', '-show_entries',
               'stream=width,height,r_frame_rate:format=duration', '-of', 'json', path])
    j = json.loads(out)
    s = j['streams'][0]
    num, den = (int(x) for x in s['r_frame_rate'].split('/'))
    return int(s['width']), int(s['height']), num / max(den, 1), float(j['format'].get('duration', 0))


def make_mp4(args, seek, length, out):
    rate = min(20000, int(64000 / max(length, 0.1)))  # kbit/s: about 8 MB for the clip
    for _ in range(6):
        vf = (f'scale=1920:-2:flags=lanczos:{color_in(args)}{look(args)},'
              'scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,'
              'setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv')
        run([args.ffmpeg, '-hide_banner', '-v', 'error', '-ss', f'{seek:.3f}', '-i', args.video, '-t', f'{length:.3f}',
             '-vf', vf, '-c:v', 'libx264', '-preset', 'slow', '-crf', '18', '-maxrate', f'{rate}k',
             '-bufsize', f'{rate}k', '-profile:v', 'high', '-pix_fmt', 'yuv420p', '-colorspace', 'bt709',
             '-color_primaries', 'bt709', '-color_trc', 'bt709', '-color_range', 'tv', '-movflags', '+faststart',
             '-an', '-y', out])
        size = os.path.getsize(out)
        if size < LIMIT:
            return size, rate
        rate = rate * 8 // 10
    return size, rate


def make_gif(args, seek, length, out, work):
    middle = os.path.join(work, 'clip_640.mkv')
    run([args.ffmpeg, '-hide_banner', '-v', 'error', '-ss', f'{seek:.3f}', '-i', args.video, '-t', f'{length:.3f}',
         '-vf', f'scale=640:-2:flags=lanczos:{color_in(args)}{look(args)}', '-c:v', 'ffv1', '-y', middle])
    try_path = os.path.join(work, 'try.gif')
    try:
        for fps, colours in GIF_TRIES:
            rate = 'null' if fps >= 30 else f'fps={fps}'
            run([args.ffmpeg, '-hide_banner', '-v', 'error', '-i', middle, '-filter_complex',
                 f'[0:v]{rate},split[a][b];[a]palettegen=max_colors={colours}:stats_mode=full[p];'
                 f'[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle', '-y', try_path])
            size = os.path.getsize(try_path)
            if size < LIMIT:
                shutil.move(try_path, out)
                return size, fps, colours
        return None
    finally:
        for p in (middle, try_path):
            if os.path.exists(p):
                os.remove(p)


def make_sheet(args, seek, length, mark, out, width, height):
    count = SHEET_COLUMNS * SHEET_ROWS
    tile_h = int(round(SHEET_WIDTH * height / width / 2)) * 2
    k = min(count - 1, max(0, int(mark / length * count)))
    x, y = (k % SHEET_COLUMNS) * SHEET_WIDTH, (k // SHEET_COLUMNS) * tile_h
    vf = (f'fps={count / length:.6f},scale={SHEET_WIDTH}:{tile_h}:flags=lanczos:{color_in(args)}{look(args)},'
          f'format=rgb24,tile={SHEET_COLUMNS}x{SHEET_ROWS},drawbox=x={x}:y={y}:w={SHEET_WIDTH}:h={tile_h}:color=red:t=6')
    run([args.ffmpeg, '-hide_banner', '-v', 'error', '-ss', f'{seek:.3f}', '-i', args.video, '-t', f'{length:.3f}',
         '-vf', vf, '-frames:v', '1', '-y', out])
    return k


def repeats(args, seek, length):
    """Frames that repeat the one before (a stutter in the recording): mean luma change < 0.3."""
    out = run([args.ffmpeg, '-hide_banner', '-v', 'error', '-ss', f'{seek:.3f}', '-i', args.video, '-t', f'{length:.3f}',
               '-vf', 'scale=160:-2:flags=area,format=gray,tblend=all_mode=difference,signalstats,'
                      'metadata=print:key=lavfi.signalstats.YAVG:file=-', '-f', 'null', '-'])
    values = [float(v) for v in re.findall(r'YAVG=([\d.]+)', out)]
    return sum(1 for v in values if v < 0.3), len(values)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('video')
    p.add_argument('--at', required=True, help='the moment, as the log has it (HH:MM:SS[.mmm])')
    p.add_argument('--start', required=True,
                   help="the log's time at the video's first frame: HH:MM:SS[.mmm], LOG=VIDEO, or auto (with --log)")
    p.add_argument('--log', help="the bout's log, for --start auto")
    p.add_argument('--before', type=float, default=3.0, help='seconds before --at (default 3)')
    p.add_argument('--after', type=float, default=3.0, help='seconds after --at (default 3)')
    p.add_argument('--gif', action='store_true', help='a GIF too')
    p.add_argument('--bright', action='store_true', help='lift the dark recording (the curve of prod.sh)')
    p.add_argument('--no-mp4', action='store_true', help='only the GIF and the sheet')
    p.add_argument('--matrix', default='bt601', help='the recording\'s colour matrix (default bt601)')
    p.add_argument('--range', default='full', help='the recording\'s range (default full)')
    p.add_argument('--ffmpeg', default=shutil.which('ffmpeg') or 'ffmpeg')
    p.add_argument('-o', '--out', help='output prefix (default: next to the video, <name>_<HHMMSS>)')
    args = p.parse_args()
    if not (os.path.isfile(args.ffmpeg) or shutil.which(args.ffmpeg)):
        sys.exit('ffmpeg was not found: put its folder on the PATH, or give --ffmpeg <path to ffmpeg.exe>')
    ffprobe = os.path.join(os.path.dirname(args.ffmpeg), 'ffprobe' + os.path.splitext(args.ffmpeg)[1]) \
        if os.path.dirname(args.ffmpeg) else (shutil.which('ffprobe') or 'ffprobe')
    at = botlog.parse_clock(args.at)
    start = botlog.parse_start(args.start, botlog.Log(args.log) if args.log else None)
    if start is None:
        sys.exit("--start auto found no 'recording.txt appeared' or 'mark: 0' line (give --log, or a time)")
    seek, length, mark = window(at, start, args.before, args.after)
    width, height, fps, duration = probe(ffprobe, args.video)
    if duration and seek >= duration:
        sys.exit(f'--at is {seek:.1f} s into a video of {duration:.1f} s')
    length = min(length, duration - seek) if duration else length
    stem = os.path.splitext(os.path.basename(args.video))[0]
    prefix = args.out or os.path.join(os.path.dirname(os.path.abspath(args.video)),
                                      f'{stem}_{botlog.clock(at)[:8].replace(":", "")}')
    os.makedirs(os.path.dirname(os.path.abspath(prefix)) or '.', exist_ok=True)
    work = os.path.dirname(os.path.abspath(prefix))
    print(f'{args.video}: {width}x{height} at {fps:.2f} fps; log {botlog.clock(at)} is {seek + mark:.2f} s in; '
          f'the clip is {seek:.2f} s + {length:.2f} s{" (bright)" if args.bright else ""}')
    if not args.no_mp4:
        size, rate = make_mp4(args, seek, length, prefix + '.mp4')
        print(f'  {prefix}.mp4: {size / 1e6:.2f} MB (at most {rate} kbit/s){"" if size < LIMIT else "  OVER 9.5 MB"}')
    if args.gif:
        got = make_gif(args, seek, length, prefix + '.gif', work)
        if got:
            print(f'  {prefix}.gif: {got[0] / 1e6:.2f} MB, {got[1]} fps, {got[2]} colours')
        else:
            print('  the GIF did not fit in 9.5 MB at 12 fps: make the clip shorter (--before/--after)')
    k = make_sheet(args, seek, length, mark, prefix + '-sheet.png', width, height)
    print(f'  {prefix}-sheet.png: {SHEET_COLUMNS * SHEET_ROWS} frames, {length / (SHEET_COLUMNS * SHEET_ROWS):.2f} s apart; '
          f'--at is frame {k + 1} (row {k // SHEET_COLUMNS + 1}, column {k % SHEET_COLUMNS + 1}), boxed in red')
    same, frames = repeats(args, seek, length)
    print(f'  repeated frames in the recording: {same} of {frames}')


if __name__ == '__main__':
    main()
