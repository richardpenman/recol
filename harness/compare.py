"""Compare a screenshot of the reconstruction (8-bit BMP: palette indices) with one of the original
(the harness's RGB PNG, through DOSBox-X and a 24-bit X display, whose colours are slightly off).
Each reference pixel is mapped to the nearest colour of the BMP's palette; pixels whose nearest
colour differs from the BMP's (allowing palette entries of equal colour) are counted.

    compare.py OURS.bmp REFERENCE.png [DIFF.png]
"""
import sys
import numpy as np
from PIL import Image


def compare(ours_path, ref_path, diff_path=None):
    ours = Image.open(ours_path)
    if ours.mode != 'P':
        raise SystemExit('%s: not an indexed image' % ours_path)
    pal = np.array(ours.getpalette()[:768], dtype=int).reshape(-1, 3)
    idx = np.array(ours)
    ref = np.array(Image.open(ref_path).convert('RGB'), dtype=int)
    # nearest palette colour of each distinct reference colour
    colours, inverse = np.unique(ref.reshape(-1, 3), axis=0, return_inverse=True)
    dist = ((colours[:, None, :] - pal[None, :, :]) ** 2).sum(2)
    nearest = pal[dist.argmin(1)]
    ref_q = nearest[inverse.reshape(-1)].reshape(ref.shape)
    ours_rgb = pal[idx]
    diff = (ref_q != ours_rgb).any(2)
    if diff_path:
        img = (ours_rgb // 3).astype(np.uint8)
        img[diff] = [255, 0, 0]
        Image.fromarray(img).resize((640, 400), Image.NEAREST).save(diff_path)
    return int(diff.sum())


if __name__ == '__main__':
    n = compare(*sys.argv[1:4])
    print('%d pixels differ' % n)
    sys.exit(1 if n else 0)
