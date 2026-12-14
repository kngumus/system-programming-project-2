import csv
import os
import re
import subprocess
import tempfile
from pathlib import Path
from statistics import mean

ROOT = Path(__file__).resolve().parents[2]
SHELL = ROOT / "minishell"
OUTPUT = Path(__file__).resolve().parent

FILE_COUNT = 100
FILE_SIZE = 1024
REPETITIONS = 3

LINK_COUNTS = [0, 25, 50, 100, 200]

EXPECTED_SIZE = FILE_COUNT * FILE_SIZE


def run_mydu(directory, tracking):
    command = "mydu" if tracking else "mydu -n"

    result = subprocess.run(
        [str(SHELL)],
        input=f'{command} "{directory}"\n',
        capture_output=True,
        text=True,
        check=True
    )

    match = re.search(
        r"Total logical size: (\d+) bytes",
        result.stdout
    )

    if not match:
        raise RuntimeError(result.stdout + result.stderr)

    if "Errors: 0" not in result.stdout:
        raise RuntimeError(result.stdout)

    return int(match.group(1))


def create_tree(directory, link_count):
    originals = directory / "originals"
    links = directory / "nested" / "links"

    originals.mkdir()
    links.mkdir(parents=True)

    for i in range(FILE_COUNT):
        file = originals / f"file_{i}.bin"
        file.write_bytes(b"X" * FILE_SIZE)

    for i in range(link_count):
        source = originals / f"file_{i % FILE_COUNT}.bin"
        target = links / f"link_{i}.bin"

        os.link(source, target)


def main():
    raw_results = []
    summary = []

    for link_count in LINK_COUNTS:

        with tempfile.TemporaryDirectory(dir=OUTPUT) as temp:

            directory = Path(temp)

            create_tree(directory, link_count)

            enabled_results = []
            disabled_results = []

            for repetition in range(1, REPETITIONS + 1):

                enabled = run_mydu(directory, True)
                disabled = run_mydu(directory, False)

                expected_disabled = (
                    FILE_COUNT + link_count
                ) * FILE_SIZE

                if enabled != EXPECTED_SIZE:
                    raise RuntimeError("Incorrect tracked size")

                if disabled != expected_disabled:
                    raise RuntimeError("Incorrect untracked size")

                enabled_results.append(enabled)
                disabled_results.append(disabled)

                deviation = (
                    (disabled - EXPECTED_SIZE)
                    / EXPECTED_SIZE
                ) * 100

                raw_results.append([
                    link_count,
                    repetition,
                    EXPECTED_SIZE,
                    enabled,
                    disabled,
                    deviation
                ])

            enabled_mean = mean(enabled_results)
            disabled_mean = mean(disabled_results)

            deviation_mean = (
                (disabled_mean - EXPECTED_SIZE)
                / EXPECTED_SIZE
            ) * 100

            summary.append([
                link_count,
                EXPECTED_SIZE,
                enabled_mean,
                disabled_mean,
                deviation_mean
            ])

            print(
                f"Links: {link_count:3d} | "
                f"Enabled: {enabled_mean:.0f} B | "
                f"Disabled: {disabled_mean:.0f} B | "
                f"Deviation: {deviation_mean:.2f}%"
            )

    with open(
        OUTPUT / "raw_results.csv",
        "w",
        newline=""
    ) as file:

        writer = csv.writer(file)

        writer.writerow([
            "hard_links",
            "repetition",
            "expected_bytes",
            "tracking_enabled",
            "tracking_disabled",
            "deviation_percent"
        ])

        writer.writerows(raw_results)

    with open(
        OUTPUT / "summary.csv",
        "w",
        newline=""
    ) as file:

        writer = csv.writer(file)

        writer.writerow([
            "hard_links",
            "expected_bytes",
            "enabled_mean",
            "disabled_mean",
            "deviation_percent"
        ])

        writer.writerows(summary)

    print("\nE3 experiment completed successfully.")
    print("30 executions verified.")
    print("Results saved to CSV files.")


if __name__ == "__main__":
    main()