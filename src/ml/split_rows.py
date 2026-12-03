import glob, json, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import pipeline

folder = os.path.join(pipeline.ROOT, "ml", "data", "strokes")
made = skipped = 0
for path in sorted(glob.glob(os.path.join(folder, "*.json"))):
    base = os.path.basename(path)
    label = base.rsplit("_", 1)[0]
    if len(label) < 3 or not label.isalnum() or len(set(label)) != 1:
        continue                          # only rows like aaaaaaaaaa
    with open(path, encoding="utf-8") as f:
        strokes = [s for s in json.load(f)["strokes"] if s]
    chars, H = pipeline.build_chars(strokes)
    if len(chars) != len(label):
        print(f"{base}: found {len(chars)} letters, expected {len(label)}. Skipped, so leave more space between letters")
        skipped += 1
        continue
    stamp = base.rsplit("_", 1)[1][:-5]
    for i, c in enumerate(sorted(chars, key=lambda k: k["box"][0])):
        out = os.path.join(folder, f"{label[0]}_{stamp}{i:02d}.json")
        with open(out, "w", encoding="utf-8") as f:
            json.dump({"strokes": [strokes[j] for j in c["strokes"]]}, f)
        made += 1
    os.rename(path, path + ".done")       # keep the row, but stop reading it as a word
print(f"made {made} single-letter samples, skipped {skipped} rows")