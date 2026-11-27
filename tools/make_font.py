"""
Builds src/render/font_data.c: anti-aliased glyphs for printable ASCII,
rasterised from TrueType fonts and stored as rectangles ("runs") of equal
coverage, so the HUD backend can draw text with plain coloured quads.

Pure Python, no dependencies:

    python tools/make_font.py Roboto-Regular.ttf Roboto-Medium.ttf Roboto-BoldCondensed.ttf

The menu uses Roboto (Apache License 2.0, see docs/fonts.md).
"""
import os
import struct
import sys

LEVELS = 4          # coverage levels per pixel (alpha 1/4 .. 4/4)
SUBSAMPLES = 8      # vertical sub-scanlines per pixel; horizontal coverage is exact
CURVE_STEPS = 6     # line segments per quadratic curve

FIRST, LAST = 32, 126


class Font:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.data = f.read()
        num_tables = struct.unpack_from(">H", self.data, 4)[0]
        self.tables = {}
        for i in range(num_tables):
            tag, _, offset, length = struct.unpack_from(">4sIII", self.data, 12 + 16 * i)
            self.tables[tag.decode("latin-1")] = (offset, length)

        head = self.tables["head"][0]
        self.units = struct.unpack_from(">H", self.data, head + 18)[0]
        self.long_loca = struct.unpack_from(">h", self.data, head + 50)[0] == 1
        self.num_glyphs = struct.unpack_from(">H", self.data, self.tables["maxp"][0] + 4)[0]

        hhea = self.tables["hhea"][0]
        self.ascender, self.descender = struct.unpack_from(">hh", self.data, hhea + 4)
        self.num_hmetrics = struct.unpack_from(">H", self.data, hhea + 34)[0]
        self.cmap = self._read_cmap()

    def _read_cmap(self):
        base = self.tables["cmap"][0]
        count = struct.unpack_from(">H", self.data, base + 2)[0]
        for i in range(count):
            platform, encoding, offset = struct.unpack_from(">HHI", self.data, base + 4 + 8 * i)
            sub = base + offset
            if struct.unpack_from(">H", self.data, sub)[0] == 4 and (platform, encoding) in ((3, 1), (0, 3), (0, 4)):
                return self._read_format4(sub)
        raise ValueError("no format 4 cmap")

    def _read_format4(self, sub):
        segs = struct.unpack_from(">H", self.data, sub + 6)[0] // 2
        ends = sub + 14
        starts = ends + 2 * segs + 2
        deltas = starts + 2 * segs
        ranges = deltas + 2 * segs
        table = {}
        for code in range(FIRST, LAST + 1):
            for s in range(segs):
                end = struct.unpack_from(">H", self.data, ends + 2 * s)[0]
                if code > end:
                    continue
                start = struct.unpack_from(">H", self.data, starts + 2 * s)[0]
                if code < start:
                    break
                delta = struct.unpack_from(">h", self.data, deltas + 2 * s)[0]
                range_offset = struct.unpack_from(">H", self.data, ranges + 2 * s)[0]
                if range_offset == 0:
                    glyph = (code + delta) & 0xFFFF
                else:
                    at = ranges + 2 * s + range_offset + 2 * (code - start)
                    glyph = struct.unpack_from(">H", self.data, at)[0]
                    if glyph:
                        glyph = (glyph + delta) & 0xFFFF
                table[code] = glyph
                break
        return table

    def advance(self, glyph):
        hmtx = self.tables["hmtx"][0]
        index = min(glyph, self.num_hmetrics - 1)
        return struct.unpack_from(">H", self.data, hmtx + 4 * index)[0]

    def _glyph_range(self, glyph):
        loca = self.tables["loca"][0]
        if self.long_loca:
            a, b = struct.unpack_from(">II", self.data, loca + 4 * glyph)
        else:
            a, b = struct.unpack_from(">HH", self.data, loca + 2 * glyph)
            a, b = a * 2, b * 2
        return self.tables["glyf"][0] + a, b - a

    def contours(self, glyph):
        """Closed polygons in font units, curves flattened."""
        start, length = self._glyph_range(glyph)
        if length == 0:
            return []
        count = struct.unpack_from(">h", self.data, start)[0]
        if count >= 0:
            return self._simple(start, count)
        return self._composite(start)

    def _simple(self, start, count):
        d = self.data
        p = start + 10
        ends = list(struct.unpack_from(">%dH" % count, d, p))
        p += 2 * count
        p += 2 + struct.unpack_from(">H", d, p)[0]
        total = ends[-1] + 1 if ends else 0

        flags = []
        while len(flags) < total:
            flag = d[p]
            p += 1
            flags.append(flag)
            if flag & 8:
                repeat = d[p]
                p += 1
                flags.extend([flag] * repeat)

        def coords(short_bit, same_bit):
            nonlocal p
            values, value = [], 0
            for flag in flags:
                if flag & short_bit:
                    delta = d[p]
                    p += 1
                    value += delta if flag & same_bit else -delta
                elif not flag & same_bit:
                    value += struct.unpack_from(">h", d, p)[0]
                    p += 2
                values.append(value)
            return values

        xs = coords(2, 16)
        ys = coords(4, 32)
        polygons, first = [], 0
        for end in ends:
            points = [(xs[i], ys[i], flags[i] & 1) for i in range(first, end + 1)]
            first = end + 1
            if points:
                polygons.append(flatten(points))
        return polygons

    def _composite(self, start):
        d = self.data
        p = start + 10
        polygons = []
        while True:
            flags, glyph = struct.unpack_from(">HH", d, p)
            p += 4
            if flags & 1:
                dx, dy = struct.unpack_from(">hh", d, p)
                p += 4
            else:
                dx, dy = struct.unpack_from(">bb", d, p)
                p += 2
            xx, xy, yx, yy = 1.0, 0.0, 0.0, 1.0
            if flags & 8:
                xx = yy = struct.unpack_from(">h", d, p)[0] / 16384.0
                p += 2
            elif flags & 0x40:
                xx, yy = (v / 16384.0 for v in struct.unpack_from(">hh", d, p))
                p += 4
            elif flags & 0x80:
                xx, xy, yx, yy = (v / 16384.0 for v in struct.unpack_from(">hhhh", d, p))
                p += 8
            for polygon in self.contours(glyph):
                polygons.append([(x * xx + y * yx + dx, x * xy + y * yy + dy) for x, y in polygon])
            if not flags & 0x20:
                break
        return polygons


def flatten(points):
    """TrueType contour (on/off-curve points) to a polygon."""
    n = len(points)
    # Start from an on-curve point (or the midpoint of two off-curve ones).
    start = next((i for i in range(n) if points[i][2]), None)
    if start is None:
        a, b = points[0], points[1]
        origin = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        start = 0
    else:
        origin = points[start][:2]
    polygon = [origin]
    current = origin
    control = None
    for k in range(1, n + 1):
        x, y, on = points[(start + k) % n]
        if on:
            if control is None:
                polygon.append((x, y))
            else:
                polygon.extend(curve(current, control, (x, y)))
                control = None
            current = (x, y)
        else:
            if control is not None:
                mid = ((control[0] + x) / 2, (control[1] + y) / 2)
                polygon.extend(curve(current, control, mid))
                current = mid
            control = (x, y)
    if control is not None:
        polygon.extend(curve(current, control, origin))
    return polygon


def curve(a, c, b):
    out = []
    for i in range(1, CURVE_STEPS + 1):
        t = i / CURVE_STEPS
        u = 1 - t
        out.append((u * u * a[0] + 2 * u * t * c[0] + t * t * b[0],
                    u * u * a[1] + 2 * u * t * c[1] + t * t * b[1]))
    return out


def rasterise(polygons, width, height):
    """Coverage 0..1 per pixel, non-zero winding."""
    cover = [[0.0] * width for _ in range(height)]
    edges = []
    for polygon in polygons:
        for i in range(len(polygon)):
            (x0, y0), (x1, y1) = polygon[i], polygon[(i + 1) % len(polygon)]
            if y0 != y1:
                edges.append((x0, y0, x1, y1))
    weight = 1.0 / SUBSAMPLES
    for row in range(height):
        line = cover[row]
        for k in range(SUBSAMPLES):
            sy = row + (k + 0.5) / SUBSAMPLES
            hits = []
            for x0, y0, x1, y1 in edges:
                if (y0 <= sy < y1) or (y1 <= sy < y0):
                    x = x0 + (sy - y0) * (x1 - x0) / (y1 - y0)
                    hits.append((x, 1 if y1 > y0 else -1))
            hits.sort()
            winding = 0
            for i, (x, direction) in enumerate(hits):
                before = winding
                winding += direction
                if before == 0 and winding != 0:
                    span_start = x
                elif before != 0 and winding == 0:
                    add_span(line, span_start, x, weight, width)
    return cover


def add_span(line, a, b, weight, width):
    a = max(a, 0.0)
    b = min(b, float(width))
    if b <= a:
        return
    first, last = int(a), int(b)
    if first == last:
        line[first] += (b - a) * weight
        return
    line[first] += (first + 1 - a) * weight
    for x in range(first + 1, min(last, width)):
        line[x] += weight
    if last < width:
        line[last] += (b - last) * weight


def build_face(path, em):
    font = Font(path)
    scale = em / font.units
    ascent = font.ascender * scale
    line_height = int(round((font.ascender - font.descender) * scale))
    glyphs, runs = [], []
    for code in range(FIRST, LAST + 1):
        glyph = font.cmap.get(code, 0)
        advance = font.advance(glyph) * scale
        polygons = [[(x * scale, ascent - y * scale) for x, y in polygon] for polygon in font.contours(glyph)]
        first_run = len(runs)
        if polygons:
            xs = [x for polygon in polygons for x, _ in polygon]
            left = int(xs and min(xs) // 1)
            right = int(-(-max(xs) // 1))
            width = max(right - left, 1)
            shifted = [[(x - left, y) for x, y in polygon] for polygon in polygons]
            cover = rasterise(shifted, width, line_height)
            runs.extend(make_runs(cover, left))
        glyphs.append((first_run, len(runs) - first_run, int(round(advance * 16))))
    return {"name": os.path.basename(path), "em": em, "line_height": line_height,
            "baseline": int(round(ascent)), "glyphs": glyphs, "runs": runs}


def make_runs(cover, left):
    """Rows of equal coverage level, then stacked vertically where identical."""
    open_runs, done = {}, []
    for y, line in enumerate(cover):
        row_runs = []
        x = 0
        while x < len(line):
            level = min(LEVELS, int(line[x] * LEVELS + 0.5))
            if level == 0:
                x += 1
                continue
            start = x
            while x < len(line) and min(LEVELS, int(line[x] * LEVELS + 0.5)) == level:
                x += 1
            row_runs.append((start + left, x - start, level))
        still_open = {}
        for key in row_runs:
            if key in open_runs:
                run = open_runs.pop(key)
                run[3] += 1
                still_open[key] = run
            else:
                still_open[key] = [key[0], y, key[1], 1, key[2]]
        done.extend(open_runs.values())
        open_runs = still_open
    done.extend(open_runs.values())
    done.sort(key=lambda r: (r[1], r[0]))
    return done


def emit(faces, out_path):
    lines = [
        "/* Generated by tools/make_font.py from Roboto (Apache License 2.0). Do not edit. */",
        '#include "font.h"',
        "",
    ]
    for index, (key, face) in enumerate(faces):
        lines.append("/* %s at %g px */" % (face["name"], face["em"]))
        lines.append("static const FontRun k_runs_%s[] = {" % key)
        for x, y, w, h, level in face["runs"]:
            lines.append("    { %d, %d, %d, %d, %d }," % (x, y, w, h, level))
        lines.append("};")
        lines.append("static const FontGlyph k_glyphs_%s[FONT_GLYPHS] = {" % key)
        for first, count, advance in face["glyphs"]:
            lines.append("    { %d, %d, %d }," % (first, count, advance))
        lines.append("};")
        lines.append("")
    lines.append("const FontFace k_font_faces[FONT_FACES] = {")
    for key, face in faces:
        lines.append("    { %d, %d, %d, k_glyphs_%s, k_runs_%s }," % (
            face["line_height"], face["baseline"], LEVELS, key, key))
    lines.append("};")
    with open(out_path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    regular, medium, condensed = sys.argv[1:]
    # Order matches FONT_SMALL, FONT_BODY, FONT_TITLE, FONT_CAPS in font.h.
    faces = [
        ("small", build_face(regular, 15.0)),
        ("body", build_face(medium, 18.0)),
        ("title", build_face(condensed, 38.0)),
        ("caps", build_face(condensed, 15.0)),
    ]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = os.path.join(root, "src", "render", "font_data.c")
    emit(faces, out)
    for key, face in faces:
        print("%s: %d runs, line height %d" % (key, len(face["runs"]), face["line_height"]))


if __name__ == "__main__":
    main()
