# make_sounds.py <raw folder> <out folder>: trims, band-limits and evens out the spoken clips, and makes the rotor horn.
import pathlib
import sys
import wave

import numpy as np

raw, out = map(pathlib.Path, sys.argv[1:3])


def save(name, x, rate):
    x = np.clip(x, -1, 1)
    with wave.open(str(out / name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes((x * 32000).astype("<i2").tobytes())


for p in sorted(raw.glob("*.wav")):
    with wave.open(str(p)) as w:
        rate = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2") / 32768
    loud = np.flatnonzero(np.abs(x) > 0.01)
    x = x[max(0, loud[0] - rate // 100) : loud[-1] + rate // 25]
    f = np.fft.rfft(np.pad(x, (0, rate // 4)))
    hz = np.fft.rfftfreq(len(x) + rate // 4, 1 / rate)  # a headset: 350 to 4200 Hz
    gain = (
        1
        / np.sqrt(1 + (350 / np.maximum(hz, 1)) ** 6)
        / np.sqrt(1 + (hz / 4200) ** 8)
        * (1 + 0.8 * np.exp(-(((hz - 2500) / 900) ** 2)))
    )
    x = np.fft.irfft(f * gain)[: len(x)]
    x = np.tanh(x / np.abs(x).max() * 2.4)  # squeezed, so it carries over the engine
    n = rate // 200
    x[:n] *= np.linspace(0, 1, n)
    x[-n:] *= np.linspace(1, 0, n)
    save(p.name, x / np.abs(x).max() * 0.9, rate)

rate = 22050
t = np.arange(int(rate * 0.62)) / rate  # low-rotor horn: two rising chirps
x = np.zeros_like(t)
for at in (0.0, 0.31):
    q = (t - at) / 0.24
    on = (q >= 0) & (q < 1)
    ph = 2 * np.pi * (520 * (t - at) + 0.5 * 1500 * (t - at) ** 2)
    x += on * np.sign(np.sin(ph)) * np.minimum(1, np.minimum(q, 1 - q).clip(0) * 25)
f = np.fft.rfft(x)
hz = np.fft.rfftfreq(len(x), 1 / rate)
x = np.fft.irfft(f / np.sqrt(1 + (hz / 3500) ** 6), len(x))
if not (out / "rotor_horn.wav").exists():
    save("rotor_horn.wav", x / np.abs(x).max() * 0.55, rate)
