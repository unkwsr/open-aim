import json, struct, sys, io, os, colorsys
from PIL import Image
d = sys.argv[1]
DXGI = {131: 71, 132: 71, 133: 71, 134: 71, 135: 74, 136: 74, 137: 77, 138: 77, 145: 98, 146: 98}
def dds(w, h, fmt, data):
    hdr = struct.pack('<4sIIIIIII44sIIIIIIIIIIIII', b'DDS ', 124, 0x1007, h, w, len(data), 0, 1, b'\0' * 44,
                      32, 4, 0x30315844, 0, 0, 0, 0, 0, 0x1000, 0, 0, 0, 0)
    return hdr + struct.pack('<IIIII', DXGI[fmt], 3, 0, 1, 0) + data
def mean(k, s, m):
    im = Image.open(io.BytesIO(dds(m['w'], m['h'], m['fmt'], open(os.path.join(d, f'{k}{s}.raw'), 'rb').read()))).convert('RGB')
    px = list(im.getdata()); n = len(px)
    return [sum(p[i] for p in px) / n / 255 for i in range(3)]
rows = []
for k, e in enumerate(json.load(open(os.path.join(d, 'list.json')))):
    try: a, b = mean(k, 'a', e['a']), mean(k, 'b', e['b'])
    except Exception as x: rows.append((9, e['name'], str(x)[:60])); continue
    lum = lambda c: .3 * c[0] + .59 * c[1] + .11 * c[2]
    dist = sum((a[i] - b[i]) ** 2 for i in range(3)) ** .5
    rows.append((round(dist, 3), e['name'], f"old {lum(a):.2f} new {lum(b):.2f}  {e['file']}"))
rows.sort(key=lambda r: -r[0])
for r in rows[:45]: print(*r)
print('total', len(rows), '>0.15:', sum(r[0] > .15 for r in rows), '>0.25:', sum(r[0] > .25 for r in rows))
