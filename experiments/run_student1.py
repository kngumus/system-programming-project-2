#!/usr/bin/env python3

import csv
import os
import platform
import random
import re
import statistics
import subprocess
import tempfile
import time

from datetime import datetime
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
MINISHELL = ROOT / "minishell"

E1_DIR = ROOT / "experiments" / "E1_redirection"
E2_DIR = ROOT / "experiments" / "E2_traversal"

FILE_COUNTS = (100, 1000, 5000)
DEPTHS = (1, 10, 40)
DIRECTORY_COUNT = 41
FILE_SIZE = 1024
REPETITIONS = 5

ENV = dict(os.environ, LC_ALL="C")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def write_csv(path, rows):
    require(bool(rows), f"No results for {path}")

    with path.open("w", newline="", encoding="utf-8") as output:
        writer = csv.DictWriter(output, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def run_shell(command, cwd):
    start = time.perf_counter_ns()

    result = subprocess.run(
        [str(MINISHELL)],
        input=command + "\n",
        text=True,
        capture_output=True,
        cwd=cwd,
        env=ENV,
        timeout=60
    )

    elapsed_ms = (time.perf_counter_ns() - start) / 1_000_000

    return result, elapsed_ms


# =========================================================
# EXPERIMENTAL ENVIRONMENT
# =========================================================

def system_info():
    sections = [
        f"Recorded: {datetime.now().astimezone().isoformat()}",
        f"Platform: {platform.platform()}",
        f"Python: {platform.python_version()}",
        f"Logical CPUs: {os.cpu_count()}",
        f"Project directory: {ROOT}"
    ]

    commands = [
        ("Operating system", ["cat", "/etc/os-release"]),
        ("Kernel", ["uname", "-a"]),
        ("CPU information", ["lscpu"]),
        ("Memory", ["free", "-h"]),
        ("Filesystem", [
            "findmnt", "-T", str(ROOT),
            "-o", "SOURCE,FSTYPE,TARGET"
        ]),
        ("Compiler", ["gcc", "--version"]),
        ("Git revision", ["git", "rev-parse", "HEAD"]),
        ("Working tree status", ["git", "status", "--short"])
    ]

    for label, command in commands:
        result = subprocess.run(
            command,
            capture_output=True,
            text=True,
            env=ENV
        )

        sections.append(f"\n=== {label} ===")

        sections.append(
            result.stdout.strip() or
            result.stderr.strip()
        )

    path = ROOT / "experiments" / "environment.txt"

    path.write_text(
        "\n".join(sections) + "\n",
        encoding="utf-8"
    )


# =========================================================
# E1: REDIRECTION ORDER
# =========================================================

def experiment_e1(work):

    print("\n=== E1: REDIRECTION ORDER ===")

    base = "sh -c 'echo STDOUT; echo STDERR >&2'"

    cases = [
        (
            "baseline",
            "",
            "STDOUT\n",
            "STDERR\n",
            None
        ),
        (
            "stdout_only",
            " > out.txt",
            "",
            "STDERR\n",
            "STDOUT\n"
        ),
        (
            "stderr_only",
            " 2> out.txt",
            "STDOUT\n",
            "",
            "STDERR\n"
        ),
        (
            "stdout_then_dup",
            " > out.txt 2>&1",
            "",
            "",
            "STDOUT\nSTDERR\n"
        ),
        (
            "dup_then_stdout",
            " 2>&1 > out.txt",
            "STDERR\n",
            "",
            "STDOUT\n"
        )
    ]

    rows = []

    for name, suffix, expected_stdout, expected_stderr, expected_file in cases:

        for repetition in range(1, 4):

            case_dir = work / f"e1_{name}_{repetition}"
            case_dir.mkdir()

            command = base + suffix

            result, _ = run_shell(command, case_dir)

            output_file = case_dir / "out.txt"

            file_content = (
                output_file.read_text(encoding="utf-8")
                if output_file.exists()
                else None
            )

            passed = (
                result.returncode == 0
                and result.stdout == expected_stdout
                and result.stderr == expected_stderr
                and file_content == expected_file
            )

            rows.append({
                "scenario": name,
                "repetition": repetition,
                "command": command,
                "stdout_capture": result.stdout,
                "stderr_capture": result.stderr,
                "file_created": output_file.exists(),
                "file_content": (
                    file_content if file_content is not None else ""
                ),
                "exit_status": result.returncode,
                "result": "PASS" if passed else "FAIL"
            })

    write_csv(E1_DIR / "results.csv", rows)

    for row in rows:
        print(
            f"[{row['result']}] "
            f"{row['scenario']} "
            f"run {row['repetition']}"
        )

    passed_count = sum(
        row["result"] == "PASS" for row in rows
    )

    print(f"E1 verification: {passed_count}/{len(rows)} passed")

    require(
        passed_count == len(rows),
        "E1 output differs from expected results."
    )


# =========================================================
# E2: DIRECTORY TRAVERSAL
# =========================================================

def create_tree(root, file_count, depth):

    root.mkdir()

    directories = [root]

    current = root

    # Create a chain with the requested maximum depth.
    for index in range(1, depth + 1):

        current = current / f"d{index:02d}"

        current.mkdir()
        directories.append(current)

    # Keep total directory count identical across all trees.
    remaining = DIRECTORY_COUNT - len(directories)

    for index in range(remaining):

        directory = root / f"extra{index:02d}"

        directory.mkdir()
        directories.append(directory)

    require(
        len(directories) == DIRECTORY_COUNT,
        "Incorrect directory count."
    )

    # Distribute files evenly across all directories.
    for index in range(file_count):

        directory = directories[index % DIRECTORY_COUNT]

        path = directory / f"file{index:06d}.bin"

        # Create sparse files with identical logical sizes.
        with path.open("wb") as output:
            output.truncate(FILE_SIZE)


def parse_stats(output):

    patterns = {
        "logical_bytes": r"^Total logical size: (\d+) bytes",
        "regular_files": r"^Regular files: (\d+)$",
        "directories": r"^Directories: (\d+)$",
        "errors": r"^Errors: (\d+)$"
    }

    stats = {}

    for name, pattern in patterns.items():

        match = re.search(
            pattern,
            output,
            flags=re.MULTILINE
        )

        require(
            match is not None,
            f"Missing {name} in output:\n{output}"
        )

        stats[name] = int(match.group(1))

    return stats


def verify_traversal(result, file_count):

    stats = parse_stats(result.stdout)

    passed = (
        result.returncode == 0
        and result.stderr == ""
        and stats["logical_bytes"] == file_count * FILE_SIZE
        and stats["regular_files"] == file_count
        and stats["directories"] == DIRECTORY_COUNT
        and stats["errors"] == 0
    )

    return stats, passed


def experiment_e2(work):

    print("\n=== E2: DIRECTORY TRAVERSAL ===")

    configs = [
        (count, depth)
        for count in FILE_COUNTS
        for depth in DEPTHS
    ]

    datasets = {}

    print("Preparing controlled test datasets...")

    for count, depth in configs:

        tree = work / f"files_{count}_depth_{depth}"

        create_tree(tree, count, depth)

        datasets[(count, depth)] = tree

        print(
            f"Prepared: files={count}, "
            f"depth={depth}, "
            f"directories={DIRECTORY_COUNT}"
        )

    print("\nPerforming one warm-up per configuration...")

    for count, depth in configs:

        tree = datasets[(count, depth)]

        result, _ = run_shell(
            f'mydu -n "{tree}"',
            work
        )

        _, passed = verify_traversal(result, count)

        require(
            passed,
            f"Warm-up failed: files={count}, depth={depth}"
        )

    print("\nStarting measured runs...")

    rows = []

    rng = random.Random(301)

    for repetition in range(1, REPETITIONS + 1):

        # Interleave configurations in reproducible random order.
        run_order = configs.copy()
        rng.shuffle(run_order)

        for count, depth in run_order:

            tree = datasets[(count, depth)]

            result, elapsed = run_shell(
                f'mydu -n "{tree}"',
                work
            )

            stats, passed = verify_traversal(result, count)

            rows.append({
                "repetition": repetition,
                "file_count": count,
                "max_depth": depth,
                "elapsed_ms": round(elapsed, 6),
                "expected_bytes": count * FILE_SIZE,
                **stats,
                "exit_status": result.returncode,
                "result": "PASS" if passed else "FAIL"
            })

            print(
                f"[{'PASS' if passed else 'FAIL'}] "
                f"run={repetition} "
                f"files={count:5d} "
                f"depth={depth:2d} "
                f"time={elapsed:.3f} ms"
            )

    write_csv(E2_DIR / "raw_results.csv", rows)

    summary = []

    for count, depth in configs:

        group = [
            row for row in rows
            if row["file_count"] == count
            and row["max_depth"] == depth
        ]

        times = [row["elapsed_ms"] for row in group]

        summary.append({
            "file_count": count,
            "max_depth": depth,
            "directories": DIRECTORY_COUNT,
            "runs": len(times),
            "mean_ms": round(statistics.mean(times), 6),
            "median_ms": round(statistics.median(times), 6),
            "stddev_ms": round(statistics.stdev(times), 6),
            "min_ms": round(min(times), 6),
            "max_ms": round(max(times), 6),
            "logical_bytes": count * FILE_SIZE,
            "total_errors": sum(row["errors"] for row in group),
            "passed_runs": sum(
                row["result"] == "PASS" for row in group
            )
        })

    write_csv(E2_DIR / "summary.csv", summary)

    print("\n=== E2 SUMMARY ===")

    print(
        f"{'Files':>7} {'Depth':>6} "
        f"{'Mean(ms)':>12} {'StdDev(ms)':>12} "
        f"{'Errors':>7} {'Passed':>8}"
    )

    for row in summary:

        print(
            f"{row['file_count']:7d} "
            f"{row['max_depth']:6d} "
            f"{row['mean_ms']:12.3f} "
            f"{row['stddev_ms']:12.3f} "
            f"{row['total_errors']:7d} "
            f"{row['passed_runs']:4d}/{REPETITIONS}"
        )

    passed_count = sum(
        row["result"] == "PASS" for row in rows
    )

    print(f"\nE2 verification: {passed_count}/{len(rows)} passed")

    require(
        passed_count == len(rows),
        "E2 verification failed."
    )


def main():

    require(MINISHELL.is_file(), "Run make before experiments.")

    E1_DIR.mkdir(parents=True, exist_ok=True)
    E2_DIR.mkdir(parents=True, exist_ok=True)

    system_info()

    # Keep fixtures on the same filesystem as the project.
    # All generated test datasets are removed automatically.
    with tempfile.TemporaryDirectory(
        prefix=".student1_experiment_",
        dir=ROOT
    ) as directory:

        work = Path(directory)

        experiment_e1(work)
        experiment_e2(work)

    print("\n=== EXPERIMENTS COMPLETE ===")

    print("E1: experiments/E1_redirection/results.csv")
    print("E2: experiments/E2_traversal/raw_results.csv")
    print("E2: experiments/E2_traversal/summary.csv")
    print("Environment: experiments/environment.txt")


if __name__ == "__main__":
    main()
