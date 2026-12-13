#!/usr/bin/env python3
"""Draws the Vita bubble icon and LiveArea pictures for LSPDFR: Vita Edition.
The Vita wants 8-bit indexed PNGs, so everything is drawn with a small palette.
  make_icons.py <out dir>   ->  <out>/icon0.png, <out>/livearea/contents/{bg,startup}.png, template.xml"""
import os, struct, sys, zlib

PAL = [
    (14, 20, 34), (20, 30, 52), (28, 42, 70), (38, 56, 90),       # 0-3 night blue, dark to light
    (236, 232, 214), (200, 60, 50), (50, 90, 210),                # 4 off-white, 5 red, 6 blue
    (210, 170, 70), (18, 18, 20), (120, 116, 100), (255, 120, 100), (120, 160, 255),  # 7 gold, 8 black, 9 grey, 10-11 light glows
]

FONT = {  # 5x7 letters, one string per row
    'L': ['10000'] * 6 + ['11111'], 'S': ['01111', '10000', '10000', '01110', '00001', '00001', '11110'],
    'P': ['11110', '10001', '10001', '11110', '10000', '10000', '10000'],
    'D': ['11110', '10001', '10001', '10001', '10001', '10001', '11110'],
    'F': ['11111', '10000', '10000', '11110', '10000', '10000', '10000'],
    'R': ['11110', '10001', '10001', '11110', '10100', '10010', '10001'],
    'V': ['10001', '10001', '10001', '10001', '10001', '01010', '00100'],
    'I': ['01110', '00100', '00100', '00100', '00100', '00100', '01110'],
    'T': ['11111'] + ['00100'] * 6, 'A': ['01110', '10001', '10001', '11111', '10001', '10001', '10001'],
    'E': ['11111', '10000', '10000', '11110', '10000', '10000', '11111'],
    'N': ['10001', '11001', '10101', '10011', '10001', '10001', '10001'],
    'O': ['01110', '10001', '10001', '10001', '10001', '10001', '01110'],
    'H': ['10001', '10001', '10001', '11111', '10001', '10001', '10001'],
    ':': ['00000', '00100', '00100', '00000', '00100', '00100', '00000'], ' ': ['00000'] * 7,
}

class Img:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.p = bytearray(w * h)
    def rect(self, x0, y0, x1, y1, c):
        for y in range(max(0, y0), min(self.h, y1)):
            self.p[y * self.w + max(0, x0): y * self.w + min(self.w, x1)] = bytes([c]) * (min(self.w, x1) - max(0, x0))
    def sky(self):
        for y in range(self.h):   # banded night sky, darker at the top
            self.rect(0, y, self.w, y + 1, min(3, y * 4 // self.h))
    def text(self, s, x, y, scale, c, shadow=8):
        for dx, col in ((scale // 2 + 1, shadow), (0, c)) if shadow is not None else ((0, c),):
            cx = x + dx
            for ch in s:
                for r, row in enumerate(FONT[ch]):
                    for k, bit in enumerate(row):
                        if bit == '1':
                            self.rect(cx + k * scale, y + dx + r * scale, cx + (k + 1) * scale, y + dx + (r + 1) * scale, col)
                cx += 6 * scale
    def text_c(self, s, y, scale, c):
        self.text(s, (self.w - (len(s) * 6 - 1) * scale) // 2, y, scale, c)
    def lightbar(self, cx, y, w, h):
        self.rect(cx - w // 2 - 4, y - 4, cx + w // 2 + 4, y + h + 4, 8)
        self.rect(cx - w // 2, y, cx, y + h, 5)
        self.rect(cx, y, cx + w // 2, y + h, 6)
        self.rect(cx - w // 2 + 3, y + 3, cx - w // 4, y + h // 2, 10)
        self.rect(cx + w // 4, y + 3, cx + w // 2 - 3, y + h // 2, 11)
    def skyline(self, base, step, rng):
        x = 0
        while x < self.w:
            bw = 10 + rng() % (step + 1)
            bh = base // 4 + rng() % (base // 2)
            self.rect(x, self.h - bh, x + bw, self.h, 8)
            for wy in range(self.h - bh + 6, self.h - 4, 9):   # a few lit windows
                for wx in range(x + 3, x + bw - 4, 7):
                    if rng() % 5 == 0:
                        self.rect(wx, wy, wx + 3, wy + 4, 7)
            x += bw + 2

def lcg(seed):
    s = [seed]
    def f():
        s[0] = (s[0] * 1103515245 + 12345) & 0x7fffffff
        return s[0] >> 8
    return f

def save(img, path):
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    raw = b''.join(b'\0' + bytes(img.p[y * img.w:(y + 1) * img.w]) for y in range(img.h))
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', img.w, img.h, 8, 3, 0, 0, 0))
    data += chunk(b'PLTE', b''.join(bytes(p) for p in PAL))
    data += chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(data)

def main():
    out = sys.argv[1]
    os.makedirs(os.path.join(out, 'livearea', 'contents'), exist_ok=True)

    ic = Img(128, 128)
    ic.sky(); ic.skyline(36, 12, lcg(7))
    ic.lightbar(64, 14, 84, 14)
    ic.text_c('LSPDFR', 44, 3, 4)
    ic.text_c('VITA', 78, 3, 7)
    save(ic, os.path.join(out, 'icon0.png'))

    bg = Img(840, 500)
    bg.sky(); bg.skyline(260, 40, lcg(3))
    bg.lightbar(420, 60, 300, 34)
    bg.text_c('LSPDFR', 140, 12, 4)
    bg.text_c('VITA EDITION', 250, 6, 7)
    save(bg, os.path.join(out, 'livearea', 'contents', 'bg.png'))

    st = Img(280, 158)
    st.rect(0, 0, 280, 158, 2); st.rect(4, 4, 276, 154, 1)
    st.lightbar(140, 22, 120, 16)
    st.text_c('START SHIFT', 74, 3, 4)
    save(st, os.path.join(out, 'livearea', 'contents', 'startup.png'))

    with open(os.path.join(out, 'livearea', 'contents', 'template.xml'), 'w') as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n'
                '<livearea style="a1" format-ver="01.00" content-rev="1">\n'
                '  <livearea-background>\n    <image>bg.png</image>\n  </livearea-background>\n'
                '  <gate>\n    <startup-image>startup.png</startup-image>\n  </gate>\n'
                '</livearea>\n')

main()
