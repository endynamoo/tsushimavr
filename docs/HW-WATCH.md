# Hardware watch (`hw.trigger`)

`hw.trigger` arms hardware **data** breakpoints (DR0-DR3) on up to four exact
addresses. It exists to answer one question without guessing: *which code reads
or writes this piece of camera state?* The vectored exception handler logs the
faulting RIP (with its module offset), the thread id and the full register set
at the first unique access sites. Nothing is ever written to game memory.

The page guard (`guard.trigger`) still exists for the first-access-on-a-page
case; it also chases one write/read pair through `PAGE_GUARD`. The hardware
watch is the precise tool: it fires on *every* access to the watched bytes and
works for reads, which the page guard cannot see after the first fault.

## Files

All three live in the same directory as `tsushimavr.asi` (`build\bin` in a
development build, the game folder after deployment):

| File | Purpose |
|---|---|
| `hw.trigger` | arm / re-arm; the file is read and deleted within 100 ms |
| `hw.stop` | any content; disarms and clears DR0-DR7 on every thread |
| `guard.trigger` | one hex address for the `PAGE_GUARD` probe (unchanged) |

## Format

One item per line. `#` starts a comment, blank lines are ignored.

```
# the transform object from the camera hook (module+0xB2E309)
rbx=caller

# watch the buffer the object points at, and its entry at +0xC0
[rbx+0x98]:8
[rbx+0x98]+0xC0:8

# pointer fields: watch the object each one points at
[rbx+0x20]:8
[rbx+0x26]:8
```

| Item | Meaning |
|---|---|
| `rbx=caller` | newest transform object seen in RBX at the camera post-process hook (published every call, must be < 3 s old) |
| `rbx=prev` | the object that `caller` replaced, for double-buffered state |
| `rbx=0x1F4A2B3C400` | a literal object pointer |
| `[expr]` | read the qword at `expr` and use it as the watch address |
| `expr+N` / `expr-N` | pointer arithmetic (hex constants) |
| `0x203C90E81A0` | a plain absolute address |
| `:N` | watch N bytes, 1..32 (default 8) |
| `write=1` | trap writes only, and log each one (up to 60) with the new value, the registers and up to 16 return addresses (default `0`) |
| `follow=1` | re-evaluate the expressions every 500 ms and re-arm when a pointer moves (default `0`) |

`(...)` groups and the operators `+`/`-` are supported; numbers are hex.

Examples:

| Line | Watches |
|---|---|
| `[rbx+0x98]+0xC0` | the data at `*(rbx+0x98) + 0xC0` |
| `rbx+0x20` | the field at `rbx+0x20` itself (whoever reads or writes the pointer) |
| `[rbx+0x20]` | the object the field points at |
| `0x203C90E81A0:32` | 32 bytes at that address: four 8-byte slots |

## Limits

- **Four slots.** DR0-DR3 are four 1/2/4/8-byte addresses. A longer range is
  split into 8-byte slots (a 32-byte range uses all four). Entries that do not
  fit are skipped and logged.
- **Alignment.** Each slot is aligned down to its length (hardware requires
  it); the log shows the aligned address it actually armed.
- **Readable only.** Every address is validated with `VirtualQuery` first:
  committed, readable, not a guard page, and fully inside one region. Anything
  else is skipped with `hw: skip "..."`, including a `[...]` dereference whose
  pointer is not mapped.
- **Per thread.** Debug registers are architectural state of each thread, so
  the probe writes them on every thread of the process and rescans every 500 ms
  for threads created later.
- **Read/Write.** `RWn = 11`, so both reads and writes trap. With `write=1` it is
  `01`: only writes trap. Use that for a value that is read all the time and rarely
  changed, where readers would use up the detailed lines. The return addresses come
  from the exe's unwind data, starting at the code that did the write. The RIP is
  the instruction after it.

## Log

Arming:

```
hw: rbx=caller -> 000002CDBC28C080
hw: armed 4 slot(s) dr7=0xBBBB0055 on 137 thread(s)
hw:   slot0 watch=000002CDBC28E000 len=8 expr="[rbx+0x98]" mem=0x3F80000000000000
hw:   slot1 watch=000002CDBC28E0C0 len=8 expr="[rbx+0x98]+0xC0" mem=0x...
hw:   slot2 watch=000002CDBF1A2040 len=8 expr="[rbx+0x20]" mem=0x...
hw:   slot3 watch=000002CDBF1A2080 len=8 expr="[rbx+0x26]" mem=0x...
hw: follow=off; create hw.stop to disarm
```

First hits (three detailed sites per slot, then RIP-only lines, 48 unique sites
total):

```
hw: hit slot=1 watch=000002CDBC28E0C0 len=8 expr="[rbx+0x98]+0xC0" rip=00007FF7103AE4C2 (module+0xB2E4C2) thread=17992 dr6=0x00000002 dr7=0xBBBB0055
hw:   rax=.. rbx=.. rcx=.. rdx=.. rsi=.. rdi=.. rbp=.. rsp=..
hw:   r8=.. r9=.. r10=.. r11=.. r12=.. r13=.. r14=.. r15=..
hw:   mem=... f=[...]
```

Every 5 s while armed:

```
hw: status hits=1842 slot0=0 slot1=1842 slot2=0 slot3=0 sites=3 threads=141 refused=0
```

`slot0=0` after a few seconds means that particular address is not touched —
that is a result too (the buffer head is not read).

## Live test: the look-at target

The camera caller at `module+0xB2E09D` holds a transform object in RBX. Writing
the palette camera translation at `module+0xB2E309` works, but yaw/pitch there
are ignored, so the view direction comes from an upstream look-at target. The
suspect fields are `[rbx+0x98]` (a buffer of camera-like matrices, `+0xC0`
inside it) and the pointer fields at `[rbx+0x20]` / `[rbx+0x26]`.

1. Run the game until gameplay. `tsushimavr.log` prints, every 2 s:

   ```
   camera: caller rbx=000002CDBC28C080 f80=... f98=000002CDBC28E000 ...
   ```

2. Write `hw.trigger` next to `tsushimavr.asi` — `python tools/hw_watch.py`
   writes exactly this set (use `--dir` for another folder, `--stop` to
   disarm), or copy `tools/hw_watch_example.trigger`:

   ```
   rbx=caller
   [rbx+0x98]:8
   [rbx+0x98]+0xC0:8
   [rbx+0x20]:8
   [rbx+0x26]:8
   ```

3. Read the arm block. Confirm `slot1 watch == slot0 watch + 0xC0` and that
   slot2/slot3 are mapped; a `hw: skip` line names the field that is not a
   pointer this frame.

4. Move the camera. The hits for slot1 identify the code that consumes
   `[rbx+0x98]+0xC0`; hits for slot2/slot3 identify the code that reads the
   look-at target. Those RIPs are the candidates to hook instead of the palette.

5. `hw.stop` disarms. `follow=1` keeps the watch on the live object if the game
   flips between two transform objects.

Do not poke the watched memory while a watch is armed: a write there is exactly
what the probe is looking for, and a debugger or script writing it would look
like the game.
