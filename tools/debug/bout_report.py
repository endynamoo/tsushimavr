"""One page on a bout, from its log (Markdown).

    python -I tools/debug/bout_report.py <tsushimavr.log> [--video bout.mp4 --start HH:MM:SS[.mmm]|auto]
                                         [--exe GhostOfTsushima.exe] [--asi tsushimavr.asi] [-o report.md]

Duration, crashes (each stack frame named), swings, real hits and why others missed, miss marks
(miss_mark.txt), fake attacks and pairs, hand-overs of Jin's body (finisher START/END), guards,
blocks, evades, attackers at once, arrows at Jin, deaths, drops, bow and gadget use, frame rate,
and every 'NOT ready' / 'not as expected' / 'FAILED' line once.

--start is the log's clock at the video's first frame: HH:MM:SS[.mmm]; or LOG=VIDEO, a moment
seen in both (12:18:23.205=10:45.1); or 'auto' (the default with --video): the line 'mark: switch
recording.txt appeared', which sync_marks.txt logs when the recording script makes recording.txt
(docs/DEBUG-TOOLS.md). Then each time also shows the video's time (v MM:SS.s), for clip.py.
"""
import argparse
import os
import statistics
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import botlog  # noqa: E402


class Video:
    def __init__(self, start_ms):
        self.start = start_ms

    def at(self, ms):
        if self.start is None or ms is None:
            return ''
        v = (ms - self.start) / 1000.0
        sign = '-' if v < 0 else ''
        v = abs(v)
        return f' (v {sign}{int(v // 60):02}:{v % 60:04.1f})'


def name_frame(module, offset, names, exe, asi):
    if module.lower().startswith('ghostoftsushima'):
        func = exe.func_at(offset) if exe else None
        return names.describe(offset, func)
    if module.lower() == 'tsushimavr.asi':
        if asi:
            f, strings = botlog.asi_strings(asi, offset)
            where = f'in function +0x{f[0]:X}' if f else 'no unwind entry'
            return where + ('; it logs: ' + ' | '.join(s[:70] for s in strings[:3]) if strings else '')
        return 'the mod (give --asi tsushimavr.asi of that build to name it)'
    return ''


def report(log, args):
    m = botlog.metrics(log)
    names = botlog.Names()
    exe = botlog.Pdata(args.exe) if args.exe else None
    asi = botlog.Pdata(args.asi) if args.asi else None
    start = botlog.parse_start(args.start, log)
    v = Video(start)
    out = []
    w = out.append
    w(f'# Bout report: {os.path.basename(log.path)}')
    w('')
    w(f'- Log: {log.path}')
    w(f'- Started {m["started"] or "?"}; lines {botlog.clock(m["first"])} to {botlog.clock(m["last"])}: '
      f'**{botlog.span(m["duration_ms"])}**, {m["lines"]} lines, {m["sessions"]} start(s) in the file')
    if args.video:
        w(f'- Video: {args.video}; its first frame is log time '
          f'{botlog.clock(start) if start is not None else "unknown (give --start)"}')
    if m['switches_on']:
        w(f'- Switch files the log names as ON: {", ".join(m["switches_on"])}')
    sync = m['sync_start']
    if sync:
        w(f'- Sync marks start at {sync.clock}{v.at(sync.ms)}: {sync.text}')
    w('')

    # Crashes
    w('## Crashes')
    if not m['crashes'] and not m['previous_crash']:
        w('None.')
    for c in m['crashes']:
        w(f'- **{c["clock"]}{v.at(c["ms"])}: {c["text"]}**')
        rows = []
        for n, module, offset in c['frames']:
            rows.append((f'#{n:02}', f'{module}+0x{offset:X}', name_frame(module, offset, names, exe, asi)))
        if rows:
            w('')
            w(botlog.md_table(rows, ['frame', 'where', 'name']))
            w('')
        if c['regs']:
            w('  Registers: ' + ' / '.join(c['regs']))
        before = [l for l in log.around(c['ms'], 1500, 0) if l.sub not in ('xr', 'crash', 'CRASH (unhandled)', 'stats', 'mesh')]
        if before:
            w('  The last lines before it:')
            w('')
            w('```')
            for l in before[-12:]:
                w(f'[{l.clock}] {l.sub}: {l.text[:200]}')
            w('```')
    for l in m['previous_crash']:
        w(f'- The start before this one: {l.text}')
    w('')

    # Swings and hits
    w('## Swings, hits and misses')
    speeds = m['real_hit_speeds']
    w(f'- Swings: about **{m["swings_highest"]}** (the highest swing number in the log; '
      f'{m["swings_seen"]} of them met something)')
    w(f'- Real hits: **{m["real_hits"]}**' + (f', at {statistics.median(speeds):.0f} cm/s median, '
                                              f'{max(speeds):.0f} at most' if speeds else '') +
      f'; health taken to 0 by hits: {m["kills_by_hits"]}')
    if m['miss_reasons']:
        w('- Why a blade that met someone did not hit:')
        w('')
        w(botlog.md_table(m['miss_reasons'].most_common(), ['reason', 'times']))
        w('')
    w(f'- L3 presses: {m["l3_presses"]}; miss marks: {len(m["miss_marks"])}')
    for mark in m['miss_marks']:
        w(f'  - mark {mark["n"]} at {botlog.clock(mark["ms"])}{v.at(mark["ms"])}: **{mark["verdict"]}**')
        w(f'    {mark["head"]}')
        context = [l for l in log.around(mark['ms'], 1500, 100, subs={'real hit', 'guard', 'fake attack', 'block', 'parry', 'dodge'})]
        for l in context[-8:]:
            w(f'    - [{l.clock}] {l.sub}: {l.text[:160]}')
    w('')

    # Enemies' answers
    w("## The enemies' answers to VR swings")
    w(f'- Fake attacks (a VR swing shown to the enemies as Jin\'s attack): **{m["fake_attacks"]}**; '
      f'outcomes: {dict(m["fake_outcomes"]) or "none"}')
    w(f'- Paired reactions started: {m["pairs_started"]}; planned reactions played: {m["pairs_played"]}')
    if m['game_chose']:
        w(f'- The game chose: {dict(m["game_chose"])}')
    w('')

    # Hand-overs
    w("## Hand-overs of Jin's body")
    for key, what in (('finisher', "the game's moves (finisher gate: finishers, counters, pairs)"),
                      ('roll', 'rolls (the game has his arms)')):
        spans = m[key + '_spans']
        w(f'- {what}: **{m[key + "_count"]}**, {botlog.span(m[key + "_total_ms"])} in all, '
          f'the longest {botlog.span(m[key + "_longest_ms"])}')
        for s, e, l in spans[:25]:
            dur = botlog.span(e - s) if e is not None else 'not ended in the log'
            w(f'  - {botlog.clock(s)}{v.at(s)}: {dur}')
        if len(spans) > 25:
            w(f'  - ... and {len(spans) - 25} more')
    if m['moves']:
        w('- How the game\'s moves went:')
        w('')
        w(botlog.md_table(m['moves'].most_common(), ['move', 'times']))
        w('')
    if m['arbiter']:
        w('- Combat arbiter (combat_trace.txt), by kind of line:')
        w('')
        w(botlog.md_table(m['arbiter'].most_common(12), ['line', 'times']))
        w('')
    if m['pace_over'] or m['pace_paired']:
        over = m['pace_over']
        w(f'- The pace while the game had his body: {len(over)} second(s) with more stretched steps than '
          f'free ones ({sum(n for _, n in over)} more in all; the game\'s own steps stretched'
          f'{": " + ", ".join(botlog.clock(t)[:8] + v.at(t) for t, _ in over[:10]) if over else ""}); '
          f'steps a pair moved him in, left as the game\'s: {m["pace_paired"]}')
    w('')

    # Guards and blocks
    w('## Guards, blocks and parries')
    if m['blocks']:
        w(botlog.md_table(m['blocks'].most_common(), ['what', 'times']))
        w('')
    else:
        w('No blocks or parries logged.')
    timing = m['lb_timing']
    if timing:
        before = [ms for _, _, ms in timing]
        inside = sum(1 for _, i, _ in timing if i)
        w('')
        w(f'- LB against an attack: {len(timing)} time(s), {inside} in its window and {len(timing) - inside} '
          f'before it; {statistics.median(before):.0f} ms before the blades meet (median; '
          f'{min(before)} to {max(before)})')
        for result in sorted({r for r, _, _ in timing}):
            values = [ms for r, _, ms in timing if r == result]
            w(f'  - {result}: {len(values)}, {statistics.median(values):.0f} ms before they meet (median)')
    if m['guard_windows']:
        w('')
        w("- What the game chose for VR swings, and the enemy's guard window then: " +
          ', '.join(f'{k}: {c}' for k, c in m['guard_windows'].most_common()))
    if m['deflects']:
        w('')
        w('- The blade met an open guard (the deflect at contact): ' +
          ', '.join(f'{k}: {c}' for k, c in m['deflects'].most_common()))
    interesting =[(k, c) for k, c in m['guard'].most_common() if 'ready' not in k and 'watching for' not in k]
    if interesting:
        w('')
        w("The enemies' guards (guard: lines, by kind):")
        w('')
        w(botlog.md_table(interesting[:12], ['line', 'times']))
    w('')

    # Evades
    w('## Evades')
    w(', '.join(f'{k}: {c}' for k, c in m['evades'].most_common()) or 'None logged.')
    if m['evade_why']:
        w('')
        w('- Why not: ' + ', '.join(f'{k}: {c}' for k, c in m['evade_why'].most_common()))
    w('')

    # Attackers at once
    w('## Attackers at once')
    w(f'- From the wave trace (members told 3 attack or 4 attacking, all directors): most at once '
      f'**{m["attacking_peak"]}**' + (f' at {m["attacking_peak_at"]}' if m['attacking_peak_at'] else '') +
      ('' if m['attacking_timeline'] else ' (no wave_trace.txt lines)'))
    if m['census_attacking_peak'] is not None:
        w(f'- From the enemy census: most attacking at once **{m["census_attacking_peak"]}**')
    if m['waves']:
        w(f'- Waves: {dict(m["waves"])}')
    tl = m['attacking_timeline']
    if tl:
        buckets = {}
        for ms, n in tl:
            k = ms // 10000
            buckets[k] = max(buckets.get(k, 0), n)
        busy = [(k, n) for k, n in sorted(buckets.items()) if n > 0]
        if busy:
            line = ', '.join(f'{botlog.clock(k * 10000)[:8]}{v.at(k * 10000)} {n}' for k, n in busy[:40])
            w(f'- The most at once in each 10 s that had any: {line}' + (' ...' if len(busy) > 40 else ''))
    helped = m['help_after_hit']
    if helped:
        soon = sorted(x for x in helped if x is not None)
        w(f'- After a VR hit on an enemy, another enemy\'s attack at Jin started within 3 s after '
          f'**{len(soon)} of {len(helped)}** hits' +
          (f' (median {statistics.median(soon):.0f} ms, within 1 s {sum(1 for x in soon if x <= 1000)})'
           if soon else ''))
    gaps = m['enemy_attack_gaps']
    if gaps:
        w(f'- Time between enemy attacks at Jin (under 10 s): median {statistics.median(gaps):.0f} ms, '
          f'under 1 s {sum(1 for g in gaps if g < 1000)} of {len(gaps)}')
    w('')

    # Arrows
    w('## Arrows at Jin (archer timing)')
    gaps = m['arrow_gaps_ms']
    w(f'- Arrows at Jin: **{m["arrows_at_jin"]}**; outcomes {dict(m["arrow_outcomes"]) or "none"}; '
      f'most in flight at once {m["arrows_at_once"]}')
    if gaps:
        w(f'- Time between arrows: median {statistics.median(gaps) / 1000:.1f} s, shortest '
          f'{min(gaps) / 1000:.2f} s, longest {max(gaps) / 1000:.1f} s')
    w('')

    # Deaths, drops
    w('## Deaths, revivals, drops and pickups')
    w(f'- Jin died {len(m["deaths"])} time(s)' + (': ' + ', '.join(l.clock + v.at(l.ms) for l in m['deaths']) if m['deaths'] else '') +
      f'; came back {len(m["revivals"])} time(s)')
    if m['drops']:
        w(f'- {dict(m["drops"])}')
    w('')

    # Bow and gadgets
    w('## Bow and gadgets')
    w(', '.join(f'{k}: {c}' for k, c in m['bow'].most_common()) or 'None used.')
    w('')

    # Frame rate
    w('## Frame rate')
    w(f'- Headset loop: {botlog.fps_text(m["xr_fps"])}')
    w(f'- Game presents: {botlog.fps_text(m["present_fps"])}')
    w('')

    # Inputs
    w('## Buttons')
    w(', '.join(f'{k} {c}' for k, c in m['inputs'].most_common()) or 'None logged.')
    w('')

    # Problems
    w("## 'NOT ready', 'not as expected', 'FAILED' and the like (each kind once)")
    if not m['problems']:
        w('None.')
    for key, (l, count) in m['problems'].items():
        w(f'- {l.clock}{v.at(l.ms)} x{count}: {l.sub}: {l.text[:220]}')
    w('')

    if m['switch_changes']:
        w('## Switch files that came or went (sync_marks.txt)')
        for l in m['switch_changes']:
            w(f'- {l.clock}{v.at(l.ms)}: {l.text}')
        w('')
    return '\n'.join(out)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('log')
    p.add_argument('--video', help='the bout\'s recording (only named in the report; see clip.py)')
    p.add_argument('--start', help="log time of the video's first frame: HH:MM:SS[.mmm], LOG=VIDEO, or 'auto'")
    p.add_argument('--exe', help="the game's exe of that build, to name crash frames by function")
    p.add_argument('--asi', help='tsushimavr.asi of that build, to name the mod\'s crash frames')
    p.add_argument('-o', '--out', help='write the report here (default: print it)')
    args = p.parse_args()
    if args.video and not args.start:
        args.start = 'auto'
    text = report(botlog.Log(args.log), args)
    if args.out:
        with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text + '\n')
        print(f'wrote {args.out}')
    else:
        sys.stdout.reconfigure(encoding='utf-8')
        print(text)


if __name__ == '__main__':
    main()
