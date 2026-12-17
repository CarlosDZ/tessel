import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BACK = (0x1C, 0x1C, 0x1C, 255)
TEXT = (0xD4, 0xD4, 0xD4, 255)
ICO_SIZES = (16, 24, 32, 48, 256)


def placeholder():
    on, off = (0xFF, 0x00, 0xFF, 255), (0x00, 0x00, 0x00, 255)
    return 4, 4, [[on if (x + y) % 2 == 0 else off for x in range(4)]
                  for y in range(4)]


def png_read(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        sys.exit(f"{path}: not a png")
    i, idat, pal, trns = 8, b"", [], b""
    while i < len(data):
        n, kind = struct.unpack(">I4s", data[i:i + 8])
        body = data[i + 8:i + 8 + n]
        if kind == b"IHDR":
            w, h, depth, color, _, _, lace = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            pal = [tuple(body[k:k + 3]) for k in range(0, n, 3)]
        elif kind == b"tRNS":
            trns = body
        elif kind == b"IDAT":
            idat += body
        i += 12 + n
    if depth != 8 or lace or color not in (2, 3, 6):
        sys.exit(f"{path}: only 8 bit rgb, rgba or indexed png")
    bpp = {2: 3, 3: 1, 6: 4}[color]
    raw, stride, rows, prev, o = zlib.decompress(idat), w * bpp, [], None, 0
    prev = bytearray(stride)
    for _ in range(h):
        f, line = raw[o], bytearray(raw[o + 1:o + 1 + stride])
        o += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b, c = prev[x], prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else b if pb <= pc else c
                line[x] = (line[x] + pred) & 255
        row = []
        for x in range(w):
            if color == 3:
                k = line[x]
                row.append(pal[k] + (trns[k] if k < len(trns) else 255,))
            elif color == 2:
                row.append(tuple(line[x * 3:x * 3 + 3]) + (255,))
            else:
                row.append(tuple(line[x * 4:x * 4 + 4]))
        rows.append(row)
        prev = line
    return w, h, rows


def scale(img, size):
    w, h, px = img
    return [[px[y * h // size][x * w // size] for x in range(size)]
            for y in range(size)]


def png_write(path, px):
    w, h = len(px[0]), len(px)
    raw = b"".join(b"\0" + bytes(c for p in row for c in p) for row in px)

    def chunk(kind, body):
        crc = zlib.crc32(kind + body) & 0xFFFFFFFF
        return struct.pack(">I", len(body)) + kind + body + struct.pack(
            ">I", crc)

    head = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) +
                           chunk(b"IDAT", zlib.compress(raw, 9)) +
                           chunk(b"IEND", b""))


def ico_write(path, img):
    entries, blobs = [], []
    for size in ICO_SIZES:
        px = scale(img, size)
        mask_row = (size + 31) // 32 * 4
        body = struct.pack("<IiiHHIIiiII", 40, size, 2 * size, 1, 32, 0, 0,
                           0, 0, 0, 0)
        body += b"".join(bytes(c for p in row for c in (p[2], p[1], p[0], p[3]))
                         for row in reversed(px))
        body += b"\0" * mask_row * size
        entries.append((size, body))
    offset = 6 + 16 * len(entries)
    out = struct.pack("<HHH", 0, 1, len(entries))
    for size, body in entries:
        side = 0 if size >= 256 else size
        out += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(body),
                           offset)
        offset += len(body)
        blobs.append(body)
    open(path, "wb").write(out + b"".join(blobs))


def bmp_write(path, px):
    w, h = len(px[0]), len(px)
    pad = (4 - w * 3 % 4) % 4
    body = b"".join(bytes(c for p in row for c in (p[2], p[1], p[0])) +
                    b"\0" * pad for row in reversed(px))
    head = struct.pack("<2sIHHI", b"BM", 54 + len(body), 0, 0, 54)
    info = struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, len(body), 2835,
                       2835, 0, 0)
    open(path, "wb").write(head + info + body)


def bdf_read(path):
    font, glyph, bitmap = {"glyphs": {}}, None, None
    for line in open(path, encoding="ascii", errors="replace"):
        f = line.split()
        if not f:
            continue
        if f[0] == "FONT_ASCENT":
            font["ascent"] = int(f[1])
        elif f[0] == "FONT_DESCENT":
            font["descent"] = int(f[1])
        elif f[0] == "ENCODING":
            glyph = {"code": int(f[1])}
        elif f[0] == "DWIDTH":
            glyph["advance"] = int(f[1])
        elif f[0] == "BBX":
            glyph["box"] = tuple(int(v) for v in f[1:5])
        elif f[0] == "BITMAP":
            bitmap = []
        elif f[0] == "ENDCHAR":
            glyph["rows"] = bitmap
            font["glyphs"][glyph["code"]] = glyph
            bitmap = None
        elif bitmap is not None:
            bitmap.append(int(f[0], 16) << (32 - len(f[0]) * 4))
    return font


def text_width(font, s):
    return sum(font["glyphs"][ord(c)]["advance"] for c in s)


def text(px, font, s, x, top, color):
    base = top + font["ascent"]
    for c in s:
        g = font["glyphs"][ord(c)]
        w, h, ox, oy = g["box"]
        for j, bits in enumerate(g["rows"]):
            for i in range(w):
                if bits >> (31 - i) & 1:
                    px[base - oy - h + j][x + ox + i] = color
        x += g["advance"]


def canvas(w, h):
    return [[BACK] * w for _ in range(h)]


def blit(px, icon, x, y):
    for j, row in enumerate(icon):
        for i, p in enumerate(row):
            if p[3] >= 128:
                px[y + j][x + i] = p


def side(img, font):
    px, icon = canvas(164, 314), scale(img, 96)
    blit(px, icon, 34, 72)
    text(px, font, "Tessel", (164 - text_width(font, "Tessel")) // 2, 192,
         TEXT)
    return px


def header(img, font):
    px, icon = canvas(150, 57), scale(img, 40)
    w = 40 + 10 + text_width(font, "Tessel")
    x = (150 - w) // 2
    blit(px, icon, x, 8)
    text(px, font, "Tessel", x + 50,
         (57 - font["ascent"] - font["descent"]) // 2, TEXT)
    return px


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit("usage: images.py TERMINUS_DIR [ICON.png]")
    img = png_read(sys.argv[2]) if len(sys.argv) == 3 else placeholder()
    if img[0] != img[1]:
        sys.exit("the icon is square")
    big = bdf_read(os.path.join(sys.argv[1], "ter-u32b.bdf"))
    small = bdf_read(os.path.join(sys.argv[1], "ter-u24b.bdf"))
    win, lin = os.path.join(ROOT, "pkg/windows"), os.path.join(
        ROOT, "pkg/linux")
    ico_write(os.path.join(win, "tessel.ico"), img)
    png_write(os.path.join(lin, "tessel.png"), scale(img, 256))
    bmp_write(os.path.join(win, "side.bmp"), side(img, big))
    bmp_write(os.path.join(win, "header.bmp"), header(img, small))


main()
