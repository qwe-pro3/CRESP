#!/usr/bin/env python3
"""Summarize archived MAPF runs without external Python dependencies."""
from __future__ import annotations

import argparse
import csv
import json
import math
from pathlib import Path
import statistics


def number(value):
    try:
        result = float(value)
        return result if math.isfinite(result) else None
    except (ValueError, TypeError):
        return None


def read_csv(path):
    with Path(path).open(encoding="utf-8-sig", newline="") as stream:
        return [{str(k).strip(): v for k, v in row.items() if k is not None}
                for row in csv.DictReader(stream)]


def extract_metrics(run_dir, spec):
    """Missing optional columns remain None; lower bound is never distance sum."""
    run_dir = Path(run_dir)
    result_files = [p for p in run_dir.glob("results*.csv") if "initLNS" not in p.name]
    if len(result_files) != 1:
        raise ValueError(f"expected one main results CSV, found {len(result_files)}")
    rows = read_csv(result_files[0])
    if len(rows) != 1:
        raise ValueError(f"expected one result row, found {len(rows)}")
    raw = rows[0]
    cost = number(raw.get("solution cost"))
    distance = number(raw.get("sum of distance", raw.get("sum of distances")))
    initial = number(raw.get("initial solution cost"))
    metrics = {
        "final_flowtime": cost,
        "shortest_distance_sum": distance,
        "final_delay": cost - distance if cost is not None and distance is not None else None,
        "initial_flowtime": initial,
        "initial_delay": initial - distance if initial is not None and distance is not None else None,
        "solver_runtime_seconds": number(raw.get("runtime")),
        "initial_solution_seconds": number(raw.get("runtime of initial solution")),
        "preprocessing_seconds": number(raw.get("preprocessing runtime")),
        "iterations_reported": number(raw.get("iterations")),
        "reported_delay_auc": number(raw.get("area under curve")),
        # This upstream column is a repair outcome, NOT feasibility of the final solution.
        "raw_last_iteration_success": number(raw.get("success")),
        "delay_at_budget": None,
        "recomputed_delay_auc": None,
        "auc_start_seconds": None,
        "auc_horizon_seconds": spec["time_limit_seconds"],
        "auc_definition": "left-step delay integral from first feasible solution to cutoff; excludes initialization",
    }
    stats_files = [p for p in run_dir.glob("iterations*.csv") if "initLNS" not in p.name]
    samples = []
    if len(stats_files) == 1 and distance is not None:
        for row in read_csv(stats_files[0]):
            t, value = number(row.get("runtime")), number(row.get("sum of costs"))
            if t is not None and value is not None and value >= distance and t >= 0:
                samples.append((t, value - distance))
        if any(samples[i][0] > samples[i + 1][0] for i in range(len(samples) - 1)):
            raise ValueError("iteration timestamps are not monotonic")
    if not samples and initial is not None and distance is not None:
        t0 = metrics["initial_solution_seconds"]
        # Only reconstruct a constant curve if there were no repairs.
        if t0 is not None and metrics["iterations_reported"] == 1:
            samples = [(t0, initial - distance)]
    if spec["mode"] == "time_budget":
        horizon = spec["time_limit_seconds"]
        usable = [(t, value) for t, value in samples if t <= horizon]
        if usable:
            auc = sum(value * (usable[i + 1][0] - t)
                      for i, (t, value) in enumerate(usable[:-1]))
            auc += usable[-1][1] * (horizon - usable[-1][0])
            metrics.update(delay_at_budget=usable[-1][1], recomputed_delay_auc=auc,
                           auc_start_seconds=usable[0][0])
    else:
        metrics["auc_definition"] += "; fixed-iteration runs: AUC is not a comparison metric"
    return metrics, raw


def mean(values):
    values = [v for v in values if isinstance(v, (int, float)) and math.isfinite(v)]
    return statistics.mean(values) if values else None


def write_csv(path, rows):
    fields = list(dict.fromkeys(k for row in rows for k in row))
    with Path(path).open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)


def summarize(batch_dir, output_dir=None):
    batch_dir = Path(batch_dir).resolve()
    batch = json.loads((batch_dir / "batch.json").read_text())
    output_dir = Path(output_dir).resolve() if output_dir else batch_dir / "summary"
    # Never replace a prior analysis silently, even if raw data are unchanged.
    output_dir.mkdir(parents=True, exist_ok=False)
    manifests = []
    for run_root in sorted((batch_dir / "runs").iterdir()):
        attempts = sorted(run_root.glob("attempt-*/manifest.json"))
        if attempts:
            manifests.append(json.loads(attempts[-1].read_text()))
    runs, groups = [], {}
    metrics_to_average = ["final_flowtime", "final_delay", "delay_at_budget",
                          "recomputed_delay_auc", "initial_solution_seconds", "iterations_reported"]
    for record in manifests:
        spec, metrics = record["spec"], record.get("metrics", {})
        row = {k: spec[k] for k in ("instance_id", "map", "scenario", "agent_count", "seed", "variant",
                                     "split", "mode", "time_limit_seconds", "max_iterations")}
        row.update(status=record["status"], attempt=record["attempt"],
                   outer_wall_seconds=record.get("wall_seconds"), run_dir=record["run_dir"])
        row.update(metrics)
        for key, value in metrics.items():
            if key.startswith("diagnostic_") and isinstance(value, (int, float)) and key not in metrics_to_average:
                metrics_to_average.append(key)
        row.update({"raw_" + k: v for k, v in record.get("raw_result", {}).items()})
        runs.append(row)
        key = tuple(spec[k] for k in ("instance_id", "map", "scenario", "agent_count", "variant", "split",
                                      "mode", "time_limit_seconds", "max_iterations"))
        groups.setdefault(key, []).append(row)
    grouped = []
    for rows in groups.values():
        row = {k: rows[0][k] for k in ("instance_id", "map", "scenario", "agent_count", "variant", "split",
                                      "mode", "time_limit_seconds", "max_iterations")}
        solved = [r for r in rows if r["status"] == "succeeded"]
        row.update(runs=len(rows), solved=len(solved), non_solved=len(rows) - len(solved))
        for key in metrics_to_average:
            row["mean_" + key] = mean(r.get(key) for r in solved)
        grouped.append(row)
    baseline = batch["config"].get("baseline_variant")
    pair_keys = ("instance_id", "map", "scenario", "agent_count", "seed", "split", "mode", "time_limit_seconds", "max_iterations")
    by_base = {tuple(r[k] for k in pair_keys): r for r in runs if r["variant"] == baseline}
    pairs = []
    for row in runs:
        if row["variant"] == baseline:
            continue
        base = by_base.get(tuple(row[k] for k in pair_keys))
        pair = {k: row[k] for k in pair_keys}
        pair.update(variant=row["variant"], baseline=baseline, variant_status=row["status"],
                    baseline_status=base["status"] if base else "missing")
        for key in ("final_delay", "delay_at_budget", "recomputed_delay_auc"):
            value, reference = row.get(key), base.get(key) if base else None
            both = (row["status"] == "succeeded" and base and base["status"] == "succeeded"
                    and value is not None and reference is not None)
            pair[key + "_delta"] = value - reference if both else None
            pair[key + "_relative_delta"] = (value - reference) / reference if both and reference != 0 else None
        pairs.append(pair)
    write_csv(output_dir / "runs.csv", runs)
    write_csv(output_dir / "by_instance.csv", grouped)
    write_csv(output_dir / "paired.csv", pairs)
    def fmt(value):
        return f"{value:.4f}" if isinstance(value, (int, float)) else "—"
    lines = [f"# {batch['config']['name']} — exploratory results", "",
             f"Config SHA256: `{batch['config_sha256']}`", "",
             f"Planned runs: {batch['planned_runs']}; latest recorded attempts: {len(runs)}; not yet recorded: {batch['planned_runs'] - len(runs)}.", "",
             "Each row summarizes seeds within one exact map/scenario/agent-count condition. Scenarios are not pooled.",
             "Means include solved runs only; non-solved counts are shown and must not be omitted in comparisons.",
             "The provided Paris random-1 configuration is development data, not independent test evidence.", "",
             "| Instance | Agents | Variant | Solved / runs | Final delay | Delay at cutoff | Delay AUC |",
             "|---|---:|---|---:|---:|---:|---:|"]
    for row in grouped:
        lines.append(f"| {row['instance_id']} | {row['agent_count']} | {row['variant']} | {row['solved']} / {row['runs']} | "
                     f"{fmt(row['mean_final_delay'])} | {fmt(row['mean_delay_at_budget'])} | {fmt(row['mean_recomputed_delay_auc'])} |")
    diagnostic_keys = [key for key in metrics_to_average if key.startswith("diagnostic_")]
    if diagnostic_keys:
        lines += ["", "## Mechanism diagnostics (means across solved seeds in each instance)", "",
                  "| Instance | Agents | Variant | " + " | ".join(key.removeprefix("diagnostic_") for key in diagnostic_keys) + " |",
                  "|---|---:|---|" + "---:|" * len(diagnostic_keys)]
        for row in grouped:
            lines.append(f"| {row['instance_id']} | {row['agent_count']} | {row['variant']} | " +
                         " | ".join(fmt(row.get("mean_" + key)) for key in diagnostic_keys) + " |")
    lines += ["", "`final_flowtime` is total path length; `final_delay = final_flowtime - shortest_distance_sum`.",
              "Final cost may be recorded after the cutoff. `delay_at_budget` uses the last logged solution at or before the cutoff.",
              "AUC is the left-step integral of delay from the first feasible solution to the time budget; initialization is excluded.",
              "Fixed-iteration runs intentionally leave the cutoff/AUC comparison columns empty. Their large safety time limit is not a performance horizon.",
              "Paired CSV matches exact instance + agent count + seed + budget + mode; negative deltas favor the variant. Zero baseline has no relative delta.",
              "The upstream `success` field is preserved as raw data and is not treated as overall solution feasibility.",
              "Review raw outputs and initialization failures before drawing performance conclusions.", ""]
    (output_dir / "summary.md").write_text("\n".join(lines), encoding="utf-8")
    return output_dir


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("batch_dir", type=Path)
    parser.add_argument("--output-dir", type=Path, help="must not already exist")
    args = parser.parse_args()
    print(summarize(args.batch_dir, args.output_dir))
