"""Run Valgrind Massif for all twelve combinations and build heap graphs."""
import argparse
import csv
import pathlib
import subprocess
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

parser = argparse.ArgumentParser()
parser.add_argument("executable", type=pathlib.Path)
parser.add_argument("--count", type=int, default=100000)
parser.add_argument("--rounds", type=int, default=5)
parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("results/massif"))
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)

def read_massif(path):
    snapshots = []
    data = {}
    for line in path.read_text().splitlines():
        if line.startswith("snapshot="):
            if "mem_heap_B" in data:
                snapshots.append(data)
            data = {}
        if "=" in line:
            key, value = line.split("=", 1)
            if key in {"time", "mem_heap_B", "mem_heap_extra_B", "mem_stacks_B"}:
                data[key] = int(value)
    if "mem_heap_B" in data:
        snapshots.append(data)
    return snapshots

with (args.output / "peaks.csv").open("w", newline="") as f:
    writer = csv.writer(f)
    writer.writerow(["container", "allocator", "peak_heap_kib"])
    for c in ["List", "Vector", "std::list", "std::vector"]:
        plt.figure(figsize=(9, 5))
        for a in ["std", "arena", "pool"]:
            name = c.replace("::", "_") + "_" + a
            path = args.output / (name + ".out")
            subprocess.run(
                ["valgrind", "--tool=massif", "--time-unit=B",
                 "--max-snapshots=200", "--peak-inaccuracy=0.0",
                 "--massif-out-file=" + str(path), str(args.executable.resolve()),
                 c, a, str(args.count), str(args.rounds)], check=True
            )
            with (args.output / (name + ".txt")).open("w") as log:
                subprocess.run(["ms_print", str(path)], stdout=log, check=True)
            data = read_massif(path)
            memory = [(s["mem_heap_B"] + s["mem_heap_extra_B"]) / 1024 for s in data]
            time = [s["time"] / 1024**2 for s in data]
            writer.writerow([c, a, f"{max(memory):.1f}"])
            plt.plot(time, memory, label=a)
        plt.title(c + " - Valgrind Massif")
        plt.xlabel("Massif time (MiB of allocation/free traffic)")
        plt.ylabel("Heap + allocator overhead (KiB)")
        plt.legend()
        plt.grid(alpha=0.3)
        plt.tight_layout()
        plt.savefig(args.output / (c.replace("::", "_") + ".png"), dpi=160)
        plt.close()
