# make_sounds.py <raw folder> <out folder> [folder of switch recordings]: trims, band-limits and evens out the spoken clips, and makes the chimes and rotor tones.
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

# The chimes follow "The design and production of auditory warnings for helicopters 1: the Sea King" (ISVR report AC527A,
# 1986), figures 7 to 17. A pulse is a table of frequencies and weights, replayed faster for a higher note.
# pulse: frequencies, weights, its own note, whether it fades slowly, delay of the upper half in s
RED = [985, 1175, 1465, 1655, 1945, 2135, 2425], [300, 498, 630, 690, 982, 1026, 1119], 240, True, 0.05
AMBER = [500, 900, 1200, 1400, 1500, 1550, 1575, 1590, 1595], [545, 347, 557, 641, 628, 626, 641, 656, 660], 225, True, 0
HEIGHT = (
    [600, 1000, 1400, 1800, 2000, 2100, 2150, 2175, 2190, 2200],
    [2184, 298, 641, 730, 1099, 1073, 1009, 987, 976, 969],
    200,
    False,
    0,
)


def pulse(kind, note):
    freqs, weights, own, fades, delay = kind
    k = note / own
    length, rise = 0.15 / k, 0.025 / k
    t = np.arange(int(length * rate)) / rate
    x = np.zeros_like(t)
    for i, (f, w) in enumerate(zip(freqs, weights)):
        late = delay / k if i >= len(freqs) // 2 else 0
        x += w * np.sin(2 * np.pi * f * k * t + 0.7 * i * i) * np.clip((t - late) / rise, 0, 1)
    end = np.sin(np.clip((length - t) / (length - rise if fades else rise), 0, 1) * np.pi / 2)
    return x * end ** (2 if fades else 1) / sum(weights)


def chime(name, kind, notes, apart, quieter=()):  # quieter: dB, for the first ones
    x = np.zeros(int((apart * len(notes) + 0.06) * rate))
    for i, note in enumerate(notes):
        p = pulse(kind, note) * 10 ** (-(quieter[i] if i < len(quieter) else 0) / 20)
        at = int(i * apart * rate)
        x[at : at + len(p)] += p[: len(x) - at]
    make(name, x, 0.75)


def tone(name, start, stop, length, gap, times):  # glides from one pitch to the other
    t = np.arange(int(length * rate)) / rate
    turns = start * t + (stop - start) * t * t / 2 / length
    x = np.sin(2 * np.pi * turns) + 0.3 * np.sin(6 * np.pi * turns)
    x *= np.clip(np.minimum(t, length - t) / 0.008, 0, 1)
    make(name, np.tile(np.concatenate([x, np.zeros(int(gap * rate))]), times), 0.5)


def make(name, x, loud):  # yours stay
    if not (out / name).exists():
        save(name, x / np.abs(x).max() * loud, rate)


chime("chime_warning.wav", RED, [279, 279, 352, 352, 352, 352], 0.132, [8, 4, 0, 0, 4, 0])
chime("chime_caution.wav", AMBER, [317, 317, 317, 330, 225], 0.153, [8, 4])
chime("chime_height.wav", HEIGHT, [213, 242, 284], 0.161)  # notes: as heard in an AW101
# An EC135 with Helionix: 600 to 460 Hz, slowly, and 1400 to 1470 Hz, quickly. How slowly and quickly is a guess.
tone("rotor_horn.wav", 600, 460, 0.22, 0.18, 2)
tone("rotor_high.wav", 1400, 1470, 0.07, 0.05, 4)

# The controls of the start panel: single clicks cut out of real switches. Recordings by Joseph Sardin and DavidGreck from
# bigsoundbank.com, public domain (CC0), numbers as there; as <third folder>/<number>.wav, mono, 44100 Hz (ffmpeg -ac 1 -ar 44100).
CLICK = 44100


def click(
    name, *cuts
):  # when to play it (s), recording, where the click starts in it (s), speed: below 1 is heavier, loudness
    x = np.zeros(int((cuts[-1][0] + 0.2) * CLICK))
    for at, number, start, speed, loud in cuts:
        with wave.open(str(pathlib.Path(sys.argv[3]) / f"{number}.wav")) as w:
            a = np.frombuffer(w.readframes(w.getnframes()), "<i2") / 32768
        n = int(0.15 * CLICK)
        y = np.interp((start - 0.004) * CLICK + np.arange(n) * speed, np.arange(len(a)), a)
        y *= np.clip(np.arange(n) / 90, 0, 1) * np.clip((n - np.arange(n)) / (0.06 * CLICK), 0, 1)
        i = int(at * CLICK)
        x[i : i + n] += loud * y / np.abs(y).max()
    if not (out / name).exists():
        loudest = np.sqrt(np.convolve(x * x, np.ones(882) / 882, "same").max())  # all equally loud over 20 ms
        save(name, 0.95 * np.tanh(x / loudest * 0.15), CLICK)  # only the tips of the quietest ones get rounded


if len(sys.argv) > 3:
    # 0540 an old switch, 0026 a wall switch, 1092 a circuit breaker, 0321 small clicks
    click("sw_battery_on.wav", (0, "0540", 6.251, 0.92, 1))
    click("sw_battery_off.wav", (0, "0540", 1.691, 0.92, 1))
    click("sw_starter_on.wav", (0, "0026", 0.256, 0.9, 1))
    click("sw_starter_off.wav", (0, "0026", 1.863, 0.9, 1))
    click("sw_fuel_on.wav", (0, "1092", 0.302, 0.75, 1))
    click("sw_fuel_off.wav", (0, "1092", 2.431, 0.75, 1))
    small = [0.262, 0.782, 1.256, 1.752, 2.341]
    click(
        "sw_throttle_on.wav", *[(0.05 * i, "0321", t, 0.9, 0.45) for i, t in enumerate(small)], (0.26, "1092", 4.051, 0.9, 1)
    )
    click(
        "sw_throttle_off.wav",
        *[(0.05 * i, "0321", t, 0.8, 0.45) for i, t in enumerate(small[::-1])],
        (0.26, "1092", 6.974, 0.8, 1),
    )
