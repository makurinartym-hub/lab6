"""Run each case in a separate process and save median timings and peak RSS."""
import argparse
import csv
import pathlib
import statistics
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("executable", type=pathlib.Path)
parser.add_argument("--count", type=int, default=100000)
parser.add_argument("--rounds", type=int, default=5)
parser.add_argument("--repeat", type=int, default=3)
parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("results/benchmark.csv"))
args = parser.parse_args()
args.output.parent.mkdir(parents=True, exist_ok=True)
with args.output.open("w", newline="") as file:
    writer = csv.writer(file)
    writer.writerow(["container", "allocator", "time_ms", "peak_rss_kib", "checksum"])
    for c in ["List", "Vector", "std::list", "std::vector"]:
        for a in ["std", "arena", "pool"]:
            rows = [
                subprocess.check_output(
                    [str(args.executable.resolve()), c, a, str(args.count), str(args.rounds)],
                    text=True
                ).strip().split(",")
                for _ in range(args.repeat)
            ]
            expected = args.rounds * args.count * (args.count - 1) // 2
            assert all(int(r[4]) == expected for r in rows)
            row = [c, a, f"{statistics.median(float(r[2]) for r in rows):.3f}",
                   max(int(r[3]) for r in rows), expected]
            writer.writerow(row)
            print(*row, sep=",")
