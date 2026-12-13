# SPDX-License-Identifier: GPL-2.0-or-later
# Ptolemy Dock icon: a small isometric harbour - the Pharos on its island, a wooden jetty and a Greek ship.
# Ground in 2:1 isometric, buildings and the ship drawn three-quarter, as late-1990s city builders mixed them.
# Light from the upper left; outlines are dark shades of each thing's own colour. Every colour is in the
# Mac OS 8-bit system palette, so the 256-colour icon is the drawing itself.
from PIL import Image
C = {'C': (0xFF,0xFF,0xCC), 'S': (0xFF,0xCC,0x99), 'T': (0xCC,0x99,0x66), 'B': (0x99,0x66,0x33), 'D': (0x66,0x33,0x00),
     'W': (0xFF,0xFF,0xFF), 'Y': (0xFF,0xFF,0x00), 'O': (0xFF,0x99,0x00), 'R': (0xFF,0x33,0x00), 'r': (0xCC,0x33,0x33),
     'L': (0x99,0xFF,0xFF), 'A': (0x33,0xCC,0xFF), 'M': (0x00,0x99,0xCC), 'N': (0x00,0x66,0x99), 'n': (0x00,0x33,0x66),
     'g': (0xCC,0xCC,0xCC), 'h': (0x99,0x99,0x99), 'i': (0x66,0x66,0x66), 'q': (0x99,0x33,0x00), 'd': (0x33,0x00,0x00),
     'k': (0x66,0x00,0x00)}
EDGE = {'L': 'n', 'A': 'N', 'M': 'n', 'N': 'n', 'C': 'B', 'S': 'B', 'T': 'D', 'B': 'D', 'W': 'B', 'g': 'i', 'h': 'i',
        'r': 'k', 'Y': 'q', 'O': 'q', 'R': 'k', 'D': 'd', 'q': 'k', 'i': 'D'}
EDGE16 = dict(EDGE)
OUTLINE = set('nNBDikqd') - set('B')

def blank(n): return [['.'] * n for _ in range(n)]
def put(g, x, y, c):
    if 0 <= x < len(g) and 0 <= y < len(g) and c != '.': g[y][x] = c
def get(g, x, y): return g[y][x] if 0 <= x < len(g) and 0 <= y < len(g) else '.'
def art(g, x0, y0, rows):
    for dy, row in enumerate(rows):
        for dx, c in enumerate(row): put(g, x0 + dx, y0 + dy, c)
def diamond(g, cx, top, half, colour):
    # a flat 2:1 diamond: `half` rows from the top corner to the side corners, as wide as 4 * half
    for k in range(2 * half):
        w = 2 * (k + 1) if k < half else 2 * (2 * half - k)
        for x in range(cx - w, cx + w): put(g, x, top + k, colour(x, top + k, k))
def outline(g, keep=()):
    add = []
    for y in range(len(g)):
        for x in range(len(g)):
            if g[y][x] != '.': continue
            near = [get(g, x + dx, y + dy) for dx, dy in ((0,-1),(-1,0),(1,0),(0,1))]
            near = [c for c in near if c != '.' and c in EDGE and EDGE[c] != c]
            if near: add.append((x, y, EDGE[near[0]]))
    for x, y, c in add: g[y][x] = c

def icon32():
    g = blank(32)
    # the sea: a diamond tile, lighter along its far edges, a few glints
    diamond(g, 16, 17, 7, lambda x, y, k: 'A' if k < 2 else 'M' if k < 10 else 'N')
    for x, y in ((24, 20), (25, 20), (12, 29), (13, 29), (26, 25), (27, 25), (6, 27), (7, 27)): put(g, x, y, 'L')
    # the rock the tower stands on
    diamond(g, 8, 21, 3, lambda x, y, k: 'g' if k < 3 else 'h')
    for x in range(2, 14):
        if get(g, x, 26) in 'gh' and get(g, x, 27) != 'g': put(g, x, 27, 'i')
    # the ship, moored behind the jetty: a galley with a ram and an eye, a red wale, one square sail
    art(g, 15, 9, [".........B.....",
                   "......BBBBBBB..",
                   "......WWrWWrW..",
                   "......WWrWWrW..",
                   "......WWrWWrW..",
                   ".......WrWWr...",
                   ".........B.....",
                   ".........B...T.",
                   "T........B...TB",
                   "TB.......B...B.",
                   ".BrrrrrrrrrrrB.",
                   "..BWBBBBBBBBB..",
                   "DDDDDDDDDDDD..."])
    # the jetty: a broad deck of planks on posts, from the rock out towards the ship; it stays on the tile
    sea = [row[:] for row in g]
    for x in range(12, 24):
        y = 22 + (x - 12) // 2
        for dy, colour in enumerate('CST' if x % 2 else 'CTT'):
            if sea[y + dy][x] in 'AMNLgh': put(g, x, y + dy, colour)
        if sea[y + 3][x] in 'AMNL': put(g, x, y + 3, 'B')
        if x % 3 == 0 and sea[y + 4][x] in 'AMNL': put(g, x, y + 4, 'D')
    # the Pharos, slender: three tiers and the fire basket
    art(g, 4, 5, ["...R.R...",
                  "..RORYR..",
                  "..OYYYO..",
                  "..qqqqq..",
                  "...YOB...",
                  "...YOB...",
                  ".CCCCCCS.",
                  "..BBBBB..",
                  "..CSSTB..",
                  "..CSSTB..",
                  "..CSSTB..",
                  "CCCCCCCCS",
                  ".BBBBBBB.",
                  ".CSSSTTB.",
                  ".CSSSTDB.",
                  ".CSSSTDB.",
                  ".CSSSTTB.",
                  ".CDDSTTB.",
                  ".CDDSTTB.",
                  ".CDDSTTB."])
    outline(g)
    return g

def icon16():
    g = blank(16)
    diamond(g, 8, 9, 3, lambda x, y, k: 'A' if k < 1 else 'M' if k < 4 else 'N')
    put(g, 12, 12, 'L'); put(g, 13, 12, 'L')
    art(g, 0, 0, ["................",
                  "...R.R..........",
                  "..ROYR.....B....",
                  "..qqqq...BBBBB..",
                  "...YB....WrWrW..",
                  "..CCCS...WrWrW..",
                  "...CTB....WrW...",
                  "..CCCCS....B....",
                  "..CSTB...T.B.T..",
                  "..CDTB...BrrrrB.",
                  "..CDTBCS..BBBB..",
                  "hhhhhhhSCS......",
                  ".......BTCS.....",
                  ".........BB....."])
    outline(g)
    return g

def image(grid, scale=1):
    n = len(grid); im = Image.new('RGBA', (n * scale, n * scale), (0, 0, 0, 0))
    for y in range(n):
        for x in range(n):
            if grid[y][x] != '.':
                im.paste((*C[grid[y][x]], 255), (x * scale, y * scale, (x + 1) * scale, (y + 1) * scale))
    return im

g, g16 = icon32(), icon16()
if __name__ == '__main__':
    s = Image.new('RGBA', (560, 270), (204, 204, 204, 255)); s.alpha_composite(image(g, 8), (4, 4)); s.alpha_composite(image(g16, 8), (270, 4))
    for i, bg in enumerate([(221,221,221), (255,255,255), (102,102,153), (0,0,0)]):
        t = Image.new('RGBA', (60, 44), (*bg, 255)); t.alpha_composite(image(g), (4, 6)); t.alpha_composite(image(g16), (40, 14))
        s.alpha_composite(t, (410 + (i % 2) * 70, 150 + (i // 2) * 60))
    s.save('sheet7.png')
    print('\n'.join(''.join(r) for r in g))
