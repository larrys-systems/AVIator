# make_start_noises.py <recordings> <out folder>: what you hear while the engine is started by hand, for src/audio/ambience.h.
# Recordings, all public domain (CC0), as <number>.wav, mono, 44100 Hz (ffmpeg -ac 1 -ar 44100):
#   425480 a Bell 206 from the starter to flight, by schneidi67, freesound.org     83695 a spark igniter, by GallerShades, freesound.org
#   0709 an electric pump, by Joseph Sardin, bigsoundbank.com
import pathlib
import sys
import wave

import numpy as np

raw, out = map(pathlib.Path, sys.argv[1:3])
R = 44100


def load(name, a, b, low=60):  # seconds a to b, without what is below low Hz
    with wave.open(str(raw / f"{name}.wav")) as w:
        w.setpos(int(a * R))
        x = np.frombuffer(w.readframes(int((b - a) * R)), "<i2") / 32768
    f = np.fft.rfft(x)
    hz = np.fft.rfftfreq(len(x), 1 / R)
    return np.fft.irfft(f / np.sqrt(1 + (low / np.maximum(hz, 0.1)) ** 8), len(x))


def save(name, x, rms):
    x = x * rms / np.sqrt((x * x).mean())
    x = np.where(np.abs(x) > 0.7, np.sign(x) * (0.7 + 0.28 * np.tanh((np.abs(x) - 0.7) / 0.28)), x)
    with wave.open(str(out / name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(R)
        w.writeframes((x * 32000).astype("<i2").tobytes())


def loop(x, fade):  # its end runs into its beginning
    n = int(fade * R)
    k = np.sin(np.linspace(0, np.pi / 2, n))
    y = x[:-n].copy()
    y[:n] = x[:n] * k + x[-n:] * k[::-1]
    return y


def steady(x, line, span):  # the whine still climbs a little there: played so that its pitch stays
    n, step = 16384, 1102
    at = np.arange(0, len(x) - n, step)
    hz = np.fft.rfftfreq(n * 4, 1 / R)
    top = []
    for i in at:  # the line may only move a little from one look to the next
        band = np.abs(hz - (top[-1] if top else line)) < (12 if top else span)
        top.append(hz[band][np.abs(np.fft.rfft(x[i : i + n] * np.hanning(n), n * 4))[band].argmax()])
    curve = np.poly1d(np.polyfit((at + n / 2) / R, top, 2))
    pitch = curve(np.arange(len(x)) / R)
    print(f"  whine {pitch[0]:.0f} to {pitch[-1]:.0f} Hz, off the curve by {np.std(top - curve((at + n / 2) / R)):.1f} Hz")
    where = np.concatenate([[0], np.cumsum(pitch[len(x) // 2] / pitch)[:-1]])
    return np.interp(where[where < len(x) - 1], np.arange(len(x)), x)


def aligned(x, fade):  # cut where the end swings like the beginning, or the whine cancels itself out in the fade
    n = int(fade * R)
    best = max(range(0, 2000), key=lambda k: float(x[:n] @ x[len(x) - n - k : len(x) - k]))
    return loop(x[: len(x) - best], fade)


save("st_pump.wav", loop(load("0709", 2, 7), 0.8), 0.1)
save("st_starter.wav", aligned(steady(load("425480", 26.1, 28.9, 250), 3500, 200), 0.35), 0.1)
save("st_idle.wav", loop(load("425480", 92, 98.5), 1.2), 0.1)
x = load("425480", 31.65, 38.4)
x[: int(0.02 * R)] *= np.linspace(0, 1, int(0.02 * R))
x[-int(2.2 * R) :] *= np.cos(np.linspace(0, np.pi / 2, int(2.2 * R))) ** 2
save("st_light.wav", x, 0.16)
s = load("83695", 0, 6, 900)  # ten sparks, 0.12 s each
env = np.convolve(np.abs(s), np.ones(64) / 64, "same")
sparks = []
i = int(0.95 * R)
while len(sparks) < 10:
    i += int(np.argmax(env[i:] > 0.2 * env[int(1.2 * R) :].max()))
    y = s[i - 150 : i - 150 + int(0.12 * R)] * np.clip(np.arange(int(0.12 * R)) / 60, 0, 1)
    sparks.append(y / np.abs(y).max() * np.clip((len(y) - np.arange(len(y))) / (0.06 * R), 0, 1))
    i += int(0.25 * R)
save("st_sparks.wav", np.concatenate(sparks), 0.06)
