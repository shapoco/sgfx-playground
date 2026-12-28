#!/usr/bin/env python3
"""The music of the demo, computed: 60 beats a minute, one beat a second, so that
the bars of four seconds fall on the scenes (app/timeline.cpp).

  python3 make_bgm.py        writes quantization.wav (stereo, to listen to),
                             quantization.mp3 and bgm.adpcm (what the boards play)

The idea: a small motif (D F E A) on a felt piano. The more of the world has
turned into cubes, the coarser its steps in time and level become, until the
last note is a bare square wave.
"""
import os, subprocess, sys, wave
import numpy as np

R = 32000
END = 266
N = R * END
rng = np.random.default_rng(11)
HERE = os.path.dirname(os.path.abspath(__file__))
A4 = 440.0
NAMES = dict(C=-9, Db=-8, D=-7, Eb=-6, E=-5, F=-4, Gb=-3, G=-2, Ab=-1, A=0, Bb=1, B=2)


def hz(n):
    return A4 * 2 ** ((NAMES[n[:-1]] + 12 * (int(n[-1]) - 4)) / 12)


class Bus:
    def __init__(self):
        self.x = np.zeros((2, N), np.float32)

    def add(self, t, s, gain=1.0, pan=0.0):
        i = int(t * R)
        if i >= N or i < 0:
            return
        s = s[:N - i].astype(np.float32) * gain
        self.x[0, i:i + len(s)] += s * np.sqrt((1 - pan) / 2)
        self.x[1, i:i + len(s)] += s * np.sqrt((1 + pan) / 2)


def T(d):
    return np.arange(int(d * R)) / R


def env(d, a, r):
    t = T(d)
    return np.clip(t / a, 0, 1) ** 1.5 * np.clip((d - t) / r, 0, 1) ** 1.5


def lowpass(x, fc):
    # A gentle slope in the spectrum, no ringing
    n = 1 << (x.shape[-1] - 1).bit_length()  # (a power of two: fast)
    q = np.fft.rfftfreq(n, 1 / R)
    return np.fft.irfft(np.fft.rfft(x, n, axis=-1) / (1 + (q / fc) ** 2), n, axis=-1)[..., :x.shape[-1]]


def highpass(x, fc):
    n = 1 << (x.shape[-1] - 1).bit_length()
    q = np.fft.rfftfreq(n, 1 / R)
    return np.fft.irfft(np.fft.rfft(x, n, axis=-1) * (q / fc) ** 2 / (1 + (q / fc) ** 2), n, axis=-1)[..., :x.shape[-1]]


def piano(f, vel=1.0, d=6.0):
    """Felt on the strings: a dark tone, slightly out of tune with itself"""
    t = T(d)
    s = np.zeros(len(t))
    for det in (-0.0011, 0.0009):
        for k in range(1, 9):
            fk = f * k * np.sqrt(1 + 0.0004 * k * k) * (1 + det)
            if fk > 9000:
                break
            s += np.sin(2 * np.pi * fk * t + k) * np.exp(-t * (0.55 + 0.42 * k) * (f / 220) ** 0.35) / k ** (1.7 + 0.5 * (1 - vel))
    knock = lowpass(rng.normal(size=len(t)) * np.exp(-t * 90), 500) * 0.8
    return (s * 0.5 + knock) * np.clip(t / 0.006, 0, 1) * np.clip((d - t) / 0.4, 0, 1) * vel


def pad(notes, d, a=3.0, r=3.5, bright=5, breath=0.0):
    t = T(d)
    s = np.zeros((2, len(t)))
    for n in notes:
        f = hz(n)
        for c in range(2):
            for det in rng.uniform(-0.0045, 0.0045, 3):
                ph = rng.uniform(0, 7)
                vib = 1.5e-3 * np.sin(2 * np.pi * rng.uniform(0.1, 0.35) * t + ph)
                p = 2 * np.pi * f * (1 + det) * (t + vib)
                for k in range(1, bright + 1):
                    s[c] += np.sin(p * k + ph * k) / k ** 1.6
    s *= env(d, a, r) / (len(notes) * 3)
    if breath:
        s += lowpass(rng.normal(size=s.shape), 700) * breath * env(d, a, r)
    return s


def choir(notes, d, a=3.0, r=4.0):
    """The pad through the formants of an 'o'"""
    s = pad(notes, d, a, r, bright=18)
    f = np.fft.rfft(s, axis=-1)
    q = np.fft.rfftfreq(s.shape[-1], 1 / R)
    g = sum(w * np.exp(-((q - c) / b) ** 2) for c, b, w in ((420, 130, 1.0), (820, 160, 0.6), (2600, 300, 0.12))) + 0.05
    return np.fft.irfft(f * g, s.shape[-1], axis=-1) * 2.2


def thud(f=46, d=1.1, vel=1.0):
    t = T(d)
    return np.sin(2 * np.pi * (f * t + 1.6 * (1 - np.exp(-t * 28)))) * np.exp(-t * 5.5) * vel


def tick(f, d=0.05):
    t = T(d)
    return np.sign(np.sin(2 * np.pi * f * t)) * np.exp(-t * 110)


def crush(x, step, bits):
    """Rounding: the level to 2^bits steps, the time to `step` samples"""
    y = np.repeat(x[..., ::step], step, axis=-1)[..., :x.shape[-1]]
    q = 2.0 ** (bits - 1)
    return np.round(y * q) / q


def stutter(bus, t, d, grain, src_len=0.12):
    """The picture tears: a piece of what is playing, repeated"""
    i, g = int(t * R), int(grain * R)
    n = int(d * R)
    piece = bus.x[:, i:i + int(src_len * R)][:, :g].copy()
    out = np.tile(piece, n // g + 1)[:, :n] * np.linspace(1, 0.4, n)
    bus.x[:, i:i + n] = crush(out, 5, 5)


piano_bus, pads, low, bits, noise = Bus(), Bus(), Bus(), Bus(), Bus()


def add2(bus, t, s, gain):
    i = int(t * R)
    m = min(s.shape[1], N - i)
    bus.x[:, i:i + m] += (s[:, :m] * gain).astype(np.float32)


def motif(t, notes, vel=0.6, beat=2.0, crushed=None, pan=0.0, gain=0.5):
    for k, n in enumerate(notes):
        if n == "-":
            continue
        s = piano(hz(n), vel * (0.9 + 0.2 * rng.random()))
        if crushed:
            s = crush(s * 0.9, *crushed)
        at = t + k * beat + (0 if crushed else rng.uniform(0, 0.03))
        (bits if crushed else piano_bus).add(at, s, gain, pan)


# --- 0-36: the server room. A hum of the mains, fans, blinking
def hum(t, d, gain):
    x = T(d)
    s = sum(np.sin(2 * np.pi * f * x + p) * g for f, p, g in ((50, 0, 1), (100, 1, 0.7), (150, 2, 0.22), (200.4, 3, 0.16), (300.7, 1, 0.07)))
    s = s * (1 + 0.12 * np.sin(2 * np.pi * 0.23 * x)) * env(d, 3, 2.5)
    fan = lowpass(rng.normal(size=(2, len(x))), 420) * env(d, 4, 2.5)
    add2(noise, t, np.stack([s, s]) * 0.05 + fan * 0.35, gain)


def blinks(t, d, rate, gain, fs=(1760, 2093, 2637, 3520)):
    for at in t + np.sort(rng.uniform(0, d, int(rate * d))):
        noise.add(round(at * 8) / 8, tick(rng.choice(fs)), gain * rng.uniform(0.3, 1), rng.uniform(-0.8, 0.8))


hum(0, 38, 1.0)
blinks(3, 31, 2.2, 0.018)
for t, ch in ((2, ["D2", "A2", "D3"]), (10, ["D2", "A2", "F3"]), (18, ["Bb1", "F2", "D3"]), (26, ["G1", "D2", "Bb2", "Eb3"])):
    add2(pads, t, pad(ch, 11), 0.30)
motif(8, ["D4", "F4", "E4", "A3"], 0.5)
motif(20, ["D4", "F4", "E4", "Bb3"], 0.5)
# The one that is wrong: a false note, irregular
for at in (25.4, 26.1, 27.9, 28.3, 30.2, 30.55, 30.8, 32.0, 32.3, 32.5, 32.7, 32.85, 33.0):
    bits.add(at, crush(np.sin(2 * np.pi * hz("Eb5") * T(0.09)) * env(0.09, 0.004, 0.03), 6, 4), 0.13, 0.25)
x = T(3.6)  # ... and the fall into it
fall = lowpass(rng.normal(size=(2, len(x))), 1800) * (x / 3.6) ** 3
fall += np.sin(2 * np.pi * (55 * x + 60 * (x / 3.6) ** 4)) * (x / 3.6) ** 2 * 0.25
add2(noise, 32.6, fall, 0.42)

# --- 36-70: inside. Cold, wide; then the pulse of something alive
low.add(36.2, thud(38, 2.5), 0.9)
for t, ch in ((36, ["D3", "A3", "E4"]), (44, ["Bb2", "F3", "E4"]), (52, ["D3", "Ab3", "Eb4"]), (60, ["Db3", "G3", "D4"])):
    add2(pads, t, choir(ch, 11.5, 2.5, 4), 0.26)
motif(38, ["A5", "-", "E5", "-"], 0.35, 1.5, gain=0.35)
t = 46.0
while t < 77.5:  # its heart, faster and faster
    k = np.clip((t - 46) / 30, 0, 1)
    low.add(t, thud(48, 0.9), 0.45 + 0.35 * k)
    low.add(t + 0.28, thud(42, 0.8), 0.28 + 0.2 * k)
    t += 2.0 if t < 58 else 1.0
# Division: clicks that double
for g in range(9):
    a = 52 + g * 2
    for at in a + rng.uniform(0, 2, min(2 ** g, 70)):
        bits.add(np.round(at * 16) / 16, crush(tick(rng.choice([311, 415, 622, 830, 1244]), 0.06), 4, 4), 0.045 + 0.02 * rng.random(), rng.uniform(-0.9, 0.9))
add2(pads, 58, pad(["D1", "D2", "Eb2"], 13, 6, 2, bright=8), 0.42)

# --- 70-92: red in the server room, the monitor
hum(69.5, 23.5, 1.25)
blinks(70, 20, 6, 0.024, (1244, 1318, 2489))
add2(pads, 69, pad(["G1", "D2", "Ab2", "Eb3"], 12, 2, 3, bright=7), 0.36)
add2(pads, 79, pad(["Gb1", "Db2", "G2", "D3"], 14, 2, 2.5, bright=7), 0.36)
for k in range(12):  # the alarm that nobody comes for: far away, soft
    s = pad(["Eb4"], 0.62, 0.05, 0.25, bright=3)[0] if k % 2 == 0 else pad(["D4"], 0.62, 0.05, 0.25, bright=3)[0]
    bits.add(80 + k, lowpass(s, 900), 0.16 * min(1, (k + 2) / 6), -0.3)

# --- 92-132: the screens. A music box that is too friendly, and wears out
BOX = ["D5", "A5", "F5", "A5", "E5", "A5", "D5", "F5", "Bb4", "F5", "D5", "F5", "C5", "E5", "A4", "C5"]


def box(f, d=1.6):
    x = T(d)
    return (np.sin(2 * np.pi * f * x) + 0.35 * np.sin(2 * np.pi * f * 3.01 * x) * np.exp(-x * 6) + 0.12 * np.sin(2 * np.pi * f * 5.4 * x) * np.exp(-x * 14)) * np.exp(-x * 3.2)


for k in range(76):
    t = 93 + k * 0.5
    if t > 130.5:
        break
    wear = np.clip((t - 99) / 28, 0, 1)
    if rng.random() < 0.55 * wear:
        continue
    s = box(hz(BOX[k % 16]) * (1 - 0.02 * wear * rng.random()))
    if wear > 0:
        s = crush(s, 1 + int(9 * wear), 8 - 4.5 * wear)
    bits.add(t, s, 0.105, 0.25 * np.sin(k))
for t, ch in ((92, ["D2", "A2", "F3"]), (100, ["Bb1", "F2", "D3"]), (106, ["G1", "D2", "Bb2"]), (114, ["Gb1", "Db2", "A2"]), (120, ["F1", "C2", "Ab2", "E3"]), (126, ["E1", "B1", "F2", "Bb2"])):
    add2(pads, t, pad(ch, 10, 2.5, 3, bright=5), 0.34)
for t in np.arange(100, 132, 2.0):
    low.add(t, thud(44, 1.0), 0.35 + 0.012 * (t - 100))

# --- 132-194: out into the room
low.add(132, thud(34, 3.0), 1.2)
hit = pad(["D1", "D2", "Eb2", "A2", "Eb3"], 9, 0.02, 7, bright=14)
add2(pads, 132, crush(hit, 3, 8), 0.75)
for t, ch in ((138, ["D2", "A2", "Eb3", "F3"]), (146, ["Bb1", "F2", "D3", "E3"]), (156, ["G1", "D2", "Bb2", "Gb3"]), (164, ["Gb1", "Db2", "A2", "F3"]),
              (173, ["F1", "C2", "Ab2", "E3"]), (182, ["E1", "B1", "G2", "Bb2", "Eb3"])):
    add2(pads, t, pad(ch, 12, 3, 3.5, bright=7), 0.36)
t = 134.0
while t < 193:
    low.add(t, thud(46, 1.0), 0.6)
    low.add(t + 0.28, thud(41, 0.8), 0.36)
    t += 2 if t < 164 else 1.5
for t in np.arange(134, 193, 0.25):  # what is being taken, piece by piece
    k = 0.25 + 0.55 * np.clip((t - 134) / 50, 0, 1)
    if rng.random() < k:
        bits.add(t, crush(tick(rng.choice([155, 207, 311, 415, 622]), 0.08), 5, 4), 0.075 * rng.uniform(0.4, 1), rng.uniform(-0.9, 0.9))
motif(140, ["D4", "F4", "E4", "A3"], 0.6, 2, (3, 7), -0.2, 0.42)
motif(157, ["D4", "F4", "E4", "Bb3"], 0.6, 1.5, (5, 6), 0.2, 0.40)
motif(166, ["D4", "F4", "Eb4", "A3"], 0.6, 1.5, (7, 5.4), -0.2, 0.38)
motif(175, ["D4", "F4", "Eb4", "Ab3"], 0.6, 1.5, (9, 5), 0.2, 0.36)
motif(184, ["D4", "F4", "Eb4", "Ab3"], 0.6, 2, (12, 4.6), 0, 0.34)

# --- 194-250: the end. A choir over it, up to the earth
for t, d, ch, g in ((193, 14, ["D2", "A2", "D3", "F3"], 0.34), (204, 10, ["Bb1", "F2", "D3", "F3", "A3"], 0.38), (211, 10, ["G1", "D2", "Bb2", "D3", "A3"], 0.42),
                    (218, 9, ["A1", "E2", "A2", "D3", "E3"], 0.46), (224, 9, ["Bb1", "F2", "Bb2", "D3", "A3"], 0.52), (230, 10, ["C2", "G2", "Eb3", "G3", "D4"], 0.58),
                    (236, 14.4, ["D2", "A2", "D3", "F3", "E4", "A4"], 0.66)):
    s = choir(ch, d, 3, 3.5 if t < 236 else 0.6)
    k = np.clip((t - 200) / 40, 0, 1)
    add2(pads, t, crush(s, 1 + int(2 * k), 10 - 2.5 * k) if k > 0 else s, g)
    if t >= 204:
        add2(pads, t, pad([ch[0][:-1] + "1"], d, 2, 3 if t < 236 else 0.6, bright=9), g * 0.8)
for t in np.arange(206, 236, 2.0):
    low.add(t, thud(40, 1.4), 0.55 + 0.012 * (t - 206))
for t in np.arange(236, 250, 1.0):
    low.add(t, thud(38, 1.2), 0.95)
motif(196, ["D5", "F5", "E5", "A4"], 0.45, 2, None, 0, 0.42)
motif(220, ["D4", "F4", "E4", "A4", "D5", "F5", "E5", "A5"], 0.7, 2, (6, 6), 0, 0.36)
for t in np.arange(206, 249.5, 0.125):
    if rng.random() < 0.2 + 0.7 * np.clip((t - 206) / 40, 0, 1):
        bits.add(t, crush(tick(rng.choice([155, 207, 311, 415, 622, 830]), 0.07), 5, 4), 0.06 * rng.uniform(0.3, 1), rng.uniform(-0.9, 0.9))

# --- Mix: a large dark room behind everything but the square waves
def room(x, d, dark, wet):
    t = T(d)
    ir = rng.normal(size=(2, len(t))) * np.exp(-t * 6.0 / d)
    ir = lowpass(ir, dark); ir[:, :int(0.02 * R)] = 0
    ir /= np.sqrt((ir ** 2).sum(-1, keepdims=True))
    n = 1 << int(np.ceil(np.log2(x.shape[1] + len(t))))
    return x + wet * np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)[:, :x.shape[1]]


mix = Bus()
mix.x = (room(piano_bus.x, 5.5, 2200, 0.75) + room(pads.x, 4.5, 1800, 0.45) + low.x * 0.62 + room(bits.x, 2.2, 2600, 0.28) + room(noise.x, 2.5, 2500, 0.22)).astype(np.float32)
for t, d, g in ((99.4, 0.35, 0.05), (132.0, 0.45, 0.045), (135.2, 0.25, 0.03), (141, 0.25, 0.04), (109.5, 0.3, 0.05), (125, 0.25, 0.03), (165, 0.3, 0.05), (185, 0.3, 0.04), (209, 0.3, 0.05)):
    stutter(mix, t, d, g)
# At 250 it stops, as the earth does; what remains is dry
x = mix.x
i = int(250 * R)
fade = np.ones(N); fade[i:i + int(0.05 * R)] = np.linspace(1, 0, int(0.05 * R)); fade[i + int(0.05 * R):] = 0
x = x * fade
# The level, evened out over a few seconds, then a soft limit
e = np.sqrt(lowpass(np.pad((x ** 2).mean(0), 0), 0.15).clip(1e-7))
x = x * (0.13 / np.maximum(e, 0.05)) ** 0.45
x = np.tanh(x * 2.1) * 0.80
# The title: the motif, and its last note rounded
last = Bus()
for k, n in enumerate(["D4", "F4", "E4"]):
    last.add(251.5 + k * 1.5, piano(hz(n), 0.6, 5), 0.42)
tone = T(3.2)
last.add(256.0, np.sign(np.sin(2 * np.pi * hz("A3") * tone)) * np.floor(8 * np.exp(-tone * 1.1) + 0.5) / 8, 0.10)
for k in range(10):
    last.add(256 + k * 0.125 + (k > 5) * 0.5, tick(rng.choice([311, 415, 622]), 0.06), 0.10, rng.uniform(-0.5, 0.5))
x = x + np.tanh(room(last.x, 4, 2000, 0.35))
x[:, -R // 2:] *= np.linspace(1, 0, R // 2)
x = np.clip(x / max(1, np.abs(x).max() / 0.95), -1, 1)


def save(path, y, rate):
    with wave.open(path, "wb") as w:
        w.setnchannels(y.shape[0]); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes((y.T * 32767).astype("<i2").tobytes())


out = os.path.join(HERE, "quantization.wav")
save(out, x, R)
subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", out, "-b:a", "192k", os.path.join(HERE, "quantization.mp3")], check=True)

# --- For the boards
subprocess.run([sys.executable, os.path.join(HERE, "encode.py")], check=True)
for a in range(0, END, 14):
    seg = x[:, a * R:(a + 14) * R]
    print("%3d s  rms %.3f  peak %.2f" % (a, np.sqrt((seg ** 2).mean()), np.abs(seg).max()))
