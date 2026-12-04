#!/usr/bin/env python3
"""A test clip in the videos' format (docs/ASSETS.md: MPEG-1 video and MP2 sound in an MPEG program
stream, what pl_mpeg plays), made without ffmpeg or any library: Python alone.

  mpeg1_clip.py OUT.MPG [--size 320x200] [--fps 24] [--seconds 2] [--colours ff0000,0000ff]
                        [--sound tone|silent|none]

The picture: the colours one after the other, each for an equal share of the clip, the whole frame
in it but for a lighter bar of 16 pixels across the top that moves a macroblock to the right each
frame (so that every frame differs). Every frame is an intra frame whose 8 x 8 blocks are each of
one colour, so only their DC coefficients are coded (no DCT needed): exact colours, a few KB a
frame. The sound (44,100 Hz mono, 64 kbit/s MP2): `tone`, a steady note near 1 kHz (one subband
at a constant level), `silent` (every subband without bits, as import_art.py's silent track
decodes), or `none` (no sound stream).

It is for the tests (tests/video_test.py) and for trying the player without a real video; real
videos are made with tools/import_art.py (ffmpeg)."""
import argparse
import struct
import sys

FRAME_RATES = {24: 2, 25: 3, 30: 5, 50: 6, 60: 8}       # frame_rate_code of the sequence header
SAMPLE_RATE = 44100
MP2_FRAME_BYTES = 144000 * 64 // SAMPLE_RATE           # 64 kbit/s, no padding: 208 bytes
MP2_SAMPLES = 1152


class Bits:
    def __init__(self):
        self.out = bytearray()
        self.acc = 0
        self.n = 0

    def put(self, value, count):
        for i in range(count - 1, -1, -1):
            self.acc = self.acc << 1 | (value >> i & 1)
            self.n += 1
            if self.n == 8:
                self.out.append(self.acc)
                self.acc = self.n = 0

    def code(self, bits):
        for b in bits:
            self.put(int(b), 1)

    def align(self):
        while self.n:
            self.put(0, 1)

    def start_code(self, code):
        self.align()
        self.out += bytes((0, 0, 1, code))

    def data(self):
        self.align()
        return bytes(self.out)


# ---- the picture ----

DC_LUMA = ['100', '00', '01', '101', '110', '1110', '11110', '111110', '1111110']
DC_CHROMA = ['00', '01', '10', '110', '1110', '11110', '111110', '1111110', '11111110']


def ycbcr(rgb):
    r, g, b = ((rgb >> 16 & 255) / 255, (rgb >> 8 & 255) / 255, (rgb & 255) / 255)
    y = 16 + 65.481 * r + 128.553 * g + 24.966 * b
    cb = 128 - 37.797 * r - 74.203 * g + 112.0 * b
    cr = 128 + 112.0 * r - 93.786 * g - 18.214 * b
    return [max(1, min(254, round(v))) for v in (y, cb, cr)]


def dc_block(bits, value, predictor, table):
    """An intra block of one colour: its DC (the colour, as the predictor's units are) and EOB."""
    diff = value - predictor
    size = abs(diff).bit_length()
    bits.code(table[size])
    if size:
        bits.put(diff if diff > 0 else diff + (1 << size) - 1, size)
    bits.code('10')     # end of block
    return value


def picture(bits, number, width, height, colour_of):
    """An intra picture: colour_of(mb_x, mb_y) is the macroblock's (Y, Cb, Cr)."""
    bits.start_code(0x00)
    bits.put(number % 1024, 10)     # temporal reference
    bits.put(1, 3)                  # I picture
    bits.put(0xffff, 16)            # vbv delay
    bits.put(0, 1)                  # extra_bit_picture
    for mb_y in range((height + 15) // 16):
        bits.start_code(0x01 + mb_y)
        bits.put(8, 5)              # quantizer_scale (DC only: unused)
        bits.put(0, 1)              # extra_bit_slice
        pred = [128, 128, 128]      # (the DC predictors' reset, at each slice)
        for mb_x in range((width + 15) // 16):
            bits.code('1')          # address increment 1
            bits.code('1')          # macroblock type: intra
            y, cb, cr = colour_of(mb_x, mb_y)
            for _ in range(4):
                pred[0] = dc_block(bits, y, pred[0], DC_LUMA)
            pred[1] = dc_block(bits, cb, pred[1], DC_CHROMA)
            pred[2] = dc_block(bits, cr, pred[2], DC_CHROMA)


def video_stream(width, height, fps, count, colours):
    """The elementary stream's pieces: the sequence and GOP headers with the first picture, then a
    picture each."""
    pieces = []
    lighter = [ycbcr(min(c | 0x808080, 0xffffff)) for c in colours]
    base = [ycbcr(c) for c in colours]
    mbs = (width + 15) // 16
    for n in range(count):
        part = min(len(colours) - 1, n * len(colours) // count)
        bits = Bits()
        if n == 0:
            bits.start_code(0xb3)
            bits.put(width, 12)
            bits.put(height, 12)
            bits.put(1, 4)          # square pixels
            bits.put(FRAME_RATES[fps], 4)
            bits.put(0x3ffff, 18)   # variable bit rate
            bits.put(1, 1)
            bits.put(64, 10)        # vbv buffer size
            bits.put(0, 1)          # constrained parameters
            bits.put(0, 1)          # default intra matrix
            bits.put(0, 1)          # default non-intra matrix
            bits.start_code(0xb8)
            bits.put(0, 25)         # time code
            bits.put(1, 1)          # closed GOP
            bits.put(0, 1)          # broken link
        bar = n % mbs
        picture(bits, n, width, height,
                lambda x, y: lighter[part] if y == 0 and x == bar else base[part])
        pieces.append(bits.data())
    pieces[-1] += bytes((0, 0, 1, 0xb7))    # sequence end
    return pieces


# ---- the sound ----

def mp2_frame(tone):
    """A frame of MPEG-1 Layer II, 44,100 Hz mono at 64 kbit/s: with the tone, subband 1 alone at a
    steady level (15 levels: allocation 3 of its 4-bit table), else no subband with bits."""
    bits = Bits()
    bits.put(0x7ff, 11)             # sync
    bits.put(3, 2)                  # MPEG-1
    bits.put(2, 2)                  # Layer II
    bits.put(1, 1)                  # no CRC
    bits.put(4, 4)                  # 64 kbit/s
    bits.put(0, 2)                  # 44,100 Hz
    bits.put(0, 1)                  # no padding
    bits.put(0, 1)                  # private
    bits.put(3, 2)                  # mono
    bits.put(0, 2)                  # mode extension
    bits.put(0, 4)                  # copyright, original, emphasis
    # bit allocation, table B.2a (mono at 64 kbit/s: sblimit 27): 4 bits for subbands 0-10, 3 for
    # 11-22, 2 for 23-26
    for sb in range(27):
        width = 4 if sb < 11 else 3 if sb < 23 else 2
        bits.put(3 if tone and sb == 1 else 0, width)
    if tone:
        bits.put(2, 2)              # one scale factor for the three parts
        bits.put(9, 6)              # scale factor 9: 2 / 2^3 = 0.25
        for _ in range(36):         # 3 parts x 4 granules x 3 samples, 4 bits each
            bits.put(3, 4)          # a steady level (7 - 3 of 7.5 steps of the scale)
    data = bits.data()
    return data + bytes(MP2_FRAME_BYTES - len(data))


# ---- the program stream ----

def time_stamp(prefix, ticks):
    return bytes((prefix << 4 | (ticks >> 29 & 0x0e) | 1, ticks >> 22 & 0xff, (ticks >> 14 & 0xfe) | 1,
                  ticks >> 7 & 0xff, (ticks << 1 & 0xfe) | 1))


def pack_header(scr):
    mux = 2500      # (50 bytes a second units: the rate does not matter to the player)
    return bytes((0, 0, 1, 0xba)) + time_stamp(2, scr) + bytes((0x80 | mux >> 15, mux >> 7 & 0xff, (mux << 1 & 0xfe) | 1))


def system_header(audio):
    streams = bytes((0xe0, 0xe0 | 1 << 5, 0x40)) + (bytes((0xc0, 0xc0, 0x20)) if audio else b'')
    mux = 2500
    body = bytes((0x80 | mux >> 15, mux >> 7 & 0xff, (mux << 1 & 0xfe) | 1,
                  (1 if audio else 0) << 2 | 0x00, 0xe1, 0xff)) + streams
    return bytes((0, 0, 1, 0xbb)) + struct.pack('>H', len(body)) + body


def pes(stream_id, payload, pts):
    header = time_stamp(2, pts) if pts is not None else b'\x0f'
    body = header + payload
    return bytes((0, 0, 1, stream_id)) + struct.pack('>H', len(body)) + body


def program_stream(video, fps, audio):
    """Video pieces (one a frame) and MP2 frames interleaved by time, each packet after a pack
    header; the time stamps 90 kHz from a start of 0.2 s."""
    start = 18000
    packets = [(start + i * 90000 // fps, 0, pes(0xe0, piece, start + i * 90000 // fps)) for i, piece in enumerate(video)]
    packets += [(start + j * MP2_SAMPLES * 90000 // SAMPLE_RATE, 1, pes(0xc0, frame, start + j * MP2_SAMPLES * 90000 // SAMPLE_RATE))
                for j, frame in enumerate(audio)]
    packets.sort(key=lambda p: (p[0], p[1]))
    out = bytearray(pack_header(0) + system_header(bool(audio)))
    for time, _, packet in packets:
        out += pack_header(max(0, time - 9000)) + packet
    out += bytes((0, 0, 1, 0xb9))
    return bytes(out)


def make(path, width=320, height=200, fps=24, seconds=2.0, colours=(0xff0000, 0x0000ff), sound='tone'):
    count = max(1, round(seconds * fps))
    video = video_stream(width, height, fps, count, list(colours))
    audio = []
    if sound != 'none':
        frames = -(-round(seconds * SAMPLE_RATE) // MP2_SAMPLES)
        audio = [mp2_frame(sound == 'tone')] * frames
    with open(path, 'wb') as f:
        f.write(program_stream(video, fps, audio))
    return count


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('out')
    ap.add_argument('--size', default='320x200')
    ap.add_argument('--fps', type=int, default=24, choices=sorted(FRAME_RATES))
    ap.add_argument('--seconds', type=float, default=2.0)
    ap.add_argument('--colours', default='ff0000,0000ff')
    ap.add_argument('--sound', default='tone', choices=['tone', 'silent', 'none'])
    a = ap.parse_args()
    width, height = (int(v) for v in a.size.lower().split('x'))
    if not (16 <= width <= 4095 and 16 <= height <= 4095):
        sys.exit('size: 16 to 4095 each way')
    colours = [int(c, 16) for c in a.colours.split(',')]
    count = make(a.out, width, height, a.fps, a.seconds, colours, a.sound)
    print('%s: %dx%d, %d frames at %d a second, sound %s' % (a.out, width, height, count, a.fps, a.sound))


if __name__ == '__main__':
    main()
