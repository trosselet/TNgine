"""Draws the letters of Strates and writes Assets/Fonts/Strates.ttf.

Every letter is a few strokes of one chisel: corners are cut, never rounded. Only needed again when a
letter changes:  python Tools/make_font.py   (numpy, opencv-python, fonttools)
"""
import os
import cv2
import numpy as np
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

UNIT, FINE = 100, 40          # font units and pixels in one step of the drawing grid
PEN, THIN = 0.94, 0.74        # width of a stroke, and of a slanted one
GAP = 0.98                    # between two letters
TOP, FOOT = 7.6, -2.7

# "x,y x,y ...; ...": strokes along their middle. "d" first: slanted. Baseline 0, small letters 4, capitals 6.
LETTERS = {
    'a': '.3,4 2,4 3,3 3,0;3,0 1,0 0,.8 0,1.5 .8,2.3 3,2.3', 'b': '0,6.4 0,0;0,0 2,0 3,1 3,3 2,4 0,4',
    'c': '2.8,4 1,4 0,3 0,1 1,0 2.8,0', 'd': '3,6.4 3,0;3,0 1,0 0,1 0,3 1,4 3,4',
    'e': '2.8,0 1,0 0,1 0,3 1,4 2,4 3,3 3,2 0,2', 'f': '2.3,6.4 1.6,6.4 .8,5.6 .8,0;0,4 2.1,4',
    'g': '3,4 1,4 0,3 0,1 1,0 3,0;3,4 3,-1.2 2.2,-2 .3,-2', 'h': '0,6.4 0,0;0,4 2,4 3,3 3,0',
    'i': '0,4 0,0;0,5.9 0,6.1', 'j': '.9,4 .9,-1.2 .1,-2 -.2,-2;.9,5.9 .9,6.1',
    'k': '0,6.4 0,0;d3,4 .5,1.9;d1.3,2.4 3,0', 'l': '0,6.4 0,.8 .7,0 .9,0',
    'm': '0,4 0,0;0,4 1.6,4 2.4,3.2 2.4,0;2.4,3.4 3,4 4,4 4.8,3.2 4.8,0', 'n': '0,4 0,0;0,4 2,4 3,3 3,0',
    'o': '1,0 0,1 0,3 1,4 2,4 3,3 3,1 2,0 1,0', 'p': '0,4 0,-2;0,4 2,4 3,3 3,1 2,0 0,0',
    'q': '3,4 3,-2;3,4 1,4 0,3 0,1 1,0 3,0', 'r': '0,4 0,0;0,2.9 1.1,4 2.1,4',
    's': '2.7,4 .9,4 0,3.3 0,2.8 .8,2.1 1.9,1.9 2.8,1.2 2.8,.7 2,0 0,0', 't': '.8,5.8 .8,.8 1.6,0 2.2,0;0,4 2.2,4',
    'u': '0,4 0,1 1,0 3,0;3,4 3,0', 'v': 'd0,4 1.6,0 3.2,4', 'w': 'd0,4 1.2,0 2.5,3.4 3.8,0 5,4', 'x': 'd0,4 3,0;d3,4 0,0',
    'y': '0,4 0,1 1,0 3,0;3,4 3,-1.2 2.2,-2 .3,-2', 'z': '0,4 3,4;d3,4 0,0;0,0 3,0',
    'A': '0,0 0,4.6 1.4,6 2,6 3.4,4.6 3.4,0;0,2.4 3.4,2.4', 'B': '0,0 0,6 2.2,6 3.2,5.1 3.2,4.1 2.4,3.2 0,3.2;2.4,3.2 3.4,2.2 3.4,1 2.4,0 0,0',
    'C': '3.2,6 1.2,6 0,4.8 0,1.2 1.2,0 3.2,0', 'D': '0,0 0,6 2.2,6 3.4,4.8 3.4,1.2 2.2,0 0,0', 'E': '2.9,6 0,6 0,0 2.9,0;0,3.1 2.4,3.1',
    'F': '2.9,6 0,6 0,0;0,3 2.4,3', 'G': '3.2,6 1.2,6 0,4.8 0,1.2 1.2,0 3.4,0 3.4,2.8 2,2.8', 'H': '0,6 0,0;3.4,6 3.4,0;0,3.1 3.4,3.1',
    'I': '0,6 0,0', 'J': '2.4,6 2.4,1.1 1.3,0 0,0', 'K': '0,6 0,0;d3.2,6 .5,3;d1.3,3.7 3.4,0', 'L': '0,6 0,0 2.8,0',
    'M': '0,0 0,6;d0,6 2.2,2.4 4.4,6;4.4,6 4.4,0', 'N': '0,0 0,6;d0,6 3.6,0;3.6,0 3.6,6', 'O': '1.2,0 0,1.2 0,4.8 1.2,6 2.4,6 3.6,4.8 3.6,1.2 2.4,0 1.2,0',
    'P': '0,0 0,6 2.2,6 3.3,5 3.3,3.7 2.2,2.7 0,2.7', 'Q': '1.2,0 0,1.2 0,4.8 1.2,6 2.4,6 3.6,4.8 3.6,1.2 2.4,0 1.2,0;d2.1,1.6 3.7,-.5',
    'R': '0,0 0,6 2.2,6 3.3,5 3.3,3.8 2.2,2.8 0,2.8;d1.7,2.8 3.4,0', 'S': '3.2,6 1.1,6 0,5 0,4.2 .9,3.3 2.5,2.8 3.4,1.9 3.4,1 2.4,0 0,0',
    'T': '0,6 3.6,6;1.8,6 1.8,0', 'U': '0,6 0,1.2 1.2,0 2.2,0 3.4,1.2 3.4,6', 'V': 'd0,6 1.8,0 3.6,6', 'W': 'd0,6 1.4,0 2.9,5 4.4,0 5.8,6',
    'X': 'd0,6 3.4,0;d3.4,6 0,0', 'Y': 'd0,6 1.8,2.9 3.6,6;1.8,2.9 1.8,0', 'Z': '0,6 3.3,6;d3.3,6 0,0;0,0 3.3,0',
    '0': '1,0 0,1 0,5 1,6 2,6 3,5 3,1 2,0 1,0', '1': '.2,5 1.2,6 1.2,0;0,0 2.4,0', '2': '0,6 2,6 3,5 3,3.9 0,.9 0,0 3,0',
    '3': '0,6 2,6 3,5 3,4.1 2.1,3.2 .9,3.2;2.1,3.2 3,2.3 3,1 2,0 0,0', '4': 'd2,6 0,2.2;0,1.7 3.3,1.7;2.4,3.4 2.4,0', '5': '2.9,6 0,6 0,3.6 2,3.6 3,2.6 3,1 2,0 0,0',
    '6': '2.7,6 1.2,6 0,4.8 0,1 1,0 2,0 3,1 3,2.5 2,3.5 0,3.5', '7': '0,6 3,6 3,5;d3,5 1,0', '8': '1,3.2 .1,4.1 .1,5.1 1,6 2,6 2.9,5.1 2.9,4.1 2,3.2 1,3.2 0,2.2 0,1 1,0 2,0 3,1 3,2.2 2,3.2',
    '9': '.3,0 1.8,0 3,1.2 3,5 2,6 1,6 0,5 0,3.5 1,2.5 3,2.5',
    '.': '0,0 0,.1', ',': '.2,.1 .2,-.3;d.2,-.3 -.2,-1', ':': '0,.4 0,.5;0,3.4 0,3.5', ';': '.2,3.4 .2,3.5;.2,.4 .2,0;d.2,0 -.2,-.8',
    '!': '0,6 0,2.2;0,0 0,.1', '?': '0,6 1.8,6 2.7,5.1 2.7,4 1.4,2.9 1.4,2.2;1.4,0 1.4,.1', "'": '0,6.2 0,5', '"': '0,6.2 0,5;1.5,6.2 1.5,5',
    '-': '0,2.3 1.9,2.3', '+': '0,2.6 2.8,2.6;1.4,4 1.4,1.2', '=': '0,3.5 2.6,3.5;0,1.7 2.6,1.7', '/': 'd2.4,6.6 0,-.8', '\\': 'd0,6.6 2.4,-.8',
    '(': '1.2,6.8 .2,5.6 .2,.2 1.2,-1', ')': '0,6.8 1,5.6 1,.2 0,-1', '[': '1.2,6.7 .1,6.7 .1,-.9 1.2,-.9', ']': '0,6.7 1.1,6.7 1.1,-.9 0,-.9',
    '{': '1.7,6.7 .9,6.1 .9,3.7 .1,2.9 .9,2.1 .9,-.3 1.7,-.9', '}': '0,6.7 .8,6.1 .8,3.7 1.6,2.9 .8,2.1 .8,-.3 0,-.9', '<': 'd2.4,4.7 .2,2.6 2.4,.5', '>': 'd0,4.7 2.2,2.6 0,.5',
    '%': 'd3.9,6 .3,0;.3,5.7 .9,5.7 .9,4.9 .3,4.9 .3,5.7;3.3,1.1 3.9,1.1 3.9,.3 3.3,.3 3.3,1.1', '#': 'd1.1,5.6 .5,.2;d2.7,5.6 2.1,.2;0,4 3.2,4;0,1.8 3.2,1.8', '*': 'd1.2,6 1.2,3.6;d.1,5.4 2.3,4.2;d2.3,5.4 .1,4.2',
    '&': 'd3.6,0 .7,4;.7,4 .7,5.2 1.4,6 2,6 2.6,5.3 2.6,4.6 0,2.2 0,.9 .9,0 1.9,0 3.4,1.6 3.4,2.6', '@': '3.4,1.6 2.2,1.6 1.5,2.3 1.5,3.3 2.2,4 3.4,4 3.4,1.6 4.6,1.6 4.6,4.6 3.4,5.8 1.2,5.8 0,4.6 0,.8 1.2,-.4 4.2,-.4',
    '$': '3.2,5.4 1.1,5.4 0,4.6 0,3.9 .9,3.2 2.4,2.7 3.3,2 3.3,1.3 2.3,.5 0,.5;1.7,6.4 1.7,-.5', '_': '0,-1 3.4,-1', '|': '0,6.8 0,-1.2', '^': 'd0,4.6 1.3,6.2 2.6,4.6', '~': '0,2.3 .7,2.9 1.9,2.1 2.6,2.7', '`': 'd0,6.4 .8,5.4',
    '\u2026': '0,0 0,.1;1.9,0 1.9,.1;3.8,0 3.8,.1', '\u2022': '0,2.4 .4,2.4 .4,2.9 0,2.9 0,2.4', '\u2014': '0,2.3 4.4,2.3', '\u2018': 'd.4,6.3 0,5.2', '\u2019': 'd.4,6.3 0,5.2', '\u201c': 'd.4,6.3 0,5.2;d1.9,6.3 1.5,5.2', '\u201d': 'd.4,6.3 0,5.2;d1.9,6.3 1.5,5.2',
    '\u2190': '0,2.6 3.8,2.6;d1.7,4.4 0,2.6 1.7,.8', '\u2192': '0,2.6 3.8,2.6;d2.1,4.4 3.8,2.6 2.1,.8', '\u2191': '1.7,5 1.7,0;d0,3.3 1.7,5 3.4,3.3', '\u2193': '1.7,5 1.7,0;d0,1.7 1.7,0 3.4,1.7',
    '\u2713': 'd0,2.4 1.4,.6 4,5', '\u2715': 'd0,4.4 3.4,.8;d3.4,4.4 0,.8', '\u00b0': '0,5 0,6 1,6 1,5 0,5', '\u00d7': 'd0,3.8 2.4,1.2;d2.4,3.8 0,1.2', '\u00ab': 'd1.4,4 0,2.4 1.4,.8;d3,4 1.6,2.4 3,.8', '\u00bb': 'd0,4 1.4,2.4 0,.8;d1.6,4 3,2.4 1.6,.8',
    '\u00a1': '0,4 0,-1.6;0,5.4 0,5.5', '\u00bf': '2.7,-2 .9,-2 0,-1.1 0,0 1.3,1.1 1.3,1.8;1.3,3.9 1.3,4', '\u00df': '0,0 0,5.4 1,6.4 1.9,6.4 2.8,5.5 2.8,4.6 2,3.8;2,3.8 3,2.8 3,1 2,0 1.3,0', '\u00e6': '.2,4 2.4,4;2.4,4 2.4,0;2.4,2.2 .8,2.2 0,1.5 0,.7 .8,0 5,0;2.4,4 4,4 5,3 5,2.1 2.4,2.1', '\u0153': '', '\u00f8': '1,0 0,1 0,3 1,4 2,4 3,3 3,1 2,0 1,0;d3.2,4.6 -.2,-.6',
}
LETTERS.pop('\u0153')
MARKS = {'acute': 'd-.4,5.4 .6,6.6', 'grave': 'd.4,5.4 -.6,6.6', 'hat': 'd-1,5.4 0,6.5 1,5.4', 'dots': '-.8,5.8 -.8,5.9;.8,5.8 .8,5.9', 'tilde': '-1.2,5.6 -.5,6.2 .4,5.5 1.1,6.1', 'ring': '-.5,5.4 -.5,6.3 .5,6.3 .5,5.4 -.5,5.4', 'tail': '.1,-.2 .1,-1 .6,-1.4 .2,-2 -.5,-2'}
DRESSED = {'aàáâäãå': ('grave', 'acute', 'hat', 'dots', 'tilde', 'ring'), 'eèéêë': ('grave', 'acute', 'hat', 'dots'), 'iìíîï': ('grave', 'acute', 'hat', 'dots'),
           'oòóôöõ': ('grave', 'acute', 'hat', 'dots', 'tilde'), 'uùúûü': ('grave', 'acute', 'hat', 'dots'), 'nñ': ('tilde',), 'cç': ('tail',), 'yýÿ': ('acute', 'dots')}


def strokes(text):
    out = []
    for part in text.split(';'):
        slanted = part.startswith('d')
        out.append((slanted, [tuple(map(float, p.split(','))) for p in part.lstrip('d').split()]))
    return out


def dressed():
    out = {}
    for letters, marks in DRESSED.items():
        for letter, mark in zip(letters[1:], marks):
            for small in (True, False):
                base = letters[0] if small else letters[0].upper()
                body = strokes('0,4 0,0' if base == 'i' else LETTERS[base])
                wide = max(x for _, line in body for x, _ in line)
                rise = 0.0 if small or mark == 'tail' else 1.7
                body += [(s, [(x + wide / 2, y + rise) for x, y in line]) for s, line in strokes(MARKS[mark])]
                if not small and letter == 'ÿ':
                    continue
                out[letter if small else letter.upper()] = (body, wide)
    return out


def pen(width):
    size = int(round(width * FINE)) | 1
    cut = int(size * 0.17)      # a nick at each corner of the chisel
    mark = np.ones((size, size), np.uint8)
    for i in range(cut):
        for a, b in ((i, slice(0, cut - i)), (i, slice(size - cut + i, size)), (size - 1 - i, slice(0, cut - i)), (size - 1 - i, slice(size - cut + i, size))):
            mark[a, b] = 0
    return mark


def outline(lines):
    margin = 4
    high = int((TOP - FOOT + 2 * margin) * FINE)
    wide = int((max(x for _, line in lines for x, _ in line) + 2 * margin) * FINE)
    sheet = np.zeros((high, wide), np.uint8)
    for slanted, line in lines:
        one = np.zeros_like(sheet)
        points = np.array([[(x + margin) * FINE, (TOP + margin - y) * FINE] for x, y in line], np.int32)
        cv2.polylines(one, [points], False, 1, 1)
        sheet |= cv2.dilate(one, pen(THIN if slanted else PEN))
    found, tree = cv2.findContours(sheet, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    out = []
    for contour, (_, _, _, parent) in zip(found, tree[0]):
        flat = cv2.approxPolyDP(contour, 1.6, True)[:, 0, :]
        if len(flat) < 3:
            continue
        shape = [(int(round((x / FINE - margin) * UNIT)), int(round((TOP + margin - y / FINE) * UNIT))) for x, y in flat]
        turn = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(shape, shape[1:] + shape[:1]))
        if (turn < 0) != (parent < 0):          # outside clockwise, holes the other way
            shape.reverse()
        out.append(shape)
    return out


def main():
    drawn = {c: (strokes(s), max(x for _, line in strokes(s) for x, _ in line)) for c, s in LETTERS.items()}
    drawn.update(dressed())
    names, glyphs, widths, table = ['.notdef', 'space', 'nbsp'], {}, {'.notdef': (400, 0), 'space': (230, 0), 'nbsp': (230, 0)}, {32: 'space', 160: 'nbsp'}
    for name in names:
        glyphs[name] = TTGlyphPen(None).glyph()
    for letter, (lines, wide) in sorted(drawn.items()):
        name = f'u{ord(letter):04X}'
        side = (PEN + GAP) / 2
        ink = TTGlyphPen(None)
        for shape in outline([(s, [(x + side, y + PEN / 2) for x, y in line]) for s, line in lines]):
            ink.moveTo(shape[0])
            for point in shape[1:]:
                ink.lineTo(point)
            ink.closePath()
        names.append(name)
        glyphs[name] = ink.glyph()
        widths[name] = (int((wide + PEN + GAP) * UNIT), 0)
        table[ord(letter)] = name
    font = FontBuilder(1000, isTTF=True)
    font.setupGlyphOrder(names)
    font.setupCharacterMap(table)
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics({n: (w, getattr(glyphs[n], 'xMin', 0) or 0) for n, (w, _) in widths.items()})
    font.setupHorizontalHeader(ascent=int(TOP * UNIT) + 60, descent=int(FOOT * UNIT))
    font.setupNameTable({'familyName': 'Strates', 'styleName': 'Regular'})
    font.setupOS2(sTypoAscender=int(TOP * UNIT), sTypoDescender=int(FOOT * UNIT))
    font.setupPost()
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Assets', 'Fonts', 'Strates.ttf')
    font.save(path)
    print(len(names), 'glyphs,', os.path.getsize(path), 'bytes')


if __name__ == '__main__':
    main()
