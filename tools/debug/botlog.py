"""Shared parsing for the debug tools (docs/DEBUG-TOOLS.md): the mod's log, bout metrics, and
names for game and mod code offsets.

The log is tsushimavr.log's format: a header, then '[HH:MM:SS.mmm] subsystem: text'. Lines are
not always in time order (the crash handler writes its lines through its own handle), so times
are kept as written; only a wrap past midnight is unwound.

Nothing here runs code from a log, a dump or an exe: they are read as data. No network.
"""
import bisect
import collections
import os
import re
import statistics

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))

LINE = re.compile(r'^\[(\d\d):(\d\d):(\d\d)\.(\d{3})\] ([^:\[\]]{1,40}?): ?(.*)$')
STARTED = re.compile(r'^started (\d{4}-\d\d-\d\d) (\d\d:\d\d:\d\d)')
DAY_MS = 24 * 3600 * 1000

Line = collections.namedtuple('Line', 'n ms clock sub text')


def parse_clock(text):
    """'HH:MM:SS', 'HH:MM:SS.mmm' or 'MM:SS' (or plain seconds) -> ms."""
    text = text.strip()
    if re.fullmatch(r'\d+(\.\d+)?', text):
        return int(round(float(text) * 1000))
    parts = text.split(':')
    if not 2 <= len(parts) <= 3:
        raise ValueError(f'not a time: {text!r}')
    parts = [float(p) for p in parts]
    if len(parts) == 2:
        parts.insert(0, 0.0)
    h, m, s = parts
    return int(round(((h * 60 + m) * 60 + s) * 1000))


def parse_start(text, log=None):
    """The log's time at a video's first frame, in ms, from:
    'HH:MM:SS[.mmm]'  the log time itself;
    'LOG=VIDEO'       a moment seen in both, e.g. '12:18:23.205=10:45.1' (log time = video time);
    'auto'            the line 'mark: switch recording.txt appeared' (the recording script makes
                      recording.txt as it starts), else the sync marks' start ('mark: 0').
    None if 'auto' finds nothing."""
    if text is None:
        return None
    text = text.strip()
    if text == 'auto':
        if log is None:
            return None
        for l in log.lines:
            if l.sub == 'mark' and l.text.startswith('switch recording.txt appeared'):
                return l.ms
        for l in log.lines:
            if l.sub == 'mark' and l.text.startswith('0 (sync marks start'):
                return l.ms
        return None
    if '=' in text:
        at_log, at_video = text.split('=', 1)
        return parse_clock(at_log) - parse_clock(at_video)
    return parse_clock(text)


def clock(ms):
    """ms (since midnight, may pass 24 h) -> 'HH:MM:SS.mmm'."""
    ms = int(round(ms)) % DAY_MS
    h, rest = divmod(ms, 3600000)
    m, rest = divmod(rest, 60000)
    s, milli = divmod(rest, 1000)
    return f'{h:02}:{m:02}:{s:02}.{milli:03}'


def span(ms):
    """A duration in ms -> '1 h 02 min', '3 min 05 s', '4.2 s'."""
    s = ms / 1000.0
    if s >= 3600:
        return f'{int(s // 3600)} h {int(s % 3600 // 60):02} min'
    if s >= 60:
        return f'{int(s // 60)} min {int(s % 60):02} s'
    return f'{s:.1f} s'


class Log:
    def __init__(self, path=None, text=None):
        self.path = path
        if text is None:
            with open(path, encoding='utf-8', errors='replace') as f:
                text = f.read()
        self.started = None  # 'YYYY-MM-DD HH:MM:SS' of the first session in the file
        self.sessions = 0
        self.lines = []
        base = 0
        top = None
        for n, raw in enumerate(text.splitlines(), 1):
            raw = raw.rstrip('\r')
            m = STARTED.match(raw)
            if m:
                self.sessions += 1
                self.started = self.started or f'{m.group(1)} {m.group(2)}'
                continue
            m = LINE.match(raw)
            if not m:
                continue
            ms = ((int(m.group(1)) * 60 + int(m.group(2))) * 60 + int(m.group(3))) * 1000 + int(m.group(4))
            if top is not None and ms + base < top - DAY_MS // 2:
                base += DAY_MS  # past midnight
            ms += base
            top = ms if top is None else max(top, ms)
            self.lines.append(Line(n, ms, clock(ms), m.group(5).strip(), m.group(6)))

    @property
    def first(self):
        return min((l.ms for l in self.lines), default=0)

    @property
    def last(self):
        return max((l.ms for l in self.lines), default=0)

    def sub(self, *names):
        names = set(names)
        return [l for l in self.lines if l.sub in names]

    def grep(self, pattern, subs=None):
        rx = re.compile(pattern)
        return [l for l in self.lines if (subs is None or l.sub in subs) and rx.search(l.text)]

    def around(self, ms, before=1500, after=200, subs=None):
        return [l for l in self.lines if ms - before <= l.ms <= ms + after and (subs is None or l.sub in subs)]


def shape(text):
    """A line with its numbers and addresses taken out: lines of one kind look the same."""
    text = re.sub(r'0x[0-9A-Fa-f]+', 'H', text)
    text = re.sub(r'\b[0-9A-F]{6,}\b', 'H', text)
    text = re.sub(r'-?\d+(\.\d+)?', 'N', text)
    return text


# --- Bout metrics ---------------------------------------------------------------------------

PROBLEM = re.compile(r'NOT ready|not as expected|FAILED|NOT hooked|NOT installed|cannot be read|'
                     r'did NOT|could not|vigem update failed')
CRASH = re.compile(r'^(0x[0-9A-Fa-f]+) \(([^)]*)\) at ([^,\s]+)(?:, (reading|writing|executing) (0x[0-9A-Fa-f]+))?'
                   r'(?:, thread (\d+))?')
FRAME = re.compile(r'^\s*#(\d+) (\S+)\+0x([0-9A-Fa-f]+)')
MEMBER = re.compile(r'\[([0-9A-F]+) r(-?\d+) i(-?\d+) s(-?\d+) hp(-?[\d.]+) (-?[\d.]+)m\]')
FPS = re.compile(r'loop frame avg=([\d.]+) ms \(([\d.]+) fps\)')
PRESENT = re.compile(r'present fps=([\d.]+)')


def _num(text, rx, group=1, cast=float):
    m = re.search(rx, text)
    return cast(m.group(group)) if m else None


def _spans(lines, start_rx, end_rx, last_ms):
    """START/END pairs -> [(start ms, end ms or None, start line)]."""
    out = []
    open_at = None
    for l in lines:
        if re.search(start_rx, l.text):
            if open_at is not None:
                out.append((open_at.ms, l.ms, open_at))
            open_at = l
        elif re.search(end_rx, l.text) and open_at is not None:
            out.append((open_at.ms, l.ms, open_at))
            open_at = None
    if open_at is not None:
        out.append((open_at.ms, None, open_at))
    return out


def metrics(log):
    """Everything a bout report or an A/B comparison shows, from one log."""
    L = log.lines
    m = collections.OrderedDict()
    m['first'] = log.first
    m['last'] = log.last
    m['duration_ms'] = log.last - log.first
    m['sessions'] = log.sessions
    m['lines'] = len(L)
    m['started'] = log.started
    # Switches seen on (the mod logs '<file>.txt ... ON').
    switches = set()
    for l in L:
        for f in re.findall(r'\b([a-z0-9_]+\.txt)\b[^.]{0,40}?\bON\b', l.text):
            switches.add(f)
        mm = re.match(r'debug: (\S+\.txt) ON', l.sub + ': ' + l.text)
        if mm:
            switches.add(mm.group(1))
    m['switches_on'] = sorted(switches)

    # Crashes: the handler's block, and starts that the next start says crashed.
    crashes = []
    for i, l in enumerate(L):
        if l.sub == 'CRASH (unhandled)':
            c = CRASH.match(l.text)
            frames = []
            regs = []
            for k in L[i + 1:i + 60]:
                if k.sub != 'crash':
                    continue
                f = FRAME.match(k.text)
                if f:
                    frames.append((int(f.group(1)), f.group(2), int(f.group(3), 16)))
                elif re.match(r'r[a-z0-9]+=', k.text):
                    regs.append(k.text)
                elif k.text.startswith('minidump written') or k.text.startswith('please send'):
                    break
            crashes.append({'ms': l.ms, 'clock': l.clock, 'text': l.text,
                            'code': c.group(1) if c else None, 'what': c.group(2) if c else None,
                            'at': c.group(3) if c else None, 'access': (c.group(4), c.group(5)) if c and c.group(4) else None,
                            'thread': c.group(6) if c else None, 'frames': frames, 'regs': regs})
    m['crashes'] = crashes
    m['previous_crash'] = [l for l in L if l.sub == 'launch' and 'crashed' in l.text]

    # Swings and real hits.
    swing_numbers = [int(x) for l in L if l.sub in ('real hit', 'guard', 'finisher')
                     for x in re.findall(r'\bswing (\d+)\b', l.text)]
    m['swings_highest'] = max(swing_numbers, default=0)
    m['swings_seen'] = len(set(swing_numbers))
    hits = [l for l in L if l.sub == 'real hit' and re.match(r'swing \d+ id \d+ target', l.text)]
    m['real_hits'] = len(hits)
    m['real_hit_speeds'] = [v for v in (_num(l.text, r'at (\d+) cm/s') for l in hits) if v is not None]
    kills = [l for l in L if l.sub == 'real hit' and re.search(r'went from [\d.]+ to 0\.00 health', l.text)]
    m['kills_by_hits'] = len(kills)
    misses = collections.Counter()
    for l in L:
        if l.sub == 'real hit':
            mm = re.match(r'none, (only a (?:flick|poke)|[^(]+?) \(', l.text)
            if mm:
                misses[mm.group(1).strip()] += 1
            mm = re.match(r'swing \d+ at \S+ not meant: (.+?) at \d+ cm/s', l.text)
            if mm:
                misses['not meant: ' + mm.group(1)] += 1
        elif l.sub == 'guard':
            if re.search(r'is stopped by (a thing|the shield)', l.text):
                misses['stopped by his guard (shield or weapon)'] += 1
    m['miss_reasons'] = misses
    # Miss marks (miss_mark.txt).
    marks = []
    for l in L:
        mm = re.match(r'miss mark (\d+): verdict: (.*)', l.sub + ': ' + l.text)
        if mm:
            head = next((k for k in L if k.sub.startswith('miss mark ' + mm.group(1)) and 'L3 at' in k.text), None)
            marks.append({'n': int(mm.group(1)), 'ms': head.ms if head else l.ms, 'verdict': mm.group(2),
                          'head': head.text if head else ''})
    m['miss_marks'] = marks
    m['l3_presses'] = sum(1 for l in L if l.sub == 'input' and l.text.startswith('L3 pressed'))

    # Fake attacks and pairs.
    fakes = [l for l in L if l.sub == 'fake attack' and l.text.startswith('Jin attacks')]
    m['fake_attacks'] = len(fakes)
    m['fake_outcomes'] = collections.Counter(
        (_num(l.text, r'outcome -?\d+ (\w+)', cast=str) or '?') for l in fakes)
    m['pairs_started'] = sum(1 for l in fakes if 'paired reaction STARTED' in l.text)
    m['pairs_played'] = sum(1 for l in L if l.sub == 'fake attack' and 'PLAYS his planned reaction' in l.text)
    m['game_chose'] = collections.Counter(
        _num(l.text, r'the game chose -?\d+ (\w+)', cast=str) for l in L
        if l.sub == 'fake attack' and 'the game chose' in l.text)

    # Hand-overs: the game's moves (finisher gate) and rolls.
    for key, sub, start, end in (('finisher', 'finisher', r'^START', r'^END'), ('roll', 'roll', r'^START', r'^END')):
        spans = _spans([l for l in L if l.sub == sub], start, end, log.last)
        done = [(e - s) for s, e, _ in spans if e is not None]
        m[key + '_spans'] = spans
        m[key + '_count'] = len(spans)
        m[key + '_total_ms'] = sum(done)
        m[key + '_longest_ms'] = max(done, default=0)
    m['moves'] = collections.Counter()
    for l in L:
        if l.sub == 'finisher':
            mm = re.match(r"the game's ([\w -]+?) (landed|: it did not land|: X started nothing|ended by|was not offered)", l.text)
            if mm:
                m['moves'][f'{mm.group(1)} {mm.group(2).lstrip(": ")}'] += 1
    m['arbiter'] = collections.Counter(shape(l.text)[:90] for l in L if l.sub in ('arbiter', 'combat', 'combat trace'))

    # Guards, blocks, parries.
    m['guard'] = collections.Counter(shape(l.text)[:80] for l in L if l.sub == 'guard')
    blocks = collections.Counter()
    for l in L:
        if l.sub == 'parry':
            mm = re.search(r'ms before they meet: ([a-z ]+?) \(', l.text)
            if mm:
                blocks['LB for an attack: ' + mm.group(1)] += 1
            mm = re.search(r'arrow from [\d.]+ m, \d+ ms before it lands: ([a-z ]+?),', l.text)
            if mm:
                blocks['LB for an arrow: ' + mm.group(1)] += 1
        elif l.sub == 'block':
            mm = re.match(r'an attack by \S+: (\w[\w ]*?)[ (,]', l.text)
            if mm:
                blocks['blade met an attack: ' + mm.group(1)] += 1
        elif l.sub == 'parry slip':
            blocks['the sword slipped after a block'] += 1
    m['blocks'] = blocks
    # Jin's LB against an attack: in the attack's window or before it, and how long before the
    # blades meet; and what the enemies' guard windows were when the game chose an outcome.
    timing = []
    for l in L:
        if l.sub == 'parry':
            mm = re.match(r'LB for an attack by \S+, (BEFORE|in) (-?\d+) ms into its window, (-?\d+|[0-9A-F]+) ms '
                          r'before they meet: ([a-z ]+?) \(', l.text)
            # A meet that is not known shows as a huge number: left out.
            if mm and re.fullmatch(r'-?\d+', mm.group(3)) and -10000 <= int(mm.group(3)) <= 10000:
                timing.append((mm.group(4), mm.group(1) == 'in', int(mm.group(3))))
    m['lb_timing'] = timing
    m['guard_windows'] = collections.Counter()
    for l in L:
        if l.sub == 'fake attack':
            mm = re.search(r'the game chose -?\d+ (\w+) .*his guard window (OPEN|closed)', l.text)
            if mm:
                m['guard_windows'][f'{mm.group(1)}, his guard window {mm.group(2)}'] += 1

    # Evades.
    m['evades'] = collections.Counter()
    for l in L:
        if l.sub == 'dodge':
            if ' evades (' in l.text:
                m['evades']['evaded (' + ('FORCED' if 'FORCED' in l.text else "the game's own") + ')'] += 1
            elif 'did not evade' in l.text:
                m['evades']['did not evade'] += 1
            elif 'is asked to evade' in l.text:
                m['evades']['asked to evade'] += 1
            elif 'never played' in l.text:
                m['evades']['stored evade never played'] += 1
    # Why evades did not play (EnemyDodge.cpp WhyText), by reason.
    m['evade_why'] = collections.Counter()
    for l in L:
        if l.sub == 'dodge':
            mm = re.search(r'did not evade in \d+ ms \(\d+ update\(s\) of his node\): ([^;]+);.*evade set (\w+)',
                           l.text)
            if mm:
                m['evade_why'][f'{mm.group(1)}, evade set {mm.group(2)}'] += 1

    # The deflect at contact (fakeattack::DeflectAtContact): started, or no pair planned, with the
    # katana's current ability the evaluator saw just before (bouts 95 to 98: the plan was refused
    # every time it was not the combat stance B268C4A0500EBF05).
    m['deflects'] = collections.Counter()
    ability = None
    for l in L:
        if l.sub != 'fake attack':
            continue
        mm = re.match(r"pair: evaluated with the katana's current ability ([0-9A-F]{16})", l.text)
        if mm:
            ability = (l.ms, mm.group(1))
        elif l.text.startswith('deflect: the blade met'):
            seen = ability[1] if ability and l.ms - ability[0] <= 50 else 'not logged'
            result = 'started' if 'STARTED' in l.text else 'no pair planned' if 'planned no pair' in l.text else 'other'
            m['deflects'][f'{result} (the katana\'s current ability {seen})'] += 1

    # Help after a hit (the owner's group flow: "if I attack one guy and he is hit, another enemy
    # should be trying to help them by hitting me"): after each VR hit on an enemy, how long until
    # ANOTHER enemy's attack at Jin starts (a ring entry or a move at Jin), within kHelpMs.
    help_ms = 3000
    hits, attacks = [], []
    for l in L:
        if l.sub == 'real hit':
            mm = re.match(r'swing \d+ id \d+ target ([0-9A-F]+)', l.text)
            if mm and not (hits and hits[-1][1] == mm.group(1) and l.ms - hits[-1][0] < 300):
                hits.append((l.ms, mm.group(1)))
        elif (l.sub == 'ring' and re.match(r'enemy ([0-9A-F]+) attacks JIN', l.text)) or \
                (l.sub == 'move' and re.match(r'enemy ([0-9A-F]+) starts move key \S+ at JIN', l.text)):
            who = l.text.split()[1]
            # One attack is logged several times (the ring, the move): one a second for each enemy.
            if not any(w == who[-6:] and l.ms - t < 1000 for t, w in attacks[-8:]):
                attacks.append((l.ms, who[-6:]))
    m['help_after_hit'] = []
    for t, foe in hits:
        later = [a - t for a, who in attacks if 0 <= a - t <= help_ms and who != foe[-6:]]
        m['help_after_hit'].append(min(later) if later else None)
    m['enemy_attack_gaps'] = [b[0] - a[0] for a, b in zip(attacks, attacks[1:]) if b[0] - a[0] < 10000]

    # The pace while the game had his body (CombatPace.h): a second with more stretched steps
    # than free ones stretched the game's own (bouts 95, 96); "a pair moved him in N" is new.
    m['pace_over'] = []
    m['pace_paired'] = 0
    for l in L:
        if l.sub == 'pace':
            free = _num(l.text, r'on foot in (\d+)', cast=int)
            stretched = _num(l.text, r'stretched in (\d+)', cast=int)
            if free is not None and stretched is not None and stretched > free:
                m['pace_over'].append((l.ms, stretched - free))
            paired = _num(l.text, r'a pair moved him in (\d+)', cast=int)
            m['pace_paired'] += paired or 0

    # Attackers at once: the wave trace (each director's members told 3 or 4), the census, and
    # the waves the mod widened.
    latest = {}
    peak = (0, None)
    timeline = []
    for l in L:
        if l.sub == 'wavetrace' and l.text.startswith('dir '):
            d = l.text.split()[1]
            members = MEMBER.findall(l.text)
            latest[d] = sum(1 for mem in members if mem[2] in ('3', '4') and float(mem[4]) > 0)
            total = sum(latest.values())
            timeline.append((l.ms, total))
            if total > peak[0]:
                peak = (total, l)
    m['attacking_peak'] = peak[0]
    m['attacking_peak_at'] = peak[1].clock if peak[1] else None
    m['attacking_timeline'] = timeline
    census = [int(x) for l in L if l.sub == 'census' for x in re.findall(r'most attacking at once in the last second (\d+)', l.text)]
    m['census_attacking_peak'] = max(census, default=None)
    m['waves'] = collections.Counter()
    for l in L:
        if l.sub == 'attackers':
            if re.match(r'melee wave \d+', l.text):
                m['waves']['melee waves widened'] += 1
                at = _num(l.text, r': (\d+) attack at once', cast=int)
                if at is not None:
                    m['waves'][f'melee wave: {at} attack at once'] += 1
            elif re.match(r'(archer )?wave \d+: \d+ archer', l.text):
                m['waves']['arrow waves with melee'] += 1
        elif l.sub == 'wavetrace' and re.match(r'(MELEE|ARROW) wave', l.text):
            m['waves'][l.text.split()[0].lower() + ' waves started'] += 1

    # Arrows at Jin (archer timing).
    arrows = [l for l in L if l.sub == 'arrow' and re.match(r'a \w+ at Jin from', l.text)]
    m['arrows_at_jin'] = len(arrows)
    gaps = [b.ms - a.ms for a, b in zip(arrows, arrows[1:])]
    m['arrow_gaps_ms'] = gaps
    m['arrow_outcomes'] = collections.Counter()
    for l in L:
        if l.sub == 'arrow' and l.text.startswith('the one from'):
            m['arrow_outcomes']['HIT Jin' if 'HIT Jin' in l.text else 'missed him'] += 1
        elif l.sub == 'parry' and re.match(r'(the )?arrow from [\d.]+ m deflected', l.text):
            m['arrow_outcomes']['deflected'] += 1
        elif l.sub == 'parry' and 'HIT Jin after LB' in l.text:
            m['arrow_outcomes']['HIT Jin after LB'] += 1
    # Arrows in flight together: each lands at its time.
    flights = []
    for l in arrows:
        eta = _num(l.text, r'lands in ([\d.]+) s') or 0.0
        flights.append((l.ms, l.ms + eta * 1000))
    most = 0
    for s, _ in flights:
        most = max(most, sum(1 for a, b in flights if a <= s <= b))
    m['arrows_at_once'] = most

    # Deaths and revivals, drops and pickups.
    m['deaths'] = [l for l in L if l.sub == 'real hit' and l.text.startswith('Jin is dead')]
    m['revivals'] = [l for l in L if l.sub == 'real hit' and l.text.startswith('Jin is alive')]
    m['drops'] = collections.Counter()
    for l in L:
        if l.sub == 'drop' and 'PICKED UP' in l.text:
            m['drops']['picked up: ' + ('the scabbard' if 'scabbard' in l.text else 'the sword')] += 1
        elif l.sub == 'parry slip':
            m['drops']['sword slipped from the hand after a block'] += 1
        elif l.sub == 'drop' and 'a death or a LOAD' in l.text:
            m['drops']['a death or a load'] += 1
        elif l.sub == 'highlight' and 'dropped' in l.text:
            m['drops']['a dropped one lit (in reach)'] += 1
    # Bow and gadgets.
    m['bow'] = collections.Counter()
    for l in L:
        if l.sub == 'bow':
            if re.match(r'ARROW \S+ launched', l.text):
                m['bow']['arrows launched along the hands'] += 1
            elif l.text.startswith('LOOSE') or 'loosed at' in l.text:
                m['bow']['loosed'] += 1
            elif l.text.startswith('nocked'):
                m['bow']['nocked'] += 1
            elif re.match(r'(LG took the bow|RG took an arrow)', l.text):
                m['bow']['took ' + ('the bow' if 'the bow' in l.text[:15] else 'an arrow')] += 1
            elif 'REFUSED' in l.text:
                m['bow']['grip refused'] += 1
        elif l.sub == 'gadgets':
            mm = re.match(r'\w+ took the (\w[\w ]*?) \(', l.text)
            if mm:
                m['bow']['took the ' + mm.group(1)] += 1
            elif re.match(r'\S+ thrown at', l.text):
                m['bow']['thrown'] += 1
            elif l.text.startswith('RB pressed for'):
                m['bow']['RB for a throw'] += 1
    # Frame rate.
    fps = [float(x) for l in L if l.sub == 'xr' for x in FPS.findall(l.text) for x in [x[1]]]
    m['xr_fps'] = fps
    m['present_fps'] = [float(x) for l in L if l.sub == 'game' for x in PRESENT.findall(l.text)]
    # Inputs.
    m['inputs'] = collections.Counter(l.text.replace(' pressed', '') for l in L
                                      if l.sub == 'input' and l.text.endswith(' pressed'))
    # Problems, once each.
    problems = collections.OrderedDict()
    for l in L:
        if l.sub in ('CRASH (unhandled)',):
            continue
        if PROBLEM.search(l.text):
            key = l.sub + ': ' + shape(l.text)[:120]
            if key not in problems:
                problems[key] = [l, 0]
            problems[key][1] += 1
    m['problems'] = problems
    # Sync marks.
    m['sync_start'] = next((l for l in L if l.sub == 'mark' and l.text.startswith('0 (sync marks start')), None)
    m['switch_changes'] = [l for l in L if l.sub == 'mark' and l.text.startswith('switch ')]
    return m


def fps_text(values):
    if not values:
        return 'none logged'
    q = sorted(values)
    low = q[max(0, len(q) // 20)]  # the 5th percentile
    return f'median {statistics.median(q):.1f}, 5% low {low:.1f}, min {q[0]:.1f}, max {q[-1]:.1f} ({len(q)} samples)'


# --- Names for code offsets --------------------------------------------------------------------

class Names:
    """Known names of the game's code and data offsets: src/core/Signatures.h, the port table
    (docs/port/*.tsv: where each offset is used), comments next to offsets in src/, and
    RE-NOTES.md (offsets of the current build; the old build's are in [brackets] there)."""

    def __init__(self, repo=REPO):
        self.points = collections.defaultdict(list)  # rva -> [label]
        self._load_signatures(os.path.join(repo, 'src', 'core', 'Signatures.h'))
        port = os.path.join(repo, 'docs', 'port')
        if os.path.isdir(port):
            for name in sorted(os.listdir(port)):
                if name.endswith('.tsv'):
                    self._load_port(os.path.join(port, name))
        self._load_source(os.path.join(repo, 'src'))
        self._load_notes(os.path.join(repo, 'docs', 'RE-NOTES.md'))
        self.sorted = sorted(self.points)

    def _add(self, rva, label):
        if 0x1000 <= rva < 0x4000000 and label not in self.points[rva]:
            self.points[rva].append(label)

    def _load_signatures(self, path):
        if not os.path.exists(path):
            return
        for line in open(path, encoding='utf-8', errors='replace'):
            mm = re.match(r'\s*\{"(\w+)", 0x([0-9A-Fa-f]+),', line)
            if mm:
                self._add(int(mm.group(2), 16), mm.group(1) + ' (Signatures.h)')

    def _load_port(self, path):
        for line in open(path, encoding='utf-8', errors='replace'):
            if line.startswith('#') or '\t' not in line:
                continue
            cols = line.rstrip('\n').split('\t')
            if len(cols) >= 4:
                try:
                    rva = int(cols[1], 16)
                except ValueError:
                    continue
                where = cols[3].split(';')[0].strip().replace('\\', '/')
                self._add(rva, f'used in {where}')

    def _load_source(self, root):
        if not os.path.isdir(root):
            return
        rx = re.compile(r'(?:\+|\b)0x([0-9A-Fa-f]{5,7})\b')
        for folder, _, files in os.walk(root):
            for name in files:
                if not name.endswith(('.cpp', '.h')) or name == 'Signatures.h':
                    continue
                path = os.path.join(folder, name)
                rel = os.path.relpath(path, root).replace('\\', '/')
                lines = open(path, encoding='utf-8', errors='replace').read().splitlines()
                for i, line in enumerate(lines):
                    for mm in rx.finditer(line):
                        rva = int(mm.group(1), 16)
                        text = line.strip()
                        comment = text.split('//', 1)[1].strip() if '//' in text else ''
                        if not comment and i and lines[i - 1].strip().startswith('//'):
                            comment = lines[i - 1].strip().lstrip('/ ').strip()
                        cm = re.search(r'constexpr \w+ (k\w+)', text)
                        label = (cm.group(1) + ': ' if cm else '') + comment
                        if label.strip():
                            self._add(rva, f'{label[:90]} ({rel}:{i + 1})')

    def _load_notes(self, path):
        if not os.path.exists(path):
            return
        for i, line in enumerate(open(path, encoding='utf-8', errors='replace'), 1):
            for mm in re.finditer(r'(?<!\[)`\+0x([0-9A-Fa-f]{5,7})`', line):
                text = re.sub(r'\s+', ' ', line.strip().lstrip('-* '))
                self._add(int(mm.group(1), 16), f'RE-NOTES.md:{i}: {text[:100]}')

    def exact(self, rva):
        return list(self.points.get(rva, []))

    def within(self, lo, hi):
        i = bisect.bisect_left(self.sorted, lo)
        out = []
        while i < len(self.sorted) and self.sorted[i] < hi:
            out.append((self.sorted[i], self.points[self.sorted[i]]))
            i += 1
        return out

    def nearest_below(self, rva, reach=0x4000):
        i = bisect.bisect_right(self.sorted, rva) - 1
        if i >= 0 and rva - self.sorted[i] <= reach:
            return self.sorted[i], self.points[self.sorted[i]]
        return None

    def describe(self, rva, func=None):
        """One line for a game offset: its function (if the exe's .pdata is known), names in it,
        or the nearest known name below it."""
        parts = []
        if func:
            parts.append(f'in function +0x{func[0]:X} (+0x{rva - func[0]:X} into it)')
        exact = self.exact(rva)
        if exact:
            parts.append('known: ' + exact[0])
            return '; '.join(parts)
        if func:
            start = self.exact(func[0])
            if start:
                parts.append('the function: ' + start[0])
                return '; '.join(parts)
            inside = self.within(func[0], rva)
            if inside:
                a, labels = inside[-1]
                parts.append(f'known in it: +0x{a:X} ({rva - a:#x} before), {labels[0]}')
                return '; '.join(parts)
            parts.append('nothing known in it')
            return '; '.join(parts)
        near = self.nearest_below(rva)
        if near:
            parts.append(f'nearest known below: +0x{near[0]:X} ({rva - near[0]:#x} before), {near[1][0]}')
        elif not parts:
            parts.append('no known name near')
        return '; '.join(parts)


class Pdata:
    """Function ranges of an exe or dll from its .pdata (pefile), to name a code offset by its
    function. Read as data only."""

    def __init__(self, path):
        import pefile  # only when an exe is given
        pe = pefile.PE(path, fast_load=True)
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_EXCEPTION']])
        self.pe = pe
        self.entries = {e.struct.BeginAddress: e for e in getattr(pe, 'DIRECTORY_ENTRY_EXCEPTION', [])}
        self.funcs = sorted((b, e.struct.EndAddress) for b, e in self.entries.items())
        self.begins = [f[0] for f in self.funcs]
        self.timestamp = pe.FILE_HEADER.TimeDateStamp
        self.size = pe.OPTIONAL_HEADER.SizeOfImage

    def primary(self, begin):
        """A chained unwind entry (a part of a function split by the compiler) -> the start of
        the function it belongs to."""
        seen = 0
        e = self.entries.get(begin)
        while e is not None and getattr(e, 'unwindinfo', None) is not None and e.unwindinfo.Flags & 4 and seen < 16:
            chained = e.unwindinfo.get_chained_function_entry()
            nb = getattr(chained, 'BeginAddress', None)
            if nb is None and getattr(chained, 'struct', None) is not None:
                nb = chained.struct.BeginAddress
            if nb is None or nb == begin:
                break
            begin, e, seen = nb, self.entries.get(nb), seen + 1
        return begin

    def func_at(self, rva):
        """(function start, end of the part that holds rva), or None."""
        i = bisect.bisect_right(self.begins, rva) - 1
        if i >= 0 and self.funcs[i][0] <= rva < self.funcs[i][1]:
            return self.primary(self.funcs[i][0]), self.funcs[i][1]
        return None


def asi_strings(pdata, rva, most=6):
    """The log formats (and other text) a function of tsushimavr.asi refers to: its name, in
    effect (as tools/asistr.py did). Needs capstone; disassembly of the file's bytes only."""
    import capstone
    f = pdata.func_at(rva)
    lo, hi = f if f else (max(0x1000, rva - 0x200), rva + 0x40)
    img = pdata.pe.get_memory_mapped_image()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    out = []
    for ins in md.disasm(bytes(img[lo:hi]), lo):
        if ins.mnemonic == 'lea' and 'rip + ' in ins.op_str:
            try:
                disp = int(ins.op_str.split('rip + ')[1].rstrip(']'), 16)
            except ValueError:
                continue
            a = ins.address + ins.size + disp
            s = bytes(img[a:a + 120]).split(b'\0')[0]
            if len(s) > 6 and all(32 <= c < 127 for c in s):
                t = s.decode()
                if t not in out:
                    out.append(t)
        if len(out) >= most:
            break
    return f, out


def md_table(rows, header):
    """A Markdown table."""
    out = ['| ' + ' | '.join(header) + ' |', '|' + '|'.join('---' for _ in header) + '|']
    for r in rows:
        out.append('| ' + ' | '.join(str(c).replace('|', '/') for c in r) + ' |')
    return '\n'.join(out)
