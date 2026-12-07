#!/usr/bin/env python3
"""Runs esports-team-name-generator's data build in order, from raw_data/ to resources/ (design section 8).

    python build_data.py            the build, then check_team.py
    python build_data.py --twice    the build twice; fails unless the second run's derived
                                    files and tables are byte-identical to the first's

fetch_raw.py is not run: the downloads in raw_data/ are the build's fixed input.
"""
import hashlib
import subprocess
import sys

from esportsteamgen_data import DERIVED, RESOURCES, SCRIPTS

STEPS = ("read_sources.py", "prepare_tables.py", "check_team.py")


def run():
    for step in STEPS:
        print(f"== {step}", flush=True)
        result = subprocess.run([sys.executable, str(SCRIPTS / step)], cwd=SCRIPTS,
                                capture_output=True, text=True, encoding="utf-8")
        if result.returncode:
            sys.stdout.write(result.stdout[-4000:])
            sys.stderr.write(result.stderr[-4000:])
            sys.exit(f"{step} failed ({result.returncode})")
        for line in result.stdout.strip().splitlines()[-3:]:
            print(f"   {line[:200]}")


def digest():
    out = {}
    for root in (DERIVED, RESOURCES):
        for path in sorted(root.rglob("*")):
            if path.is_file():
                out[str(path.relative_to(root.parent))] = hashlib.sha256(path.read_bytes()).hexdigest()
    return out


def main():
    run()
    if "--twice" in sys.argv:
        first = digest()
        run()
        second = digest()
        changed = sorted(k for k in first.keys() | second.keys() if first.get(k) != second.get(k))
        if changed:
            sys.exit(f"the rebuild changed {len(changed)} file(s): {changed[:10]}")
        print(f"rebuild byte-identical ({len(first)} files)")


if __name__ == "__main__":
    main()
