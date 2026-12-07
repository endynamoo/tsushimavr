"""Records the game's sound to a WAV, for trailers and clips.

    python tools/record_game_audio.py OUT.wav --process GhostOfTsushima.exe [--exe PATH]
    python tools/record_game_audio.py OUT.wav [--device "Speakers (Virtual Desktop Audio)"]

With --process (use it for every bout): runs build/bin/process_audio.exe (built by CMake from
tools/process_audio/ProcessAudio.cpp), which records only that process tree's sound through
Windows' process loopback (Windows 10 build 20348+ / Windows 11), on whichever device it plays.
Music or anything else the PC plays stays out. It waits for the process, fills the silences by
the wall clock (the WAV stays in step with the video) and also stops when the game exits.
--exe gives the exe's path if it is not in build/bin.

Without --process, the old way: it records everything the PC plays (background music included).

Uses WASAPI loopback through the `soundcard` package (BSD-3, pure Python + cffi). It stops
when OUT.wav.stop appears next to it, or on Ctrl+C. OUT.wav.start holds the wall-clock time
(epoch seconds) of the first sample, to line the sound up with the video's boutN_start.txt.
The default device is the system's default speaker; with Virtual Desktop the game plays to
"Speakers (Virtual Desktop Audio)".
"""

import os
import subprocess
import sys
import time
import wave

RATE = 48000
BLOCK = RATE // 10  # 100 ms


def run_process_audio(out, process):
    """Records only `process`'s sound with process_audio.exe; returns its exit code."""
    exe = None
    if '--exe' in sys.argv:
        exe = sys.argv[sys.argv.index('--exe') + 1]
    else:
        repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        for c in (os.path.join(repo, 'build', 'bin', 'process_audio.exe'),
                  os.path.join(os.path.dirname(os.path.abspath(__file__)), 'process_audio.exe')):
            if os.path.exists(c):
                exe = c
                break
    if not exe or not os.path.exists(exe):
        sys.exit('process_audio.exe not found: build it (cmake --build build --config Release '
                 '--target process_audio) or give --exe PATH')
    proc = subprocess.Popen([exe, '--process', process, '--out', out])
    while True:
        try:
            return proc.wait()
        except KeyboardInterrupt:  # the exe gets the Ctrl+C too and closes its WAV itself
            pass


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    if '--process' in sys.argv:
        sys.exit(run_process_audio(out, sys.argv[sys.argv.index('--process') + 1]))
    import numpy as np
    import soundcard as sc
    name = None
    if '--device' in sys.argv:
        name = sys.argv[sys.argv.index('--device') + 1]
    speaker = sc.get_speaker(name) if name else sc.default_speaker()
    mic = sc.get_microphone(id=str(speaker.name), include_loopback=True)
    stop = out + '.stop'
    if os.path.exists(stop):
        os.remove(stop)
    with wave.open(out, 'wb') as w, mic.recorder(samplerate=RATE, channels=2) as rec:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        first = True
        while not os.path.exists(stop):
            data = rec.record(numframes=BLOCK)
            if first:
                with open(out + '.start', 'w') as f:
                    f.write('%.6f' % (time.time() - len(data) / RATE))
                first = False
            pcm = np.clip(data, -1.0, 1.0)
            w.writeframes((pcm * 32767).astype('<i2').tobytes())
    print('stopped:', out)


if __name__ == '__main__':
    main()
