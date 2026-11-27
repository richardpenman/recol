"""Read the framebuffer Xvfb writes with -fbdir (an XWD dump) as a Pillow image."""
import struct, sys
from PIL import Image

def read_xwd(path, crop=None):
    d = open(path, 'rb').read()
    h = struct.unpack_from('>25I', d, 0)
    header_size, width, height, byte_order = h[0], h[4], h[5], h[7]
    bpp, bpl, ncolors = h[11], h[12], h[19]
    pix = header_size + ncolors * 12
    if bpp != 32:
        raise ValueError('expected a 24/32-bit screen, got %d bpp' % bpp)
    raw = d[pix:pix + bpl * height]
    im = Image.frombuffer('RGBX', (width, height), raw, 'raw', 'BGRX' if byte_order == 0 else 'XRGB', bpl, 1).convert('RGB')
    return im.crop(crop) if crop else im

if __name__ == '__main__':
    read_xwd(sys.argv[1]).save(sys.argv[2])
