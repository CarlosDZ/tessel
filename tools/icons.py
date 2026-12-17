#!/usr/bin/env python3
import os
import re
import sys

SIZE = 24


def subpaths(d):
    toks = re.findall(r"[MmHhVvLlZz]|-?\d+(?:\.\d+)?", d)
    paths, cur, x, y, sx, sy, cmd, i = [], [], 0.0, 0.0, 0.0, 0.0, None, 0
    while i < len(toks):
        t = toks[i]
        if t.isalpha():
            cmd = t
            i += 1
            if cmd in "Zz":
                if cur:
                    paths.append(cur)
                cur, x, y = [], sx, sy
            continue
        n = float(t)
        if cmd in "Mm":
            m = float(toks[i + 1])
            if cur:
                paths.append(cur)
            x, y = (n, m) if cmd == "M" else (x + n, y + m)
            sx, sy, cur = x, y, [(x, y)]
            cmd = "L" if cmd == "M" else "l"
            i += 2
        elif cmd in "Ll":
            m = float(toks[i + 1])
            x, y = (n, m) if cmd == "L" else (x + n, y + m)
            cur.append((x, y))
            i += 2
        elif cmd in "Hh":
            x = n if cmd == "H" else x + n
            cur.append((x, y))
            i += 1
        elif cmd in "Vv":
            y = n if cmd == "V" else y + n
            cur.append((x, y))
            i += 1
        else:
            raise ValueError("path command " + str(cmd))
    if cur:
        paths.append(cur)
    return paths


def raster(svg):
    paths = []
    for d in re.findall(r'\sd="([^"]+)"', svg):
        paths += subpaths(d)
    edges = []
    for p in paths:
        for a, b in zip(p, p[1:] + p[:1]):
            if a[1] != b[1]:
                edges.append((a, b))
    rows = []
    for py in range(SIZE):
        cy = py + 0.5
        row = []
        for px in range(SIZE):
            cx, w = px + 0.5, 0
            for (x0, y0), (x1, y1) in edges:
                if (y0 <= cy) != (y1 <= cy):
                    xi = x0 + (cy - y0) * (x1 - x0) / (y1 - y0)
                    if xi > cx:
                        w += 1 if y1 > y0 else -1
            row.append(w != 0)
        rows.append(row)
    return rows


def toas(rows):
    out = ["size = %d %d" % (SIZE, SIZE), "", "palette {", "\t. = clear",
           "\tx = tessel.text d4d4d4", "}", "", "base {"]
    for r in rows:
        out.append("\trow = " + "".join("x" if v else "." for v in r))
    out.append("}")
    return "\n".join(out) + "\n"


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit("usage: icons.py SVG_DIR [ICONS_DIR]")
    svg_dir = sys.argv[1]
    icons = sys.argv[2] if len(sys.argv) == 3 else "icons"
    with open(os.path.join(icons, "sources")) as f:
        for line in f:
            w = line.split()
            if not w or w[0].startswith("#") or w[1] == "-":
                continue
            with open(os.path.join(svg_dir, w[1] + ".svg")) as s:
                rows = raster(s.read())
            if "flip" in w[2:]:
                rows = [r[::-1] for r in rows]
            if "turn" in w[2:]:
                rows = [list(r) for r in zip(*rows[::-1])]
            with open(os.path.join(icons, w[0] + ".toas"), "w") as o:
                o.write(toas(rows))


if __name__ == "__main__":
    main()
