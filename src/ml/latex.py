"""Handwritten expression -> LaTeX.  python latex.py strokes.json result.tex

Reads the strokes the app exports for a lassoed expression, reads each character with
the letter model, then uses where things sit to build fractions, powers and subscripts.
On success the LaTeX is written to result.tex. If the writing can't be read, nothing is
written, a message goes to stderr and the exit code is 2, so the app keeps the handwriting.
"""
import json, os, sys
import numpy as np

MIN_CHAR_CONF = 0.20     # any character the model is this unsure of makes the whole thing an error
MIN_MEAN_CONF = 0.45
SYMBOLS = {"*": r"\cdot ", "x": "x", "×": r"\times ", "÷": r"\div ", "<": "<", ">": ">",
           "#": r"\#", "%": r"\%", "&": r"\&", "$": r"\$", "{": r"\{", "}": r"\}"}


class Unreadable(Exception):
    pass


def box_of(points):
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    return [min(xs), min(ys), max(xs), max(ys)]


def union(a, b):
    return [min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])]


class Reader:
    def __init__(self, strokes, classify=None, symbol=None):
        self.strokes = strokes
        self.boxes = [box_of(s) for s in strokes]
        heights = sorted(b[3] - b[1] for b in self.boxes)
        self.H = max(float(np.percentile(heights, 75)), 1.0)
        self.confs = []
        if classify is None:
            import pipeline
            classify = pipeline.classify
            symbol = pipeline.geometry_symbol
        self.classify = classify
        self.symbol = symbol

    # ---- fractions -------------------------------------------------------
    def flat(self, i):
        x0, y0, x1, y1 = self.boxes[i]
        return (y1 - y0) < 0.25 * (x1 - x0) and (x1 - x0) > 1.2 * self.H

    def find_bar(self, idx):
        """The widest flat stroke with something above it and something below it."""
        best = None
        for i in idx:
            if not self.flat(i):
                continue
            x0, y0, x1, y1 = self.boxes[i]
            cy = (y0 + y1) / 2
            above = below = False
            for j in idx:
                if j == i:
                    continue
                bx = self.boxes[j]
                cx = (bx[0] + bx[2]) / 2
                if x0 - 0.1 * self.H <= cx <= x1 + 0.1 * self.H:
                    if (bx[1] + bx[3]) / 2 < cy:
                        above = True
                    else:
                        below = True
            if above and below and (best is None or x1 - x0 > self.boxes[best][2] - self.boxes[best][0]):
                best = i
        return best

    def parse(self, idx):
        if not idx:
            return ""
        bar = self.find_bar(idx)
        if bar is not None:
            bx = self.boxes[bar]
            cy = (bx[1] + bx[3]) / 2
            left, right, top, bottom = [], [], [], []
            for j in idx:
                if j == bar:
                    continue
                b = self.boxes[j]
                cx = (b[0] + b[2]) / 2
                if cx < bx[0] - 0.1 * self.H:
                    left.append(j)
                elif cx > bx[2] + 0.1 * self.H:
                    right.append(j)
                elif (b[1] + b[3]) / 2 < cy:
                    top.append(j)
                else:
                    bottom.append(j)
            # A bar with only a dot above and a dot below is a division sign, not a fraction
            def dot(j):
                b = self.boxes[j]
                return (b[2] - b[0]) < 0.35 * self.H and (b[3] - b[1]) < 0.35 * self.H
            if all(dot(j) for j in top + bottom):
                return self.parse(left) + r"\div " + self.parse(right)
            return (self.parse(left) + r"\frac{" + self.parse(top) + "}{" + self.parse(bottom) + "}"
                    + self.parse(right))
        return self.parse_row(idx)

    # ---- a row of characters, with powers and subscripts -----------------
    def group(self, idx):
        """Strokes that overlap sideways belong to one character (an = or a + or an i's dot)."""
        order = sorted(idx, key=lambda i: self.boxes[i][0])
        chars = []
        margin = 0.08 * self.H
        for i in order:
            b = self.boxes[i]
            if chars and b[0] <= chars[-1]["box"][2] + margin:
                chars[-1]["strokes"].append(i)
                chars[-1]["box"] = union(chars[-1]["box"], b)
            else:
                chars.append({"strokes": [i], "box": list(b)})
        return chars

    def read_char(self, c, ref_top, ref_bottom):
        sym = self.symbol(c, self.strokes, ref_top, ref_bottom, self.H)
        if sym:
            return sym, 1.0
        text, conf = self.classify([self.strokes[i] for i in c["strokes"]])
        return text, conf

    def parse_row(self, idx):
        chars = self.group(idx)
        if not chars:
            return ""
        tall = [c for c in chars if c["box"][3] - c["box"][1] >= 0.5 * self.H]
        if tall:
            ref_top = float(np.median([c["box"][1] for c in tall]))
            ref_bottom = float(np.median([c["box"][3] for c in tall]))
        else:
            ref_top = ref_bottom = None
        href = (ref_bottom - ref_top) if tall else self.H
        mid = (ref_top + ref_bottom) / 2 if tall else None

        out, level = [], 0          # level: 0 normal, 1 power, -1 subscript
        for c in chars:
            h = c["box"][3] - c["box"][1]
            cy = (c["box"][1] + c["box"][3]) / 2
            lvl = 0
            if tall and out and h < 0.75 * href:
                if cy < ref_top + 0.3 * href:
                    lvl = 1
                elif cy > ref_bottom - 0.3 * href and c["box"][3] > ref_bottom - 0.1 * href:
                    # a small mark low on the line is a subscript only if it isn't a comma or dot
                    lvl = -1
            text, conf = self.read_char(c, ref_top, ref_bottom)
            if text in (".", ",", "'"):
                lvl = 0
            self.confs.append(conf)
            if conf < MIN_CHAR_CONF:
                raise Unreadable("One of the characters could not be read")
            text = SYMBOLS.get(text, text)
            if lvl != level:
                if level != 0:
                    out.append("}")
                if lvl != 0:
                    out.append(("^{" if lvl == 1 else "_{"))
                level = lvl
            out.append(text)
        if level != 0:
            out.append("}")
        return "".join(out).strip()


def convert(strokes, classify=None, symbol=None):
    strokes = [s for s in strokes if len(s) > 0]
    if not strokes:
        raise Unreadable("Nothing to convert. Lasso some handwriting first")
    r = Reader(strokes, classify, symbol)
    latex = r.parse(list(range(len(strokes))))
    if not latex or not r.confs and "frac" not in latex:
        raise Unreadable("The handwriting could not be recognized")
    if r.confs and sum(r.confs) / len(r.confs) < MIN_MEAN_CONF:
        raise Unreadable("The handwriting could not be recognized")
    return latex


def main():
    strokes_path, out_path = sys.argv[1], sys.argv[2]
    if os.path.exists(out_path):
        os.remove(out_path)
    try:
        with open(strokes_path, encoding="utf-8") as f:
            latex = convert(json.load(f)["strokes"])
    except Unreadable as e:
        print(str(e), file=sys.stderr)
        sys.exit(2)
    except Exception as e:                      # model missing, bad file, anything else
        print("Could not convert: " + str(e), file=sys.stderr)
        sys.exit(2)
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(latex)


if __name__ == "__main__":
    main()