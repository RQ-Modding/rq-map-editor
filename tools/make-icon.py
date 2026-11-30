"""Draws RQ Map Editor's placeholder icon by code: a room of cells on the grid, in the editor's colours.

    python tools/make-icon.py

Writes res/rq-map-editor.png (256 by 256) and res/rq-map-editor.ico (256, 48, 32 and 16, each a PNG).
A placeholder until Moru draws the program's icon, as Moru drew RQ Scene Editor's and Rance
Browser's; nothing in it is made by a generative AI.
"""
import os
import struct
import zlib

BG = (16, 24, 19)          # the Copandon look's page
EDGE = (207, 166, 76)      # its gold
SOLID = (32, 49, 40)
FLOOR = (176, 160, 124)    # the editor's colour of a skin's floor
CARPET = (196, 72, 72)
START = (120, 210, 110)
EXIT = (90, 200, 230)
LINE = (24, 36, 30)

# 8 by 8 cells, north up: '#' solid, '.' floor, 'c' carpet, 'S' the start, 'E' an exit
ROOM = [
    "###EE###",
    "#..cc..#",
    "#..cc..#",
    "...cc...",
    "...cc...",
    "#..cc..#",
    "#..cS..#",
    "########",
]


def draw(size):
    px = [[BG for _ in range(size)] for _ in range(size)]
    r = size * 0.16
    # a rounded square with a gold edge
    for y in range(size):
        for x in range(size):
            cx = min(max(x + 0.5, r), size - r)
            cy = min(max(y + 0.5, r), size - r)
            d = ((x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2) ** 0.5
            if d > r:
                px[y][x] = None
            elif d > r - max(1.0, size / 48):
                px[y][x] = EDGE
    m = size * 0.14
    cell = (size - 2 * m) / 8
    for j, row in enumerate(ROOM):
        for i, ch in enumerate(row):
            c = {'#': SOLID, '.': FLOOR, 'c': CARPET, 'S': CARPET, 'E': FLOOR}[ch]
            x0, y0 = m + i * cell, m + j * cell
            for y in range(int(y0), int(y0 + cell)):
                for x in range(int(x0), int(x0 + cell)):
                    if 0 <= x < size and 0 <= y < size and px[y][x] is not None:
                        on_line = size >= 48 and (x == int(x0) or y == int(y0))
                        px[y][x] = LINE if on_line else c
            if ch == 'S':
                cxp, cyp = x0 + cell / 2, y0 + cell / 2
                for y in range(int(y0), int(y0 + cell)):
                    for x in range(int(x0), int(x0 + cell)):
                        if ((x + 0.5 - cxp) ** 2 + (y + 0.5 - cyp) ** 2) ** 0.5 < cell * 0.38:
                            px[y][x] = START
            if ch == 'E':
                # an arrow pointing north
                for y in range(int(y0), int(y0 + cell)):
                    for x in range(int(x0), int(x0 + cell)):
                        t = (y + 0.5 - y0) / cell
                        half = cell * 0.4 * t
                        if 0.15 < t < 0.85 and abs(x + 0.5 - (x0 + cell / 2)) < half:
                            px[y][x] = EXIT
    return px


def png(px):
    size = len(px)
    raw = bytearray()
    for row in px:
        raw.append(0)
        for p in row:
            raw += bytes(p) + b'\xff' if p is not None else b'\x00\x00\x00\x00'

    def chunk(kind, data):
        c = struct.pack('>I', len(data)) + kind + data
        return c + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b''))


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    res = os.path.join(root, 'res')
    os.makedirs(res, exist_ok=True)
    big = png(draw(256))
    with open(os.path.join(res, 'rq-map-editor.png'), 'wb') as f:
        f.write(big)
    images = [big] + [png(draw(s)) for s in (48, 32, 16)]
    sizes = [256, 48, 32, 16]
    head = struct.pack('<HHH', 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = b''
    for s, data in zip(sizes, images):
        entries += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    with open(os.path.join(res, 'rq-map-editor.ico'), 'wb') as f:
        f.write(head + entries + b''.join(images))


if __name__ == '__main__':
    main()
