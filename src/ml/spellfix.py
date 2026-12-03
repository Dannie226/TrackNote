import itertools, os

MAX_LEN = 9           # longer words have too many combinations to try
MIN_OPTION_PROB = 0.02
MIN_FIX_SCORE = 1e-4  # the whole combination must still be believable to the model

_BUILTIN = """
the be to of and a in that have i it for not on with he as you do at this but his by from they we say her she or an
will my one all would there their what so up out if about who get which go me when make can like time no just him
know take people into year your good some could them see other than then now look only come its over think also
back after use two how our work first well way even new want because any these give day most us is are was were
been has had did does done said made went came took saw found called used find here thing many must great where
force forces physics motion energy mass speed velocity acceleration gravity work power
heat light sound wave waves charge field current voltage atom atoms cell cells matter chemistry formula
note notes page pages text word words write written read reading draw drawing line lines list math time today
tomorrow yesterday week month name number numbers class homework test quiz exam study lecture chapter lab project
meeting idea ideas plan plans task tasks todo done example examples problem problems answer answers question
questions answer solve solution equation equations function value values result results sum total add plus minus
times divide divided equals equal less more greater first second third last next left right up down high low long
short big small old young hot cold fast slow easy hard hello world cat dog house home school book books paper pen
pencil table chair door window water food love life friend friends family mother father sister brother man woman
boy girl child children city country state street road car bus train phone computer screen app data code program
system file files folder science physics chemistry biology history english art music game games story stories
""".split()


def _load():
    here = os.path.dirname(os.path.abspath(__file__))
    path = os.path.join(here, "..", "..", "assets", "models", "words.txt")
    words = set(_BUILTIN)
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            words.update(w.strip().lower() for w in f if w.strip().isalpha())
    return words


_WORDS = None


def is_word(w):
    global _WORDS
    if _WORDS is None:
        _WORDS = _load()
    return w.lower() in _WORDS


# Letters the model often swaps for each other, tried as extra guesses at a low probability
CONFUSIONS = {
    "j": "i", "l": "i", "i": "l", "1": "li", "0": "o", "o": "0", "5": "s", "s": "5",
    "8": "b", "u": "v", "v": "u", "n": "hr", "h": "n", "r": "n", "c": "e", "e": "c",
    "a": "o", "q": "g", "g": "q", "t": "f", "f": "t", "m": "n", "w": "v",
}
EXTRA_PROB = 0.05


def _choices(chars):
    out = []
    for c in chars:
        opts = {t.lower(): p for t, p in c.get("options", []) if t.isalpha() and p >= MIN_OPTION_PROB}
        for t in CONFUSIONS.get(c["text"].lower(), ""):
            if t.isalpha():
                opts.setdefault(t, EXTRA_PROB)
        if c["text"].isalpha():
            opts.setdefault(c["text"].lower(), max(c["conf"], 0.01))
        out.append(sorted(opts.items(), key=lambda kv: -kv[1]))
    return out


def best_fix(chars):
    """The most likely real word these characters could be, as a list of (letter, prob), or None."""
    if len(chars) < 2 or len(chars) > MAX_LEN:
        return None
    alpha = sum(1 for c in chars if c["text"].isalpha())
    # digits and symbols may be misread letters, but a word that is mostly digits is a number
    if alpha * 2 < len(chars) or any(len(c["text"]) != 1 for c in chars):
        return None
    choices = _choices(chars)
    if any(not opts for opts in choices):
        return None
    best, best_score = None, 0.0
    for combo in itertools.product(*choices):
        if not is_word("".join(t for t, _ in combo)):
            continue
        score = 1.0
        for _, p in combo:
            score *= p
        if score > best_score:
            best, best_score = combo, score
    return list(best) if best and best_score >= MIN_FIX_SCORE else None


def _text(chars):
    return "".join(c["text"] for c in chars)


def fix_word(chars):
    """Fixes one word in place if it isn't a word and a likely reading of it is."""
    text = _text(chars)
    if len(chars) < 3 or is_word(text):
        return
    fix = best_fix(chars)
    if fix:
        for c, (t, p) in zip(chars, fix):
            c["text"], c["conf"] = t, p


def fix_line(words):
    """Words that were split apart by a gap are joined if that makes a real word."""
    i = 0
    while i + 1 < len(words):
        a, b = words[i], words[i + 1]
        both_unknown = not is_word(_text(a)) and not is_word(_text(b))
        if both_unknown and not (_text(a).isdigit() or _text(b).isdigit()):
            fix = best_fix(a + b)
            if fix:
                joined = a + b
                for c, (t, p) in zip(joined, fix):
                    c["text"], c["conf"] = t, p
                words[i:i + 2] = [joined]
                continue
        i += 1


def fix_page(page):
    """page: lines of words of characters, as pipeline.recognize returns it. Fixes it in place."""
    for words in page:
        fix_line(words)
        for word in words:
            fix_word(word)
    return page