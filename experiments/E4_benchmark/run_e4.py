import csv
import filecmp
import os
import random
import resource
import subprocess
import tempfile
import time

from pathlib import Path
from statistics import mean

ROOT = Path(__file__).resolve().parents[2]
OUTPUT = Path(__file__).resolve().parent
SHELL = ROOT / "minishell"

FILE_SIZE = 20 * 1024 * 1024
REPETITIONS = 3

METHODS = [
    "A",
    "B_128",
    "B_1024",
    "B_8192",
    "B_65536",
    "C",
    "D_128",
    "D_1024",
    "D_8192",
    "D_65536"
]


def run_benchmark(source, prefix, method):

    target = Path(f"{prefix}_{method}.bin")

    command = (
        f'mycat_bench "{source}" "{prefix}" {method}\n'
    )

    if target.exists():
        target.unlink()

    before = resource.getrusage(resource.RUSAGE_CHILDREN)

    start = time.perf_counter()

    result = subprocess.run(
        [str(SHELL)],
        input=command,
        capture_output=True,
        text=True
    )

    real_time = time.perf_counter() - start

    after = resource.getrusage(resource.RUSAGE_CHILDREN)

    user_time = after.ru_utime - before.ru_utime
    system_time = after.ru_stime - before.ru_stime

    if result.returncode != 0:
        raise RuntimeError(
            f"{method} failed: {result.stderr}"
        )

    if not target.is_file():
        raise RuntimeError(f"{method}: missing output")

    if source.stat().st_size != target.stat().st_size:
        raise RuntimeError(f"{method}: size mismatch")

    filecmp.clear_cache()

    if not filecmp.cmp(source, target, shallow=False):
        raise RuntimeError(f"{method}: content mismatch")

    return real_time, user_time, system_time


def main():

    results = {method: [] for method in METHODS}

    raw_results = []

    rng = random.Random(2026)

    with tempfile.TemporaryDirectory(dir=OUTPUT) as temp:

        directory = Path(temp)

        source = directory / "source.bin"
        prefix = directory / "output"

        print("Creating 20 MiB source file...")

        with source.open("wb") as file:
            for _ in range(20):
                file.write(os.urandom(1024 * 1024))

        if source.stat().st_size != FILE_SIZE:
            raise RuntimeError("Incorrect source size")

        print("Source file created successfully.")

        for repetition in range(1, REPETITIONS + 1):

            print(f"\n=== REPETITION {repetition} ===")

            order = METHODS.copy()
            rng.shuffle(order)

            for method in order:

                print(f"Running {method}...", flush=True)

                real, user, system = run_benchmark(
                    source, prefix, method
                )

                results[method].append(
                    (real, user, system)
                )

                raw_results.append([
                    method,
                    repetition,
                    FILE_SIZE,
                    real,
                    user,
                    system,
                    "PASS"
                ])

                print(
                    f"[PASS] {method:8s} | "
                    f"Real: {real:.6f}s | "
                    f"User: {user:.6f}s | "
                    f"System: {system:.6f}s",
                    flush=True
                )

    with (OUTPUT / "raw_results.csv").open(
        "w", newline=""
    ) as file:

        writer = csv.writer(file)

        writer.writerow([
            "method",
            "repetition",
            "source_bytes",
            "real_time_s",
            "user_time_s",
            "system_time_s",
            "verification"
        ])

        writer.writerows(raw_results)

    with (OUTPUT / "summary.csv").open(
        "w", newline=""
    ) as file:

        writer = csv.writer(file)

        writer.writerow([
            "method",
            "run_1_s",
            "run_2_s",
            "run_3_s",
            "mean_real_s",
            "mean_user_s",
            "mean_system_s"
        ])

        print("\n=== FINAL RESULTS ===")

        for method in METHODS:

            values = results[method]

            real_times = [row[0] for row in values]
            user_times = [row[1] for row in values]
            system_times = [row[2] for row in values]

            writer.writerow([
                method,
                *real_times,
                mean(real_times),
                mean(user_times),
                mean(system_times)
            ])

            print(
                f"{method:8s} | "
                f"Real: {mean(real_times):.6f}s | "
                f"User: {mean(user_times):.6f}s | "
                f"System: {mean(system_times):.6f}s"
            )

    print("\nE4 experiment completed successfully.")
    print("30 measurements verified.")
    print("CSV files saved.")


if __name__ == "__main__":
    main()