"""Records what the PC plays (the game's sound) to a WAV, for trailers and clips.

    python tools/record_game_audio.py OUT.wav [--device "Speakers (Virtual Desktop Audio)"]

Uses WASAPI loopback through the `soundcard` package (BSD-3, pure Python + cffi). It stops
when OUT.wav.stop appears next to it, or on Ctrl+C. OUT.wav.start holds the wall-clock time
(epoch seconds) of the first sample, to line the sound up with the video's boutN_start.txt.
The default device is the system's default speaker; with Virtual Desktop the game plays to
"Speakers (Virtual Desktop Audio)".
"""

import os
import sys
import time
import wave

import numpy as np
import soundcard as sc

RATE = 48000
BLOCK = RATE // 10  # 100 ms


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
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
