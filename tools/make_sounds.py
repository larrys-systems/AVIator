# make_sounds.py <raw folder> <out folder>: trims, band-limits and evens out the spoken clips, and makes the chimes and rotor tones.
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


# The controls of the start panel. A click is a very short burst of noise that shakes the switch (high, gone at once) and the
# panel it sits in (low, a little longer). Every part has its own seed, so the files always come out the same.
CLICK = 44100


def hit(x, at, loud, body, snap, thud, seed, hard=1.0):  # at: s. body: Hz of the panel, snap: Hz of the switch
    rng = np.random.default_rng(seed)
    t = np.arange(int(0.16 * CLICK)) / CLICK
    y = 0.9 * hard * rng.standard_normal(len(t)) * np.exp(-t / 0.0011)  # the contact itself
    for i, k in enumerate((1, 1.62, 2.41, 3.37)):  # no whole ratios, or it rings like a bell
        y += 0.9 * hard / (i + 1) ** 0.7 * np.sin(2 * np.pi * snap * k * t + i) * np.exp(-t / (0.006 / k**0.5))
    for i, k in enumerate((1, 1.71, 2.66)):
        y += 0.36 * thud / (i + 1) * np.sin(2 * np.pi * body * k * t) * np.exp(-t / (0.016 / k))
    y *= np.clip(t / 0.0002, 0, 1) * np.clip((0.16 - t) / 0.02, 0, 1)
    i = int(at * CLICK)
    x[i : i + len(y)] += loud * y[: len(x) - i]


def click(name, *hits, length=0.3, loud=0.9):
    if (out / name).exists():
        return
    x = np.zeros(int(length * CLICK))
    for i, h in enumerate(hits):
        hit(x, *h[:5], seed=100 + i, hard=h[5] if len(h) > 5 else 1.0)
    x = np.tanh(1.5 * x / np.abs(x).max())
    save(name, x / np.abs(x).max() * loud, CLICK)


# at, loudness, panel Hz, switch Hz, thud: the spring gives a little first, then the handle snaps over
click(
    "sw_battery_on.wav", (0, 0.22, 260, 2600, 0.3), (0.016, 1, 210, 2100, 0.9), (0.085, 0.7, 95, 900, 1.6, 0.35)
)  # a relay
click("sw_battery_off.wav", (0, 0.2, 240, 2300, 0.3), (0.014, 0.9, 185, 1750, 0.9), (0.05, 0.45, 85, 700, 1.5, 0.3))
click(
    "sw_starter_on.wav",
    (0, 0.22, 280, 2900, 0.3),
    (0.014, 1, 230, 2400, 0.8),
    (0.06, 1, 75, 800, 2.0, 0.4),
    (0.083, 0.35, 80, 1100, 1.0, 0.4),
)
click("sw_starter_off.wav", (0, 0.8, 110, 1300, 1.2, 0.5), (0.02, 0.25, 130, 1500, 0.5, 0.4), loud=0.6)  # lets go by itself
click(
    "sw_fuel_on.wav", (0, 0.35, 170, 1500, 0.8), (0.055, 1, 130, 1250, 1.5), (0.071, 0.35, 150, 1700, 0.5)
)  # out of its latch, over
click("sw_fuel_off.wav", (0, 0.3, 160, 1400, 0.8), (0.04, 1, 115, 1050, 1.7), (0.058, 0.3, 140, 1500, 0.5))
UP, DOWN = [0, 0.05, 0.095, 0.135, 0.17], [0, 0.04, 0.085, 0.135, 0.19]  # notches of the throttle, then its stop
click(
    "sw_throttle_on.wav",
    *[(t, 0.4 + 0.05 * i, 240 + 12 * i, 2200 + 120 * i, 0.35) for i, t in enumerate(UP)],
    (0.215, 1, 150, 1500, 1.4),
    length=0.42,
)
click(
    "sw_throttle_off.wav",
    *[(t, 0.6 - 0.05 * i, 290 - 12 * i, 2700 - 120 * i, 0.35) for i, t in enumerate(DOWN)],
    (0.24, 0.9, 125, 1200, 1.4),
    length=0.44,
)
