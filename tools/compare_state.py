# Byte-compares memory dumps (frame_state_N.bin from dump_state) of two runs.
#   python tools/compare_state.py A.bin B.bin               differing ranges (merged when <16 bytes apart)
#   python tools/compare_state.py A.bin B.bin A0.bin B0.bin  only differences NOT already there in the
#                                                           baseline pair A0/B0 (an early frame): two
#                                                           processes always differ in heap pointers and
#                                                           handles, so new differences are the desync
import struct, sys

def load(p):
    d, out, i = open(p, "rb").read(), [], 0
    while i < len(d):
        addr, n = struct.unpack_from("<II", d, i)
        out.append((addr, d[i + 8:i + 8 + n])); i += 8 + n
    return out

def diff_bytes(x, y):
    return {k for k in range(len(x)) if x[k] != y[k]} if x != y else set()

base = None
sys.argv = [a for a in sys.argv if a != "-a"] + (["-a"] if "-a" in sys.argv else [])
if len(sys.argv) > 4 and sys.argv[3] != "-a":
    base = [diff_bytes(x, y) for (_, x), (_, y) in zip(load(sys.argv[3]), load(sys.argv[4]))]
total = 0
for i, ((addr, x), (_, y)) in enumerate(zip(load(sys.argv[1]), load(sys.argv[2]))):
    ks = sorted(diff_bytes(x, y) - (base[i] if base else set()))
    ranges = []
    for k in ks:
        if ranges and k - ranges[-1][1] < 16: ranges[-1][1] = k
        else: ranges.append([k, k])
    total += len(ranges)
    print(f"section @ {addr:08x} ({len(x)} bytes): {len(ranges)} {'new ' if base else ''}differing ranges")
    for s, e in (ranges if "-a" in sys.argv else ranges[:40]):
        print(f"  {addr + s:08x}..{addr + e:08x} ({e - s + 1} bytes)  a: {x[s:min(e + 1, s + 16)].hex()}  b: {y[s:min(e + 1, s + 16)].hex()}")
print(("IDENTICAL" + (" apart from the baseline" if base else "")) if total == 0 else f"{total} differing ranges")
