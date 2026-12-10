#!/usr/bin/env python3
"""Builds resources/lite and resources/full (design section 7) from curated/, raw_data/derived/
and the sibling libraries' data. Run read_sources.py first."""
import math
import re
from collections import Counter, defaultdict

from esportsteamgen_data import (CASINGS, CURATED, DERIVED, LOCAL_LANGUAGES, NEAR_MIN, REGIONS, SHAPES,
                                 TIERS_OF_TEAMS, deletions, fnv1a64, fold, fold_tag, normalise, read_tsv,
                                 sibling, write_all_tiers)

TIER_NAMES = [t for t, _, _ in TIERS_OF_TEAMS]
CASED_SHAPES = ("word", "compound", "coined", "heritage", "local", "the_group", "phrase", "joke", "sponsor", "club")
# English kinds whose words are drawn shorter: real names are short (median 6 characters for a word,
# 10 for a compound), so a word longer than SHORT characters has its weight times (SHORT / length)^3.
SHORTENED_KINDS = ("noun", "creature", "adjective", "group", "heritage_adj", "heritage_people")
SHORT = 6
# Short copies of three kinds for compounds ("Rare Atom", "Fire Flux", "DragonClaw"): kind_short holds
# the kind's words of up to this many characters.
SHORT_COPIES = {"noun": 5, "adjective": 5, "creature": 6}
LANGUAGE_NAMES = {"Portuguese": "pt", "Spanish": "es", "Castilian": "es", "Japanese": "ja", "Russian": "ru",
                  "Polish": "pl", "Chinese": "zh", "Mandarin": "zh", "Mandarin Chinese": "zh", "Cantonese": "zh"}
PLACES = {"lite": 25, "full": 150}
# Valve's sample codes Wales apart from the United Kingdom.
PLAYER_COUNTRIES = {"WLS": "GB"}
# Sources of real clubs, refused only as the club templates can make them (design 6).
CLUB_SOURCES = ("wikidata_clubs", "curated-club")


def classified():
    rows = read_tsv(CURATED / "classified.tsv")
    for r in rows:
        regions = r["regions"].split(",") if r["regions"] else []
        r["region"] = regions[0] if len(regions) == 1 else ""
    return rows


def product_of_margins(rows, key_a, values_a, key_b, values_b, item, items, smooth=0.5):
    """P(item | a, b) proportional to P(item | a) P(item | b) / P(item), from counts with
    `smooth` added to every cell; the full cross is too small to count directly."""
    def shares(subset):
        c = Counter(item(r) for r in subset)
        total = sum(c[i] + smooth for i in items)
        return {i: (c[i] + smooth) / total for i in items}
    overall = shares(rows)
    by_a = {a: shares([r for r in rows if key_a(r) == a]) for a in values_a}
    by_b = {b: shares([r for r in rows if key_b(r) == b]) for b in values_b}
    out = {}
    for a in values_a:
        for b in values_b:
            out[(a, b)] = normalise({i: by_a[a][i] * by_b[b][i] / overall[i] for i in items})
    return out


def shapes_table(rows):
    main = [r for r in rows if r["shape"] in SHAPES]
    p = product_of_margins(main, lambda r: r["region"], REGIONS, lambda r: r["tier"], TIER_NAMES,
                           lambda r: r["shape"], SHAPES)
    out = [{"region": reg, "tier": t, "shape": s, "weight": w[s], "evidence": "measured"}
           for (reg, t), w in p.items() for s in SHAPES]
    write_all_tiers("shapes.tsv", f"Shapes by region and tier (design 5.2): the product of the region and tier "
                    f"margins of {len(main)} hand-classified names of Valve's standings, 0.5 added to each count",
                    ["region", "tier", "shape", "weight", "evidence"], out)
    regions = Counter(r["region"] for r in main if r["region"])
    return {k: v / sum(regions.values()) for k, v in regions.items()}


def casing_of(name):
    letters = [c for c in name if c.isalpha()]
    if len(letters) > 1 and all(c.isupper() for c in letters):
        return "upper"
    if letters and all(c.islower() for c in letters):
        return "lower"
    if re.search(r"[a-z][A-Z]", name) and not re.fullmatch(r"(?:[A-Z][a-z]+)+", name.replace(" ", "")):
        return "stylised"
    return "as_written"


def casing_table(rows):
    cased = [dict(r, casing=casing_of(r["name"])) for r in rows if r["shape"] in CASED_SHAPES]
    p = product_of_margins(cased, lambda r: r["shape"], CASED_SHAPES, lambda r: r["tier"], TIER_NAMES,
                           lambda r: r["casing"], CASINGS)
    out = [{"shape": s, "tier": t, "casing": c, "weight": w[c]} for (s, t), w in p.items() for c in CASINGS]
    write_all_tiers("casing.tsv", f"Casing by shape and tier (design 5.1): the product of the shape and tier margins "
                    f"of {len(cased)} hand-classified names; stylised is an internal capital (FaZe, paiN, VexX)",
                    ["shape", "tier", "casing", "weight"], out)


def digits_table(rows):
    names = [r["name"] for r in rows if r["shape"] == "alphanumeric"]
    digits = Counter(c for n in names for c in n if c.isdigit())
    letters = Counter(c.upper() for n in names for c in n if c.isalpha() and c.isascii())
    numbers = Counter(m for n in names for m in re.findall(r"\d{2,}", n))
    out = [{"kind": "digit", "value": d, "weight": digits[d] + 0.5} for d in "0123456789"]
    out += [{"kind": "letter", "value": c, "weight": letters[c] + 0.5} for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ"]
    out += [{"kind": "number", "value": n, "weight": c} for n, c in sorted(numbers.items())]
    write_all_tiers("digits.tsv", f"Digits, letters and numbers of the {len(names)} alphanumeric names of Valve's "
                    "standings (0.5 added to every digit and letter)", ["kind", "value", "weight"], out)


def regions_table(rows, region_shares):
    out = []
    for reg in REGIONS:
        rs = [r for r in rows if r["region"] == reg and r["shape"] in ("word", "local", "club", "joke")]
        local = [r for r in rs if r["language"] in LOCAL_LANGUAGES]
        out.append({"region": reg, "key": "weight", "value": region_shares[reg]})
        out.append({"region": reg, "key": "local_rate", "value": len(local) / len(rs)})
        langs = Counter(r["language"] for r in local)
        # 0.5 added to the languages the region has names in; one it has none in stays at 0.
        total = sum(n + 0.5 for n in langs.values())
        for lang in LOCAL_LANGUAGES:
            out.append({"region": reg, "key": lang, "value": (langs[lang] + 0.5) / total if langs[lang] else 0})
    write_all_tiers("regions.tsv", "Regions (design 3): each one's share of the standings' teams; local_rate, the share "
                    "of word, local, club and joke names in a local language; and that language's shares (0.5 added "
                    "to each language the region has names in)",
                    ["region", "key", "value"], out)


def countries_table():
    valve = {r["country"]: r for r in read_tsv(DERIVED / "region_map.tsv")}
    players = Counter()
    for r in read_tsv(DERIVED / "players.tsv"):
        players[PLAYER_COUNTRIES.get(r["country"], r["country"])] += int(r["players"])
    out = []
    for c in read_tsv(sibling("country-generator", "full", "countries.tsv")):
        code = c["cca2"]
        v = valve.get(code)
        if v is not None:
            region, evidence = v["region"] or "asia", "valve" if v["region"] else "valve_africa"
        else:
            region = {"Europe": "europe", "Americas": "americas"}.get(c["region"], "asia")
            region, evidence = region, "continent"
        best, share, main, top = "", 0.0, "", 0.0
        for part in c["language_shares"].split(";"):
            if ":" not in part:
                continue
            name, pct = part.rsplit(":", 1)
            lang = LANGUAGE_NAMES.get(name.strip())
            if lang and float(pct) > share:
                best, share = lang, float(pct)
            if float(pct) > top:
                main, top = lang or "", float(pct)
        if share < 20:
            best = ""
        out.append({"country": code, "region": region, "language": best, "club_language": main,
                     "players": players[code], "evidence": evidence})
    write_all_tiers("countries.tsv", "Countries (design 3): Valve's region (model/util/region.js; an African country "
                    "draws from Asia, the lowest-priority region, as an all-African roster would), else the continent; "
                    "the local language of 1.0 spoken by 20% or more, and club_language, the country's most spoken "
                    "language when it is one of them (country-generator's language shares); players, the distinct "
                    "players of the country in Valve's sample of match data (data/matchdata_sample_20230829.json), "
                    "the weight of its towns in club names",
                    ["country", "region", "language", "club_language", "players", "evidence"], out)
    return {r["country"] for r in out}


def places_table(countries):
    by_country = defaultdict(list)
    for tier in ("full",):
        for r in read_tsv(sibling("city-generator", tier, "cities.tsv")):
            name = r["name"]
            pop = int(r["population"] or 0)
            if pop < 15000 or len(name) > 14 or len(name.split()) > 2 or not re.fullmatch(r"[\w' .-]+", name):
                continue
            if any(not (c.isascii() or c.isalpha()) for c in name):
                continue
            by_country[r["country_code"]].append((pop, name))
    rows = {"lite": [], "full": []}
    for code in sorted(by_country):
        if code not in countries:
            continue
        seen, ranked = set(), []
        for pop, name in sorted(by_country[code], key=lambda x: (-x[0], x[1])):
            if name not in seen:
                seen.add(name)
                ranked.append((pop, name))
        for tier, n in PLACES.items():
            rows[tier] += [{"country": code, "place": name, "weight": round(math.sqrt(pop))} for pop, name in ranked[:n]]
    full_places = {r["place"] for r in rows["full"]}
    write_all_tiers("places.tsv", "Places for club names (design 5.3): city-generator's cities of 15,000 people or more "
                    "with a name of up to 14 characters and two words, the largest 25 per country (lite) or 150 (full), "
                    "weighted by the square root of the population", ["country", "place", "weight"], rows["full"],
                    rows["lite"])
    return full_places


def tag_rule(name, tag):
    strip = r"\b(team|esports?|e-sports?|gaming|clan|club|gg)\b"
    full = name.strip()
    short = re.sub(strip, "", full, flags=re.I).strip() or full
    t = tag.upper()
    letters = lambda s: re.sub(r"[^A-Z0-9]", "", s.upper())
    words = [w for w in re.split(r"[\s.\-]+", full) if w]
    if letters(short) == t or letters(full) == t:
        return "whole"
    small = ("in", "the", "of", "do", "da")
    if len(words) > 1 and "".join(w[0] for w in words if w.lower() not in small).upper() in (t, t[:-1]):
        return "initials"
    camel = re.findall(r"[A-Z0-9][a-z]*", re.sub(strip, "", full, flags=re.I).replace(" ", ""))
    if len(camel) > 1 and "".join(w[0] for w in camel).upper() in (t, t[:-1]):
        return "initials"
    s = letters(short)
    if s.startswith(t):
        return "prefix"
    if s and t[0] == s[0] and (re.sub(r"[AEIOU]", "", s[1:]).startswith(t[1:]) or (len(t) == 2 and t[1] in s[1:])):
        return "consonants"
    if len(words) > 1 and len(t) >= 3 and t.startswith(letters(words[0])[:2]):
        return "syllables"
    return "other"


def tags_table():
    majors = read_tsv(DERIVED / "majors.tsv")
    rules, lengths = Counter(), Counter()
    for r in majors:
        tag = r["codes"].split(",")[0]
        rules[tag_rule(r["name"], tag)] += 1
        lengths[len(tag)] += 1
    out = [{"kind": "rule", "value": k, "weight": rules[k]} for k in
           ("prefix", "initials", "whole", "consonants", "syllables") if rules[k]]
    out += [{"kind": "length", "value": str(k), "weight": lengths[k]} for k in sorted(lengths) if 2 <= k <= 5]
    block = sorted({fold_tag(r["tag"]) for r in read_tsv(CURATED / "tag_block.tsv")})
    out += [{"kind": "block", "value": t, "weight": 0} for t in block]
    write_all_tiers("tags.tsv", f"Tag rules and lengths (design 5.4): the {len(majors)} bracket codes of the Majors' "
                    f"Wikipedia pages, a proxy for the teams' own tags; {rules['other']} codes that follow no rule left out. "
                    f"block: {len(block)} tags never drawn (curated/tag_block.tsv)",
                    ["kind", "value", "weight"], out)


def copy_curated():
    words = [r for r in read_tsv(CURATED / "words.tsv") if float(r["weight"]) > 0]
    short = [dict(r, kind=r["kind"] + "_short") for r in words
             if r["language"] == "en" and r["kind"] in SHORT_COPIES and len(r["word"]) <= SHORT_COPIES[r["kind"]]]
    for r in words:
        if r["language"] == "en" and r["kind"] in SHORTENED_KINDS and len(r["word"]) > SHORT:
            r["weight"] = float(r["weight"]) * (SHORT / len(r["word"])) ** 3
    words += short
    write_all_tiers("words.tsv", "Word lists (design 5.3), curated: scripts/curated/words.tsv without the words set aside; "
                    f"English nouns, creatures, adjectives, groups and heritage words over {SHORT} characters weighted by "
                    f"({SHORT} / length)^3, as real names are short; noun_short, adjective_short and creature_short: the words "
                    f"of up to {SHORT_COPIES['noun']}, {SHORT_COPIES['adjective']} and {SHORT_COPIES['creature']} characters, "
                    "for compounds; symbol: the emblem symbol of symbols.tsv the word stands for, empty for none",
                    ["language", "kind", "scope", "word", "weight", "flags", "symbol"], words)
    write_all_tiers("symbols.tsv", "Curated: scripts/curated/symbols.tsv, the emblem symbols a word may stand for and "
                    "their families", ["symbol", "family"], read_tsv(CURATED / "symbols.tsv"))
    for name, cols in (("coined.tsv", ["language", "part", "text", "weight"]),
                       ("templates.tsv", ["shape", "language", "scope", "template", "full", "weight"]),
                       ("forms.tsv", ["form", "weight", "shapes"]),
                       ("divisions.tsv", ["division", "suffix", "tag_mark", "weight"])):
        write_all_tiers(name, f"Curated: scripts/curated/{name} (see its first line for the sources)", cols,
                        read_tsv(CURATED / name))
    return words


def club_names(places):
    """The folds of every name the club templates make of the places, short and full."""
    out = set()
    for t in read_tsv(CURATED / "templates.tsv"):
        if t["shape"] != "club":
            continue
        for text in (t["template"], t["full"]):
            if text and re.fullmatch(r"[^{}]*\{place\}[^{}]*", text):
                out |= {fold(text.replace("{place}", p)) for p in places}
    return out


def real_table(places):
    names = read_tsv(DERIVED / "real_names.tsv")
    # Clubs: only those the club templates can make, and only themselves, not one letter away.
    producible = club_names(places)
    clubs = {fold(r["name"]) for r in names if r["source"] in CLUB_SOURCES} & producible
    folded = {fold(r["name"]) for r in names if r["source"] not in CLUB_SOURCES} - {""}
    hashes = {("name", fnv1a64(f)) for f in folded | clubs}
    for f in folded:
        if len(f) >= NEAR_MIN:
            hashes |= {("deletion", fnv1a64(d)) for d in deletions(f)}
    tags = {fold_tag(c) for r in read_tsv(DERIVED / "majors.tsv") for c in r["codes"].split(",")}
    tags |= {fold_tag(r["name"]) for r in read_tsv(DERIVED / "corpus.tsv")
             if len(fold_tag(r["name"])) <= 4 and " " not in r["name"].strip()}
    hashes |= {("tag", fnv1a64(t)) for t in tags if 2 <= len(t) <= 5}
    out = [{"kind": k, "hash": f"{h:016x}"} for k, h in sorted(hashes)]
    sources = {r["source"] for r in names} - set(CLUB_SOURCES)
    write_all_tiers("real.tsv", f"Real names refused (design 6): fnv1a64 of {len(folded)} folded real team and "
                    f"brand names from {len(sources)} sources and their one-letter deletions "
                    f"from {NEAR_MIN} letters, of {len(clubs - folded)} more real clubs that the club templates make "
                    f"(Wikidata's sports clubs), and of {len(tags)} real tags; never the names", ["kind", "hash"], out)
    return len(folded), len(clubs - folded), len(out)


def main():
    rows = classified()
    region_shares = shapes_table(rows)
    casing_table(rows)
    digits_table(rows)
    regions_table(rows, region_shares)
    countries = countries_table()
    places = places_table(countries)
    tags_table()
    words = copy_curated()
    n_real, n_clubs, n_hashes = real_table(places)
    print(f"{len(words)} words, {len(countries)} countries, {n_real} real names and {n_clubs} clubs "
          f"in {n_hashes} hashes")


if __name__ == "__main__":
    main()
