import argparse
import csv
import re
from pathlib import Path
import shlex
import struct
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


def check(simulator, name, capacity, policy, expected_misses, output, cwd, cachesim):
    trace = DATA / f"{name}.txt"
    actual = run([simulator, "text", policy, trace, str(capacity)],
                 output / f"{name}-requests.csv", cwd)
    rows = list(csv.DictReader(actual.splitlines()))
    ids = trace.read_text().split()
    requests = len(ids)
    hits = sum(int(row["hit"]) for row in rows)
    misses = len(rows) - hits
    if (len(rows), misses) != (requests, expected_misses):
        raise SystemExit(f"{name}.txt C={capacity}: expected {expected_misses}/{requests}, "
                         f"got {misses}/{len(rows)}")
    if name == "basic":
        basic_operations(rows, policy)

    totals = {"capacity": capacity, "requests": requests, "hits": hits, "misses": misses}
    counters = {key: sum(int(row[key]) for row in rows) for key in COUNTERS}
    result = {"trace": name, "policy": policy, **totals}
    if cachesim is None:
        # Exercise the binary driver without downloading a trace.
        binary_trace = cwd / f"{name}.bin"
        binary_trace.write_bytes(b"".join(struct.pack("<IQ12x", 0, int(id)) for id in ids))
        actual = run([simulator, "binary", policy, binary_trace, str(capacity)],
                     output / f"{name}-binary.csv", cwd)
        expected = {key: str(value) for key, value in (totals | counters).items()}
        aggregate = list(csv.DictReader(actual.splitlines()))
        if aggregate != [expected]:
            raise SystemExit(f"{name}.bin C={capacity}: expected {expected}, got {aggregate}")
    else:
        reference = run([cachesim, trace, "txt", policy, str(capacity), "--ignore-obj-size", "1",
                         "--num-thread", "1"], output / f"{name}-reference.log", cwd)
        exact = re.findall(r"^EXACT requests=(\d+) misses=(\d+)$", reference, re.MULTILINE)
        if exact != [(str(requests), str(misses))]:
            raise SystemExit(f"{name}.txt C={capacity}: simulator got {misses}/{requests}, "
                             f"reference counters {exact}")
        result["reference_misses"] = int(exact[0][1])
    return result | counters


def main():
    parser = argparse.ArgumentParser(description="Replay the two short KT2 cache checks")
    parser.add_argument("--policy", choices=("lru", "sieve", "arc"), default="lru")
    parser.add_argument("--simulator", type=Path, required=True)
    parser.add_argument("--cachesim", type=Path, help="also compare with cachesim's EXACT counters")
    parser.add_argument("--output", type=Path, help="directory for logs and the summary CSV")
    args = parser.parse_args()
    policy = args.policy
    simulator = args.simulator.resolve()
    cachesim = args.cachesim.resolve() if args.cachesim else None

    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        output = (args.output or work).resolve()
        output.mkdir(parents=True, exist_ok=True)
        summary = output / "summary.csv"
        summary.unlink(missing_ok=True)

        rows = [
            check(simulator, "basic", 2, policy, 4, output, work, cachesim),
            check(simulator, "order", 3, policy, {"lru": 4, "sieve": 5, "arc": 4}[policy],
                  output, work, cachesim),
        ]
        with summary.open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
        print(summary.read_text(), end="")
        if cachesim is None:
            print(f"PASS {policy}: fixture counts and matching text/binary totals")
        else:
            print(f"PASS {policy}: exact reference agreement and basic.txt operation counts; logs in {output}")


if __name__ == "__main__":
    main()
