#!/usr/bin/env python3
"""Generate E2 report figures from the recorded summary CSV (requires matplotlib)."""
import csv
from pathlib import Path
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

folder = Path(__file__).resolve().parent / 'E2_traversal'
with (folder / 'summary.csv').open(newline='', encoding='utf-8') as f:
    rows = {(int(r['file_count']), int(r['max_depth'])): r for r in csv.DictReader(f)}
counts = [100, 1000, 5000]
depths = [1, 10, 40]
assert set(rows) == {(n, d) for n in counts for d in depths}

def values(keys, field):
    return [float(rows[k][field]) for k in keys]

def finish(fig, ax, name):
    ax.set_ylabel('Mean elapsed time (ms)')
    ax.set_ylim(bottom=0)
    ax.grid(axis='y', alpha=.25)
    ax.spines[['top', 'right']].set_visible(False)
    ax.legend(frameon=False, loc='upper left')
    fig.text(.5, .015, 'Five measured runs per configuration; error bars show ±1 sample SD.', ha='center', fontsize=9)
    fig.tight_layout(rect=(0, .05, 1, 1))
    for suffix in ('png', 'svg'):
        fig.savefig(folder / f'{name}.{suffix}', dpi=220, bbox_inches='tight')
    plt.close(fig)

fig, ax = plt.subplots(figsize=(7.4, 4.5))
for depth in depths:
    keys = [(n, depth) for n in counts]
    ax.errorbar(counts, values(keys, 'mean_ms'), yerr=values(keys, 'stddev_ms'), marker='o', capsize=4, label=f'Depth {depth}')
ax.set_xlabel('Number of regular files')
ax.set_xticks(counts, [f'{n:,}' for n in counts])
ax.set_title('E2: File count and traversal command time', loc='left', fontweight='bold')
finish(fig, ax, 'figure_1_file_count')

fig, ax = plt.subplots(figsize=(7.4, 4.5))
for i, n in enumerate(counts):
    keys = [(n, d) for d in depths]
    ax.bar([j + (i-1)*.24 for j in range(3)], values(keys, 'mean_ms'), width=.24, yerr=values(keys, 'stddev_ms'), capsize=3, label=f'{n:,} files')
ax.set_xticks(range(3), [str(d) for d in depths])
ax.set_xlabel('Maximum directory depth (root = 0)')
ax.set_title('E2: Directory depth and traversal command time', loc='left', fontweight='bold')
finish(fig, ax, 'figure_2_depth')
