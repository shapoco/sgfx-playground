#!/usr/bin/env python3
"""The sounds, synthesized: make_sounds.py ../app/model/sounds [DIR for WAV files]
IMA ADPCM, 16 kHz, mono. In the order of enum Sound in app/actors.hpp; the wind, a loop, is the last."""
import sys, wave
import numpy as np
R = 16000; rng = np.random.RandomState(5)
T = lambda s: np.arange(int(s * R)) / R
def noise(n): return rng.uniform(-1, 1, n)
def band(x, lo, hi, soft=.35):                      # in the spectrum, with soft edges
    n = len(x); f = np.maximum(np.fft.rfftfreq(n, 1 / R), 1); g = 1 / (1 + (lo / f) ** (2 / soft)) / (1 + (f / hi) ** (2 / soft)); return np.fft.irfft(np.fft.rfft(x) * g, n)
def env(t, a, d, p=1.0): return np.minimum(t / max(a, 1e-4), 1) * np.exp(-np.maximum(t - a, 0) / d) ** p
def tone(f, t): f = np.broadcast_to(f, t.shape); return np.sin(2 * np.pi * np.cumsum(f) / R)
def modes(t, fs, d, amp=None): return sum((1 if amp is None else amp[i]) * np.sin(2 * np.pi * f * t + i) * np.exp(-t / (d * (1 - .055 * i))) for i, f in enumerate(fs))
def sweepnoise(t, f0, f1, w=.5):                     # a band that moves: the rush of a blade
    n = noise(len(t)); out = np.zeros(len(t)); K = 10
    for k in range(K):
        c = f0 * (f1 / f0) ** (k / (K - 1)); m = np.exp(-((np.linspace(0, 1, len(t)) - k / (K - 1)) * K / 1.4) ** 2); out += band(n, c * (1 - w / 2), c * (1 + w / 2)) * m
    return out
def room(x, wet=.25, s=.9, tail=.5):                 # stone walls
    x = x.copy(); x[-480:] *= np.linspace(1, 0, 480)
    n = int(R * s); ir = band(noise(n) * np.exp(-np.arange(n) / R / (s / 4)), 150, 3500); ir[:int(.012 * R)] = 0; ir /= np.sqrt(np.sum(ir ** 2)); L = len(x) + int(tail * R)
    y = np.fft.irfft(np.fft.rfft(x, L + n) * np.fft.rfft(ir, L + n))[:L]; z = np.zeros(L); z[:len(x)] = x; y = z + wet * y; k = int(.12 * R); y[-k:] *= np.linspace(1, 0, k); return y
def growl(t, f, form, rough=28, breath=.3, seed=0):   # a throat: pulses through formants
    f = np.broadcast_to(f, t.shape) * (1 + .06 * band(noise(len(t)), 3, 25) / .05 * .25); ph = np.cumsum(f) / R; p = 2 * (ph % 1) - 1; p = np.sign(p) * np.abs(p) ** .5 + breath * noise(len(t))
    p *= .6 + .4 * np.sin(2 * np.pi * np.cumsum(np.full(len(t), rough) * (1 + .3 * np.sin(9 * t))) / R); return sum(a * band(p, c * .82, c * 1.2) for c, a in form)
def shape(t, *pts): return np.interp(t / t[-1], *zip(*pts))
STEEL = [1180, 1873, 2650, 3417, 4390, 5210, 6330, 7150]
def swing(s, f0, f1, k): t = T(s); return sweepnoise(t, f0, f1, .7) * np.sin(np.pi * np.clip(t / s, 0, 1)) ** 1.4 * k + .06 * modes(t, STEEL[2:5], .10) * env(t, s * .5, .1)
def cut(s, deep):
    t = T(s); wet = band(noise(len(t)), 250, 1900) * env(t, .002, .05 * deep) + .8 * band(noise(len(t)), 700, 4200) * np.exp(-((t - .045 * deep) / .02) ** 2)
    thud = tone(150 / deep * np.exp(-t * 9) + 48, t) * env(t, .002, .07 * deep); return 1.1 * wet + 1.3 * thud + .13 * modes(t, STEEL[:4], .05)
def block():                                          # a blow on a padded plate: weight and a dull crack, nothing that rings
    t = T(.24); return 1.5 * tone(130 * np.exp(-t * 16) + 52, t) * env(t, .001, .045) + 7.5 * band(noise(len(t)), 220, 800) * env(t, .001, .034) + 1.0 * band(noise(len(t)), 900, 2600) * env(t, .0005, .007) + .35 * band(noise(len(t)), 120, 420) * env(np.maximum(t - .03, 0), .004, .03) * (t > .03)
def step(): t = T(.22); return 1.1 * tone(95 * np.exp(-t * 14) + 45, t) * env(t, .002, .035) + .5 * band(noise(len(t)), 500, 2600) * env(t, .003, .022) + .10 * modes(t, [2210, 3130, 4470], .05) * env(np.maximum(t - .03, 0), .004, .05)
def roll():
    t = T(.62); x = .5 * band(noise(len(t)), 150, 1100) * np.sin(np.pi * t / .62) ** .7
    for k in (.05, .19, .30, .44): u = np.maximum(t - k, 0); x += (t > k) * (.8 * tone(90 * np.exp(-u * 12) + 50, u) * env(u, .002, .04) + .04 * modes(u, [1490, 2350, 3620, 4710], .03))
    return x
def crawler(): t = T(.55); return growl(t, 210 * shape(t, (0, .8), (.2, 1.5), (.5, 1.1), (1, .7)), [(900, 1), (2300, .9), (3600, .5)], 46, .8) * shape(t, (0, 0), (.06, 1), (.5, .7), (1, 0))
def stalker(): t = T(.95); return growl(t, 145 * shape(t, (0, .7), (.18, 1.9), (.45, 1.5), (1, .55)), [(620, 1), (1450, .9), (3100, .7)], 31, .6) * shape(t, (0, 0), (.08, 1), (.6, .8), (1, 0)) + .25 * sweepnoise(t, 2200, 900) * shape(t, (0, 0), (.2, 1), (1, 0))
def brute(): t = T(1.15); return growl(t, 62 * shape(t, (0, .8), (.25, 1.25), (.6, 1), (1, .6)), [(240, 1.3), (560, 1), (1250, .5)], 17, .35) * shape(t, (0, 0), (.12, 1), (.65, .85), (1, 0))
def bite(): t = T(.24); return 1.0 * band(noise(len(t)), 900, 3800) * (env(t, .001, .012) + .8 * (t > .05) * np.exp(-np.maximum(t - .05, 0) / .02)) + .8 * tone(170 * np.exp(-t * 12) + 60, t) * env(t, .001, .04)
def die(k):
    if k == 1: t = T(.75); x = growl(t, 330 * shape(t, (0, 1.4), (.15, 1.9), (1, .35)), [(1100, 1), (2700, .9), (4000, .5)], 60, .9)
    elif k == 2: t = T(1.3); x = growl(t, 190 * shape(t, (0, 1.2), (.12, 2.0), (.5, 1.2), (1, .3)), [(700, 1), (1650, .9), (3300, .6)], 24, .7)
    else: t = T(1.7); x = growl(t, 75 * shape(t, (0, 1.2), (.15, 1.5), (.6, .9), (1, .4)), [(260, 1.3), (610, 1), (1400, .6)], 13, .5)
    return x * shape(t, (0, 0), (.04, 1), (.5, .75), (1, 0))
def slam(): t = T(.9); return 1.6 * tone(85 * np.exp(-t * 6) + 34, t) * env(t, .002, .17) + .9 * band(noise(len(t)), 60, 900) * env(t, .002, .10) + .35 * band(noise(len(t)), 900, 4000) * env(t, .02, .16) * (.4 + .6 * (rng.rand(len(t) // 160 + 1) > .55).repeat(160)[:len(t)])
def spit(): t = T(.42); return sweepnoise(t, 380, 1700, .9) * env(t, .03, .12) * 1.4 + .8 * growl(t, 95 * shape(t, (0, 1), (.3, 1.7), (1, .6)), [(420, 1), (980, .8)], 25, .8) * env(t, .02, .12)
def splash():
    t = T(.5); x = .8 * band(noise(len(t)), 500, 3000) * env(t, .002, .05)
    for k in range(7): u = np.maximum(t - rng.uniform(.02, .34), 0); x += .28 * tone(rng.uniform(320, 900) * (1 + 7 * u), u) * env(u, .004, .02) * (u > 0)
    return x
def charge(): t = T(1.0); f = shape(t, (0, 1), (1, 1.5)); return sum(tone(b * f, t) * a for b, a in ((330, .5), (415, .35), (495, .35), (660, .25), (1320, .12))) * shape(t, (0, 0), (.85, 1), (1, .2)) * (.8 + .2 * np.sin(2 * np.pi * (6 + 8 * t) * t)) + .22 * sweepnoise(t, 900, 5200) * shape(t, (0, 0), (.9, 1), (1, 0))
def blast(): t = T(1.4); return 1.5 * tone(120 * np.exp(-t * 5) + 32, t) * env(t, .003, .26) + 1.0 * sweepnoise(t, 3800, 260, 1.0) * env(t, .003, .28) + .22 * modes(t, [660, 990, 1320, 1980, 2640], .55) + .5 * band(noise(len(t)), 80, 600) * env(t, .003, .3)
def bolt(): t = T(.6); return .7 * tone(1500 * np.exp(-t * 7) + 320, t) * env(t, .003, .13) + .45 * tone(2260 * np.exp(-t * 6) + 480, t) * env(t, .003, .10) + .5 * sweepnoise(t, 4200, 900) * env(t, .01, .14)
def heal():                                           # not a blessing: a heart that hammers, a strained swell, the breath let go
    t = T(1.5); x = np.zeros(len(t)); up = shape(t, (0, .1), (.55, 1), (.70, .25), (1, 0))
    for k, a in ((.04, .8), (.22, .5), (.50, 1.0), (.66, .65), (.90, 1.2), (1.04, .8)): u = np.maximum(t - k, 0); x += (t >= k) * a * (1.5 * tone(95 * np.exp(-u * 18) + 46, u) * env(u, .003, .055) + 3.5 * band(noise(len(t)), 200, 650) * env(u, .002, .035))
    f = 73.4 * shape(t, (0, 1), (.6, 1.12), (1, 1.06)); saw = lambda f: 2 * ((np.cumsum(f) / R) % 1) - 1
    d = band(saw(f) + saw(f * 1.059) + .7 * saw(f * 1.414), 110, 900) * up * (.75 + .25 * np.sin(2 * np.pi * 9 * t))
    return x + 1.9 * band(d, 220, 1100) + .30 * sweepnoise(t, 300, 2600, .8) * shape(t, (0, 0), (.58, 1), (.66, .2), (1, 0)) + .28 * band(noise(len(t)), 500, 2200) * shape(t, (0, 0), (.62, 0), (.68, 1), (1, 0))
def grunt(): t = T(.36); return growl(t, 125 * shape(t, (0, 1), (.2, 1.25), (1, .75)), [(560, 1.1), (1050, .9), (2500, .35)], 70, .22) * shape(t, (0, 0), (.08, 1), (.45, .7), (1, 0))
def bell(): t = T(4.2); return band(modes(t, [147, 294, 349, 440, 588, 882, 1180], 1.6, [.7, 1, .8, .55, .6, .3, .16]) * np.minimum(t / .004, 1), 100, 1500) * np.minimum((4.2 - t) / .6, 1)
def wind():
    n = int(6 * R); t = np.arange(n) / R; k = lambda a, b: np.sin(2 * np.pi * a * t / 6 + b)     # everything repeats after 6 seconds
    x = band(noise(n), 140, 420, .6) * (.55 + .25 * k(1, 0) + .15 * k(3, 1)) + .5 * band(noise(n), 480, 640, .25) * np.maximum(0, .35 + .4 * k(2, 2) + .25 * k(5, .5)); return x
LIST = [("SWING", lambda: swing(.24, 700, 3200, 1.0), .50), ("SWING2", lambda: swing(.38, 380, 2100, 1.2), .62), ("HIT", lambda: room(cut(.26, 1), .16, .5, .2), .85), ("HIT2", lambda: room(cut(.36, 1.5), .22, .7, .35), .98),
        ("BLOCK", lambda: room(block(), .10, .35, .10), 1.0), ("STEP", lambda: room(step(), .30, .6, .25), .50), ("ROLL", lambda: room(roll(), .2, .5, .15), .55), ("CRAWLER_CRY", lambda: room(crawler(), .3, .9, .35), .62), ("STALKER_CRY", lambda: room(stalker(), .4, 1.2, .5), .72),
        ("BRUTE_CRY", lambda: room(brute(), .4, 1.2, .5), .88), ("BITE", lambda: room(bite(), .2, .5, .15), .70), ("CRAWLER_DIE", lambda: room(die(1), .35, 1, .4), .70), ("STALKER_DIE", lambda: room(die(2), .45, 1.3, .6), .82), ("BRUTE_DIE", lambda: room(die(3), .45, 1.3, .6), .95),
        ("SLAM", lambda: room(slam(), .35, 1.1, .4), 1.0), ("SPIT", lambda: room(spit(), .25, .7, .2), .70), ("SPLASH", lambda: room(splash(), .25, .6, .2), .60), ("CHARGE", lambda: room(charge(), .3, .9, .2), .60), ("BLAST", lambda: room(blast(), .5, 1.5, .8), 1.0),
        ("BOLT", lambda: room(bolt(), .4, 1.0, .4), .70), ("HEAL", lambda: room(heal(), .25, 1.0, .3), .85), ("GRUNT", lambda: room(grunt(), .3, .7, .25), .66), ("BELL", lambda: bell(), .55), ("WIND", wind, .34)]
STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
         1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
def adpcm(x):
    out = bytearray((len(x) + 1) // 2); p = i = 0
    for n, v in enumerate(x):
        s = STEPS[i]; d = int(v) - p; c = 8 if d < 0 else 0; d = abs(d); e = s >> 3
        for bit, k in ((4, s), (2, s >> 1), (1, s >> 2)):
            if d >= k: c |= bit; d -= k; e += k
        p = max(-32768, min(32767, p - e if c & 8 else p + e)); i = max(0, min(88, i + (-1 if c & 7 < 4 else ((c & 7) - 3) * 2))); out[n >> 1] |= c << (n & 1) * 4
    return bytes(out)
if __name__ == "__main__":
    base = sys.argv[1]; total = 0; rows = []
    with open(base + ".cpp", "w") as f:
        f.write('// Generated by assets/make_sounds.py\n#include "sounds.hpp"\nnamespace sound_data {\nnamespace {\n')
        for name, make, level in LIST:
            x = make()
            if name != "WIND":
                q = np.abs(x) > np.abs(x).max() * .004; x = x[:len(x) - int(np.argmax(q[::-1]))]
            # (the small loudspeakers give nothing below 150 Hz: some of it an octave higher)
            low = band(x, 20, 170); x = band(x, 90, 7600, .3) + .5 * (np.abs(low) - np.mean(np.abs(low))) if name != "WIND" else x
            if name != "WIND": x[-160:] *= np.linspace(1, 0, 160)
            x = np.round(x / np.abs(x).max() * level * 30000).astype(int); a = adpcm(x); a += bytes(-len(a) % 4); total += len(a)
            f.write(f"alignas(4) const uint32_t {name}[] = {{{','.join('0x%x' % v for v in np.frombuffer(a, '<u4'))}}};\n"); rows.append(f"{{{name}, {len(x)}}}")
            if len(sys.argv) > 2:
                w = wave.open(f"{sys.argv[2]}/{name}.wav", "wb"); w.setparams((1, 2, R, 0, "NONE", "")); w.writeframes(x.astype("<i2").tobytes()); w.close()
        f.write("}\nconst Sound sounds[COUNT] = {" + ", ".join(rows) + "};\n}\n")
    open(base + ".hpp", "w").write(f"// Generated by assets/make_sounds.py\n#pragma once\n#include <cstdint>\nnamespace sound_data {{\nstruct Sound {{ const uint32_t *data; uint32_t samples; }};\nconstexpr int COUNT = {len(LIST)};\nextern const Sound sounds[COUNT];\n}}\n")
    print(len(LIST), "sounds,", total, "bytes")
