#!/usr/bin/env python3
"""Reads raw_data/ into raw_data/derived/ (design section 8):

- corpus.tsv: every team name of Valve's standings files, with its regions, the dates it was
  ranked and its best global rank (the design's probe, Milestone 0);
- region_map.tsv: Valve's country to sub-region to region map, read from model/util/region.js;
- majors.tsv: the teams of the Majors' bracket templates, with their codes (`|name_ABC=`) and
  the organisation's page title;
- players.tsv: the distinct players of each country in Valve's sample of match data;
- real_names.tsv: every real name for the refuse list, with its source.

Fails if a corpus name is missing from curated/classified.tsv, so a refreshed clone cannot add
names without a hand reading.
"""
import json
import re
import sys
from collections import Counter

from esportsteamgen_data import CURATED, DERIVED, RAW, read_tsv, write_tsv

WIKI_PEOPLE = ("players", "personalities", "people", "streamers", "coaches", "commentators")


def corpus():
    names = {}
    for path in sorted((RAW / "vrs").glob("*/*/standings_*.md")):
        m = re.match(r"standings_(\w+?)_(\d{4}_\d{2}_\d{2})\.md", path.name)
        if not m:
            continue
        region, date = m.group(1), m.group(2)
        for line in path.read_text(encoding="utf-8").splitlines():
            cells = [c.strip() for c in line.split("|")]
            if len(cells) < 6 or not cells[1].isdigit():
                continue
            rank, name = int(cells[1]), cells[3]
            d = names.setdefault(name, {"regions": set(), "first": date, "last": date, "best": 9999, "n": 0})
            if region == "global":
                d["best"] = min(d["best"], rank)
            else:
                d["regions"].add(region)
            d["first"], d["last"] = min(d["first"], date), max(d["last"], date)
            d["n"] += 1
    rows = [{"name": k, "regions": ",".join(sorted(d["regions"])), "first": d["first"], "last": d["last"],
             "best_global": d["best"], "appearances": d["n"]}
            for k, d in sorted(names.items(), key=lambda kv: (kv[1]["best"], kv[0]))]
    write_tsv(DERIVED / "corpus.tsv", "Valve counter-strike_regional_standings, live/ and invitation/ standings files",
              ["name", "regions", "first", "last", "best_global", "appearances"], rows)
    return rows


def region_map():
    text = (RAW / "vrs" / "model" / "util" / "region.js").read_text(encoding="utf-8")
    pairs = re.findall(r"countrycode\s*:\s*'(\w\w)'\s*,\s*region\s*:\s*'(\w+)'", text)
    # getCountryRegion(): EU and MENA are Europe, NA and SA the Americas, AF none, the rest Asia.
    fold = {"EU": "europe", "MENA": "europe", "NA": "americas", "SA": "americas", "AF": ""}
    rows = [{"country": c.upper(), "subregion": r, "region": fold.get(r, "asia")} for c, r in sorted(pairs)]
    write_tsv(DERIVED / "region_map.tsv", "Valve counter-strike_regional_standings, model/util/region.js",
              ["country", "subregion", "region"], rows)
    return rows


def players():
    """The players' countries of Valve's sample of match data: how many distinct players each
    country has, the measure of which countries play (only the counts are kept)."""
    seen = {}
    for path in sorted((RAW / "vrs" / "data").glob("matchdata_sample_*.json")):
        for m in json.loads(path.read_text(encoding="utf-8"))["matches"]:
            for p in m["team1Players"] + m["team2Players"]:
                if p.get("countryIso"):
                    seen[p["playerId"]] = p["countryIso"].upper()
    counts = Counter(seen.values())
    rows = [{"country": c, "players": n} for c, n in sorted(counts.items())]
    write_tsv(DERIVED / "players.tsv", "Valve counter-strike_regional_standings, data/matchdata_sample_*.json: "
              "distinct players by country", ["country", "players"], rows)
    return rows


def wikidata_label(text):
    """A label of a Wikidata TSV result, without its quotes, language and a final "(...)"."""
    text = re.sub(r'^"(.*)"@[\w-]+$', r"\1", text)
    return re.sub(r"\s*\(.*?\)$", "", text)


def clean_link(text):
    text = re.sub(r"<ref[^>]*/>|<ref.*?</ref>|\{\{[Ee]fn.*", "", text, flags=re.S)
    m = re.search(r"\[\[([^\]|]+)(?:\|([^\]]+))?\]\]", text)
    if m:
        return (m.group(2) or m.group(1)).strip(), m.group(1).strip()
    return re.sub(r"'''|''|\{\{[^}]*\}\}|<[^>]+>", "", text).strip(), ""


def majors():
    found = {}
    for path in sorted((RAW / "wikipedia_majors").glob("*.wiki")):
        text = path.read_text(encoding="utf-8")
        for m in re.finditer(r"\|\s*name_([A-Za-z0-9]{2,5})\s*=\s*([^\n|]*(?:\|[^\n\]]*\]\])?)", text):
            name, page = clean_link(m.group(2))
            if not name or re.search(r"\d{4}$", name):
                continue
            d = found.setdefault(name, {"codes": {}, "page": page, "events": set()})
            d["codes"][m.group(1)] = d["codes"].get(m.group(1), 0) + 1
            d["events"].add(path.stem)
            d["page"] = d["page"] or page
    rows = [{"name": n, "page": re.sub(r"\s*\(.*?\)$", "", d["page"]),
             "codes": ",".join(c for c, _ in sorted(d["codes"].items(), key=lambda kv: (-kv[1], kv[0]))),
             "events": len(d["events"])} for n, d in sorted(found.items())]
    write_tsv(DERIVED / "majors.tsv", "English Wikipedia, the Counter-Strike Majors' bracket templates (|name_CODE=)",
              ["name", "page", "codes", "events"], rows)
    return rows


def real_names(corpus_rows, majors_rows):
    out = {}

    def add(name, source):
        name = name.strip()
        if name and not re.fullmatch(r"Q\d+", name):
            out.setdefault((name, source), None)

    for r in corpus_rows:
        add(r["name"], "vrs")
    for r in read_tsv(RAW / "wikidata_teams.tsv"):
        add(re.sub(r'^"|"@en$', "", r["?label"]), "wikidata")
    for r in read_tsv(RAW / "wikidata_clubs.tsv"):
        add(wikidata_label(r["?label"]), "wikidata_clubs")
    for r in read_tsv(RAW / "wikidata_gambling.tsv"):
        add(wikidata_label(r["?label"]), "wikidata_gambling")
    for r in read_tsv(RAW / "wikipedia_categories.tsv"):
        if not any(w in r["category"].lower() for w in WIKI_PEOPLE):
            add(re.sub(r"\s*\(.*?\)$", "", r["title"]), "wikipedia_categories")
    for r in majors_rows:
        add(r["name"], "wikipedia_majors")
        if r["page"]:
            add(r["page"], "wikipedia_majors")
    for r in read_tsv(CURATED / "real_extra.tsv"):
        add(r["name"], r["source"])
    rows = [{"name": n, "source": s} for n, s in sorted(out)]
    write_tsv(DERIVED / "real_names.tsv", "real team and sponsor names for the refuse list, by source",
              ["name", "source"], rows)
    return rows


def main():
    rows = corpus()
    classified = {r["name"] for r in read_tsv(CURATED / "classified.tsv")}
    new = [r["name"] for r in rows if r["name"] not in classified]
    region_map()
    m = majors()
    p = players()
    real = real_names(rows, m)
    print(f"{len(rows)} corpus names, {len(m)} Majors' teams, {len(p)} players' countries, {len(real)} real names")
    if new:
        sys.exit(f"{len(new)} corpus names not in curated/classified.tsv (read them by hand): {new[:20]}")


if __name__ == "__main__":
    main()
