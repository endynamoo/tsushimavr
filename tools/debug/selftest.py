"""Checks for the debug tools, without pytest, a game, a dump or a video: sample log lines, a
minidump made here in memory, and the arithmetic of clip.py and exe_diff.py.

    python -I tools/debug/selftest.py
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import botlog  # noqa: E402
import bout_report  # noqa: E402
import clip  # noqa: E402
import compare_bouts  # noqa: E402
import exe_diff  # noqa: E402
import minidump  # noqa: E402

checks = failures = 0


def check(name, ok):
    global checks, failures
    checks += 1
    if not ok:
        failures += 1
        print('FAIL', name)


SAMPLE = r"""TsushimaVR probe
started 2026-12-03 23:59:50
------------------------------------------------------------
[23:59:50.100] loader: tsushimavr.asi attached
[23:59:50.200] real hit: ready (real_hits.txt turns it on)
[23:59:50.300] fake attack: ready (fake_attack.txt turns it on); paired reactions ready; events ready; guard probe NOT ready
[23:59:50.400] debug: sync_marks.txt ON: a mark every second, and every switch file that comes or goes
[23:59:50.401] mark: 0 (sync marks start; 2 switch files now: real_hits.txt, sync_marks.txt)
[23:59:51.000] fake attack: Jin attacks 1 foe(s) with 790CCCB07CE20218, impact in 0.40 s (id 55); the ring entries carry outcome 9 Blocked; paired reaction STARTED
[23:59:51.100] real hit: none, only a flick (12 cm swept, 3 by the hand, 0 forward, 4 deep; 30 needed, running 0 cm/s)
[23:59:51.200] real hit: swing 7 id 9 target 4E12A3456 (120.00 health) point 8 at 2500 cm/s, amount 40, cut (60 cm swept, 20 by the hand, 0 forward, 10 deep)
[23:59:51.300] real hit: 4E12A3456 went from 120.00 to 0.00 health
[23:59:51.400] finisher: START, the game has his body
[23:59:52.900] finisher: END
[23:59:53.000] wavetrace: dir 4E18BAA0E00 target JIN, wave 1 (vt +12A75C0, ring 1/1) | 3 members: [12A345 r0 i4 s5 hp120 2m] [12B345 r0 i3 s5 hp100 3m] [12C345 r3 i0 s1 hp80 15m]
[23:59:53.500] wavetrace: dir 4E18BAA0F00 target JIN, wave 2 (vt +12A75C0, ring 1/1) | 1 members: [12D345 r0 i3 s5 hp50 2m]
[23:59:54.000] arrow: a CBullet at Jin from 12.0 m, 5000 cm/s, lands in 0.30 s (by its flight, aimed at 1, Jin 2, passes 30 cm from his chest)
[23:59:56.000] arrow: a CBullet at Jin from 10.0 m, 5000 cm/s, lands in 0.25 s (by its flight, aimed at 1, Jin 2, passes 30 cm from his chest)
[23:59:56.400] arrow: the one from 10.0 m HIT Jin, no LB: the blade came 31 cm from its path at best, swatting at 450 cm/s there, health 200.0 -> 157.5
[23:59:56.500] parry: LB for an attack by 4E12A3456, BEFORE 120 ms into its window, 340 ms before they meet: block (40 cm apart, 10 deg from a right angle, swing 200 cm/s, turned 5 deg, one hand)
[23:59:56.600] parry: LB for an attack by 4E12A3456, in 30 ms into its window, 160 ms before they meet: perfect parry (40 cm apart, 10 deg from a right angle, swing 900 cm/s, turned 5 deg, both hands)
[23:59:56.700] fake attack: guard: the game chose 9 Blocked for 790CCCB07CE20218 at 4E12A3456 (weapon mode 1, his guard window OPEN, his move state 5); kept
[23:59:57.000] dodge: 4E12A3456 evades (reaction 3, the game's own; his state 5 -> 7, stored 0 after, played)
[23:59:57.100] dodge: 4E12B3456 did not evade: 2 rule(s) of type 1, 4 direction(s) tried (busy, no room, or no evade set)
[23:59:58.000] input: L3 pressed
[23:59:58.100] miss mark 1: L3 at 23:59:58.000; the last 1.5 s: 40 blade images, 1 swing(s) (8 to 8), 10 with rays, 0 hit(s); fastest tip 900 cm/s 0.30 s before; nearest enemy 2.5 m (12A345 Spearman) 0.30 s before
[23:59:58.101] miss mark 1: verdict: the blade never came near an enemy: the nearest was 2.5 m from the tip (flat, to his feet), 0.30 s before L3
[23:59:59.000] census: 3 enemies (nearest 2.0 m, 2 within 4 m), attacking 2 (told 3/4), incoming at Jin 1 (0 waiting), in a pair with Jin 0, downed 0, archers 1; most attacking at once in the last second 3
[23:59:59.500] xr: loop frame avg=13.90 ms (71.9 fps)
[00:00:00.500] xr: loop frame avg=14.10 ms (70.9 fps)
[00:00:01.000] real hit: Jin is dead: no hits, and his right hand lets go
[00:00:02.000] CRASH (unhandled): 0xC0000005 (access violation) at GhostOfTsushima.exe+0xB205B8, reading 0x9C8, thread 24896
[00:00:02.000] crash: rip=00007FF6CD5305B8 rsp=00000078F22FB590 rbp=00000078F22FB690
[00:00:02.000] crash: stack (module+offset; open tsushimavr_crash.dmp in a debugger for more):
[00:00:02.000] crash:   #00 GhostOfTsushima.exe+0xB205B8
[00:00:02.000] crash:   #01 tsushimavr.asi+0x78E3F
[00:00:02.000] crash: minidump written: C:\game\tsushimavr_crash.dmp
[00:00:01.900] mark: switch hit_log.txt appeared (after mark 11)
"""


def test_clock():
    check('clock: parse', botlog.parse_clock('12:34:56.789') == ((12 * 60 + 34) * 60 + 56) * 1000 + 789)
    check('clock: no ms', botlog.parse_clock('00:01:02') == 62000)
    check('clock: minutes', botlog.parse_clock('01:02.5') == 62500)
    check('clock: seconds', botlog.parse_clock('3.25') == 3250)
    check('clock: round trip', botlog.clock(botlog.parse_clock('23:59:59.999')) == '23:59:59.999')
    check('clock: past midnight', botlog.clock(botlog.DAY_MS + 1000) == '00:00:01.000')
    check('span', botlog.span(3500) == '3.5 s' and botlog.span(125000) == '2 min 05 s' and botlog.span(3720000) == '1 h 02 min')
    try:
        botlog.parse_clock('12:xx')
        check('clock: a bad time is refused', False)
    except ValueError:
        check('clock: a bad time is refused', True)
    check('start: a log time', botlog.parse_start('12:00:05') == botlog.parse_clock('12:00:05'))
    check('start: a moment in both', botlog.parse_start('12:18:23.205=10:45.1') ==
          botlog.parse_clock('12:18:23.205') - 645100)
    check('start: nothing', botlog.parse_start(None) is None and botlog.parse_start('auto') is None)
    log = botlog.Log(path='x', text='[10:00:00.000] mark: 0 (sync marks start; 0 switch files now: )\n'
                                    '[10:00:05.000] mark: switch recording.txt appeared (after mark 5)\n')
    check('start: auto, the recording', botlog.parse_start('auto', log) == botlog.parse_clock('10:00:05'))
    log = botlog.Log(path='x', text='[10:00:00.000] mark: 0 (sync marks start; 0 switch files now: )\n')
    check('start: auto, the sync start', botlog.parse_start('auto', log) == botlog.parse_clock('10:00:00'))


def test_log():
    log = botlog.Log(path='sample.log', text=SAMPLE)
    check('log: started', log.started == '2026-12-03 23:59:50')
    check('log: lines', len(log.lines) == 35)
    check('log: subsystems with spaces', any(l.sub == 'fake attack' for l in log.lines) and
          any(l.sub == 'miss mark 1' for l in log.lines))
    check('log: past midnight is later', log.last > log.first and botlog.clock(log.last) == '00:00:02.000')
    check('log: the duration', log.last - log.first == 11900)
    check('log: out of order lines kept', log.lines[-1].clock == '00:00:01.900')
    check('log: shape', botlog.shape('swing 12 at 4E12A3456 (0x1F)') == 'swing N at H (H)')
    m = botlog.metrics(log)
    check('metrics: one crash', len(m['crashes']) == 1)
    c = m['crashes'][0]
    check('metrics: the crash', c['at'] == 'GhostOfTsushima.exe+0xB205B8' and c['access'] == ('reading', '0x9C8') and
          c['thread'] == '24896')
    check('metrics: its frames', c['frames'] == [(0, 'GhostOfTsushima.exe', 0xB205B8), (1, 'tsushimavr.asi', 0x78E3F)])
    check('metrics: real hits', m['real_hits'] == 1 and m['real_hit_speeds'] == [2500.0] and m['kills_by_hits'] == 1)
    check('metrics: swings', m['swings_highest'] == 7)
    check('metrics: a flick', m['miss_reasons'].get('only a flick') == 1)
    check('metrics: fake attacks', m['fake_attacks'] == 1 and m['fake_outcomes'].get('Blocked') == 1 and m['pairs_started'] == 1)
    check('metrics: a hand-over', m['finisher_count'] == 1 and m['finisher_total_ms'] == 1500)
    check('metrics: attackers at once over two directors', m['attacking_peak'] == 3)
    check('metrics: the census', m['census_attacking_peak'] == 3)
    check('metrics: arrows', m['arrows_at_jin'] == 2 and m['arrow_gaps_ms'] == [2000] and
          m['arrow_outcomes'].get('HIT Jin') == 1 and m['arrows_at_once'] == 1)
    check('metrics: LB timing', m['lb_timing'] == [('block', False, 340), ('perfect parry', True, 160)])
    check('metrics: blocks', m['blocks'].get('LB for an attack: block') == 1 and
          m['blocks'].get('LB for an attack: perfect parry') == 1)
    check('metrics: guard windows', m['guard_windows'].get('Blocked, his guard window OPEN') == 1)
    check('metrics: evades',m['evades'].get("evaded (the game's own)") == 1 and m['evades'].get('did not evade') == 1)
    check('metrics: a death', len(m['deaths']) == 1)
    check('metrics: a miss mark', len(m['miss_marks']) == 1 and m['miss_marks'][0]['verdict'].startswith('the blade never')
          and botlog.clock(m['miss_marks'][0]['ms']) == '23:59:58.100')
    check('metrics: L3', m['l3_presses'] == 1)
    check('metrics: fps', m['xr_fps'] == [71.9, 70.9])
    check('metrics: problems once', any('guard probe NOT ready' in l.text for l, _ in m['problems'].values()))
    check('metrics: the sync start', m['sync_start'] is not None and m['sync_start'].clock == '23:59:50.401')
    check('metrics: switches', 'sync_marks.txt' in m['switches_on'] and len(m['switch_changes']) == 1)
    # The report and the comparison run on it.
    args = argparse.Namespace(start='auto', video='bout.mp4', exe=None, asi=None)
    text = bout_report.report(log, args)
    for part in ('## Crashes', '## Swings, hits and misses', "## Hand-overs of Jin's body", '## Attackers at once',
                 '## Arrows at Jin', 'mark 1 at 23:59:58.100 (v 00:07.7)'):
        check('report: ' + part, part in text)
    rows = dict(compare_bouts.rows(m, False))
    check('compare: rows', rows['real hits'] == '1' and rows['attackers at once, most (wave trace)'] == '3')
    check('compare: a minute', dict(compare_bouts.rows(m, True))['real hits'] == f'{1 / (11900 / 60000):.2f}')


# Lines of bouts 95 and 96 (2026-12-03), shortened: the deflect at contact, help after a hit, the
# pace in a hand-over, and an evade's reason.
GUARDING = r"""TsushimaVR probe
started 2026-12-03 14:38:40
------------------------------------------------------------
[14:38:42.211] fake attack: pair: evaluated with the katana's current ability B268C4A0500EBF05
[14:38:42.212] fake attack: deflect: the blade met 5C5B946E000 in his open guard: his paired deflect STARTED, the contact is his block
[14:38:45.777] fake attack: pair: evaluated with the katana's current ability 4F37F6D4C369785B, shown to the game as the combat stance B268C4A0500EBF05
[14:38:45.777] fake attack: deflect: the blade met 5C5B946E000 in his open guard: the game planned no pair for him: the contact is as before
[14:38:46.000] real hit: swing 28 id 3 target 5C5B946E000 (126.25 health) point 5 at 2500 cm/s, amount 25, cut (100 cm swept, 40 by the hand, 0 forward, 10 deep)
[14:38:46.100] real hit: swing 28 id 3 target 5C5B946E000 (100.00 health) point 6 at 2400 cm/s, amount 25, cut (100 cm swept, 40 by the hand, 0 forward, 10 deep)
[14:38:46.285] ring: enemy 5C5B9455000 attacks JIN 5C5B38C3000: weapon 1 key 2 ability 3 (outcome -1, key 4), ring 5
[14:38:46.300] move: enemy 5C5B9455000 starts move key 790CCCB07CE20218 at JIN 5C5B38C3000 (weapon 1, clip 2)
[14:38:47.000] ring: enemy 5C5B946E000 attacks JIN 5C5B38C3000: weapon 1 key 2 ability 3 (outcome -1, key 4), ring 5
[14:38:49.000] real hit: swing 39 id 4 target 5C5B9482000 (80.00 health) point 5 at 2500 cm/s, amount 25, cut (100 cm swept, 40 by the hand, 0 forward, 10 deep)
[14:38:49.534] pace: 140 updates (0 twice in a frame); fight flag in 0 (byte 10), enemy near in 140, on foot in 86, stick in 136 (0.94 on average); the game 113 cm/s (0 standing, 0 fast), stretched in 140, up to 3.0 times; so 300 cm/s
[14:38:50.534] pace: 133 updates (0 twice in a frame); fight flag in 0 (byte 10), enemy near in 133, on foot in 91, stick in 133 (0.99 on average); the game 184 cm/s (0 standing, 0 fast), stretched in 80, up to 2.9 times; so 400 cm/s; a pair moved him in 42 (left as the game's)
[14:38:51.000] dodge: 5C5B9455000 did not evade in 300 ms (17 update(s) of his node): his node had no reactions at all (its list was empty); 0 reaction(s), 0 rule(s) of type 1, 0 direction(s) tried; evade set none
"""


def test_guarding():
    log = botlog.Log(path='guarding.log', text=GUARDING)
    m = botlog.metrics(log)
    check('guarding: deflects by ability',
          m['deflects'].get("started (the katana's current ability B268C4A0500EBF05)") == 1 and
          m['deflects'].get("no pair planned (the katana's current ability 4F37F6D4C369785B)") == 1)
    check('guarding: one swing\'s two hits on one enemy are one hit', len(m['help_after_hit']) == 2)
    check('guarding: another enemy helped 285 ms after the hit, the hit one does not count',
          m['help_after_hit'] == [285, None])
    check('guarding: the ring and the move of one attack are one', m['enemy_attack_gaps'] == [715])
    check('guarding: the pace stretched the game\'s steps in one second', m['pace_over'] == [(log.lines[10].ms, 54)])
    check('guarding: steps a pair moved him in', m['pace_paired'] == 42)
    check('guarding: why an evade did not play',
          m['evade_why'].get('his node had no reactions at all (its list was empty), evade set none') == 1 and
          m['evades'].get('did not evade') == 1)
    args = argparse.Namespace(start=None, video=None, exe=None, asi=None)
    text = bout_report.report(log, args)
    for part in ('another enemy\'s attack at Jin started within 3 s after **1 of 2** hits',
                 'The blade met an open guard (the deflect at contact)',
                 'The pace while the game had his body: 1 second(s)', 'Why not: his node had no reactions'):
        check('guarding report: ' + part, part in text)
    rows = dict(compare_bouts.rows(m, False))
    check('guarding compare', rows['VR hits answered by another attack within 3 s'] == '1 of 2' and
          rows['deflects at contact started'] == '1' and rows['open guard met, no pair planned'] == '1' and
          rows["pace: seconds that stretched the game's steps"] == '1')


def test_names():
    names = botlog.Names()
    check('names: loaded', len(names.points) > 100)
    # The first signature of the build the source is for (SetPose when this was written).
    import re
    text = open(os.path.join(botlog.REPO, 'src', 'core', 'Signatures.h'), encoding='utf-8').read()
    name, rva = re.search(r'\{"(\w+)", 0x([0-9A-Fa-f]+),', text).groups()
    rva = int(rva, 16)
    check('names: a signature', any(name in l for l in names.exact(rva)))
    near = names.nearest_below(rva + 5)
    check('names: the nearest below', near is not None and near[0] == rva)
    check('names: describe', name in names.describe(rva))
    check('names: describe in a function', f'in function +0x{rva:X}' in names.describe(rva + 0x10, (rva, rva + 0x40)))
    check('names: none far away', names.nearest_below(0x10, reach=0x10) is None)


def make_dump():
    """A small minidump: system info, misc info, two modules, a thread with a stack, its
    name, an exception, and the stack's memory."""
    game_base, mod_base = 0x7FF600000000, 0x7FFA00000000
    stack_base = 0x1000000
    blobs = []
    data = bytearray(b'\0' * 32)  # the header, written last

    def put(raw):
        data.extend(b'\0' * (-len(data) % 8))
        at = len(data)
        data.extend(raw)
        return at

    def string(text):
        raw = text.encode('utf-16-le')
        return put(struct.pack('<I', len(raw)) + raw + b'\0\0')

    game_name, mod_name = string(r'C:\game\GhostOfTsushima.exe'), string(r'C:\game\tsushimavr.asi')
    thread_name = string('TsushimaVR debug probes')
    # stack: a value that is no module, then return addresses into both modules
    stack = struct.pack('<QQQQ', 0x1234, game_base + 0xB205B8, game_base + 0xB205B8, mod_base + 0x78E3F)
    stack_rva = put(stack)
    context = bytearray(0x4D0)
    struct.pack_into('<Q', context, 0x98, stack_base)          # rsp
    struct.pack_into('<Q', context, 0xF8, game_base + 0xB205B8)  # rip
    struct.pack_into('<Q', context, 0x80, mod_base + 0x100)      # rcx into the mod
    context_rva = put(bytes(context))
    fixed = struct.pack('<13I', 0xFEEF04BD, 0x10000, (1 << 16) | 2, (3 << 16) | 4, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    modules = struct.pack('<I', 2)
    for base, size, name in ((game_base, 0x3800000, game_name), (mod_base, 0x200000, mod_name)):
        modules += struct.pack('<QIIII', base, size, 0, 0x6AF2E248, name) + fixed + b'\0' * 32
    streams = []
    streams.append((4, put(modules), len(modules)))
    threads = struct.pack('<I', 1) + struct.pack('<IIIIQQIIII', 77, 0, 0, 0, 0, stack_base, len(stack), stack_rva,
                                                     0x4D0, context_rva)
    streams.append((3, put(threads), len(threads)))
    names = struct.pack('<I', 1) + struct.pack('<IQ', 77, thread_name)
    streams.append((24, put(names), len(names)))
    exc = struct.pack('<II', 77, 0) + struct.pack('<IIQQI', 0xC0000005, 0, 0, game_base + 0xB205B8, 2) + b'\0' * 4
    exc += struct.pack('<15Q', 0, 0x9C8, *([0] * 13)) + struct.pack('<II', 0x4D0, context_rva)
    streams.append((6, put(exc), len(exc)))
    system = struct.pack('<HHHBBIIIII', 9, 6, 0, 16, 1, 10, 0, 26300, 2, 0) + b'\0' * 4 + b'GenuineIntel' + b'\0' * 12
    streams.append((7, put(system), len(system)))
    misc = struct.pack('<IIIIII', 24, 3, 4242, 1000, 7, 2)
    streams.append((15, put(misc), len(misc)))
    memory = struct.pack('<I', 1) + struct.pack('<QII', stack_base, len(stack), stack_rva)
    streams.append((5, put(memory), len(memory)))
    directory = b''.join(struct.pack('<III', kind, size, rva) for kind, rva, size in streams)
    dir_rva = put(directory)
    struct.pack_into('<IIIIIIQ', data, 0, minidump.SIGNATURE, 0xA793, len(streams), dir_rva, 0, 1060, 0)
    return bytes(data)


def test_minidump():
    d = minidump.Minidump(make_dump())
    check('dump: valid', d.valid)
    check('dump: modules', [m['name'] for m in d.modules] == ['GhostOfTsushima.exe', 'tsushimavr.asi'])
    check('dump: a version', d.modules[0]['version'] == '1.2.3.4')
    w = d.where(0x7FF600000000 + 0xB205B8)
    check('dump: where', w and w[0]['name'] == 'GhostOfTsushima.exe' and w[1] == 0xB205B8)
    check('dump: nowhere', d.where(0x1234) is None and d.where(0x7FF600000000 + 0x3800000) is None)
    e = d.exception()
    check('dump: the exception', e and e['code'] == 0xC0000005 and e['name'] == 'access violation' and
          e['params'] == [0, 0x9C8] and e['tid'] == 77)
    check('dump: its registers', e['context'].get('rip') == 0x7FF600000000 + 0xB205B8)
    t = d.threads()
    check('dump: a thread with its name', len(t) == 1 and t[0]['name'] == 'TsushimaVR debug probes')
    frames = d.stack_scan(t[0])
    check('dump: the stack scan, repeats once', [(m, o) for _, m, o in frames] ==
          [('GhostOfTsushima.exe', 0xB205B8), ('tsushimavr.asi', 0x78E3F)])
    check('dump: memory', d.read(0x1000000, 8) == struct.pack('<Q', 0x1234) and d.read(0x1000000 + 30, 8) is None)
    s = d.system()
    check('dump: system', s and s['windows'] == '10.0.26300' and s['cpus'] == 16 and s['cpu_vendor'] == 'GenuineIntel')
    check('dump: misc', d.misc() == {'flags': 3, 'pid': 4242, 'created': 1000, 'user_s': 7, 'kernel_s': 2})
    # Damaged dumps give empty answers.
    for bad in (b'', b'MDMP', b'XXXX' + make_dump()[4:], make_dump()[:200], make_dump()[:-64]):
        try:
            b = minidump.Minidump(bad)
            if b.valid:
                b.threads(), b.exception(), b.system(), b.misc(), b.unloaded()
                for t in b.threads():
                    b.stack_scan(t)
            check('dump: a damaged one does not throw', True)
        except Exception as ex:  # noqa: BLE001
            check(f'dump: a damaged one does not throw ({ex!r})', False)
    check('dump: not a dump', not minidump.Minidump(b'MZ' + b'\0' * 100).valid)


def test_clip():
    start = botlog.parse_clock('12:00:00')
    seek, length, mark = clip.window(botlog.parse_clock('12:00:10.500'), start, 3, 2)
    check('clip: the window', abs(seek - 7.5) < 1e-9 and abs(length - 5.0) < 1e-9 and abs(mark - 3.0) < 1e-9)
    seek, length, mark = clip.window(botlog.parse_clock('12:00:01'), start, 3, 2)
    check('clip: at the video start', seek == 0.0 and abs(length - 3.0) < 1e-9 and abs(mark - 1.0) < 1e-9)
    try:
        clip.window(botlog.parse_clock('11:59:59'), start, 3, 2)
        check('clip: before the video is refused', False)
    except ValueError:
        check('clip: before the video is refused', True)
    args = argparse.Namespace(bright=True, matrix='bt601', range='full')
    check('clip: the bright look', clip.CURVE in clip.look(args) and clip.SAT in clip.look(args))
    args.bright = False
    check('clip: plain', clip.look(args) == '')


def test_exe_diff():
    old = {'funcs': [(0x1000, 0x1100), (0x1100, 0x1180), (0x2000, 0x2400), (0x5000, 0x5100), (0x9000, 0x9010)]}
    # the second function grew by 0x10: everything after moves by 0x10; the last one went.
    new = {'funcs': [(0x1000, 0x1100), (0x1100, 0x1190), (0x2010, 0x2410), (0x5010, 0x5110), (0x7000, 0x7300)]}
    same, moved, lost, hit = exe_diff.walk(old, new)
    check('exe_diff: unchanged', same == 3)
    check('exe_diff: the shift', moved == [(0x2000, 0, 0x10)])
    check('exe_diff: changed', lost == [(0x1100, 0x1180), (0x9000, 0x9010)])
    added = [f for f in new['funcs'] if f[0] not in hit]
    check('exe_diff: new code', added == [(0x1100, 0x1190), (0x7000, 0x7300)])
    check('exe_diff: regions', exe_diff.cluster([(0x1000, 0x1100), (0x1200, 0x1300), (0x9000, 0x9100)]) ==
          [[0x1000, 0x1300, 2], [0x9000, 0x9100, 1]])
    img = bytearray(64)
    img[0:6] = b'hello\0'
    img[16:28] = 'world!'.encode('utf-16-le')
    check('exe_diff: text', exe_diff.text_at(img, 0) == 'hello' and exe_diff.text_at(img, 16) == 'L"world!"'
          and exe_diff.text_at(img, 40) is None)


def main():
    test_clock()
    test_log()
    test_guarding()
    test_names()
    test_minidump()
    test_clip()
    test_exe_diff()
    print(f'debug tools (python): {checks} checks, {failures} failures')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
