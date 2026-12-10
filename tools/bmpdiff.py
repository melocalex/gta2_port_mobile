#!/usr/bin/env python3
"""Compare two 24-bit BMP screenshots: python3 -I tools/bmpdiff.py a.bmp b.bmp [mask.bmp]
Prints differing pixel count/percentage, mean and max channel difference; optionally writes a mask BMP (differences in red)."""
import struct, sys

def load(p):
    d = open(p, 'rb').read()
    off = struct.unpack_from('<I', d, 10)[0]
    w, h = struct.unpack_from('<ii', d, 18)
    row = (w * 3 + 3) & ~3
    return w, h, [d[off + y * row: off + y * row + w * 3] for y in range(h)]

a, b = load(sys.argv[1]), load(sys.argv[2])
assert a[0] == b[0] and a[1] == b[1], 'size differs'
w, h = a[0], a[1]
diff = 0; tot = 0; mx = 0; mask = bytearray()
for y in range(h):
    ra, rb = a[2][y], b[2][y]
    for x in range(w):
        da = max(abs(ra[x*3+i] - rb[x*3+i]) for i in range(3))
        if da: diff += 1; tot += da; mx = max(mx, da)
        mask += bytes([0, 0, 255]) if da > 24 else (bytes([60, 60, 60]) if da else bytes([0, 0, 0]))
print('%dx%d: %d pixels differ (%.3f%%), mean diff of those %.1f, max %d, >24: %d' % (w, h, diff, 100.0 * diff / (w * h), tot / max(diff, 1), mx, mask.count(bytes([0,0,255]))//3))
if len(sys.argv) > 3:
    row = (w * 3 + 3) & ~3
    out = bytearray(b'BM' + struct.pack('<IHHI', 54 + row * h, 0, 0, 54) + struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, 0, 0, 0, 0, 0))
    for y in range(h): out += mask[y*w*3:(y+1)*w*3] + bytes(row - w*3)
    open(sys.argv[3], 'wb').write(out)
