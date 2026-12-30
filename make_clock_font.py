import ctypes
from ctypes import wintypes
import os, struct

gdi32 = ctypes.windll.gdi32

class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wintypes.DWORD), ("biWidth", wintypes.LONG), ("biHeight", wintypes.LONG),
        ("biPlanes", wintypes.WORD), ("biBitCount", wintypes.WORD), ("biCompression", wintypes.DWORD),
        ("biSizeImage", wintypes.DWORD), ("biXPelsPerMeter", wintypes.LONG),
        ("biYPelsPerMeter", wintypes.LONG), ("biClrUsed", wintypes.DWORD), ("biClrImportant", wintypes.DWORD),
    ]

class TEXTMETRICW(ctypes.Structure):
    _fields_ = [
        ("tmHeight", wintypes.LONG), ("tmAscent", wintypes.LONG), ("tmDescent", wintypes.LONG),
        ("tmInternalLeading", wintypes.LONG), ("tmExternalLeading", wintypes.LONG),
        ("tmAveCharWidth", wintypes.LONG), ("tmMaxCharWidth", wintypes.LONG),
        ("tmWeight", wintypes.LONG), ("tmOverhang", wintypes.LONG),
        ("tmDigitizedAspectX", wintypes.LONG), ("tmDigitizedAspectY", wintypes.LONG),
        ("tmFirstChar", wintypes.WCHAR), ("tmLastChar", wintypes.WCHAR),
        ("tmDefaultChar", wintypes.WCHAR), ("tmBreakChar", wintypes.WCHAR),
        ("tmItalic", wintypes.BYTE), ("tmUnderlined", wintypes.BYTE), ("tmStruckOut", wintypes.BYTE),
        ("tmPitchAndFamily", wintypes.BYTE), ("tmCharSet", wintypes.BYTE),
    ]

def build_vlw_header(px_size, chars, sym_name, out_path):
    hdc = gdi32.CreateCompatibleDC(0)
    hfont = gdi32.CreateFontW(-px_size, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4, 0, "Segoe UI")
    gdi32.SelectObject(hdc, hfont)

    tm = TEXTMETRICW()
    gdi32.GetTextMetricsW(hdc, ctypes.byref(tm))
    ascent, descent = tm.tmAscent, tm.tmDescent
    y_advance = ascent + descent

    W, H = px_size + 40, px_size + 40
    bmi = BITMAPINFOHEADER()
    bmi.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bmi.biWidth, bmi.biHeight = W, -H
    bmi.biPlanes, bmi.biBitCount = 1, 32

    bits = ctypes.c_void_p()
    hbmp = gdi32.CreateDIBSection(hdc, ctypes.byref(bmi), 0, ctypes.byref(bits), None, 0)
    gdi32.SelectObject(hdc, hbmp)
    gdi32.SetTextColor(hdc, 0x00FFFFFF)
    gdi32.SetBkColor(hdc, 0x00000000)

    glyphs = []
    for ch in chars:
        code = ord(ch)
        sz = wintypes.SIZE()
        gdi32.GetTextExtentPoint32W(hdc, ch, 1, ctypes.byref(sz))
        adv = sz.cx
        if ch == " ":
            glyphs.append((code, 0, 0, adv, 0, 0, b""))
            continue

        ctypes.memset(bits, 0, W * H * 4)
        gdi32.TextOutW(hdc, 16, 16, ch, 1)
        raw = (ctypes.c_ubyte * (W * H * 4)).from_address(bits.value)

        min_x, min_y, max_x, max_y = W, H, -1, -1
        for y in range(H):
            for x in range(W):
                idx = (y * W + x) * 4
                lum = (raw[idx + 2] * 77 + raw[idx + 1] * 150 + raw[idx] * 29) >> 8
                if lum > 0:
                    min_x, min_y = min(min_x, x), min(min_y, y)
                    max_x, max_y = max(max_x, x), max(max_y, y)

        if max_x < min_x:
            glyphs.append((code, 0, 0, adv, 0, 0, b""))
            continue

        gw, gh = max_x - min_x + 1, max_y - min_y + 1
        pix = bytearray(gw * gh)
        for y in range(gh):
            for x in range(gw):
                idx = ((min_y + y) * W + (min_x + x)) * 4
                pix[y * gw + x] = (raw[idx + 2] * 77 + raw[idx + 1] * 150 + raw[idx] * 29) >> 8

        gdY = ascent - (min_y - 16)
        dx = min_x - 16
        glyphs.append((code, gh, gw, adv, gdY, dx, bytes(pix)))

    buf = bytearray()
    buf += struct.pack(">6I", len(glyphs), 11, px_size, y_advance, ascent, descent)
    for code, h, w, adv, gdY, dx, _ in glyphs:
        buf += struct.pack(">7I", code, h, w, adv, gdY & 0xFFFFFFFF, dx & 0xFFFFFFFF, 0)
    for _, _, _, _, _, _, pix in glyphs:
        buf += pix

    os.makedirs("include", exist_ok=True)
    with open(out_path, "w") as f:
        f.write(f"#pragma once\n#include <pgmspace.h>\nconst uint8_t {sym_name}[] PROGMEM = {{\n")
        for i in range(0, len(buf), 16):
            f.write("  " + ", ".join(f"0x{b:02X}" for b in buf[i:i+16]) + ",\n")
        f.write("};\n")
    print(f"Generated {out_path} ({len(buf)} bytes)")

if __name__ == "__main__":
    digits = "0123456789.: "
    full_ascii = "".join(chr(c) for c in range(32, 127))
    build_vlw_header(48, digits, "NotoSansBold48Digits", "include/NotoSansBold48Digits.h")
    build_vlw_header(88, digits, "NotoSansBold88Digits", "include/NotoSansBold88Digits.h")
    build_vlw_header(22, full_ascii, "NotoSansBold24Full", "include/NotoSansBold24Full.h")