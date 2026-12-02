import argparse
import csv
import re
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "tests/data"
COUNTERS = ("list_inserts", "list_removes", "scanned", "metadata_writes", "evictions")
EVICTIONS = {
    "lru": {4: "2", 6: "3"},
    "sieve": {4: "2", 6: "3"},
    "arc": {4: "2", 6: "1"},
}


def run(command, log, cwd):
    result = subprocess.run(command, cwd=cwd, text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT)
    log.write_text(result.stdout)
    if result.returncode:
        raise SystemExit(f"{shlex.join(map(str, command))} exited {result.returncode}\n{result.stdout}")
    return result.stdout


def basic_operations(rows, policy):
    with (DATA / "basic-operations.csv").open() as stream:
        expected = list(csv.DictReader(stream))
    for row, fixture in zip(rows, expected, strict=True):
        request = int(fixture["request"])
        victim = EVICTIONS[policy].get(request, "")
        want = {
            "request": str(request),
            "object": fixture["object"],
            "hit": fixture[f"{policy}_hit"],
            "evicted": victim,
            "list_inserts": fixture[f"{policy}_list_insert"],
            "list_removes": fixture[f"{policy}_list_remove"],
            "scanned": fixture.get(f"{policy}_scan", "0"),
            "metadata_writes": (fixture.get(f"{policy}_bit_write")
                                or fixture.get(f"{policy}_target_write", "0")),
            "evictions": str(int(bool(victim))),
        }
        if row != want:
            raise SystemExit(f"basic.txt request {request}: expected {want}, got {row}")


def check(binary, name, capacity, policy, expected_misses, output, cwd):
    trace = DATA / f"{name}.txt"
    actual = run([binary, trace, str(capacity)], output / f"{name}-requests.csv", cwd)
    reference = run(["cachesim", trace, "txt", policy, str(capacity), "--ignore-obj-size", "1",
                     "--num-thread", "1"], output / f"{name}-reference.log", cwd)
    exact = re.findall(r"^EXACT requests=(\d+) misses=(\d+)$", reference, re.MULTILINE)
    rows = list(csv.DictReader(actual.splitlines()))
    requests = len(trace.read_text().split())
    hits = sum(int(row["hit"]) for row in rows)
    misses = len(rows) - hits
    if (len(rows), misses) != (requests, expected_misses) or exact != [(str(requests), str(misses))]:
        raise SystemExit(f"{name}.txt C={capacity}: expected {expected_misses}/{requests}, "
                         f"got {misses}/{len(rows)}, reference counters {exact}")
    if name == "basic":
        basic_operations(rows, policy)
    return {
        "trace": name, "policy": policy, "capacity": capacity, "requests": requests,
        "hits": hits, "misses": misses, "reference_misses": int(exact[0][1]),
        **{key: sum(int(row[key]) for row in rows) for key in COUNTERS},
    }


def main():
    parser = argparse.ArgumentParser(description="Replay the two short KT2 cache checks in Docker")
    parser.add_argument("--policy", choices=("lru", "sieve", "arc"), default="lru")
    parser.add_argument("--cache-class", help="C++ type from src/<policy>.hpp, constructed with capacity")
    parser.add_argument("--output", type=Path, help="directory for logs and the summary CSV")
    args = parser.parse_args()
    policy = args.policy
    cache_class = args.cache_class or {
        "lru": "LruCache", "sieve": "SieveCache", "arc": "ArcCache"}[policy]
    output = (args.output or ROOT / "nis/checkpoints/02-results" / policy).resolve()
    output.mkdir(parents=True, exist_ok=True)
    summary = output / "summary.csv"
    summary.unlink(missing_ok=True)

    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "replay-kt2"
        run(["g++", "-std=c++26", "-O1", "-g", "-Wall", "-Wextra", "-Wpedantic",
             "-fsanitize=address,undefined", "-no-pie", "-I", ROOT / "src",
             f'-DCACHE_HEADER="{policy}.hpp"', f"-DCACHE_CLASS={cache_class}",
             ROOT / "tests/replay_kt2.cpp", "-o", binary], output / "compile.log", directory)
        rows = [
            check(binary, "basic", 2, policy, 4, output, directory),
            check(binary, "order", 3, policy, {"lru": 4, "sieve": 5, "arc": 4}[policy], output, directory),
        ]
    with summary.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    print(summary.read_text(), end="")
    print(f"PASS {policy}: exact reference agreement and basic.txt operation counts; logs in {output}")


if __name__ == "__main__":
    main()
