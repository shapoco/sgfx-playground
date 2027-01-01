#!/usr/bin/env python3
"""The same frame built in bands of several heights, enlarged side by side:
how well the time within a band is made up for (band 1 is the exact picture).
Run preview.sh with the same BOARD (default: m5corep4x) before.

  BOARD=m5cores3 host/compare.py OUT.png "4,8,1" "span 13" "time 2" ..."""
import subprocess, sys, tempfile, os
from PIL import Image
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
preview = os.path.join(root, "build_host", os.environ.get("BOARD", "m5corep4x"), "preview")
bands = sys.argv[2].split(",")
sheet = Image.new("RGB", (600 * len(bands), 760))
with tempfile.TemporaryDirectory() as d:
    for i, b in enumerate(bands):
        png = os.path.join(d, b + ".png")
        args = [preview, "-t", "1.7"]
        for c in sys.argv[3:] + ["band " + b]:
            args += ["-x", c]
        subprocess.run(args + [png], check=True, stdout=subprocess.DEVNULL)
        im = Image.open(png).convert("RGB")
        x, k = im.width / 2, im.height / 480  # the dancers, in the middle
        im = im.crop((int(x - 150 * k), int(50 * k), int(x + 150 * k), int(430 * k)))
        sheet.paste(im.resize((600, 760), 0), (600 * i, 0))
sheet.save(sys.argv[1])
