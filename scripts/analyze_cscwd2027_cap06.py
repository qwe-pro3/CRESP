#!/usr/bin/env python3
"""Analyze CSCWD 2027 A-CRESP and 0.6 s cap runs, plus frozen Confirmation001 0.05 s results.

Does not overwrite Confirmation001 files. Reuses the frozen left-step AUC / prefix
definition and the paired map-stratified scenario bootstrap used in Confirmation001.
Intervals are post hoc unless otherwise labeled.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
from collections import defaultdict
from pathlib import Path
import random
import statistics
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from summarize_experiments import extract_metrics, number

HORIZONS = (15, 30, 60)
REPLICATES = 10000
BOOTSTRAP_SEED = 20260920
MAP_LABEL = {
    "random-32-32-20": "Random",
    "ost003d": "Ost",
    "Paris_1_256": "Paris",
    "den520d": "Den",
    "warehouse-20-40-10-2-2": "Warehouse",
}
VARIANT_LABEL = {
    "base-hard-reset": "Reset",
    "id-retain": "Retain",
    "id-uniform90": "Uniform",
    "a-local-light": "Local",
    "address": "ADDRESS",
    "roulette": "Roulette",
    "a-cresp": "A-CRESP",
}


def finite(value):
    try:
        value = float(value)
    except (TypeError, ValueError):
        return None
    return value if math.isfinite(value) else None


def map_stem(path):
    return Path(str(path)).stem


def map_label(path):
    return MAP_LABEL.get(map_stem(path), map_stem(path))


def prefix(points, horizon):
    usable = [(t, delay) for t, delay in points if t <= horizon]
    if not usable:
        return {"delay": None, "auc": None, "budget_feasible": False}
    area = math.fsum(
        delay * ((usable[i + 1][0] if i + 1 < len(usable) else horizon) - t)
        for i, (t, delay) in enumerate(usable)
    )
    return {"delay": usable[-1][1], "auc": area, "budget_feasible": True}


def read_curve(run_dir, metrics):
    distance = metrics["shortest_distance_sum"]
    paths = [p for p in Path(run_dir).glob("iterations*.csv") if "initLNS" not in p.name]
    if len(paths) != 1:
        raise ValueError(f"expected one iteration curve in {run_dir}")
    points = []
    with paths[0].open(encoding="utf-8-sig", newline="") as stream:
        for raw in csv.DictReader(stream):
            t = number(raw.get("runtime"))
            cost = number(raw.get("sum of costs"))
            if t is None or cost is None:
                raise ValueError(f"malformed curve row in {paths[0]}")
            points.append((t, cost - distance))
    if any(a[0] > b[0] for a, b in zip(points, points[1:])):
        raise ValueError(f"non-monotonic curve in {paths[0]}")
    return points


def load_diagnostics(run_dir):
    paths = list(Path(run_dir).glob("results*.csv.diagnostics.json"))
    if not paths:
        paths = list(Path(run_dir).glob("*.diagnostics.json"))
    if len(paths) != 1:
        return {}
    return json.loads(paths[0].read_text())


def load_new_batches(run_root: Path):
    rows = []
    batches = []
    for batch_json in sorted(run_root.glob("*/batch.json")):
        batch_dir = batch_json.parent
        batch = json.loads(batch_json.read_text())
        batches.append(batch_dir)
        planned = batch.get("planned_runs")
        manifests = sorted(batch_dir.glob("runs/*/attempt-*/manifest.json"))
        # latest attempt only per run_id
        latest = {}
        for man in manifests:
            data = json.loads(man.read_text())
            run_id = data.get("run_id") or man.parents[1].name
            latest[run_id] = (man, data)
        for man, data in latest.values():
            spec = data["spec"]
            status = data.get("status")
            run_dir = man.parent
            cap = None
            for arg in list(spec.get("extra_args") or []) + list(
                batch.get("config", {}).get("common_args") or []
            ):
                if arg.startswith("--repairTimeLimit="):
                    cap = float(arg.split("=", 1)[1])
            row = {
                "batch_dir": str(batch_dir),
                "manifest": str(man),
                "status": status,
                "instance_id": spec["instance_id"],
                "map": spec["map"],
                "scenario": spec.get("scenario"),
                "agent_count": spec["agent_count"],
                "seed": spec["seed"],
                "variant": spec["variant"],
                "cap_s": cap,
                "source": "new",
            }
            if status != "succeeded":
                rows.append(row)
                continue
            metrics, raw = extract_metrics(run_dir, spec)
            points = read_curve(run_dir, metrics)
            prefixes = {h: prefix(points, h) for h in HORIZONS}
            if prefixes[60]["delay"] is not None:
                if not math.isclose(prefixes[60]["delay"], metrics["delay_at_budget"], rel_tol=1e-12, abs_tol=1e-7):
                    raise ValueError(f"D(60) prefix mismatch in {run_dir}")
                if not math.isclose(prefixes[60]["auc"], metrics["recomputed_delay_auc"], rel_tol=1e-12, abs_tol=1e-7):
                    raise ValueError(f"AUC prefix mismatch in {run_dir}")
            diag = load_diagnostics(run_dir)
            row.update({
                "final_delay": metrics["final_delay"],
                "initial_delay": metrics["initial_delay"],
                "delay_at_budget": metrics["delay_at_budget"],
                "recomputed_delay_auc": metrics["recomputed_delay_auc"],
                "initial_solution_seconds": metrics["initial_solution_seconds"],
                "solver_runtime_seconds": metrics["solver_runtime_seconds"],
                "iterations_reported": metrics["iterations_reported"],
                "prefixes": prefixes,
                "diagnostic_accepted_repairs": diag.get("accepted_repairs"),
                "diagnostic_attempts": diag.get("attempts"),
                "diagnostic_improvement_total": diag.get("improvement_total"),
                "diagnostic_repair_calls": diag.get("repair_calls"),
                "acresp_retain_selections": diag.get("acresp_retain_selections"),
                "acresp_roulette_selections": diag.get("acresp_roulette_selections"),
                "acresp_q_retain": diag.get("acresp_q_retain"),
                "acresp_q_roulette": diag.get("acresp_q_roulette"),
                "adaptive_cresp": diag.get("adaptive_cresp"),
            })
            rows.append(row)
        succeeded = sum(1 for r in rows if r.get("batch_dir") == str(batch_dir) and r["status"] == "succeeded")
        print(f"{batch_dir.name}: planned={planned} latest={len(latest)} succeeded_in_merge={succeeded}", flush=True)
    return rows, batches


def load_frozen_confirmation(analysis_dir: Path):
    all_runs = list(csv.DictReader((analysis_dir / "all-runs.csv").open()))
    horizon = list(csv.DictReader((analysis_dir / "horizon-runs.csv").open()))
    by_key = defaultdict(dict)
    for row in horizon:
        key = (row["instance_id"], int(float(row["seed"])), row["variant"])
        h = int(float(row["horizon_s"]))
        by_key[key][h] = {
            "delay": finite(row.get("delay")),
            "auc": finite(row.get("auc")),
            "budget_feasible": str(row.get("budget_feasible", "True")).lower() in {"1", "true", "yes"},
        }
    rows = []
    for raw in all_runs:
        key = (raw["instance_id"], int(float(raw["seed"])), raw["variant"])
        prefixes = by_key.get(key, {})
        rows.append({
            "batch_dir": "confirmation-001",
            "manifest": raw.get("manifest"),
            "status": raw.get("status"),
            "instance_id": raw["instance_id"],
            "map": raw["map"],
            "scenario": raw.get("scenario"),
            "agent_count": int(float(raw["agent_count"])),
            "seed": int(float(raw["seed"])),
            "variant": raw["variant"],
            "cap_s": 0.05,
            "source": "confirmation-001",
            "final_delay": finite(raw.get("final_delay")),
            "initial_delay": finite(raw.get("initial_delay")),
            "delay_at_budget": finite(raw.get("delay_at_budget")),
            "recomputed_delay_auc": finite(raw.get("recomputed_delay_auc")),
            "initial_solution_seconds": finite(raw.get("initial_solution_seconds")),
            "solver_runtime_seconds": finite(raw.get("solver_runtime_seconds")),
            "iterations_reported": finite(raw.get("iterations_reported")),
            "prefixes": prefixes,
            "diagnostic_accepted_repairs": finite(raw.get("diagnostic_accepted_repairs")),
            "diagnostic_attempts": finite(raw.get("diagnostic_attempts")),
            "diagnostic_improvement_total": finite(raw.get("diagnostic_improvement_total")),
            "diagnostic_repair_calls": finite(raw.get("diagnostic_repair_calls")),
        })
    return rows


def assignment_mean(rows, cap, variant, horizon, field="delay"):
    """Average the two seeds per assignment, then return {instance_id: value}."""
    grouped = defaultdict(list)
    for r in rows:
        if r.get("cap_s") != cap or r["variant"] != variant or r.get("status") != "succeeded":
            continue
        prefixes = r.get("prefixes") or {}
        if horizon not in prefixes or prefixes[horizon].get(field) is None:
            continue
        grouped[(map_stem(r["map"]), r["instance_id"])].append(prefixes[horizon][field])
    out = {}
    for (mp, inst), values in grouped.items():
        out[(mp, inst)] = sum(values) / len(values)
    return out


def map_mean_from_assignments(assign_means):
    by_map = defaultdict(list)
    for (mp, inst), value in assign_means.items():
        by_map[mp].append(value)
    return {mp: sum(vs) / len(vs) for mp, vs in by_map.items()}


def relative(candidate, reference):
    if reference == 0:
        return None
    return 100.0 * (candidate - reference) / reference


def quantile(values, p):
    if not values:
        return None
    values = sorted(values)
    if len(values) == 1:
        return values[0]
    idx = (len(values) - 1) * p
    lo = math.floor(idx)
    hi = math.ceil(idx)
    if lo == hi:
        return values[lo]
    return values[lo] * (hi - idx) + values[hi] * (idx - lo)


def paired_interval(rows, cap, cand, ref, horizon, field="delay", replicates=REPLICATES, seed=BOOTSTRAP_SEED):
    """Paired scenario resampling within each map; average seeds first, then scenarios, then equal-weight maps."""
    cand_a = assignment_mean(rows, cap, cand, horizon, field)
    ref_a = assignment_mean(rows, cap, ref, horizon, field)
    maps = sorted({mp for mp, inst in cand_a if (mp, inst) in ref_a})
    strata = []
    for mp in maps:
        pairs = []
        for inst in sorted({inst for m, inst in cand_a if m == mp}):
            if (mp, inst) not in ref_a:
                continue
            pairs.append((cand_a[(mp, inst)], ref_a[(mp, inst)]))
        if pairs:
            strata.append((mp, pairs))
    if not strata:
        return None
    # point: mean per map of assignment means, then equal-weight relative
    map_rels = []
    map_abs = []
    for mp, pairs in strata:
        c = sum(a for a, b in pairs) / len(pairs)
        r = sum(b for a, b in pairs) / len(pairs)
        map_abs.append(c - r)
        rel = relative(c, r)
        if rel is not None:
            map_rels.append(rel)
    point = sum(map_rels) / len(map_rels) if map_rels else None
    rng = random.Random(seed)
    draws = []
    zero_den = 0
    for _ in range(replicates):
        rels = []
        for mp, pairs in strata:
            sample = [pairs[rng.randrange(len(pairs))] for _ in pairs]
            c = sum(a for a, b in sample) / len(sample)
            r = sum(b for a, b in sample) / len(sample)
            if r == 0:
                zero_den += 1
                continue
            rels.append(100.0 * (c - r) / r)
        if len(rels) == len(strata):
            draws.append(sum(rels) / len(rels))
    interval = None
    if draws:
        interval = (quantile(draws, 0.025), quantile(draws, 0.975))
    return {
        "candidate": cand,
        "reference": ref,
        "cap_s": cap,
        "horizon_s": horizon,
        "field": field,
        "n_maps": len(strata),
        "n_assignments": sum(len(p) for _, p in strata),
        "point_pct": point,
        "ci_lower": None if interval is None else interval[0],
        "ci_upper": None if interval is None else interval[1],
        "zero_denominator_draws": zero_den,
        "label": "post hoc",
    }


def efficiency(rows, cap, variant):
    """Run-level means of iter/s, success rate, avg gain; then mean over runs per map, then listed."""
    out = []
    for r in rows:
        if r.get("cap_s") != cap or r["variant"] != variant or r.get("status") != "succeeded":
            continue
        attempts = r.get("diagnostic_attempts")
        accepted = r.get("diagnostic_accepted_repairs")
        gain = r.get("diagnostic_improvement_total")
        iters = r.get("iterations_reported")
        if not attempts or accepted is None:
            continue
        out.append({
            "map": map_stem(r["map"]),
            "iter_s": (iters or 0) / 60.0,
            "success_pct": 100.0 * accepted / attempts if attempts else None,
            "avg_gain": (gain / accepted) if accepted else None,
        })
    by_map = defaultdict(list)
    for row in out:
        by_map[row["map"]].append(row)
    summary = {}
    for mp, items in by_map.items():
        summary[mp] = {
            "n": len(items),
            "iter_s": sum(i["iter_s"] for i in items) / len(items),
            "success_pct": sum(i["success_pct"] for i in items if i["success_pct"] is not None) / len(items),
            "avg_gain": sum(i["avg_gain"] for i in items if i["avg_gain"] is not None) / max(1, sum(i["avg_gain"] is not None for i in items)),
        }
    return summary


def write_csv(path, rows, fields):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        for row in rows:
            writer.writerow(row)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--run-root", type=Path,
                        default=ROOT / "experiments/runs/cscwd2027-cap06-acresp")
    parser.add_argument("--frozen-analysis", type=Path,
                        default=ROOT / "experiments/reports/confirmation-001/analysis")
    parser.add_argument("--output-dir", type=Path,
                        default=ROOT / "experiments/reports/cscwd2027-cap06-acresp/analysis")
    args = parser.parse_args()

    frozen = load_frozen_confirmation(args.frozen_analysis)
    new_rows, batches = load_new_batches(args.run_root)
    rows = frozen + new_rows

    succeeded_new = [r for r in new_rows if r["status"] == "succeeded"]
    failed_new = [r for r in new_rows if r["status"] != "succeeded"]
    inventory = {
        "frozen_confirmation001_runs": len(frozen),
        "new_rows": len(new_rows),
        "new_succeeded": len(succeeded_new),
        "new_not_succeeded": len(failed_new),
        "batches": [str(b) for b in batches],
    }
    print(json.dumps(inventory, indent=2), flush=True)
    if failed_new:
        print("INCOMPLETE OR FAILED:", flush=True)
        for r in failed_new:
            print(f"  cap={r.get('cap_s')} {r['variant']} {r['instance_id']} seed={r['seed']} status={r['status']}", flush=True)

    # map-level D(15/30/60) and AUC tables
    table_rows = []
    caps_variants = sorted({(r.get("cap_s"), r["variant"]) for r in rows if r.get("status") == "succeeded" and r.get("cap_s") is not None})
    for cap, variant in caps_variants:
        for horizon in HORIZONS:
            delay_a = assignment_mean(rows, cap, variant, horizon, "delay")
            auc_a = assignment_mean(rows, cap, variant, horizon, "auc")
            delay_m = map_mean_from_assignments(delay_a)
            auc_m = map_mean_from_assignments(auc_a)
            for mp, mean_d in delay_m.items():
                table_rows.append({
                    "cap_s": cap,
                    "variant": variant,
                    "policy": VARIANT_LABEL.get(variant, variant),
                    "map": map_label(mp),
                    "map_path": mp,
                    "horizon_s": horizon,
                    "n_assignments": sum(1 for m, _ in delay_a if m == mp),
                    "mean_delay": mean_d,
                    "mean_auc": auc_m.get(mp),
                })
    write_csv(args.output_dir / "map-horizon-means.csv", table_rows,
              ["cap_s", "variant", "policy", "map", "map_path", "horizon_s",
               "n_assignments", "mean_delay", "mean_auc"])

    # relative vs Reset and vs Roulette at each cap for D(60) and AUC
    rel_rows = []
    for cap in sorted({c for c, _ in caps_variants}):
        variants = [v for c, v in caps_variants if c == cap]
        for horizon, field in [(15, "delay"), (30, "delay"), (60, "delay"), (60, "auc")]:
            for ref in ("base-hard-reset", "roulette"):
                if ref not in variants:
                    continue
                for cand in variants:
                    if cand == ref:
                        continue
                    interval = paired_interval(rows, cap, cand, ref, 60 if field == "auc" else horizon, field)
                    if interval is None:
                        continue
                    # also record per-map relatives
                    cand_m = map_mean_from_assignments(assignment_mean(rows, cap, cand, 60 if field == "auc" else horizon, field))
                    ref_m = map_mean_from_assignments(assignment_mean(rows, cap, ref, 60 if field == "auc" else horizon, field))
                    per_map = {map_label(mp): relative(cand_m[mp], ref_m[mp]) for mp in cand_m if mp in ref_m}
                    rel_rows.append({
                        **interval,
                        "metric": "D" if field == "delay" else "AUC",
                        "per_map_pct": json.dumps(per_map, sort_keys=True),
                    })
    write_csv(args.output_dir / "paired-intervals.csv", rel_rows,
              ["cap_s", "horizon_s", "metric", "candidate", "reference", "point_pct",
               "ci_lower", "ci_upper", "n_maps", "n_assignments", "zero_denominator_draws",
               "label", "per_map_pct"])

    # compact cap table numbers (D(60) means)
    compact = [r for r in table_rows if r["horizon_s"] == 60]
    write_csv(args.output_dir / "d60-means.csv", compact,
              ["cap_s", "variant", "policy", "map", "n_assignments", "mean_delay", "mean_auc"])

    # efficiency
    eff_rows = []
    for cap, variant in caps_variants:
        summary = efficiency(rows, cap, variant)
        for mp, stats in summary.items():
            eff_rows.append({
                "cap_s": cap, "variant": variant, "policy": VARIANT_LABEL.get(variant, variant),
                "map": map_label(mp), **stats,
            })
    write_csv(args.output_dir / "efficiency.csv", eff_rows,
              ["cap_s", "variant", "policy", "map", "n", "iter_s", "success_pct", "avg_gain"])

    # A-CRESP selection rates
    sel_rows = []
    for r in rows:
        if r.get("variant") != "a-cresp" or r.get("status") != "succeeded":
            continue
        ret = r.get("acresp_retain_selections")
        rou = r.get("acresp_roulette_selections")
        if ret is None or rou is None:
            continue
        total = ret + rou
        sel_rows.append({
            "cap_s": r["cap_s"], "map": map_label(r["map"]), "instance_id": r["instance_id"],
            "seed": r["seed"], "retain": ret, "roulette": rou, "total": total,
            "retain_frac": ret / total if total else None,
            "q_retain": r.get("acresp_q_retain"), "q_roulette": r.get("acresp_q_roulette"),
        })
    write_csv(args.output_dir / "acresp-selections.csv", sel_rows,
              ["cap_s", "map", "instance_id", "seed", "retain", "roulette", "total",
               "retain_frac", "q_retain", "q_roulette"])

    args.output_dir.mkdir(parents=True, exist_ok=True)
    (args.output_dir / "inventory.json").write_text(json.dumps(inventory, indent=2) + "\n")
    print(f"wrote {args.output_dir}", flush=True)
    return 0 if not failed_new else 2


if __name__ == "__main__":
    raise SystemExit(main())
