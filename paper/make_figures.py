#!/usr/bin/env python3
"""Rebuild result figures from frozen Confirmation001 summary tables."""
from __future__ import annotations

import argparse
import collections
import csv
import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_MAP = os.path.join(HERE, "data", "map-means.csv")
DEFAULT_SCEN = os.path.join(HERE, "data", "scenario-means.csv")
FALLBACK_MAP = (
    "/workspace/MAPF_TACKLE_review/project/experiments/reports/"
    "confirmation-001/analysis/map-means.csv"
)
FALLBACK_SCEN = (
    "/workspace/MAPF_TACKLE_review/project/experiments/reports/"
    "confirmation-001/analysis/scenario-means.csv"
)

MAP_ORDER = ["Random", "Ost", "Paris", "Den", "Warehouse"]
MAP_ALIAS = {
    "random-32-32-20": "Random",
    "ost003d": "Ost",
    "Paris_1_256": "Paris",
    "den520d": "Den",
    "warehouse-20-40-10-2-2": "Warehouse",
}
METHODS = [
    ("id-retain", "ID Retain", "#0072B2", "///"),
    ("id-uniform90", "Uniform", "#56B4E9", "..."),
    ("a-local-light", "Local", "#E69F00", "xxx"),
    ("address", "ADDRESS", "#7F7F7F", "\\\\\\"),
    ("roulette", "Roulette", "#009E73", "---"),
]
LINE_STYLES = {
    "ID Retain": ("#0072B2", "o", "-"),
    "Uniform": ("#56B4E9", "s", "--"),
    "Local": ("#E69F00", "D", "-."),
    "ADDRESS": ("#7F7F7F", "^", ":"),
    "Roulette": ("#009E73", "v", "-"),
}


def shortmap(path: str) -> str:
    name = os.path.basename(path).replace(".map", "")
    return MAP_ALIAS.get(name, name)


def style():
    plt.rcParams.update(
        {
            "font.family": "serif",
            "font.serif": ["Times New Roman", "DejaVu Serif", "Nimbus Roman", "Times"],
            "font.size": 8,
            "axes.labelsize": 8,
            "xtick.labelsize": 8,
            "ytick.labelsize": 7,
            "legend.fontsize": 7,
            "axes.linewidth": 0.6,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
        }
    )


def load_map_means(path: str):
    by = collections.defaultdict(dict)
    with open(path) as handle:
        for row in csv.DictReader(handle):
            by[(shortmap(row["map"]), row["horizon_s"], row["variant"])] = {
                "delay": float(row["mean_delay"]),
                "auc": float(row["mean_auc"]),
            }
    return by


def load_inventory(path: str, horizon: str = "60", thr: float = 0.05):
    cells = collections.defaultdict(dict)
    with open(path) as handle:
        for row in csv.DictReader(handle):
            if row["horizon_s"] != horizon:
                continue
            key = (shortmap(row["map"]), row["scenario"])
            cells[key][row["variant"]] = float(row["mean_delay"])
    counts = {}
    for key, _name, _, _ in METHODS:
        win = tie = lose = 0
        for d in cells.values():
            c, r0 = d[key], d["base-hard-reset"]
            if c <= r0 * (1 - thr):
                win += 1
            elif c >= r0 * (1 + thr):
                lose += 1
            else:
                tie += 1
        counts[key] = (win, tie, lose)
    return counts


def fig_relative(by, out):
    maps = MAP_ORDER
    rels = {name: [] for _, name, _, _ in METHODS}
    for m in maps:
        base = by[(m, "60", "base-hard-reset")]["delay"]
        for key, name, _, _ in METHODS:
            rels[name].append(100.0 * (by[(m, "60", key)]["delay"] - base) / base)

    fig, ax = plt.subplots(figsize=(3.39, 2.55), dpi=300)
    x = np.arange(len(maps))
    width = 0.15
    offsets = np.linspace(-(len(METHODS) - 1) / 2, (len(METHODS) - 1) / 2, len(METHODS)) * width
    for off, (_, name, color, hatch) in zip(offsets, METHODS):
        ax.bar(
            x + off,
            rels[name],
            width=width * 0.95,
            label=name,
            color=color,
            edgecolor="black",
            linewidth=0.35,
            hatch=hatch,
            zorder=3,
        )
    ax.axhline(0, color="black", linewidth=0.6, zorder=2)
    ax.axhline(-5, color="0.45", linewidth=0.45, linestyle=(0, (3, 2)), zorder=1)
    ax.axhline(5, color="0.45", linewidth=0.45, linestyle=(0, (3, 2)), zorder=1)
    ax.set_xticks(x)
    ax.set_xticklabels(maps, fontsize=7)
    ax.set_ylabel("Rel. $D(60)$ vs. Reset (%)", fontsize=7)
    ax.tick_params(axis="y", labelsize=6)
    ax.set_ylim(-22, 24)
    # Legend must sit inside the axes rectangle, in the clear upper-left region.
    ax.legend(
        ncol=2,
        loc="upper left",
        frameon=True,
        fancybox=False,
        edgecolor="0.35",
        framealpha=0.92,
        borderpad=0.35,
        labelspacing=0.22,
        columnspacing=0.7,
        handlelength=1.15,
        handletextpad=0.35,
        borderaxespad=0.35,
        fontsize=6,
    )
    ax.grid(axis="y", linestyle=":", linewidth=0.35, color="0.7", zorder=0)
    fig.tight_layout()
    fig.savefig(out, bbox_inches="tight", pad_inches=0.02)
    plt.close(fig)


def fig_anytime_inventory(by, inventory, out):
    # Restored from commit 4a0c123: five anytime panels + one inventory panel.
    # Do not redesign. Regenerating may change bytes; prefer the frozen PDF/PNG
    # extracted from that commit when preparing the camera-ready figure.
    horizons = ["15", "30", "60"]
    fig, axes = plt.subplots(2, 3, figsize=(7.16, 3.35), dpi=300)
    # five anytime panels + one inventory panel
    for idx, m in enumerate(MAP_ORDER):
        r, c = divmod(idx, 3)
        ax = axes[r][c]
        base = [by[(m, h, "base-hard-reset")]["delay"] for h in horizons]
        xs = [15, 30, 60]
        for key, name, _, _ in METHODS:
            ys = [
                100.0 * (by[(m, h, key)]["delay"] - b) / b
                for h, b in zip(horizons, base)
            ]
            color, marker, ls = LINE_STYLES[name]
            ax.plot(xs, ys, color=color, marker=marker, linestyle=ls, linewidth=1.1, markersize=4, label=name)
        ax.axhline(0, color="black", linewidth=0.6)
        ax.set_xticks(xs)
        ax.set_title(m, fontsize=8, pad=2)
        ax.set_xlim(12, 63)
        ax.grid(linestyle=":", linewidth=0.4, color="0.75")
        if c == 0:
            ax.set_ylabel("Rel. $D(t)$ vs. Reset (%)")
        if r == 1:
            ax.set_xlabel("Horizon $t$ (s)")

    ax = axes[1][2]
    names = [name for _, name, _, _ in METHODS]
    wins = [inventory[k][0] for k, _, _, _ in METHODS]
    ties = [inventory[k][1] for k, _, _, _ in METHODS]
    loses = [inventory[k][2] for k, _, _, _ in METHODS]
    y = np.arange(len(names))
    ax.barh(y, wins, color="#009E73", edgecolor="black", linewidth=0.4, label="Better by >5%", zorder=3)
    ax.barh(y, ties, left=wins, color="#F0E442", edgecolor="black", linewidth=0.4, label=r"Within $\pm$5%", zorder=3)
    ax.barh(y, loses, left=np.array(wins) + np.array(ties), color="#D55E00", edgecolor="black", linewidth=0.4, label="Worse by >5%", zorder=3)
    for i, (w, t, l) in enumerate(zip(wins, ties, loses)):
        ax.text(w / 2, i, str(w), ha="center", va="center", fontsize=7)
        ax.text(w + t / 2, i, str(t), ha="center", va="center", fontsize=7)
        ax.text(w + t + l / 2, i, str(l), ha="center", va="center", fontsize=7, color="white")
    ax.set_yticks(y)
    ax.set_yticklabels(names)
    ax.set_xlim(0, 25)
    ax.set_xlabel("Assignments (25 in total)")
    ax.set_title("Inventory vs. Reset at $D(60)$", fontsize=8, pad=2)
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.32), ncol=3,
              frameon=False, fontsize=6, handlelength=1.0, columnspacing=0.8)
    ax.invert_yaxis()

    handles, labels = axes[0][0].get_legend_handles_labels()
    fig.legend(handles, labels, ncol=5, loc="upper center", frameon=False,
               bbox_to_anchor=(0.5, 1.03), columnspacing=1.0, handlelength=2.4)
    fig.tight_layout(w_pad=0.6, h_pad=0.7, rect=(0, 0, 1, 0.96))
    fig.savefig(out, bbox_inches="tight", pad_inches=0.03)
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--map-means", default=DEFAULT_MAP if os.path.exists(DEFAULT_MAP) else FALLBACK_MAP)
    parser.add_argument("--scenario-means", default=DEFAULT_SCEN if os.path.exists(DEFAULT_SCEN) else FALLBACK_SCEN)
    parser.add_argument("--out-dir", default=os.path.join(HERE, "figures"))
    parser.add_argument(
        "--rebuild-anytime",
        action="store_true",
        help="Rebuild the frozen anytime-inventory figure (Fig. 2); default is to keep the frozen PDF/PNG.",
    )
    args = parser.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)
    style()
    by = load_map_means(args.map_means)
    inv = load_inventory(args.scenario_means)
    # sanity: official Local inventory is 5/14/6
    assert inv["a-local-light"] == (5, 14, 6), inv["a-local-light"]
    assert inv["roulette"] == (7, 15, 3), inv["roulette"]
    assert inv["id-retain"] == (5, 13, 7), inv["id-retain"]
    fig_relative(by, os.path.join(args.out_dir, "d60-relative-to-reset.pdf"))
    fig_relative(by, os.path.join(args.out_dir, "d60-relative-to-reset.png"))
    # The anytime-inventory PDF/PNG are frozen.
    # Regenerating can change bytes even when the layout is unchanged.
    if args.rebuild_anytime:
        fig_anytime_inventory(by, inv, os.path.join(args.out_dir, "anytime-inventory.pdf"))
        fig_anytime_inventory(by, inv, os.path.join(args.out_dir, "anytime-inventory.png"))
    print("wrote figures in", args.out_dir)
    print("inventory", {k: inv[k] for k, _, _, _ in METHODS})


if __name__ == "__main__":
    main()
