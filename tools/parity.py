# parity.py a.bmp b.bmp: the share (%) of pixels that differ visibly between two frames.
import sys

from PIL import Image, ImageChops

VISIBLE = 8  # the largest channel difference (of 255) nobody sees

a, b = (Image.open(path).convert('RGB') for path in sys.argv[1:3])
if a.size != b.size:
    sys.exit(f'sizes differ: {a.size}, {b.size}')

r, g, b = ImageChops.difference(a, b).split()
counts = ImageChops.lighter(ImageChops.lighter(r, g), b).histogram()
print(f'{100 * sum(counts[VISIBLE + 1:]) / sum(counts):.3f}')
