#!/usr/bin/env python3
"""Generate crisp multi-resolution Windows .ico for clock-pato (pure Python, no external deps)."""
import math
import os
import struct
import zlib

SIZES = [16, 24, 32, 48, 64, 128, 256]


def clamp(v, lo=0.0, hi=1.0):
    return max(lo, min(hi, v))


def dist_segment(px, py, x1, y1, x2, y2):
    dx, dy = x2 - x1, y2 - y1
    l2 = dx * dx + dy * dy
    if l2 == 0:
        return math.hypot(px - x1, py - y1)
    t = clamp(((px - x1) * dx + (py - y1) * dy) / l2)
    return math.hypot(px - (x1 + t * dx), py - (y1 + t * dy))


def blend(dst, src):
    sa = src[3]
    if sa <= 0.0:
        return dst
    da = dst[3]
    oa = sa + da * (1.0 - sa)
    if oa <= 0.0:
        return (0.0, 0.0, 0.0, 0.0)
    r = (src[0] * sa + dst[0] * da * (1.0 - sa)) / oa
    g = (src[1] * sa + dst[1] * da * (1.0 - sa)) / oa
    b = (src[2] * sa + dst[2] * da * (1.0 - sa)) / oa
    return (r, g, b, oa)


def render_png(size):
    raw = bytearray()
    aa = 1.4 / size
    for y in range(size):
        raw.append(0)
        ny = (y + 0.5) / size * 2.0 - 1.0
        for x in range(size):
            nx = (x + 0.5) / size * 2.0 - 1.0
            r = math.hypot(nx, ny)
            px = (0.0, 0.0, 0.0, 0.0)

            # Outer subtle gradient circle (Windows 11 accent blue)
            outer_a = clamp((0.92 - r) / (aa * 1.5))
            if outer_a > 0:
                t = clamp((ny + 0.92) / 1.84)
                c = (0.06 + 0.04 * t, 0.45 - 0.12 * t, 0.85 - 0.10 * t, outer_a)
                px = blend(px, c)

            # Inner dark face
            inner_a = clamp((0.76 - r) / (aa * 1.5))
            if inner_a > 0:
                c = (0.11, 0.13, 0.17, inner_a)
                px = blend(px, c)

            # 4 cardinal tick marks (12, 3, 6, 9)
            for ang_deg in (0, 90, 180, 270):
                rad = math.radians(ang_deg)
                d = dist_segment(
                    nx, ny,
                    math.sin(rad) * 0.58, -math.cos(rad) * 0.58,
                    math.sin(rad) * 0.67, -math.cos(rad) * 0.67,
                )
                ta = clamp((0.045 - d) / aa)
                if ta > 0:
                    px = blend(px, (0.68, 0.74, 0.82, ta * 0.85))

            # Hour hand (pointing ~10:10)
            dh = dist_segment(nx, ny, 0.0, 0.0, -0.34, -0.22)
            ha = clamp((0.062 - dh) / aa)
            if ha > 0:
                px = blend(px, (0.96, 0.97, 0.99, ha))

            # Minute hand (pointing ~2:00)
            dm = dist_segment(nx, ny, 0.0, 0.0, 0.42, -0.28)
            ma = clamp((0.048 - dm) / aa)
            if ma > 0:
                px = blend(px, (0.96, 0.97, 0.99, ma))

            # Second hand (pointing down-right, crisp cyan)
            ds = dist_segment(nx, ny, -0.08, -0.10, 0.28, 0.42)
            sa = clamp((0.028 - ds) / aa)
            if sa > 0:
                px = blend(px, (0.28, 0.78, 1.0, sa))

            # Center cap
            ca = clamp((0.085 - r) / aa)
            if ca > 0:
                px = blend(px, (0.98, 0.98, 1.0, ca))

            raw.extend((
                int(clamp(px[0]) * 255 + 0.5),
                int(clamp(px[1]) * 255 + 0.5),
                int(clamp(px[2]) * 255 + 0.5),
                int(clamp(px[3]) * 255 + 0.5),
            ))

    def chunk(tag, data):
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), 9)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def main():
    script_dir = os.path.dirname(os.path.abspath(__file__))
    out_path = os.path.join(script_dir, "clock_pato.ico")
    images = [(s, render_png(s)) for s in SIZES]

    header = struct.pack("<HHH", 0, 1, len(images))
    entries = bytearray()
    offset = 6 + 16 * len(images)
    for size, png in images:
        w = 0 if size >= 256 else size
        h = 0 if size >= 256 else size
        entries.extend(struct.pack("<BBBBHHII", w, h, 0, 0, 1, 32, len(png), offset))
        offset += len(png)

    with open(out_path, "wb") as f:
        f.write(header)
        f.write(entries)
        for _, png in images:
            f.write(png)
    print(f"Generated {out_path} ({os.path.getsize(out_path)} bytes)")


if __name__ == "__main__":
    main()
