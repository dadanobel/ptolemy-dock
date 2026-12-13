# SPDX-License-Identifier: GPL-2.0-or-later
# Writes dock-icon.r (BNDL, FREF, signature and the classic icon family 128) from the grids in harbour_draw.py,
# then decodes the written Rez text back and checks every resource against the drawing.
import sys
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
import harbour_draw as draw2
from macicon import PAL8, PAL4, rez_resources, bits, depth_index
from PIL import Image

FOUR = {'C': 0, 'S': 0, 'W': 0, 'T': 11, 'B': 10, 'D': 10, 'd': 15, 'k': 10, 'q': 10,
        'Y': 1, 'O': 2, 'R': 3, 'r': 3, 'L': 0, 'A': 7, 'M': 7, 'N': 6, 'n': 6, 'g': 12, 'h': 13, 'i': 14}
# black and white: black for outlines and dark parts, a 50% pattern for shade, white for the rest
ONE = {'B': 2, 'D': 1, 'd': 1, 'k': 1, 'q': 1, 'n': 1, 'i': 1, 'r': 1, 'T': 2, 'M': 2, 'N': 2, 'h': 2}

def planes(grid):
    n = len(grid)
    i8 = bytes(PAL8.index(draw2.C[c]) if c != '.' else 0 for row in grid for c in row)
    i4 = [FOUR[c] if c != '.' else 0 for row in grid for c in row]
    i4 = bytes((i4[k] << 4) | i4[k + 1] for k in range(0, len(i4), 2))
    def pack(f):
        out = bytearray()
        for y in range(n):
            for x0 in range(0, n, 8):
                b = 0
                for x in range(x0, x0 + 8): b = b << 1 | f(x, y)
                out.append(b)
        return bytes(out)
    one = pack(lambda x, y: 0 if grid[y][x] == '.' else 1 if ONE.get(grid[y][x], 0) == 1 else (x + y) % 2 if ONE.get(grid[y][x], 0) == 2 else 0)
    mask = pack(lambda x, y: grid[y][x] != '.')
    return one + mask, i4, i8

def rez(kind, rid, data):
    hx = data.hex()
    lines = ''.join('    $"%s"\n' % hx[k:k + 64] for k in range(0, len(hx), 64))
    return "data '%s' (%d) {\n%s};\n" % (kind, rid, lines)

big, b4, b8 = planes(draw2.g)
small, s4, s8 = planes(draw2.g16)
head = open(sys.argv[1]).read().split("data 'ICN#'")[0]
text = head + ''.join(rez(k, 128, d) for k, d in (('ICN#', big), ('icl4', b4), ('icl8', b8), ('ics#', small), ('ics4', s4), ('ics8', s8)))
open(sys.argv[2], 'w').write(text)

# round trip: decode the Rez text and compare with the drawing pixel by pixel
r = {k[0]: v for k, v in rez_resources(text).items() if k[1] == '128'}
for kind, n, grid in (('icl8', 32, draw2.g), ('ics8', 16, draw2.g16)):
    idx = depth_index(r[kind], n, 8)
    bad = sum(1 for y in range(n) for x in range(n) if grid[y][x] != '.' and PAL8[idx[y][x]] != draw2.C[grid[y][x]])
    assert bad == 0, (kind, bad)
for kind, n, grid in (('ICN#', 32, draw2.g), ('ics#', 16, draw2.g16)):
    m = bits(r[kind][n * n // 8:], n)
    assert all(bool(m[y][x]) == (grid[y][x] != '.') for y in range(n) for x in range(n)), kind
assert len(r['ICN#']) == 256 and len(r['icl4']) == 512 and len(r['icl8']) == 1024
assert len(r['ics#']) == 64 and len(r['ics4']) == 128 and len(r['ics8']) == 256
print('round trip OK:', sorted(r))

# contact sheet of what the Finder draws at 8, 4 and 1 bits
def show(data, mask, n, depth):
    im = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    if depth == 1: px = bits(data, n)
    else: px = depth_index(data, n, depth)
    for y in range(n):
        for x in range(n):
            if mask[y][x]:
                c = (0, 0, 0) if depth == 1 and px[y][x] else (255, 255, 255) if depth == 1 else (PAL8 if depth == 8 else PAL4)[px[y][x]]
                im.putpixel((x, y), (*c, 255))
    return im
sheet = Image.new('RGBA', (3 * 150 + 10, 230), (221, 221, 221, 255))
for col, (kind_l, kind_s, depth) in enumerate((('icl8', 'ics8', 8), ('icl4', 'ics4', 4), ('ICN#', 'ics#', 1))):
    ml = bits(r['ICN#'][128:], 32); ms = bits(r['ics#'][32:], 16)
    L = show(r[kind_l] if depth > 1 else r['ICN#'][:128], ml, 32, depth)
    S = show(r[kind_s] if depth > 1 else r['ics#'][:32], ms, 16, depth)
    sheet.alpha_composite(L.resize((128, 128), Image.NEAREST), (10 + col * 150, 10))
    sheet.alpha_composite(S.resize((64, 64), Image.NEAREST), (10 + col * 150, 150))
    sheet.alpha_composite(L, (90 + col * 150, 160)); sheet.alpha_composite(S, (128 + col * 150, 168))
sheet.save('depths.png')
