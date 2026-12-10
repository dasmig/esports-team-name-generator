#!/usr/bin/env python3
"""Checks esports-team-name-generator's tables in both tiers (design section 8): every table
and column; shares that sum to one; every template's word kinds present; every word's emblem
symbol known, and none on joke, sponsor and division words; known folds (the C++ runtime is
tested on the same); every real corpus name refused. Then draws 20,000 names per
tier from the templates with Python's random (not the library's draws) to report how many are
too long or real, so a template that cannot fit or always hits a real name is caught early.
Exits non-zero on any failure.

    python check_team.py [lite|full ...]
"""
import random
import re
import sys
from collections import Counter, defaultdict

from esportsteamgen_data import (CASINGS, DERIVED, DIVISIONS, LANGUAGES, LOCAL_LANGUAGES, NEAR_MIN, REGIONS,
                                 RESOURCES, SHAPES, TIERS, TIERS_OF_TEAMS, deletions, fnv1a64, fold, read_tsv)

COLUMNS = {
    "shapes.tsv": ["region", "tier", "shape", "weight", "evidence"],
    "casing.tsv": ["shape", "tier", "casing", "weight"],
    "digits.tsv": ["kind", "value", "weight"],
    "regions.tsv": ["region", "key", "value"],
    "countries.tsv": ["country", "region", "language", "club_language", "players", "evidence"],
    "places.tsv": ["country", "place", "weight"],
    "tags.tsv": ["kind", "value", "weight"],
    "words.tsv": ["language", "kind", "scope", "word", "weight", "flags", "symbol"],
    "symbols.tsv": ["symbol", "family"],
    "coined.tsv": ["language", "part", "text", "weight"],
    "templates.tsv": ["shape", "language", "scope", "template", "full", "weight"],
    "forms.tsv": ["form", "weight", "shapes"],
    "divisions.tsv": ["division", "suffix", "tag_mark", "weight"],
    "real.tsv": ["kind", "hash"],
}
# Known folds: the C++ runtime's tests hold the same pairs.
FOLDS = {
    "FaZe": "faze", "FAZE": "faze", "FaZe Clan": "faze", "SemperFiZ": "semperfis", "Team Liquid": "liquid", "1win": "iwin",
    "1WIN": "iwin", "The MongolZ": "themongols", "Natus Vincere": "natusvincere", "G2 Esports": "g2",
    "9z Team": "9s", "KRÜ": "kru", "Grêmio": "gremio", "Famalicão": "famalicao", "Virtus.pro": "virtuspro",
    "Team": "team", "e-Sports": "esports", "100 Thieves": "ioothieves", "Łódź": "lods",
}
MAX_LENGTH = 20


class Check:
    def __init__(self, tier):
        self.tier, self.errors = tier, []

    def fail(self, table, message):
        self.errors.append(f"{self.tier}/{table}: {message}")


def load(tier):
    return {name: read_tsv(RESOURCES / tier / name) for name in COLUMNS}


def check_tables(c, t):
    for name, cols in COLUMNS.items():
        path = RESOURCES / c.tier / name
        header = [l for l in path.read_text(encoding="utf-8").split("\n") if l and not l.startswith("#")][0]
        if header.split("\t") != cols:
            c.fail(name, f"columns {header.split(chr(9))} != {cols}")
        if not t[name]:
            c.fail(name, "empty")
    sums = defaultdict(float)
    for r in t["shapes.tsv"]:
        if r["shape"] not in SHAPES or r["region"] not in REGIONS:
            c.fail("shapes.tsv", f"unknown {r}")
        sums[(r["region"], r["tier"])] += float(r["weight"])
    for k, v in sums.items():
        if abs(v - 1) > 1e-3:
            c.fail("shapes.tsv", f"{k} sums to {v}")
    if len(sums) != len(REGIONS) * len(TIERS_OF_TEAMS):
        c.fail("shapes.tsv", f"{len(sums)} region and tier cells")
    for r in t["casing.tsv"]:
        if r["casing"] not in CASINGS:
            c.fail("casing.tsv", f"unknown casing {r['casing']}")
    for r in t["countries.tsv"]:
        if r["region"] not in REGIONS or (r["language"] and r["language"] not in LOCAL_LANGUAGES):
            c.fail("countries.tsv", f"bad row {r}")
    if len(t["countries.tsv"]) < 240:
        c.fail("countries.tsv", f"{len(t['countries.tsv'])} countries")
    for r in t["divisions.tsv"]:
        if r["division"] not in DIVISIONS:
            c.fail("divisions.tsv", f"unknown division {r['division']}")
    for r in t["words.tsv"]:
        if r["language"] not in LANGUAGES:
            c.fail("words.tsv", f"unknown language {r['language']}")
        if r["kind"] == "latin_noun" and r["flags"] not in ("m", "f", "n"):
            c.fail("words.tsv", f"Latin noun {r['word']} without a gender")
        if r["kind"] == "latin_adj" and len(r["word"].split("|")) != 3:
            c.fail("words.tsv", f"Latin adjective {r['word']} without three forms")
    symbols = {r["symbol"] for r in t["symbols.tsv"]}
    if len(symbols) != len(t["symbols.tsv"]) or any(not r["family"] for r in t["symbols.tsv"]):
        c.fail("symbols.tsv", "a symbol twice or without a family")
    for r in t["words.tsv"]:
        if r["symbol"] and r["symbol"] not in symbols:
            c.fail("words.tsv", f"{r['word']}: unknown symbol {r['symbol']}")
        if r["symbol"] and r["kind"].startswith(("joke", "sponsor", "female_own", "academy_own", "acronym_tail")):
            c.fail("words.tsv", f"{r['word']}: a {r['kind']} word with a symbol")
    kinds = {(r["language"], r["kind"]) for r in t["words.tsv"]}
    shapes_with_template = set()
    for r in t["templates.tsv"]:
        shapes_with_template.add(r["shape"])
        for k in re.findall(r"\{(\w+)\}", r["template"] + r["full"]):
            if k in ("L", "l", "d", "n", "coined", "place"):
                continue
            if (r["language"], k) not in kinds and ("en", k) not in kinds:
                c.fail("templates.tsv", f"{r['shape']}/{r['language']}: no words of kind {k}")
        if "{place}" in r["template"] and r["shape"] != "club":
            c.fail("templates.tsv", f"{r['template']}: places only in club names")
    for s in SHAPES:
        if s not in shapes_with_template:
            c.fail("templates.tsv", f"no template for shape {s}")


def check_real(c, t):
    for name, want in FOLDS.items():
        if fold(name) != want:
            c.fail("fold", f"fold({name!r}) = {fold(name)!r}, expected {want!r}")
    names = {r["hash"] for r in t["real.tsv"] if r["kind"] == "name"}
    missing = [r["name"] for r in read_tsv(DERIVED / "corpus.tsv") if f"{fnv1a64(fold(r['name'])):016x}" not in names]
    if missing:
        c.fail("real.tsv", f"{len(missing)} corpus names not refused: {missing[:5]}")


def sampler(t, rng):
    words = defaultdict(list)
    for r in t["words.tsv"]:
        words[(r["language"], r["kind"], r["scope"])].append((r["word"], float(r["weight"])))
    heads = [r["text"] for r in t["coined.tsv"] if r["part"] == "head"]
    tails = [r["text"] for r in t["coined.tsv"] if r["part"] == "tail"]
    places = defaultdict(list)
    for r in t["places.tsv"]:
        places[r["country"]].append(r["place"])
    digits = [r["value"] for r in t["digits.tsv"] if r["kind"] == "digit"]
    numbers = [r["value"] for r in t["digits.tsv"] if r["kind"] == "number"]

    def word(lang, kind):
        for key in ((lang, kind, "*"), ("en", kind, "*")):
            if words.get(key):
                ws, wt = zip(*words[key])
                return rng.choices(ws, wt)[0]
        pool = [w for (l, k, s), v in words.items() if k == kind for w in v]
        return rng.choice(pool)[0] if pool else "?"

    def fill(template, lang):
        def one(m):
            k = m.group(1)
            if k == "L":
                return rng.choice("ABCDEFGHIJKLMNOPRSTUVWXYZ")
            if k == "l":
                return rng.choice("abcdefghijklmnoprstuvwxyz")
            if k == "d":
                return rng.choice(digits)
            if k == "n":
                return rng.choice(numbers)
            if k == "coined":
                return rng.choice(heads) + rng.choice(tails)
            if k == "place":
                return rng.choice(places[rng.choice(sorted(places))])
            if k == "latin_adj":
                return word(lang, k).split("|")[0]
            return word(lang, k)
        return re.sub(r"\{(\w+)\}", one, template)
    return fill


def check_draws(c, t):
    rng = random.Random(20261206)
    fill = sampler(t, rng)
    real = {r["hash"] for r in t["real.tsv"] if r["kind"] == "name"}
    dels = {r["hash"] for r in t["real.tsv"] if r["kind"] == "deletion"}
    by_shape = defaultdict(list)
    for r in t["templates.tsv"]:
        by_shape[r["shape"]].append(r)
    long_, hit, near = Counter(), Counter(), Counter()
    n = 20000
    for i in range(n):
        shape = SHAPES[i % len(SHAPES)]
        r = rng.choices(by_shape[shape], [float(x["weight"]) for x in by_shape[shape]])[0]
        name = fill(r["template"], r["language"] if r["language"] != "*" else "en")
        if shape == "acronym":
            name = "".join(w[0] for w in name.split()).upper()
        f = fold(name)
        h = f"{fnv1a64(f):016x}"
        if len(name) > MAX_LENGTH:
            long_[shape] += 1
        if h in real:
            hit[shape] += 1
        elif len(f) >= NEAR_MIN and (h in dels or any(f"{fnv1a64(d):016x}" in real | dels for d in deletions(f))):
            near[shape] += 1
    per = n / len(SHAPES)
    for s in SHAPES:
        if long_[s] / per > 0.5:
            c.fail("templates.tsv", f"{s}: {long_[s] / per:.0%} of draws over {MAX_LENGTH} characters")
        if (hit[s] + near[s]) / per > 0.5:
            c.fail("words.tsv", f"{s}: {(hit[s] + near[s]) / per:.0%} of draws real or one edit from real")
    print(f"  {c.tier}: of {n} template draws, over {MAX_LENGTH} characters "
          + ", ".join(f"{s} {long_[s] / per:.1%}" for s in SHAPES if long_[s]))
    print(f"  {c.tier}: real " + ", ".join(f"{s} {hit[s] / per:.1%}" for s in SHAPES if hit[s])
          + "; one edit from real " + ", ".join(f"{s} {near[s] / per:.1%}" for s in SHAPES if near[s]))


def main():
    tiers = sys.argv[1:] or list(TIERS)
    errors = []
    for tier in tiers:
        c = Check(tier)
        t = load(tier)
        check_tables(c, t)
        check_real(c, t)
        check_draws(c, t)
        errors += c.errors
    for e in errors:
        print("FAIL", e)
    if errors:
        sys.exit(f"{len(errors)} failure(s)")
    print(f"check_team: {', '.join(tiers)} pass")


if __name__ == "__main__":
    main()
