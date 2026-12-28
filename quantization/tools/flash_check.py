#!/usr/bin/env python3
"""Looks for flashing in frames written by the preview (WCAG 2.x, "three
flashes"): the most flashes in any second, and the share of the picture that
flashes more than three times in a second (above 0.25: too much).
  flash_check.py DIR     DIR: PNG files, 30 per second, in the order of names"""
import glob, os, re, sys
from multiprocessing import Pool
import numpy as np
from PIL import Image

W, H = 40, 30

def load(f):
    a = np.asarray(Image.open(f).convert("RGB").resize((W, H), Image.BOX), dtype=np.float32) / 255
    a = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    # Relative luminance; and for saturated red the measure of the red flash
    red = np.where(r / np.maximum(r + g + b, 1e-6) >= 0.8, np.maximum(0, (r - g - b) * 320), 0)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b, red

def turns(x, least, dark):
    """For each cell the frames where it has moved by `least` against the last turn"""
    out = np.zeros(x.shape, dtype=np.uint8)
    low, high, way = x[0].copy(), x[0].copy(), np.zeros(x[0].shape, dtype=np.int8)
    for i in range(1, len(x)):
        v = x[i]
        low, high = np.minimum(low, v), np.maximum(high, v)
        up = (v - low >= least) & (low < dark) & (way <= 0)
        down = (high - v >= least) & (v < dark) & (way >= 0)
        out[i] = up | down
        high = np.where(up | down, v, high)
        low = np.where(up | down, v, low)
        way = np.where(up, 1, np.where(down, -1, way))
    return out

if __name__ == "__main__":
    key = lambda f: [int(n) for n in re.findall(r"\d+", os.path.basename(f))]
    files = sorted(glob.glob(sys.argv[1] + "/*.png"), key=key)
    with Pool(8) as p:
        d = p.map(load, files, chunksize=64)
    for name, x, least, dark in (("light", np.stack([a for a, _ in d]), 0.10, 0.80), ("red", np.stack([b for _, b in d]), 20, 1e9)):
        c = np.cumsum(turns(x, least, dark), axis=0).astype(np.int32)
        sec = c[30:] - c[:-30]  # in one second; two turns are a flash
        share = (sec > 6).mean(axis=(1, 2))
        i = int(share.argmax())
        print("%-5s  most flashes of a cell in a second: %.1f; largest share of the picture over three: %.2f at %.1f s" % (name, sec.max() / 2, share[i], i / 30))
        bad = np.where(share > 0.10)[0] // 30
        print("       seconds with more than 0.10:", sorted(set(bad.tolist())))
