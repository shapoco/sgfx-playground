#!/usr/bin/env python3
"""Tone mapping of the rendered quads, and a look at them: sheet.py OUT_DIR out.png name [name ...]"""
import sys, numpy as np
from PIL import Image
def tone(a, exposure=1.0):
    a = np.maximum(a, 0) * exposure
    a = a * (2.51 * a + .03) / (a * (2.43 * a + .59) + .14)          # filmic
    return np.clip(a, 0, 1) ** (1 / 2.2)
if __name__ == "__main__":
    ims = [(tone(np.load(f"{sys.argv[1]}/{n}.npy")) * 255).astype(np.uint8) for n in sys.argv[3:]]
    W = max(i.shape[1] for i in ims); s = np.zeros((sum(i.shape[0] + 6 for i in ims), W, 3), np.uint8); y = 0
    for i in ims: s[y:y + i.shape[0], :i.shape[1]] = i; y += i.shape[0] + 6
    Image.fromarray(s).save(sys.argv[2])
