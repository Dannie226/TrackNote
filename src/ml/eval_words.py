import glob, json, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import pipeline

# Practice words with these names would collide with the recorder's symbol file names
SYMBOL_NAMES = {"hash", "star", "lparen", "rparen", "lbracket", "rbracket", "gt", "backtick",
                "plus", "slash", "bang", "question", "dash", "underscore", "dot", "comma", "equals"}

folder = os.path.join(pipeline.ROOT, "ml", "data", "strokes")
total = ok = 0
for path in sorted(glob.glob(os.path.join(folder, "*.json"))):
    label = os.path.basename(path).rsplit("_", 1)[0]
    if len(label) < 2 or not label.isalpha() or label in SYMBOL_NAMES:
        continue
    with open(path, encoding="utf-8") as f:
        strokes = json.load(f)["strokes"]
    got = pipeline.page_text(pipeline.recognize(strokes)).replace("\n", " ")
    total += 1
    ok += got == label
    if got != label:
        print(f"{label}  ->  {got}")
print(f"{ok} of {total} words exactly right")