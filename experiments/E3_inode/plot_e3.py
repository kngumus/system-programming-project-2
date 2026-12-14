import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")

import matplotlib.pyplot as plt

OUTPUT = Path(__file__).resolve().parent

with open(OUTPUT / "summary.csv", newline="") as file:
    data = list(csv.DictReader(file))

links = [int(row["hard_links"]) for row in data]

enabled = [
    float(row["enabled_mean"]) / 1024
    for row in data
]

disabled = [
    float(row["disabled_mean"]) / 1024
    for row in data
]

deviation = [
    float(row["deviation_percent"])
    for row in data
]

plt.rcParams.update({
    "font.size": 11,
    "axes.titlesize": 14,
    "axes.labelsize": 11,
    "figure.dpi": 150
})


# Figure 1: Logical size comparison

fig, ax = plt.subplots(figsize=(8, 5))

ax.plot(
    links,
    enabled,
    marker="o",
    linewidth=2.5,
    color="#176B87",
    label="Tracking Enabled"
)

ax.plot(
    links,
    disabled,
    marker="s",
    linewidth=2.5,
    color="#D97706",
    label="Tracking Disabled"
)

ax.set_title(
    "Effect of Inode Tracking on Logical File Size",
    fontweight="bold",
    pad=15
)

ax.set_xlabel("Number of Additional Hard Links")
ax.set_ylabel("Total Logical Size (KiB)")

ax.set_xticks(links)
ax.set_ylim(0, 340)

ax.grid(True, linestyle="--", alpha=0.3)
ax.legend(loc="upper left")

ax.spines["top"].set_visible(False)
ax.spines["right"].set_visible(False)

fig.tight_layout()

fig.savefig(
    OUTPUT / "inode_comparison.png",
    dpi=300,
    bbox_inches="tight"
)

fig.savefig(
    OUTPUT / "inode_comparison.svg",
    bbox_inches="tight"
)

plt.close(fig)


# Figure 2: Percentage deviation

fig, ax = plt.subplots(figsize=(8, 5))

bars = ax.bar(
    [str(x) for x in links],
    deviation,
    color="#176B87",
    width=0.6
)

for bar, value in zip(bars, deviation):
    ax.text(
        bar.get_x() + bar.get_width() / 2,
        value + 4,
        f"{value:.0f}%",
        ha="center",
        fontweight="bold"
    )

ax.set_title(
    "Size Overestimation Without Inode Tracking",
    fontweight="bold",
    pad=15
)

ax.set_xlabel("Number of Additional Hard Links")
ax.set_ylabel("Deviation (%)")

ax.set_ylim(0, 230)
ax.grid(axis="y", linestyle="--", alpha=0.3)
ax.set_axisbelow(True)

ax.spines["top"].set_visible(False)
ax.spines["right"].set_visible(False)

fig.tight_layout()

fig.savefig(
    OUTPUT / "inode_deviation.png",
    dpi=300,
    bbox_inches="tight"
)

fig.savefig(
    OUTPUT / "inode_deviation.svg",
    bbox_inches="tight"
)

plt.close(fig)

print("E3 graphs generated successfully.")