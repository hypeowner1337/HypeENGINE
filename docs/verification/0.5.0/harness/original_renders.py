#!/usr/bin/env python3
"""Render the current embedded campaign and its PMAP; compare outside source badge."""
import argparse
from pathlib import Path
import subprocess

import numpy as np
from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', type=Path, required=True)
    parser.add_argument('--map', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    embedded, external = output / 'embedded', output / 'external'
    embedded.mkdir()
    external.mkdir()
    host, map_path = str(args.host.resolve()), str(args.map.resolve())
    subprocess.run([host, 'shots', str(embedded)], check=True)
    subprocess.run([host, '--map', map_path, 'shots', str(external)], check=True)
    count = 0
    for path in sorted(embedded.glob('*.ppm')):
        a = np.asarray(Image.open(path))
        b = np.asarray(Image.open(external / path.name))
        assert a.shape == b.shape == (720, 1280, 3)
        different = np.any(a != b, axis=2)
        inside = int(different[124:165, 640:1230].sum())
        different[124:165, 640:1230] = False
        outside = int(different.sum())
        print(f'{path.name}: {inside} intentional source pixels; {outside} different elsewhere')
        assert outside == 0
        count += 1
    assert count == 12
    print('PASS: 12/12 pairs equal outside source badge x[640,1230), y[124,165).')


if __name__ == '__main__':
    main()
