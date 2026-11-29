# frame_N.rgba (u32 w, u32 h, RGBA rows bottom-up, as glReadPixels gives them) -> PNG, no libraries.
#   python tools/rgba_to_png.py runs/a_frame_480.rgba [runs/b_frame_480.rgba]   (two: also a diff image)
import struct, sys, zlib

def load(p):
    d = open(p, "rb").read()
    w, h = struct.unpack("<II", d[:8])
    rows = [d[8 + y * w * 4: 8 + (y + 1) * w * 4] for y in range(h)][::-1]  # top-down
    return w, h, rows

def save(p, w, h, rows):
    raw = b"".join(b"\0" + r for r in rows)
    chunk = lambda t, b: struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    open(p, "wb").write(png)

w, h, a = load(sys.argv[1])
save(sys.argv[1][:-5] + ".png", w, h, a)
if len(sys.argv) > 2:
    _, _, b = load(sys.argv[2])
    save(sys.argv[2][:-5] + ".png", w, h, b)
    diff, n, box = [], 0, [w, h, -1, -1]
    for y, (ra, rb) in enumerate(zip(a, b)):
        out = bytearray()
        for x in range(w):
            same = ra[x * 4:x * 4 + 3] == rb[x * 4:x * 4 + 3]
            if not same:
                n += 1; box = [min(box[0], x), min(box[1], y), max(box[2], x), max(box[3], y)]
            out += (bytes(ra[x * 4:x * 4 + 3]) + b"\x60") if same else b"\xff\x00\xff\xff"
        diff.append(bytes(out))
    save(sys.argv[1][:-5] + "_diff.png", w, h, diff)
    print(f"{n} pixels differ; box x {box[0]}..{box[2]}, y {box[1]}..{box[3]} (of {w}x{h})")
