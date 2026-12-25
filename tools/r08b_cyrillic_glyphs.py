#!/usr/bin/env python3
"""Append Russian/Cyrillic glyphs (U+0401, U+0410-U+044F, U+0451) to manga_type.h.
The existing Latin and Spanish glyphs are left untouched. Idempotent.
"""
from pathlib import Path
import re
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "include" / "manga_type.h"
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed.ttf"

CPS = [0x0401] + list(range(0x0410, 0x0430)) + list(range(0x0430, 0x0450)) + [0x0451]

# name -> (height, stride, point size, baseline row)
FONTS = {
    "small": (15, 15, 12, 10),
    "large": (27, 27, 20, 21),
    "logo": (38, 38, 28, 32),
}


def parse_array(src, name):
    m = re.search(r"static const unsigned char " + name + r"\[\]=\{(.*?)\};", src, re.S)
    if not m:
        raise SystemExit("missing array " + name)
    return [int(x) for x in re.findall(r"\d+", m.group(1))], m.span(1)


def render(ch, size, baseline, h, st):
    font = ImageFont.truetype(FONT, size)
    img = Image.new("L", (st, h), 0)
    draw = ImageDraw.Draw(img)
    draw.text((1, baseline), ch, fill=255, font=font, anchor="ls")
    pix = list(img.getdata())
    advance = int(round(font.getlength(ch)))
    advance = max(2, min(st, advance))
    return advance, pix


def main():
    src = HEADER.read_text()
    if "case 0x0401:" in src:
        print("Cyrillic glyphs already present")
        return
    for name, (h, st, size, baseline) in FONTS.items():
        adv, span = parse_array(src, name + "A")
        mask, mspan = parse_array(src, name + "M")
        assert len(mask) == len(adv) * h * st, (name, len(adv), len(mask))
        new_adv = []
        new_mask = []
        for cp in CPS:
            a, pix = render(chr(cp), size, baseline, h, st)
            new_adv.append(a)
            new_mask.extend(pix)
        adv_text = ",".join(str(x) for x in adv) + "," + ",".join(str(x) for x in new_adv)
        mask_text = ",".join(str(x) for x in mask) + "," + ",".join(str(x) for x in new_mask)
        src = src[:span[0]] + adv_text + src[span[1]:]
        # Recompute mask span after first replacement.
        _, mspan = parse_array(src, name + "M")
        src = src[:mspan[0]] + mask_text + src[mspan[1]:]

    cases = ["  case 0x0401:return 111;"]
    for i in range(0, 32):
        cases.append("  case 0x%04X:return %d;" % (0x0410 + i, 112 + i))
    for i in range(0, 32):
        cases.append("  case 0x%04X:return %d;" % (0x0430 + i, 144 + i))
    cases.append("  case 0x0451:return 176;")
    block = "\n".join(cases) + "\n"
    marker = "  case 0xBF:return 110;\n"
    if marker not in src:
        raise SystemExit("glyphIndex marker not found")
    src = src.replace(marker, marker + block, 1)
    # Keep a compile-time guard near glyphIndex.
    guard = "// Cyrillic: 66 glyphs appended at 111..176 (Jo/jo included).\n"
    src = src.replace("inline int glyphIndex(unsigned int cp){", guard + "inline int glyphIndex(unsigned int cp){", 1)
    HEADER.write_text(src)
    print("Added", len(CPS), "glyphs; total per font:", 111 + len(CPS))


if __name__ == "__main__":
    main()
