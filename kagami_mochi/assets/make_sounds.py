#!/usr/bin/env python3
"""The sounds, synthesized: IMA ADPCM, 24 kHz, mono, one after the other in sounds.bin, in the order of
enum Sound in app/sfx.hpp. WAV files for listening go to out/."""
import wave
from common import *

R = 24000
rng = np.random.default_rng(5)
T = lambda s: np.arange(int(s * R)) / R
noise_ = lambda n: rng.uniform(-1, 1, n)


def band(x, lo, hi, soft=.3):
    n = len(x)
    f = np.maximum(np.fft.rfftfreq(n, 1 / R), 1)
    return np.fft.irfft(np.fft.rfft(x) / (1 + (lo / f) ** (2 / soft)) / (1 + (f / hi) ** (2 / soft)), n)


def room(x, wet=.2, s=.5, tail=.25, bright=5000):
    n, L = int(R * s), len(x) + int(tail * R)
    ir = band(noise_(n) * np.exp(-np.arange(n) / R / (s / 5)), 250, bright)
    ir[:int(.006 * R)] = 0
    ir /= np.sqrt(np.sum(ir ** 2))
    y = np.fft.irfft(np.fft.rfft(x, L + n) * np.fft.rfft(ir, L + n))[:L] * wet
    y[:len(x)] += x
    y[-int(.08 * R):] *= np.linspace(1, 0, int(.08 * R))
    return y


def knock(s, modes, click, tone):
    """a blow: modes (Hz, level, seconds), and the noise of the touch"""
    t = T(s)
    x = sum(a * np.sin(2 * np.pi * f * t + i * 1.3) * np.exp(-t / d) for i, (f, a, d) in enumerate(modes))
    x = x * np.minimum(t / .0006, 1)
    return x + click * band(noise_(len(t)), *tone) * np.exp(-t / .0035) * np.minimum(t / .0002, 1)


# "Kon": the hollow body of thin cypress boards
def wood(k):
    f = (742, 690, 815)[k]
    return room(knock(.28, [(f, 1, .052), (f * 1.52, .55, .036), (f * 2.38, .42, .022), (f * 3.55, .22, .012), (f * .52, .35, .040)], .9, (1800, 7500)), .14, .35, .12)


# Dried cake: hard, heavy, with less of a ring
def cake(k):
    f = (468, 545)[k]
    return room(knock(.22, [(f, 1, .034), (f * 1.83, .50, .019), (f * 2.9, .26, .010), (f * .56, .45, .030)], .55, (900, 4200)), .10, .3, .1)


def peel():
    return room(knock(.18, [(610, 1, .026), (980, .5, .016), (1720, .2, .008), (330, .5, .028)], .35, (700, 3000)), .10, .3, .1)


def snap():
    x = np.zeros(int(.32 * R))
    for at, k, g in ((0, 1.0, .55), (.028, 1.12, 1.0)):
        y = knock(.20, [(1480 * k, .8, .020), (2630 * k, .6, .014), (4100 * k, .4, .008), (820 * k, .7, .028)], 1.2, (2500, 9500))
        i = int(at * R)
        x[i:i + len(y)] += g * y[:len(x) - i]
    t = T(.32)
    return room(x + .16 * np.sin(2 * np.pi * 1975 * t) * np.exp(-np.maximum(t - .03, 0) / .07) * (t > .03), .16, .4, .15)


def clatter(hits, s):
    x = np.zeros(int(s * R))
    for at, f, g in hits:
        y = knock(.16, [(f, 1, .035), (f * 1.55, .5, .024), (f * 2.45, .4, .013), (f * .5, .3, .03)], .9, (1500, 7500)) * g
        i = int(at * R)
        x[i:i + len(y)] += y[:len(x) - i]
    return room(x, .16, .4, .15)


def fanfare():
    t = T(3.6)
    out = np.zeros(len(t))
    # Brass and strings, D major from low to high, all at once; the brightness opens and sinks
    voices = [(73.42, .5), (146.83, .8), (220.0, .75), (293.66, 1), (369.99, .85), (440.0, .85), (587.33, .8), (739.99, .5), (880.0, .42), (1174.66, .25)]
    swell = np.minimum(t / .018, 1) * (.62 * np.exp(-t / .22) + .60 * np.exp(-t / 1.35))
    for n, (f, a) in enumerate(voices):
        for det in (-.0032, .0008, .0041):
            vib = 1 + det + .0032 * np.sin(2 * np.pi * (5.2 + n * .07) * t + n) * np.clip((t - .25) / .4, 0, 1) + .010 * np.exp(-t / .018)
            ph = np.cumsum(f * vib) / R + rng.uniform()
            for h in range(1, int(min(26, 10500 / f)) + 1):
                roll = 1 / h ** (.85 + .75 * (1 - np.exp(-t / .75)))
                out += a * roll * np.sin(2 * np.pi * h * ph) * swell * .3
    out /= np.abs(out).max()
    # A crash of cymbals: noise and many partials that do not fit together
    c = np.zeros(len(t))
    for _ in range(90):
        f = np.exp(rng.uniform(np.log(1800), np.log(10800)))
        c += np.sin(2 * np.pi * f * t + rng.uniform(0, 6.3)) * np.exp(-t / rng.uniform(.35, 1.5)) * rng.uniform(.3, 1)
    c = c / np.abs(c).max() + 1.5 * band(noise_(len(t)), 3200, 11000) * (np.exp(-t / .10) + .55 * np.exp(-t / .75))
    c *= np.minimum(t / .0015, 1)
    # The great drum
    d = np.sin(2 * np.pi * np.cumsum(62 + 74 * np.exp(-t / .045)) / R) * np.exp(-t / .34) + .7 * np.sin(2 * np.pi * np.cumsum(186 + 120 * np.exp(-t / .03)) / R) * np.exp(-t / .16)
    d += .6 * band(noise_(len(t)), 200, 1500) * np.exp(-t / .020)
    # Little bells afterwards
    b = np.zeros(len(t))
    for k, (f, at) in enumerate(((2349, .16), (2960, .27), (3520, .38), (4699, .52), (3520, .80), (4699, .98), (5920, 1.2))):
        u = np.maximum(t - at, 0)
        b += (t > at) * (np.sin(2 * np.pi * f * u) + .4 * np.sin(2 * np.pi * f * 2.76 * u) * np.exp(-u / .1)) * np.exp(-u / .38) * np.minimum(u / .001, 1)
    x = 1.0 * out + .34 * c + .62 * d + .055 * b
    x = np.tanh(x * 1.25)
    return room(x, .30, 1.5, .5, 7000) * np.concatenate([np.ones(int(2.9 * R)), np.linspace(1, 0, len(t) + int(.5 * R) - int(2.9 * R)) ** 1.5])


LIST = [("WOOD1", lambda: wood(0), .80), ("WOOD2", lambda: wood(1), .80), ("WOOD3", lambda: wood(2), .80), ("CAKE_1", lambda: cake(0), .85), ("CAKE_2", lambda: cake(1), .80),
        ("PEEL", peel, .70), ("SNAP", snap, .75), ("BREAK", lambda: clatter([(0, 760, 1), (.055, 930, .7), (.10, 690, .5)], .3), .75),
        ("RUIN", lambda: clatter([(0, 700, 1), (.035, 1010, .8), (.09, 560, .9), (.15, 860, .7), (.20, 640, .6), (.29, 980, .5), (.37, 730, .4), (.49, 890, .28), (.62, 690, .2)], .85), .95),
        ("FANFARE", fanfare, 1.0)]

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
         1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]


def adpcm(x):
    out, p, i = bytearray((len(x) + 1) // 2), 0, 0
    for n, v in enumerate(x):
        s = STEPS[i]
        d = int(v) - p
        c = 8 if d < 0 else 0
        d, e = abs(d), s >> 3
        for bit, k in ((4, s), (2, s >> 1), (1, s >> 2)):
            if d >= k:
                c |= bit
                d -= k
                e += k
        p = max(-32768, min(32767, p - e if c & 8 else p + e))
        i = max(0, min(88, i + (-1 if c & 7 < 4 else ((c & 7) - 3) * 2)))
        out[n >> 1] |= c << (n & 1) * 4
    return bytes(out)


if __name__ == "__main__":
    # Head: for each sound its first byte and its number of samples
    head, body = [], b""
    for name, make, level in LIST:
        x = make()
        q = np.abs(x) > np.abs(x).max() * .003
        x = x[:len(x) - int(np.argmax(q[::-1]))]
        # (the small loudspeaker gives next to nothing below 200 Hz: some of it an octave higher)
        low = band(x, 25, 190)
        x = band(band(x, 120, 11000) + .5 * np.abs(low), 110, 11500)
        x[-240:] *= np.linspace(1, 0, 240)
        x = np.round(x / np.abs(x).max() * level * 30000).astype(int)
        head += [8 * len(LIST) + len(body), len(x)]
        a = adpcm(x)
        body += a + bytes(-len(a) % 4)
        w = wave.open(os.path.join(OUT, name + ".wav"), "wb")
        w.setparams((1, 2, R, 0, "NONE", ""))
        w.writeframes(x.astype("<i2").tobytes())
        w.close()
        f = np.abs(np.fft.rfft(x[:R // 4]))
        print(f"{name}: {len(x) / R:.2f} s, strongest at {np.argmax(f) * R / min(len(x), R // 4):.0f} Hz")
    save("sounds.bin", np.frombuffer(np.array(head, "<u4").tobytes() + body, np.uint8))
