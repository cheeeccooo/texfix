#!/usr/bin/env python3
"""Disegna l'icona di Texfix e ne scrive i formati in icone/: texfix.png (Linux e finestra), texfix.ico (Windows),
texfix.icns (macOS). Vuole Pillow; si rilancia solo se si cambia il disegno, i file si tengono in git.
    python tools/icona.py"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

S = 2048                                   # si disegna grande e si riduce: i bordi vengono lisci
OUT = Path(__file__).resolve().parent.parent / "icone"


def box(x0, y0, x1, y1):
    return tuple(int(v * S) for v in (x0, y0, x1, y1))


def pts(*pairs):
    return [(x * S, y * S) for x, y in pairs]


def draw(small=False):
    """Un foglio con una sommatoria e la spunta di ciò che è a posto; piccola: senza le righe, che sarebbero macchie."""
    top, bottom = (0x6B, 0xA0, 0xFA), (0x22, 0x57, 0xC4)
    column = Image.new("RGB", (1, S))
    for y in range(S):
        t = y / (S - 1)
        column.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), radius=int(0.225 * S), fill=255)
    icon = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    icon.paste(column.resize((S, S)), (0, 0), mask)

    # il foglio, con l'angolo piegato
    l, t, r, b, f = (0.17, 0.10, 0.83, 0.90, 0.19) if small else (0.21, 0.13, 0.79, 0.87, 0.16)
    sheet = pts((l, t), (r - f, t), (r, t + f), (r, b), (l, b))
    shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).polygon([(x, y + 0.018 * S) for x, y in sheet], fill=(10, 30, 80, 110))
    icon.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(0.02 * S)))
    d = ImageDraw.Draw(icon)
    d.polygon(sheet, fill=(255, 255, 255, 255))
    d.polygon(pts((r - f, t), (r, t + f), (r - f, t + f)), fill=(0xC4, 0xD8, 0xFB, 255))

    # la sommatoria
    ink = (0x1F, 0x3F, 0x86, 255)
    x, y, w, h = (0.26, 0.24, 0.36, 0.50) if small else (0.295, 0.235, 0.29, 0.38)
    k = 0.17 if small else 0.13                      # lo spessore, in parti dell'altezza
    d.polygon([((x + a * w) * S, (y + c * h) * S) for a, c in (
        (0, 0), (1, 0), (1, 0.24), (0.90, 0.24), (0.84, k), (0.36, k), (0.72, 0.49),
        (0.32, 1 - k), (0.86, 1 - k), (0.92, 0.76), (1.02, 0.76), (1, 1), (0, 1), (0, 0.93), (0.42, 0.51), (0, 0.07))], fill=ink)
    if not small:
        for y0, x1 in ((0.69, 0.56), (0.755, 0.50)):
            d.rounded_rectangle(box(0.295, y0, x1, y0 + 0.027), radius=int(0.0135 * S), fill=(0xB4, 0xBF, 0xD3, 255))

    # la spunta
    cx, cy, q = (0.73, 0.73, 0.25) if small else (0.73, 0.735, 0.165)
    d.ellipse(box(cx - q - 0.03, cy - q - 0.03, cx + q + 0.03, cy + q + 0.03), fill=(255, 255, 255, 255))
    d.ellipse(box(cx - q, cy - q, cx + q, cy + q), fill=(0x2E, 0x9E, 0x5B, 255))
    mark = pts((cx - 0.46 * q, cy + 0.03 * q), (cx - 0.12 * q, cy + 0.37 * q), (cx + 0.48 * q, cy - 0.33 * q))
    width = int(0.20 * q * S)
    d.line(mark, fill="white", width=width, joint="curve")
    for px, py in mark:
        d.ellipse((px - width / 2, py - width / 2, px + width / 2, py + width / 2), fill="white")
    return icon


def sized(icon, side):
    return icon.resize((side, side), Image.LANCZOS)


def main():
    OUT.mkdir(exist_ok=True)
    big, small = draw(), draw(small=True)
    sized(big, 512).save(OUT / "texfix.png", optimize=True)
    frames = [sized(small if n <= 32 else big, n) for n in (16, 20, 24, 32, 48, 64, 128, 256)]
    frames[-1].save(OUT / "texfix.ico", sizes=[i.size for i in frames], append_images=frames[:-1])
    # sul Mac il disegno occupa 824 punti su 1024: intorno c'è il margine che hanno tutte le icone
    def mac(icon, side):
        page = Image.new("RGBA", (S, S), (0, 0, 0, 0))
        inner = round(S * 824 / 1024)
        page.alpha_composite(sized(icon, inner), ((S - inner) // 2,) * 2)
        return sized(page, side)
    pages = [mac(small if n <= 32 else big, n) for n in (32, 64, 128, 256, 512, 1024)]
    pages[-1].save(OUT / "texfix.icns", append_images=pages[:-1])


main()
