#!/usr/bin/env python3
"""Convert PPM screenshots from the host simulator to PNG for viewing."""
import os, sys
from PIL import Image
for path in sys.argv[1:]:
    out = os.path.splitext(path)[0] + ".png"
    Image.open(path).save(out)
    print("wrote", out)
