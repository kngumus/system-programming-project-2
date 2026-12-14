import csv
import math
from statistics import mean
from pathlib import Path

import matplotlib
matplotlib.use("Agg")

import matplotlib.pyplot as plt

OUTPUT = Path(__file__).resolve().parent

with (OUTPUT / "summary.csv").open(newline="") as file:
    data = list(csv.DictReader(file))

with (OUTPUT / "raw_results.csv").open(newline="") as file:
    raw = list(csv.DictReader(file))

methods = [row["method"] for row in data]

if len(raw) != 30 or len(set(methods)) != 10:
    raise ValueError("Unexpected measurement count")

for row in data:
    trials = [
        r for r in raw
        if r["method"] == row["method"]
    ]

    if sorted(int(r["repetition"]) for r in trials) != [1, 2, 3]:
        raise ValueError("Missing or duplicate repetitions")

    if not all(
        r["verification"] == "PASS"
        and int(r["source_bytes"]) == 20 * 1024 * 1024
        for r in trials
    ):
        raise ValueError("Verification failed")

    for metric in ["real", "user", "system"]:
        actual = mean(
            float(r[f"{metric}_time_s"])
            for r in trials
        )

        expected = float(row[f"mean_{metric}_s"])

        if not math.isclose(actual, expected, rel_tol=1e-8):
            raise ValueError("Incorrect mean")

print("All 30 measurements and means verified.")

real = [float(r["mean_real_s"]) for r in data]
user = [float(r["mean_user_s"]) for r in data]
system = [float(r["mean_system_s"]) for r in data]

labels = [
    "A - 1 B",
    "B - 128 B",
    "B - 1 KiB",
    "B - 8 KiB",
    "B - 64 KiB",
    "C - Character",
    "D - 128 B",
    "D - 1 KiB",
    "D - 8 KiB",
    "D - 64 KiB"
]

colors = [
    "#B45309",
    "#176B87", "#176B87", "#176B87", "#176B87",
    "#8B5CF6",
    "#15803D", "#15803D", "#15803D", "#15803D"
]

plt.rcParams.update({
    "font.size": 10,
    "axes.titlesize": 14,
    "axes.labelsize": 11
})


def save_graph(fig, name):
    fig.tight_layout()

    for extension in ["png", "svg"]:
        fig.savefig(
            OUTPUT / f"{name}.{extension}",
            dpi=300,
            bbox_inches="tight"
        )

    plt.close(fig)


# Figure 1: Overall performance

fig, ax = plt.subplots(figsize=(9, 6))

ax.barh(labels, real, color=colors, height=0.65)

ax.set_xscale("log")
ax.set_xlim(0.004, 100)
ax.invert_yaxis()

for i, value in enumerate(real):
    ax.text(
        value * 1.08,
        i,
        f"{value:.5f}",
        va="center",
        fontsize=9
    )

ax.set_title(
    "Copy Performance Comparison — 20 MiB",
    fontweight="bold",
    pad=15
)

ax.set_xlabel("Mean Real Time (seconds, logarithmic scale)")
ax.grid(axis="x", linestyle="--", alpha=0.3)
ax.set_axisbelow(True)

ax.spines["top"].set_visible(False)
ax.spines["right"].set_visible(False)

save_graph(fig, "method_comparison")


# Figure 2: Buffer size effect

fig, ax = plt.subplots(figsize=(8, 5))

sizes = [128, 1024, 8192, 65536]
size_labels = ["128 B", "1 KiB", "8 KiB", "64 KiB"]

for prefix, label, color, marker in [
    ("B", "read() / write()", "#176B87", "o"),
    ("D", "fread() / fwrite()", "#D97706", "s")
]:
    rows = [
        next(r for r in data if r["method"] == f"{prefix}_{s}")
        for s in sizes
    ]

    averages = [
        float(r["mean_real_s"]) * 1000
        for r in rows
    ]

    trials = [
        [float(r[f"run_{i}_s"]) * 1000 for i in range(1, 4)]
        for r in rows
    ]

    lower = [
        avg - min(t)
        for avg, t in zip(averages, trials)
    ]

    upper = [
        max(t) - avg
        for avg, t in zip(averages, trials)
    ]

    ax.errorbar(
        sizes,
        averages,
        yerr=[lower, upper],
        marker=marker,
        linewidth=2.5,
        capsize=4,
        color=color,
        label=label
    )

ax.set_xscale("log", base=2)
ax.set_xticks(sizes, size_labels)

ax.set_title(
    "Effect of Buffer Size on Copy Performance",
    fontweight="bold",
    pad=15
)

ax.set_xlabel("Buffer Size")
ax.set_ylabel("Mean Real Time (ms)")
ax.set_ylim(bottom=0)

ax.legend()
ax.grid(True, linestyle="--", alpha=0.3)

ax.spines["top"].set_visible(False)
ax.spines["right"].set_visible(False)

save_graph(fig, "buffer_performance")


# Figure 3: User and system CPU time

fig, ax = plt.subplots(figsize=(10, 6))

positions = list(range(len(labels)))
width = 0.36

ax.barh(
    [p - width / 2 for p in positions],
    user,
    height=width,
    label="User Time",
    color="#176B87"
)

ax.barh(
    [p + width / 2 for p in positions],
    system,
    height=width,
    label="System Time",
    color="#D97706"
)

ax.set_yticks(positions, labels)
ax.invert_yaxis()
ax.set_xscale("log")

ax.set_title(
    "User and System CPU Time Comparison",
    fontweight="bold",
    pad=15
)

ax.set_xlabel("Mean CPU Time (seconds, logarithmic scale)")
ax.legend()
ax.grid(axis="x", linestyle="--", alpha=0.3)
ax.set_axisbelow(True)

ax.spines["top"].set_visible(False)
ax.spines["right"].set_visible(False)

save_graph(fig, "cpu_time_comparison")

print("All E4 graphs generated successfully.")