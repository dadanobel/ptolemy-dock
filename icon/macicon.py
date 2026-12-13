# SPDX-License-Identifier: GPL-2.0-or-later
# Decode classic Mac icon resources (ICN#, icl4, icl8, ics#, ics4, ics8, icns with il32/is32/l8mk/s8mk) from Rez text.
import re, struct, sys
from PIL import Image

def pal8():
    v = [0xFF, 0xCC, 0x99, 0x66, 0x33, 0x00]
    p = [(r, g, b) for r in v for g in v for b in v][:215]
    ramp = [0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11]
    p += [(x, 0, 0) for x in ramp] + [(0, x, 0) for x in ramp] + [(0, 0, x) for x in ramp] + [(x, x, x) for x in ramp]
    return p + [(0, 0, 0)]
PAL8 = pal8()
PAL4 = [(255,255,255),(252,243,5),(255,100,2),(221,8,6),(242,8,132),(70,0,165),(0,0,212),(2,171,234),
        (31,183,20),(0,100,17),(86,44,5),(144,113,58),(192,192,192),(128,128,128),(64,64,64),(0,0,0)]

def rez_resources(text):
    out = {}
    for m in re.finditer(r"data '(.{4})' \(([^,)]+)[^)]*\)\s*\{(.*?)\};", text, re.S):
        hexs = ''.join(re.findall(r'\$"([0-9A-Fa-f ]*)"', m.group(3))).replace(' ', '')
        out[(m.group(1), m.group(2).strip())] = bytes.fromhex(hexs)
    return out

def bits(data, n):
    w = n // 8
    return [[(data[y * w + x // 8] >> (7 - x % 8)) & 1 for x in range(n)] for y in range(n)]

def img_from_index(idx, n, pal, mask):
    im = Image.new('RGBA', (n, n))
    for y in range(n):
        for x in range(n):
            c = pal[idx[y][x]]
            im.putpixel((x, y), (*c, 255 if mask[y][x] else 0))
    return im

def depth_index(data, n, depth):
    if depth == 8: return [[data[y * n + x] for x in range(n)] for y in range(n)]
    return [[(data[(y * n + x) // 2] >> (4 if x % 2 == 0 else 0)) & 15 for x in range(n)] for y in range(n)]

def unrle(data, count):
    out = bytearray(); i = 0
    while len(out) < count and i < len(data):
        c = data[i]; i += 1
        if c < 0x80: out += data[i:i + c + 1]; i += c + 1
        else: out += bytes([data[i]]) * (c - 125); i += 1
    return bytes(out), i

def icns_elements(blob):
    assert blob[:4] == b'icns', 'not icns'
    total = struct.unpack('>I', blob[4:8])[0]
    els, off = {}, 8
    while off < total:
        t, l = blob[off:off + 4].decode('mac_roman'), struct.unpack('>I', blob[off + 4:off + 8])[0]
        els[t] = blob[off + 8:off + l]; off += l
    return total, els

def rgb32(data, n):
    px = n * n
    if len(data) == px * 4:   # uncompressed ARGB
        return [tuple(data[i*4+1:i*4+4]) for i in range(px)]
    chans, i = [], 0
    for _ in range(3):
        c, used = unrle(data[i:], px); chans.append(c); i += used
    return list(zip(*chans)), i, len(data)
