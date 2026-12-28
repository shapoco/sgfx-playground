#!/usr/bin/env python3
"""quantization.wav -> bgm.adpcm, what the boards play: mono, 11025 Hz, 4 bits a
sample.   python3 encode.py   (make_bgm.py calls it; about 20 s)

The music is dark: little above 1 kHz. Plain IMA ADPCM predicts that a sample
is like the last one, and its noise was as loud as the music from 2 kHz on: a
hiss. Here four samples predict the next, with weights of each block's own,
and the codes are searched for the least error.

A block of 256 bytes, any of which can be the first: the 4 samples before it
(16 bits, the latest first), 4 weights (16 bits, 4096: 1), the index of the
step, 0; then 476 samples, the low half of a byte first.
"""
import os, sys, wave
from multiprocessing import Pool
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RB, BLOCK, KEEP = 11025, 476, 16
STEP = np.array([7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767], np.int64)
MOVE = np.array([-1, -1, -1, -1, 2, 4, 6, 8] * 2)
CODE = np.arange(16)


def gain(m, f, rate):
    s = np.fft.rfft(m)
    return np.fft.irfft(s * f(np.fft.rfftfreq(len(m), 1 / rate)), len(m))


def for_boards(x, rate):
    """Small loudspeakers do not reach the bass: it is cut, and its overtones
    raised. The highest treble, there mostly a hiss, is softened"""
    low = lambda fc: lambda f: 1 / (1 + (f / fc) ** 2)
    high = lambda fc: lambda f: (f / fc) ** 2 / (1 + (f / fc) ** 2)
    m = x.mean(0)
    bass = gain(m, low(130), rate)
    m = gain(m, high(110), rate) * 1.25 + gain(np.tanh(bass * 4) * 0.22, high(150), rate)
    m = gain(m, lambda f: 1 / np.sqrt(1 + (f / 3000) ** 4), rate)
    n = int(len(m) * RB / rate)
    m = np.fft.irfft(np.fft.rfft(m)[:n // 2 + 1], n) * n / len(m)
    return np.tanh(m * 1.5) * 0.9


def encode(job):
    """x: blocks x BLOCK samples, hist: blocks x 4. All blocks at once, the
    KEEP best ways of each are followed"""
    x, hist, w = job
    B = len(x); rows = np.arange(B)[:, None]
    idx = np.broadcast_to(np.linspace(0, 84, KEEP).astype(np.int64), (B, KEEP)).copy()
    first = idx.copy()
    h = np.broadcast_to(hist[:, None, :], (B, KEEP, 4)).copy()
    cost = np.zeros((B, KEEP))
    back = np.zeros((BLOCK, B, KEEP), np.uint8); codes = np.zeros((BLOCK, B, KEEP), np.uint8)
    for i in range(BLOCK):
        pred = np.einsum("bkj,bj->bk", h, w) >> 12
        st = STEP[idx][..., None]
        d = (st >> 3) + np.where(CODE & 4, st, 0) + np.where(CODE & 2, st >> 1, 0) + np.where(CODE & 1, st >> 2, 0)
        v = np.clip(pred[..., None] + np.where(CODE & 8, -d, d), -32768, 32767)
        c = (cost[..., None] + (v - x[:, i, None, None]) ** 2.0).reshape(B, -1)
        best = np.argpartition(c, KEEP - 1, axis=1)[:, :KEEP]
        cost = c[rows, best]
        a, k = best >> 4, best & 15
        back[i], codes[i] = a, k
        h = np.concatenate([v.reshape(B, -1)[rows, best][..., None], h[rows, a, :3]], -1)
        idx = np.clip(idx[rows, a] + MOVE[k], 0, 88)
    at = cost.argmin(1); r = np.arange(B)
    err = cost[r, at].sum()
    out = np.zeros((B, BLOCK), np.uint8)
    for i in range(BLOCK - 1, -1, -1):
        out[:, i] = codes[i, r, at]; at = back[i, r, at]
    return out, first[r, at], err


def main():
    with wave.open(os.path.join(HERE, "quantization.wav")) as f:
        rate = f.getframerate()
        x = np.frombuffer(f.readframes(1 << 30), "<i2").reshape(-1, 2).T / 32767
    pcm = np.round(for_boards(x, rate) * 32767).astype(np.int64)
    n = len(pcm) // BLOCK
    pcm = pcm[:n * BLOCK]
    long = np.concatenate([np.zeros(4, np.int64), pcm])
    x = pcm.reshape(n, BLOCK)
    hist = np.stack([long[np.arange(n) * BLOCK + 3 - j] for j in range(4)], 1)
    # The weights of each block: least squares over it, leaning to a decay
    w = np.zeros((n, 4), np.int64)
    for b in range(n):
        y = x[b].astype(float)
        A = np.stack([long[b * BLOCK + 3 - j:b * BLOCK + 3 - j + BLOCK] for j in range(4)], 1).astype(float)
        M = A.T @ A
        w[b] = np.clip(np.round(np.linalg.solve(M + np.eye(4) * (np.trace(M) * 1e-6 + BLOCK * 4), A.T @ y) * 4096), -32768, 32767)
    parts = np.array_split(np.arange(n), 48)
    with Pool(min(8, os.cpu_count())) as p:
        res = p.map(encode, [(x[a], hist[a], w[a]) for a in parts], chunksize=1)
    codes = np.concatenate([a for a, _, _ in res]); first = np.concatenate([a for _, a, _ in res]); err = sum(e for _, _, e in res)
    out = np.zeros((n, 256), np.uint8)
    out[:, 0:8] = hist.astype("<i2").view(np.uint8).reshape(n, 8)
    out[:, 8:16] = w.astype("<i2").view(np.uint8).reshape(n, 8)
    out[:, 16] = first
    out[:, 18:] = codes[:, 0::2] | codes[:, 1::2] << 4
    out.tofile(os.path.join(HERE, "bgm.adpcm"))
    print("adpcm %d KB, noise %.1f dB below the music" % (out.size // 1024, 10 * np.log10((pcm.astype(float) ** 2).sum() / err)))
    if len(sys.argv) > 1: pcm.astype("<i2").tofile(sys.argv[1])  # (to compare with)


if __name__ == "__main__":
    main()
