"""What a crash dump says (Markdown), read only: tsushimavr_crash.dmp or any minidump.

    python -I tools/debug/crash_report.py <dump> [--exe GhostOfTsushima.exe] [--asi tsushimavr.asi]
                                          [--log tsushimavr.log] [-o crash.md]

The exception and where it happened (module + offset, named), the faulting thread's name and a
scan of its stack (values that point into modules: candidate return addresses), the mod's own
threads, the loaded GPU drivers, overlays, XR runtimes and the like with their versions, and how
long the process had run. Game frames are named from src/core/Signatures.h, the port table,
src/ comments and RE-NOTES.md (with --exe, by their function too); the mod's frames by the log
formats their function uses (--asi of the same build). The dump is parsed as data with
minidump.py: nothing in it is run.
"""
import argparse
import datetime
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import botlog  # noqa: E402
import minidump  # noqa: E402

GAME = 'ghostoftsushima.exe'
MOD = 'tsushimavr.asi'
# Modules worth naming in a crash: GPU drivers, overlays and capture, XR runtimes, NVIDIA
# Streamline, D3D, the ASI loaders, and the mod.
KINDS = [
    ('GPU driver', ('nvwgf2um', 'nvgpucomp', 'nvldumd', 'nvapi64', 'amdxc64', 'amdxx64', 'atidxx64',
                    'atiumd', 'amdenc', 'igd12um', 'igdgmm', 'igc64', 'igxe', 'intelcontrol')),
    ('overlay or capture', ('rtsshooks', 'rtss', 'gameoverlayrenderer', 'discordhook', 'graphics-hook',
                            'obs-', 'nvspcap', 'reshade', 'overwolf', 'medal', 'msiafterburner',
                            'specialk', 'fpsmonitor', 'xboxgamebar', 'gamebar')),
    ('XR runtime', ('openxr', 'virtualdesktop', 'vrclient', 'libovr', 'oculus', 'steamxr', 'pico',
                    'vdxr', 'mixedreality', 'varjo', 'pimax', 'alvr', 'vrserver')),
    ('Streamline / DLSS / FSR', ('sl.', 'nvngx', 'amd_fidelityfx', 'ffx', 'libxess')),
    ('D3D and DXGI', ('d3d12core', 'd3d12.dll', 'd3d11', 'dxgi', 'd3dcompiler', 'dxcompiler', 'dxil')),
    ('controllers', ('vigem', 'xinput', 'hid.dll', 'sdl2')),
]
# The names an ASI loader takes (tools/uninstall.ps1), when it is in the game's folder.
LOADERS = ('d3d12.dll', 'dinput8.dll', 'winmm.dll', 'version.dll', 'dsound.dll', 'dxgi.dll')


def kind_of(name, path='', game_dir=''):
    low = name.lower()
    if low == MOD:
        return 'the mod'
    folder = path.replace('/', '\\').rsplit('\\', 1)[0].lower() if '\\' in path.replace('/', '\\') else ''
    if game_dir and folder == game_dir:
        if low in LOADERS:
            return 'ASI loader'
        if low.endswith('.asi'):
            return 'another ASI mod'
    for kind, keys in KINDS:
        if any(k in low for k in keys):
            return kind
    return None


def name_frame(module, offset, names, exe, asi):
    low = module.lower()
    if low == GAME:
        return names.describe(offset, exe.func_at(offset) if exe else None)
    if low == MOD:
        if asi:
            f, strings = botlog.asi_strings(asi, offset)
            where = f'in function +0x{f[0]:X}' if f else 'no unwind entry'
            return where + ('; it logs: ' + ' | '.join(s[:70] for s in strings[:3]) if strings else '')
        return 'the mod (give --asi of the same build to name it)'
    return kind_of(module) or ''


def report(path, args):
    with open(path, 'rb') as f:
        dump = minidump.Minidump(f.read())
    out = []
    w = out.append
    w(f'# Crash report: {os.path.basename(path)}')
    w('')
    if not dump.valid:
        w('Not a minidump (no MDMP header).')
        return '\n'.join(out)
    names = botlog.Names()
    exe = botlog.Pdata(args.exe) if args.exe else None
    asi = botlog.Pdata(args.asi) if args.asi else None
    t = dump.dump_time()
    w(f'- File: {path} ({os.path.getsize(path):,} bytes), written {t:%Y-%m-%d %H:%M:%S} (local time)' if t else f'- File: {path}')
    sysinfo = dump.system()
    if sysinfo:
        w(f'- Windows {sysinfo["windows"]}{" " + sysinfo["service_pack"] if sysinfo["service_pack"] else ""}, '
          f'{sysinfo["cpus"]} logical CPUs' + (f' ({sysinfo["cpu_vendor"]})' if sysinfo['cpu_vendor'] else ''))
    misc = dump.misc()
    if misc and 'created' in misc and dump.time:
        up = dump.time - misc['created']
        w(f'- Process {misc.get("pid", "?")}: had run {botlog.span(up * 1000)} '
          f'(started {datetime.datetime.fromtimestamp(misc["created"]):%H:%M:%S}); CPU {misc["user_s"]} s user, '
          f'{misc["kernel_s"]} s kernel')
    game = next((m for m in dump.modules if m['name'].lower() == GAME), None)
    mod = next((m for m in dump.modules if m['name'].lower() == MOD), None)
    if game:
        w(f'- The game: {game["path"]}, size 0x{game["size"]:X}, timestamp 0x{game["timestamp"]:08X}'
          + (f' (the --exe given has 0x{exe.timestamp:08X}{"" if exe.timestamp == game["timestamp"] else ": NOT the same build"})' if exe else ''))
    w(f'- The mod: {mod["path"]}, timestamp 0x{mod["timestamp"]:08X} '
      f'({datetime.datetime.fromtimestamp(mod["timestamp"]):%Y-%m-%d %H:%M})' if mod else '- The mod: not loaded')
    if mod and asi and asi.timestamp != mod['timestamp']:
        w(f'  - the --asi given is another build (0x{asi.timestamp:08X}): its names may be wrong')
    w('')

    exc = dump.exception()
    threads = dump.threads()
    by_tid = {t['tid']: t for t in threads}
    w('## The exception')
    if not exc:
        w('None in the dump (a dump made by hand, or of a hang).')
    else:
        where = dump.where(exc['address'])
        place = f'{where[0]["name"]}+0x{where[1]:X}' if where else f'0x{exc["address"]:X} (in no module)'
        detail = ''
        if exc['code'] == 0xC0000005 and len(exc['params']) >= 2:
            detail = f', {"writing" if exc["params"][0] == 1 else "executing" if exc["params"][0] == 8 else "reading"} 0x{exc["params"][1]:X}'
        thread = by_tid.get(exc['tid'], {})
        w(f'- **0x{exc["code"]:08X} ({exc["name"]}) at {place}{detail}**')
        w(f'- Thread {exc["tid"]}' + (f' "{thread.get("name")}"' if thread.get('name') else ' (no name)'))
        if where:
            w(f'- {name_frame(where[0]["name"], where[1], names, exe, asi)}')
        regs = exc['context']
        if regs:
            w('- Registers: ' + ' '.join(f'{k}={v:X}' for k, v in regs.items()))
            pointing = []
            for k, v in regs.items():
                wv = dump.where(v)
                if wv and k != 'rip':
                    pointing.append(f'{k} -> {wv[0]["name"]}+0x{wv[1]:X}')
            if pointing:
                w('- Registers that point into modules: ' + ', '.join(pointing))
        if thread:
            w('')
            w("### The faulting thread's stack (values that point into modules, from rsp up)")
            w('')
            frames = dump.stack_scan(thread, most=40, start=regs.get('rsp') if regs else None)
            rows = [(f'{a:X}', f'{m}+0x{o:X}', name_frame(m, o, names, exe, asi)) for a, m, o in frames]
            w(botlog.md_table(rows, ['stack', 'where', 'name']) if rows else 'Nothing captured.')
    w('')

    # The mod's threads: any stack with tsushimavr.asi on it.
    w("## Threads with the mod on their stack")
    mine = []
    for t in threads:
        frames = dump.stack_scan(t, most=200)
        ours = [(m, o) for _, m, o in frames if m.lower() == MOD]
        if ours:
            rip = dump.where(t['context'].get('rip', 0)) if t['context'] else None
            mine.append((t, ours, rip))
    if not mine:
        w('None.')
    for t, ours, rip in mine:
        top = f'{rip[0]["name"]}+0x{rip[1]:X}' if rip else '?'
        w(f'- {t["tid"]} "{t["name"]}": now at {top}; the mod at ' + ', '.join(f'+0x{o:X}' for _, o in ours[:6]))
        if asi:
            f, strings = botlog.asi_strings(asi, ours[0][1])
            if strings:
                w(f'  - its first function logs: ' + ' | '.join(s[:60] for s in strings[:3]))
    w('')
    named = [t for t in threads if t['name']]
    w(f'## Threads: {len(threads)} ({len(named)} named)')
    counts = {}
    for t in named:
        key = t['name'].rstrip('0123456789 _#')
        counts[key] = counts.get(key, 0) + 1
    w(', '.join(f'{k} x{c}' if c > 1 else k for k, c in sorted(counts.items(), key=lambda x: -x[1])[:40]))
    w('')

    w('## Modules that matter in a crash')
    game_dir = game['path'].replace('/', '\\').rsplit('\\', 1)[0].lower() if game else ''
    rows = []
    for m in dump.modules:
        k = kind_of(m['name'], m['path'], game_dir)
        if k:
            rows.append((k, m['name'], m['version'] or '-', f'0x{m["timestamp"]:08X}', m['path']))
    rows.sort(key=lambda r: r[0])
    w(botlog.md_table(rows, ['kind', 'module', 'version', 'timestamp', 'path']) if rows else 'None found.')
    unloaded = [u for u in dump.unloaded() if kind_of(u['name'])]
    if unloaded:
        w('')
        w('Unloaded before the crash: ' + ', '.join(u['name'] for u in unloaded))
    w('')
    w(f'{len(dump.modules)} modules in all.')

    if args.log:
        log = botlog.Log(args.log)
        crash_lines = [l for l in log.lines if l.sub == 'CRASH (unhandled)']
        if crash_lines:
            w('')
            w('## In the log')
            for l in crash_lines:
                w(f'- [{l.clock}] {l.text}')
    return '\n'.join(out)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('dump')
    p.add_argument('--exe', help="the game's exe of the crashed build (to name frames by function)")
    p.add_argument('--asi', help='tsushimavr.asi of the crashed build (to name the mod\'s frames)')
    p.add_argument('--log', help='the tsushimavr.log of that start (its CRASH lines are listed)')
    p.add_argument('-o', '--out')
    args = p.parse_args()
    text = report(args.dump, args)
    if args.out:
        with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text + '\n')
        print(f'wrote {args.out}')
    else:
        sys.stdout.reconfigure(encoding='utf-8')
        print(text)


if __name__ == '__main__':
    main()
