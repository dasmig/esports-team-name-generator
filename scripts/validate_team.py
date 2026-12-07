#!/usr/bin/env python3
"""Compare the generator's draws with the corpus (design section 11; doc/data.md, "How well it
matches").

Builds scripts/sample_team.cpp, draws --count teams for each region and tier from a tier of the
data, and compares, by tier and by region (the cells weighted by the corpus's counts), the shares
of the 761 hand-classified names of Valve's standings (scripts/curated/classified.tsv):
- the shapes;
- words per short name (one, two, three or more);
- length (up to 4 characters, 5 to 8, 9 to 12, 13 or more);
- all capitals, all lower case, and a digit.
A share fails when it misses by more than 3 points and by more than three standard errors of the
corpus's share: the groups are small (71 elite names) and there are about 120 comparisons, so at two
standard errors about six would fail by chance alone with a perfect model. The real-name check is the library's own test
(tests/tests.cpp); the names are read by hand (Milestone 5).

Usage, from the library root:
    python scripts/validate_team.py [--tier lite] [--count 100000] [--cxx clang++]
Exits 1 when a check fails.
"""
import argparse
import math
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
from esportsteamgen_data import CURATED, REGIONS, RESOURCES, SHAPES, TIERS_OF_TEAMS, read_tsv  # noqa: E402

TIER_NAMES = [t for t, _, _ in TIERS_OF_TEAMS]
TOLERANCE = 0.03
STANDARD_ERRORS = 3


def features(name):
    words = len(name.split())
    letters = [c for c in name if c.isalpha()]
    n = len(name)
    return {
        "words_1": words == 1, "words_2": words == 2, "words_3+": words >= 3,
        "length_<=4": n <= 4, "length_5-8": 5 <= n <= 8, "length_9-12": 9 <= n <= 12, "length_13+": n >= 13,
        "upper": len(letters) > 1 and all(c.isupper() for c in letters),
        "lower": bool(letters) and all(c.islower() for c in letters),
        "digit": bool(re.search(r"\d", name)),
    }


def shares(rows):
    """Shares of every shape and feature among rows of (shape, name)."""
    out = Counter()
    for shape, name in rows:
        out["shape_" + shape] += 1
        for k, v in features(name).items():
            out[k] += v
    n = len(rows)
    keys = ["shape_" + s for s in SHAPES] + list(features("x"))
    return {k: out[k] / n for k in keys}, n


def build_and_sample(tier, count, cxx):
    exe = ROOT / "build" / ("sample_team.exe" if sys.platform == "win32" else "sample_team")
    exe.parent.mkdir(exist_ok=True)
    subprocess.run([cxx, "-std=c++23", "-O2", "-DNDEBUG", "-I", str(ROOT), "-o", str(exe),
                    str(ROOT / "scripts" / "sample_team.cpp")], check=True)
    out = ROOT / "build" / f"sample_team_{tier}.tsv"
    subprocess.run([str(exe), str(RESOURCES / tier), str(count), str(out)], check=True)
    return read_tsv(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tier", default="lite")
    ap.add_argument("--count", type=int, default=100000)
    ap.add_argument("--cxx", default="clang++")
    args = ap.parse_args()

    corpus = []
    for r in read_tsv(CURATED / "classified.tsv"):
        regions = r["regions"].split(",") if r["regions"] else []
        if r["shape"] in SHAPES and len(regions) == 1:
            corpus.append((regions[0], r["tier"], r["shape"], r["name"]))
    cell_n = Counter((reg, t) for reg, t, _, _ in corpus)

    drawn = defaultdict(list)
    for r in build_and_sample(args.tier, args.count, args.cxx):
        drawn[(r["region"], r["tier"])].append((r["shape"], r["short_name"]))
    cell_share = {k: shares(v)[0] for k, v in drawn.items()}

    failed = []
    for label, groups in (("tier", [(t, [(reg, t) for reg in REGIONS]) for t in TIER_NAMES]),
                          ("region", [(reg, [(reg, t) for t in TIER_NAMES]) for reg in REGIONS])):
        for group, cells in groups:
            want, n = shares([(s, name) for reg, t, s, name in corpus if (reg, t) in cells])
            total = sum(cell_n[c] for c in cells)
            got = {k: sum(cell_n[c] * cell_share[c][k] for c in cells) / total for k in want}
            bad, gaps = [], []
            for k in want:
                se = math.sqrt(max(want[k] * (1 - want[k]), 1e-9) / n)
                gap = got[k] - want[k]
                gaps.append((abs(gap), k, got[k], want[k]))
                if abs(gap) > TOLERANCE and abs(gap) > STANDARD_ERRORS * se:
                    bad.append(k)
            gaps.sort(reverse=True)
            worst = ", ".join(f"{k} {g:.3f}/{w:.3f}" for _, k, g, w in gaps[:4])
            print(f"{'ok  ' if not bad else 'FAIL'} {label} {group} (corpus {n}): largest gaps {worst}"
                  + (f"; beyond tolerance: {', '.join(bad)}" if bad else ""))
            if bad:
                failed.append(f"{label} {group}")
    if failed:
        sys.exit(f"validate_team: {len(failed)} group(s) beyond tolerance: {', '.join(failed)}")
    print("validate_team: every group within tolerance")


if __name__ == "__main__":
    main()
