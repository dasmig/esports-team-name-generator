#!/usr/bin/env python3
"""Download the raw sources into raw_data/ (git-ignored). Existing files are kept, so delete a
file (or folder) to refresh it. `fetch_raw.py NAME...` fetches only the sources whose name
contains a NAME. Exits non-zero if anything could not be fetched.

Sources (design section 4):
- vrs: Valve's counter-strike_regional_standings, a sparse clone of its standings files and its
  region map (model/util/region.js).
- wikidata: every item of class "esports team" (Q61974339), with its English label (CC0).
- wikipedia_categories: the pages under English Wikipedia's "Category:Esports teams", three
  levels down (titles only).
- wikipedia_majors: the wikitext of the Counter-Strike Major pages (MAJORS below).

Every request names the project and the organisation in its User-Agent and Wikipedia's are
spaced half a second apart.
"""
import json
import subprocess
import sys
import time
import urllib.parse
import urllib.request

from esportsteamgen_data import RAW, USER_AGENT

VRS_URL = "https://github.com/ValveSoftware/counter-strike_regional_standings.git"
WIKIPEDIA = "https://en.wikipedia.org/w/api.php"
WIKIDATA = "https://query.wikidata.org/sparql"
MAJORS = (
    "Dreamhack Winter 2013", "EMS One Katowice 2014", "ESL One Cologne 2014", "DreamHack Winter 2014",
    "ESL One Katowice 2015", "ESL One Cologne 2015", "DreamHack Open Cluj-Napoca 2015",
    "MLG Major Championship: Columbus", "ESL One Cologne 2016", "ELEAGUE Major 2017",
    "PGL Major: Kraków 2017", "ELEAGUE Major: Boston 2018", "FACEIT Major: London 2018",
    "IEM Katowice Major 2019", "StarLadder Major: Berlin 2019", "PGL Major Stockholm 2021",
    "PGL Major Antwerp 2022", "IEM Rio Major 2022", "BLAST Paris Major 2023",
    "PGL Major Copenhagen 2024", "Perfect World Shanghai Major 2024", "BLAST Austin Major 2025",
    "StarLadder Budapest Major 2025", "PGL Major Singapore 2026", "IEM Cologne Major 2026",
    "Counter-Strike Major Championships",
)
WIKIDATA_QUERY = """SELECT ?t ?label WHERE {
  ?t wdt:P31/wdt:P279* wd:Q61974339 .
  ?t rdfs:label ?label . FILTER(LANG(?label) = "en")
}"""


def get(url, params=None, accept=None):
    if params:
        url += "?" + urllib.parse.urlencode(params)
    headers = {"User-Agent": USER_AGENT}
    if accept:
        headers["Accept"] = accept
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=120) as r:
        return r.read()


def wikipedia(params):
    time.sleep(0.5)
    return json.loads(get(WIKIPEDIA, dict(params, format="json", formatversion=2)))


def fetch_vrs():
    target = RAW / "vrs"
    if target.exists():
        return
    run = lambda *a: subprocess.run(["git", *a], check=True, capture_output=True)
    run("clone", "--depth", "1", "--filter=blob:none", "--sparse", VRS_URL, str(target))
    run("-C", str(target), "sparse-checkout", "set", "--no-cone", "/live/*/standings_*.md",
        "/invitation/*/standings_*.md", "/model/util/region.js")


def fetch_wikidata():
    target = RAW / "wikidata_teams.tsv"
    if target.exists():
        return
    target.write_bytes(get(WIKIDATA, {"query": WIKIDATA_QUERY}, "text/tab-separated-values"))


def fetch_wikipedia_categories():
    target = RAW / "wikipedia_categories.tsv"
    if target.exists():
        return
    seen, pages, queue = set(), {}, [("Category:Esports teams", 0)]
    while queue:
        cat, depth = queue.pop(0)
        if cat in seen:
            continue
        seen.add(cat)
        cont = {}
        while True:
            r = wikipedia(dict(action="query", list="categorymembers", cmtitle=cat, cmlimit=500,
                               cmtype="page|subcat", **cont))
            for m in r["query"]["categorymembers"]:
                if m["ns"] == 14 and depth < 3:
                    queue.append((m["title"], depth + 1))
                elif m["ns"] == 0:
                    pages.setdefault(m["title"], cat)
            if "continue" not in r:
                break
            cont = {"cmcontinue": r["continue"]["cmcontinue"]}
    with open(target, "w", encoding="utf-8", newline="\n") as f:
        f.write("title\tcategory\n")
        for title, cat in sorted(pages.items()):
            f.write(f"{title}\t{cat}\n")


def fetch_wikipedia_majors():
    folder = RAW / "wikipedia_majors"
    folder.mkdir(parents=True, exist_ok=True)
    wanted = [t for t in MAJORS if not (folder / (safe(t) + ".wiki")).exists()]
    for i in range(0, len(wanted), 20):
        r = wikipedia(dict(action="query", prop="revisions", rvprop="content", rvslots="main",
                           redirects=1, titles="|".join(wanted[i:i + 20])))
        back = {n["to"]: n["from"] for n in r["query"].get("redirects", [])}
        back.update({n["to"]: n["from"] for n in r["query"].get("normalized", [])})
        for page in r["query"]["pages"]:
            if "revisions" not in page:
                raise RuntimeError(f"no Wikipedia page {page['title']}")
            title = back.get(page["title"], page["title"])
            title = back.get(title, title)
            (folder / (safe(title) + ".wiki")).write_text(page["revisions"][0]["slots"]["main"]["content"],
                                                         encoding="utf-8")


def safe(title):
    return "".join(c if c.isalnum() else "_" for c in title)


SOURCES = {"vrs": fetch_vrs, "wikidata": fetch_wikidata,
           "wikipedia_categories": fetch_wikipedia_categories, "wikipedia_majors": fetch_wikipedia_majors}


def main():
    RAW.mkdir(exist_ok=True)
    wanted = sys.argv[1:]
    failed = []
    for name, fetch in SOURCES.items():
        if wanted and not any(w in name for w in wanted):
            continue
        try:
            fetch()
            print(f"ok    {name}")
        except Exception as e:  # noqa: BLE001 - report every source, then fail
            failed.append(name)
            print(f"FAIL  {name}: {e}")
    if failed:
        sys.exit(f"{len(failed)} source(s) failed: {', '.join(failed)}")


if __name__ == "__main__":
    main()
