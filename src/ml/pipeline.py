import json, math, os, sys
import spellfix
os.environ["TF_CPP_MIN_LOG_LEVEL"] = "3"
os.environ["TF_ENABLE_ONEDNN_OPTS"] = "0"
import warnings
warnings.filterwarnings("ignore")
import numpy as np
import tensorflow as tf

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MODEL_PATH = os.path.join(ROOT, "assets", "models", "letters.tflite")
LABELS_PATH = os.path.join(ROOT, "assets", "models", "labels.json")
SPACE_RATIO = 2.0

# Starting guesses. They are all measured against H, the usual height of a letter
MERGE_MARGIN = 0.08    # strokes this close sideways belong to one character
SPACE_GAP = 0.5        # a gap wider than this starts a new word
NEW_LINE_DROP = 0.4    # the next character sits this far below the current line


def load_labels():
    if os.path.exists(LABELS_PATH):
        with open(LABELS_PATH, encoding="utf-8") as f:
            return json.load(f)
    return ["?"] + [chr(ord("a") + i) for i in range(26)]   # output 1 is "a"


def box_of(points):
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    return [min(xs), min(ys), max(xs), max(ys)]


def union(a, b):
    return [min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])]


def render_glyph(strokes):
    """28 by 28 picture, white ink on black, centered. Same drawing as the app's RenderGlyph."""
    img = np.zeros((28, 28), dtype=np.uint8)
    pts = [p for s in strokes for p in s]
    if not pts:
        return img
    x0, y0, x1, y1 = box_of(pts)
    scale = 20.0 / max(x1 - x0, y1 - y0, 1.0)
    off_x = (28.0 - (x1 - x0) * scale) / 2.0
    off_y = (28.0 - (y1 - y0) * scale) / 2.0

    def stamp(px, py):
        for dy in range(-2, 3):
            for dx in range(-2, 3):
                ix, iy = int(px) + dx, int(py) + dy
                if 0 <= ix < 28 and 0 <= iy < 28 and math.hypot(ix + 0.5 - px, iy + 0.5 - py) <= 1.5:
                    img[iy, ix] = 255

    for s in strokes:
        for i in range(len(s)):
            ax, ay = s[i]
            bx, by = s[min(i + 1, len(s) - 1)]
            steps = max(1, int(math.hypot(bx - ax, by - ay) * scale * 2))
            for k in range(steps + 1):
                t = k / steps
                stamp(off_x + (ax + (bx - ax) * t - x0) * scale,
                      off_y + (ay + (by - ay) * t - y0) * scale)
    return img


def build_chars(strokes):
    """Strokes drawn one after another that overlap sideways are one character (an i and its dot)."""
    boxes = [box_of(s) for s in strokes]
    H = max(float(np.percentile([b[3] - b[1] for b in boxes], 75)), 1.0)
    margin = MERGE_MARGIN * H
    chars = []
    for i, b in enumerate(boxes):
        if chars:
            c = chars[-1]["box"]
            small = (b[3] - b[1]) < 0.3 * H and (b[2] - b[0]) < 0.3 * H
            cx = (b[0] + b[2]) / 2
            overlaps = b[0] <= c[2] + margin and b[2] >= c[0] - margin
            dot = small and c[0] - 0.3 * H <= cx <= c[2] + 0.3 * H and b[3] <= c[1] + 0.25 * (c[3] - c[1])
            if overlaps or dot:
                chars[-1]["strokes"].append(i)
                chars[-1]["box"] = union(c, b)
                continue
        chars.append({"strokes": [i], "box": b})
    return chars, H


def build_lines(chars, H):
    """A new line starts when the writing jumps back left and down."""
    def cy(c):
        return (c["box"][1] + c["box"][3]) / 2
    lines = []
    for c in chars:
        if lines:
            line = lines[-1]
            prev = line[-1]
            tall = [cy(k) for k in line if k["box"][3] - k["box"][1] >= 0.5 * H] or [cy(prev)]
            line_cy = sum(tall) / len(tall)
            if c["box"][0] < prev["box"][0] - H and cy(c) > line_cy + NEW_LINE_DROP * H:
                lines.append([c])
                continue
            line.append(c)
        else:
            lines.append([c])
    for line in lines:
        line.sort(key=lambda k: k["box"][0])
    return lines


def line_reference(line, H):
    """Top and bottom of the letters on this line, or None if it holds only small marks."""
    tall = [c for c in line if c["box"][3] - c["box"][1] >= 0.5 * H]
    if not tall:
        return None, None
    return (float(np.median([c["box"][1] for c in tall])),
            float(np.median([c["box"][3] for c in tall])))


def geometry_symbol(c, strokes, ref_top, ref_bottom, H):
    """Marks that look the same once resized (- _ . , ' =) are told apart by size and position."""
    x0, y0, x1, y1 = c["box"]
    w, h = x1 - x0, y1 - y0
    lonely = ref_top is None
    if lonely:
        ref_top, ref_bottom = y1 - H, y1
    href = max(ref_bottom - ref_top, 0.5 * H)
    center = (y0 + y1) / 2

    def flat(b):
        return (b[3] - b[1]) < 0.3 * (b[2] - b[0]) and (b[2] - b[0]) >= 0.3 * href

    parts = [box_of(strokes[i]) for i in c["strokes"]]
    if len(parts) == 2 and all(flat(b) for b in parts):
        return "="
    if len(parts) == 1 and flat(parts[0]):
        return "-" if lonely or center <= ref_top + 0.85 * href else "_"
    if w < 0.3 * href and h < 0.3 * href:
        if lonely:
            return "."
        if y1 > ref_bottom + 0.12 * href:
            return ","
        if center < ref_top + 0.35 * href:
            return "'"
        return "."
    return None


_STATE = {}


def classify_top(char_strokes, k=3):
    """The model's top k guesses for one character, best first, as (letter, confidence)."""
    if "interp" not in _STATE:
        interp = tf.lite.Interpreter(model_path=MODEL_PATH)
        interp.allocate_tensors()
        _STATE.update(interp=interp, inp=interp.get_input_details()[0],
                      out=interp.get_output_details()[0], labels=load_labels())
    s = _STATE
    img = render_glyph(char_strokes).reshape(1, 28, 28, 1).astype(np.float32) / 255.0
    s["interp"].set_tensor(s["inp"]["index"], img)
    s["interp"].invoke()
    scores = s["interp"].get_tensor(s["out"]["index"])[0]
    labels = s["labels"]
    order = np.argsort(scores)[::-1][:k]
    return [(labels[i] if i < len(labels) else "?", float(scores[i])) for i in order]


def write_index(page, path):
    """One line per character: line, word, box, then the model's top three guesses."""
    with open(path, "w", encoding="utf-8") as f:
        for li, words in enumerate(page):
            for wi, w in enumerate(words):
                for c in w:
                    x0, y0, x1, y1 = c["box"]
                    opts = (c["options"] + [("", 0.0)] * 3)[:3]
                    cols = [li, wi, f"{x0:.1f}", f"{y0:.1f}", f"{x1:.1f}", f"{y1:.1f}"]
                    for t, p in opts:
                        cols += [t, f"{p:.3f}"]
                    f.write("\t".join(str(x) for x in cols) + "\n")

def classify(char_strokes):
    """The model's best guess for one character, as (letter, confidence)."""
    return classify_top(char_strokes, 1)[0]


def recognize(strokes):
    """The page as lines of words, each word a list of characters."""
    strokes = [s for s in strokes if len(s) > 0]
    page = []
    if not strokes:
        return page                      # blank page: nothing to read, nothing to say
    chars, H = build_chars(strokes)
    for line in build_lines(chars, H):
        ref_top, ref_bottom = line_reference(line, H)
        words, current, prev = [], [], None
        gaps = [b["box"][0] - a["box"][2] for a, b in zip(line, line[1:])]
        gap_limit = max(SPACE_GAP * H, SPACE_RATIO * float(np.median(gaps))) if gaps else SPACE_GAP * H
        for c in line:
            symbol = geometry_symbol(c, strokes, ref_top, ref_bottom, H)
            if symbol:
                c["options"] = [(symbol, 1.0)]
            else:
                c["options"] = classify_top([strokes[i] for i in c["strokes"]], 3)

            c["text"], c["conf"] = c["options"][0]

            if prev is not None and c["box"][0] - prev["box"][2] > SPACE_GAP * H:
                words.append(current)
                current = []
            current.append(c)
            prev = c
        words.append(current)
        page.append(words)
        spellfix.fix_page(page)
    return page


def page_text(page):
    return "\n".join(" ".join("".join(c["text"] for c in w) for w in words) for words in page)


def main():
    strokes_path, out_path = sys.argv[1], sys.argv[2]
    with open(strokes_path, encoding="utf-8") as f:
        page = recognize(json.load(f)["strokes"])

    with open(out_path, "w", encoding="utf-8") as f:
        f.write(page_text(page))

    write_index(page, os.path.splitext(out_path)[0] + ".tsv")

    # Word boxes and stroke numbers, for search results and camera snapping later
    details = {"lines": [[{
        "text": "".join(c["text"] for c in w),
        "box": [min(c["box"][0] for c in w), min(c["box"][1] for c in w),
                max(c["box"][2] for c in w), max(c["box"][3] for c in w)],
        "strokes": [i for c in w for i in c["strokes"]],
        "confidence": min(c["conf"] for c in w),
    } for w in words] for words in page]}
    with open(os.path.splitext(out_path)[0] + ".json", "w", encoding="utf-8") as f:
        json.dump(details, f)


if __name__ == "__main__":
    main()