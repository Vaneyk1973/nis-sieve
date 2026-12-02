import argparse
import csv
from pathlib import Path
import re
import subprocess
import tempfile

from check_large_traces import REQUESTS, TRACES, sha256

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "data"
REFERENCE = ROOT / "nis/checkpoints/01-results/large-traces"
CLASSES = {"lru": "LruCache", "sieve": "SieveCache", "arc": "ArcCache"}


def reference_misses(name, policy):
    misses = {}
    for line in (REFERENCE / name / "reference.txt").read_text().splitlines():
        found = re.fullmatch(rf"{policy} (\d+) EXACT requests=(\d+) misses=(\d+)", line)
        if found:
            capacity, requests, count = map(int, found.groups())
            if requests != REQUESTS:
                raise SystemExit(f"{name}: reference has {requests} requests")
            misses[capacity] = count
    if len(misses) != 6:
        raise SystemExit(f"{name}: expected 6 reference capacities for {policy}")
    return misses


def main():
    parser = argparse.ArgumentParser(description="Compare a cache from src/ with saved cachesim runs")
    parser.add_argument("--policy", choices=tuple(CLASSES), default="arc")
    args = parser.parse_args()
    policy = args.policy
    output = ROOT / "nis/checkpoints/02-results" / f"{policy}-large"
    output.mkdir(parents=True, exist_ok=True)
    summary = output / "results.csv"
    summary.unlink(missing_ok=True)

    rows = []
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "replay-trace"
        subprocess.run(["g++", "-std=c++26", "-O2", "-Wall", "-Wextra", "-Wpedantic",
                        "-I", ROOT / "src", f'-DCACHE_HEADER="{policy}.hpp"',
                        f"-DCACHE_CLASS={CLASSES[policy]}", ROOT / "tests/replay_trace.cpp",
                        "-o", binary], check=True)
        for name, _, checksum in TRACES:
            trace = DATA / f"{name}-10m.bin"
            if not trace.exists() or sha256(trace) != checksum:
                raise SystemExit(f"{trace} is missing or has a wrong SHA-256, run check_large_traces.py")
            expected = reference_misses(name, policy)
            result = subprocess.run([binary, trace, *map(str, expected)], text=True,
                                    stdout=subprocess.PIPE, check=True)
            got = list(csv.DictReader(result.stdout.splitlines()))
            if sorted(int(row["capacity"]) for row in got) != sorted(expected):
                raise SystemExit(f"{name}: expected one row per capacity {sorted(expected)}, "
                                 f"got {[row['capacity'] for row in got]}")
            for row in got:
                capacity = int(row["capacity"])
                misses = int(row["misses"])
                if int(row["requests"]) != REQUESTS or misses != expected[capacity]:
                    raise SystemExit(f"{name} C={capacity}: expected {expected[capacity]} misses, "
                                     f"got {misses} of {row['requests']}")
                stored = int(row["list_inserts"]) - int(row["list_removes"])
                if int(row["evictions"]) != max(0, misses - capacity) or not 0 < stored <= 2 * capacity:
                    raise SystemExit(f"{name} C={capacity}: counters are inconsistent: {row}")
                rows.append({"trace": name, "policy": policy, **row,
                             "reference_misses": expected[capacity]})
                print(f"{name} C={capacity}: {misses} misses, matches reference", flush=True)

    with summary.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    print(f"PASS {policy}: {len(rows)} exact comparisons on 10M-request prefixes; "
          f"results in {output.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
