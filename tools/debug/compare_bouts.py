"""The same bout metrics side by side, for an A/B test (Markdown).

    python -I tools/debug/compare_bouts.py <log A> <log B> [<log C> ...] [--per-minute] [-o compare.md]

Each column is one log (bout_report.py has the details of one). --per-minute divides the
counts by each bout's length, so bouts of different lengths compare.
"""
import argparse
import os
import statistics
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import botlog  # noqa: E402


def rows(m, per_minute):
    minutes = max(m['duration_ms'] / 60000.0, 1e-9)

    def n(x):
        return f'{x / minutes:.2f}' if per_minute else str(x)

    def med(values, fmt='{:.0f}'):
        return fmt.format(statistics.median(values)) if values else '-'

    hit_speeds = m['real_hit_speeds']
    gaps = m['arrow_gaps_ms']
    out = [
        ('length', botlog.span(m['duration_ms'])),
        ('crashes', str(len(m['crashes'])) + (' at ' + ', '.join(c['at'] or '?' for c in m['crashes']) if m['crashes'] else '')),
        ('swings (highest number)', n(m['swings_highest'])),
        ('real hits', n(m['real_hits'])),
        ('real hit speed, median cm/s', med(hit_speeds)),
        ('health taken to 0 by hits', n(m['kills_by_hits'])),
        ('refused: only a flick/poke', n(m['miss_reasons'].get('only a flick', 0) + m['miss_reasons'].get('only a poke', 0))),
        ('refused: other reasons', n(sum(c for k, c in m['miss_reasons'].items() if not k.startswith('only a')))),
        ('miss marks (L3)', n(len(m['miss_marks']))),
        ('fake attacks', n(m['fake_attacks'])),
        ('fake attacks Blocked', n(m['fake_outcomes'].get('Blocked', 0))),
        ('paired reactions started', n(m['pairs_started'])),
        ("hand-overs (the game's moves)", n(m['finisher_count'])),
        ('hand-over time, s', f"{m['finisher_total_ms'] / 1000:.1f}"),
        ('longest hand-over, s', f"{m['finisher_longest_ms'] / 1000:.1f}"),
        ('rolls', n(m['roll_count'])),
        ('blocks and parries (LB for an attack)', n(sum(c for k, c in m['blocks'].items() if k.startswith('LB for an attack')))),
        ('sword slipped after a block', n(m['blocks'].get('the sword slipped after a block', 0))),
        ('LB before the blades meet, median ms', med([ms for _, _, ms in m['lb_timing']])),
        ("VR swings met an open guard window", n(sum(c for k, c in m['guard_windows'].items() if k.endswith('OPEN')))),
        ('deflects at contact started', n(sum(c for k, c in m['deflects'].items() if k.startswith('started')))),
        ('open guard met, no pair planned', n(sum(c for k, c in m['deflects'].items() if k.startswith('no pair')))),
        ('evades', n(sum(c for k, c in m['evades'].items() if k.startswith('evaded')))),
        ('asked to evade, did not', n(m['evades'].get('did not evade', 0))),
        ('VR hits answered by another attack within 3 s',
         f"{sum(1 for x in m['help_after_hit'] if x is not None)} of {len(m['help_after_hit'])}"),
        ('time between enemy attacks at Jin, median ms', med(m['enemy_attack_gaps'])),
        ("pace: seconds that stretched the game's steps", str(len(m['pace_over']))),
        ('attackers at once, most (wave trace)', str(m['attacking_peak'])),
        ('attackers at once, most (census)', '-' if m['census_attacking_peak'] is None else str(m['census_attacking_peak'])),
        ('melee waves widened', n(m['waves'].get('melee waves widened', 0))),
        ('arrows at Jin', n(m['arrows_at_jin'])),
        ('arrows that hit Jin', n(m['arrow_outcomes'].get('HIT Jin', 0) + m['arrow_outcomes'].get('HIT Jin after LB', 0))),
        ('arrows deflected', n(m['arrow_outcomes'].get('deflected', 0))),
        ('time between arrows, median s', med(gaps, '{:.0f}') if not gaps else f'{statistics.median(gaps) / 1000:.1f}'),
        ('arrows in flight at once, most', str(m['arrows_at_once'])),
        ('deaths', n(len(m['deaths']))),
        ('headset fps, median', med(m['xr_fps'], '{:.1f}')),
        ('headset fps, 5% low', f"{sorted(m['xr_fps'])[len(m['xr_fps']) // 20]:.1f}" if m['xr_fps'] else '-'),
        ('NOT ready / FAILED kinds', str(len(m['problems']))),
    ]
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('logs', nargs='+')
    p.add_argument('--per-minute', action='store_true', help='counts a minute of each bout')
    p.add_argument('-o', '--out')
    args = p.parse_args()
    columns = []
    for path in args.logs:
        columns.append((os.path.basename(path), rows(botlog.metrics(botlog.Log(path)), args.per_minute)))
    header = ['metric' + (' (a minute)' if args.per_minute else '')] + [name for name, _ in columns]
    table = []
    for i, (label, _) in enumerate(columns[0][1]):
        table.append([label] + [col[i][1] for _, col in columns])
    text = '# Bouts compared\n\n' + botlog.md_table(table, header) + '\n'
    if args.out:
        with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
        print(f'wrote {args.out}')
    else:
        sys.stdout.reconfigure(encoding='utf-8')
        print(text)


if __name__ == '__main__':
    main()
