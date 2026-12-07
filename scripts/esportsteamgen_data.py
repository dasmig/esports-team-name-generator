"""Shared helpers for esports-team-name-generator's data build (standard library only)."""
import csv
from pathlib import Path

csv.field_size_limit(10**8)

ROOT = Path(__file__).resolve().parent.parent
SCRIPTS = ROOT / "scripts"
CURATED = SCRIPTS / "curated"
RAW = ROOT / "raw_data"
DERIVED = RAW / "derived"
RESOURCES = ROOT / "resources"
SIBLINGS = ROOT.parent
TIERS = ("lite", "full")

# Every script that reads a web source names the project and the organisation (design decision 7).
USER_AGENT = "dasmig-esports-team-name-generator/1.0 (+https://github.com/dasmig)"

REGIONS = ("europe", "americas", "asia")
TIERS_OF_TEAMS = (("elite", 1, 30), ("pro", 31, 100), ("challenger", 101, 250), ("amateur", 251, 10**9))
SHAPES = ("word", "compound", "coined", "acronym", "alphanumeric", "latin", "the_group", "heritage",
          "local", "sponsor", "club", "phrase", "joke")
CASINGS = ("as_written", "upper", "lower", "stylised")
DIVISIONS = ("academy", "female", "former")
# Languages of 1.0 (design decisions 8 and 15). Latin only for the latin shape.
LANGUAGES = ("en", "la", "pt", "es", "ja", "ru", "pl", "zh")
LOCAL_LANGUAGES = ("pt", "es", "ja", "ru", "pl", "zh")

# Real-name folding (design section 6). The C++ runtime folds the same way; tests/tests.cpp holds
# known folds that both must give.
SUFFIX_WORDS = ("team", "esports", "esport", "e", "sports", "gaming", "clan", "club", "gg")
LEET = {"0": "o", "1": "i", "3": "e", "4": "a", "5": "s", "7": "t"}
# Latin-1 Supplement and Latin Extended-A letters to their base letters; any other non-ASCII
# character is dropped.
_ACCENTS = {
    "àáâãäåāăą": "a", "æ": "ae", "çćĉċč": "c", "ďđ": "d", "èéêëēĕėęě": "e", "ĝğġģ": "g",
    "ĥħ": "h", "ìíîïĩīĭįı": "i", "ĳ": "ij", "ĵ": "j", "ķ": "k", "ĺļľŀł": "l", "ñńņňŉ": "n",
    "òóôõöøōŏő": "o", "œ": "oe", "ŕŗř": "r", "śŝşšß": "s", "ţťŧ": "t", "ùúûüũūŭůűų": "u",
    "ŵ": "w", "ýÿŷ": "y", "źżž": "z", "ðþ": "",
}
ACCENTS = {c: base for chars, base in _ACCENTS.items() for c in chars}
NEAR_MIN = 6  # folded length from which one edit away is refused


def fold(name):
    """A team name folded for the real-name check: lower case, accents to base letters, suffix
    words dropped (unless nothing else is left), leet digits to letters, a final z to s, only
    [a-z0-9] kept."""
    lowered = []
    for ch in name.lower():
        if ch.isascii():
            lowered.append(ch)
        else:
            lowered.append(ACCENTS.get(ch, " "))
    text = "".join(lowered)
    tokens = [t for t in "".join(c if c.isalnum() and c.isascii() else " " for c in text).split()]
    kept = [t for t in tokens if t not in SUFFIX_WORDS] or tokens
    folded = "".join(LEET.get(c, c) for c in "".join(kept))
    if folded.endswith("z"):
        folded = folded[:-1] + "s"
    return folded


def fold_tag(tag):
    """A tag folded: upper case, only [A-Z0-9]."""
    return "".join(c for c in tag.upper() if c.isascii() and c.isalnum())


def deletions(folded):
    """Every string one character shorter (the symmetric-deletion index of section 6)."""
    return sorted({folded[:i] + folded[i + 1:] for i in range(len(folded))})


def fnv1a64(text):
    """dasmig-core's fnv1a64 over the UTF-8 bytes."""
    h = 0xCBF29CE484222325
    for b in text.encode("utf-8"):
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def tier_of(best_rank):
    return next(t for t, lo, hi in TIERS_OF_TEAMS if lo <= best_rank <= hi)


def read_tsv(path):
    """Rows of a TSV as dicts; `#` lines are comments, short rows are padded."""
    with open(path, encoding="utf-8", newline="") as f:
        lines = [line for line in f.read().split("\n") if line and not line.startswith("#")]
    header = lines[0].rstrip("\r").split("\t")
    rows = []
    for line in lines[1:]:
        cells = line.rstrip("\r").split("\t")
        cells += [""] * (len(header) - len(cells))
        rows.append(dict(zip(header, cells)))
    return rows


def write_tsv(path, comment, columns, rows, digits=4):
    """A TSV with its source in the first line; floats as short text."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        if comment:
            f.write(f"# {comment}\n")
        f.write("\t".join(columns) + "\n")
        for row in rows:
            cells = [fmt(row.get(c, ""), digits) for c in columns]
            for cell in cells:
                if "\t" in cell or "\n" in cell:
                    raise ValueError(f"{path.name}: a control character in {cell!r}")
            f.write("\t".join(cells) + "\n")
    return path


def fmt(x, digits=4):
    """A share or ratio as short text: no trailing zeros, no exponent."""
    if x is None or x == "":
        return ""
    if isinstance(x, str):
        return x
    if isinstance(x, bool):
        return "1" if x else "0"
    if isinstance(x, int):
        return str(x)
    text = f"{x:.{digits}f}".rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


def write_all_tiers(name, comment, columns, rows, lite_rows=None, digits=4):
    write_tsv(RESOURCES / "full" / name, comment, columns, rows, digits)
    write_tsv(RESOURCES / "lite" / name, comment, columns, rows if lite_rows is None else lite_rows, digits)


def normalise(weights):
    total = sum(weights.values())
    return {k: v / total for k, v in weights.items()} if total else dict(weights)


def sibling(repo, tier, name):
    path = SIBLINGS / repo / "resources" / tier / name
    if not path.exists():
        raise SystemExit(f"{path} is missing: the build reads {repo}'s {tier} data")
    return path
