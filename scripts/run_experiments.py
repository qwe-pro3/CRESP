#!/usr/bin/env python3
"""Run a serial, immutable, resumable MAPF experiment batch from JSON."""
from __future__ import annotations

import argparse
import csv
from datetime import datetime, timezone
import hashlib
import itertools
import json
import os
from pathlib import Path
import platform
import random
import re
import shlex
import subprocess
import sys
import time

from summarize_experiments import extract_metrics
from write_build_info import source_hash


ROOT = Path(__file__).resolve().parents[1]
CONTROLLED = {"--map", "-m", "--agents", "-a", "--agentNum", "--seed", "--cutoffTime", "-t",
              "--maxIterations", "--output", "-o", "--outputPaths", "--stats", "--cfDecisionLog"}


def timestamp():
    return datetime.now(timezone.utc).isoformat()


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def digest_json(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def atomic_json(path, value):
    temporary = path.with_suffix(".json.tmp")
    temporary.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    temporary.replace(path)


def capture(command, cwd=None):
    try:
        result = subprocess.run(command, cwd=cwd, capture_output=True, text=True, timeout=10)
        return {"command": command, "returncode": result.returncode,
                "stdout": result.stdout.strip(), "stderr": result.stderr.strip()}
    except (OSError, subprocess.TimeoutExpired) as exc:
        return {"command": command, "error": str(exc)}


def git_metadata(directory):
    revision = capture(["git", "-C", str(directory), "rev-parse", "HEAD"])
    if revision.get("returncode") != 0:
        return {"available": False, "reason": revision}
    status = capture(["git", "-C", str(directory), "status", "--porcelain=v1", "--untracked-files=all"])
    diff = subprocess.run(["git", "-C", str(directory), "diff", "--binary", "HEAD"], capture_output=True, check=True).stdout
    untracked = subprocess.run(["git", "-C", str(directory), "ls-files", "--others", "--exclude-standard", "-z"],
                               capture_output=True, check=True).stdout.decode().split("\0")
    untracked_hashes = {name: sha256(Path(directory) / name) for name in untracked
                        if name and (Path(directory) / name).is_file()}
    return {"available": True, "commit": revision["stdout"], "dirty": bool(status["stdout"]),
            "status_porcelain": status["stdout"], "tracked_diff_sha256": hashlib.sha256(diff).hexdigest(),
            "untracked_sha256": untracked_hashes}


def path_from_root(value, root):
    return (root / value).resolve()


def load_config(path, root):
    path = Path(path).resolve()
    raw = path.read_bytes()
    config = json.loads(raw)
    if config.get("schema_version") != 1:
        raise ValueError("schema_version must be 1")
    if config.get("split") not in {"dev", "test"}:
        raise ValueError("split must explicitly be dev or test")
    if config.get("mode") not in {"fixed_iterations", "time_budget"}:
        raise ValueError("mode must be fixed_iterations or time_budget")
    if not re.fullmatch(r"[A-Za-z0-9_.-]+", config["name"]):
        raise ValueError("name must contain only letters, numbers, dot, underscore, hyphen")
    if config["time_limit_seconds"] <= 0 or config["max_iterations"] < 1:
        raise ValueError("positive time limit and max_iterations required")
    if not config["seeds"] or len(set(config["seeds"])) != len(config["seeds"]):
        raise ValueError("seeds must be nonempty and unique")
    ids = [v["id"] for v in config["variants"]]
    if not ids or len(set(ids)) != len(ids):
        raise ValueError("variants must have unique ids")
    if config.get("baseline_variant") not in ids:
        raise ValueError("baseline_variant must name a variant")
    if not isinstance(config.get("decision_log", False), bool):
        raise ValueError("decision_log must be a boolean")
    for args in [config.get("common_args", [])] + [v.get("extra_args", []) for v in config["variants"]]:
        if not isinstance(args, list) or any(not isinstance(arg, str) for arg in args):
            raise ValueError("argument lists must contain strings")
        for arg in args:
            if arg.split("=", 1)[0] in CONTROLLED:
                raise ValueError(f"{arg} is controlled by the runner; use the corresponding config field")
    instances = config["instances"]
    if not instances or len({i["id"] for i in instances}) != len(instances):
        raise ValueError("instances must have unique ids")
    for instance in instances:
        for key in ("map", "scenario"):
            if not path_from_root(instance[key], root).is_file():
                raise ValueError(f"missing {key}: {instance[key]}")
        counts = instance["agent_counts"]
        if not counts or len(set(counts)) != len(counts) or any(n < 1 for n in counts):
            raise ValueError("agent_counts must be positive and unique")
    return config, hashlib.sha256(raw).hexdigest()


def build_metadata(binary, config, root):
    cache = path_from_root(config.get("cmake_cache", str(binary.parent / "CMakeCache.txt")), root)
    entries = {}
    if cache.is_file():
        for line in cache.read_text(errors="replace").splitlines():
            if line and not line.startswith(("//", "#")) and "=" in line and ":" in line:
                key, value = line.split("=", 1)
                entries[key.split(":", 1)[0]] = value
    build_type = entries.get("CMAKE_BUILD_TYPE")
    if config.get("require_release", config["mode"] == "time_budget") and str(build_type).lower() != "release":
        raise ValueError(f"performance runs require a Release CMake cache; got {build_type!r} at {cache}")
    compiler = entries.get("CMAKE_CXX_COMPILER", config.get("compiler", "c++"))
    provenance_paths = [path_from_root(value, root) for value in config.get("provenance_files", [])]
    provenance_paths += [path_from_root(config.get("build_info", str(binary.parent / "build-info.json")), root),
                         binary.parent / "build-provenance.json",
                         path_from_root(config.get("dependencies_lock", "scripts/dependencies.lock.env"), root)]
    provenance = {str(path): {"sha256": sha256(path), "content": path.read_text(errors="replace")}
                  for path in provenance_paths if path.is_file()}
    missing = [str(path_from_root(value, root)) for value in config.get("provenance_files", [])
               if not path_from_root(value, root).is_file()]
    if missing:
        raise ValueError(f"configured provenance files are missing: {missing}")
    return {"binary": str(binary), "binary_sha256": sha256(binary), "cmake_cache": str(cache),
            "cmake_cache_sha256": sha256(cache) if cache.is_file() else None,
            "cmake_build_type": build_type, "compiler": capture([compiler, "--version"]),
            "build_provenance": provenance,
            "platform": platform.platform(), "machine": platform.machine(),
            "python": sys.version, "cpu_count": os.cpu_count(),
            "thread_environment": {k: os.environ.get(k) for k in ("OMP_NUM_THREADS", "MKL_NUM_THREADS", "OPENBLAS_NUM_THREADS")}}


def validate_clean_build(binary, source_dir, config, root, environment, git, source_git):
    """Opt-in fail-closed check: the actual executable must belong to this clean commit."""
    for label, metadata in (("workspace", git), ("source", source_git)):
        if not metadata.get("available") or metadata.get("dirty") is not False:
            raise ValueError(f"require_clean_build: {label} must be a clean Git checkout")
    if git["commit"] != source_git["commit"]:
        raise ValueError("require_clean_build: workspace/source commits differ")
    info_path = path_from_root(config.get("build_info", str(binary.parent / "build-info.json")), root)
    lock_path = path_from_root(config.get("dependencies_lock", "scripts/dependencies.lock.env"), root)
    cache_path = Path(environment["cmake_cache"])
    for path in (info_path, lock_path, cache_path):
        if not path.is_file():
            raise ValueError(f"require_clean_build: required evidence is missing: {path}")
    info = json.loads(info_path.read_text())
    if info.get("schema_version") != 1 or not info.get("finished_at"):
        raise ValueError("require_clean_build: missing completed build-info schema v1")
    for field in ("git_commit", "git_commit_at_finish"):
        if info.get(field) != git["commit"]:
            raise ValueError(f"require_clean_build: build-info {field} does not match current commit")
    for field in ("git_dirty", "git_dirty_at_finish"):
        if info.get(field) is not False:
            raise ValueError(f"require_clean_build: build-info {field} must be false")
    tree_hash, file_count = source_hash(source_dir)
    actual = {"binary_sha256": sha256(binary), "source_tree_sha256": tree_hash,
              "dependencies_lock_sha256": sha256(lock_path), "cmake_cache_sha256": sha256(cache_path)}
    for field, fingerprint in actual.items():
        if info.get(field) != fingerprint:
            raise ValueError(f"require_clean_build: build-info {field} mismatch; rebuild before running")
    if info.get("source_file_count") != file_count:
        raise ValueError("require_clean_build: source file count mismatch")
    if info.get("build_type") != environment.get("cmake_build_type"):
        raise ValueError("require_clean_build: build type mismatch")
    if environment["compiler"].get("returncode") != 0 or info.get("compiler_version") != environment["compiler"].get("stdout"):
        raise ValueError("require_clean_build: compiler identity mismatch")
    if actual["binary_sha256"] != environment["binary_sha256"]:
        raise ValueError("require_clean_build: binary changed after environment capture")
    return {"passed": True, "git_commit": git["commit"], "build_info": str(info_path),
            "build_info_sha256": sha256(info_path), "source_file_count": file_count, **actual}


def make_specs(config, root):
    specs = []
    for instance in config["instances"]:
        inputs = {key: str(path_from_root(instance[key], root)) for key in ("map", "scenario")}
        hashes = {key + "_sha256": sha256(value) for key, value in inputs.items()}
        for n, seed, variant in itertools.product(instance["agent_counts"], config["seeds"], config["variants"]):
            spec = {"instance_id": instance["id"], **inputs, **hashes, "agent_count": n, "seed": seed,
                    "variant": variant["id"], "extra_args": variant.get("extra_args", []),
                    "split": config["split"], "mode": config["mode"],
                    "time_limit_seconds": config["time_limit_seconds"], "max_iterations": config["max_iterations"]}
            specs.append(spec)
    random.Random(config.get("order_seed", 0)).shuffle(specs)
    return specs


def run_batch(config_path, root=ROOT, resume=False, retry_failed=False, dry_run=False):
    root = Path(root).resolve()
    config, config_hash = load_config(config_path, root)
    binary = path_from_root(config["binary"], root)
    if not binary.is_file() or not os.access(binary, os.X_OK):
        raise ValueError(f"binary is missing or not executable: {binary}")
    source_dir = path_from_root(config.get("source_directory", "counterfactual-mapf-lns"), root)
    environment = build_metadata(binary, config, root)
    git = git_metadata(root)
    source_git = git_metadata(source_dir)
    if config.get("require_clean_build", False):
        environment["clean_build_validation"] = validate_clean_build(
            binary, source_dir, config, root, environment, git, source_git)
    specs = make_specs(config, root)
    identity = {"config_sha256": config_hash, "environment": environment,
                "git": git, "source_git": source_git,
                "inputs": [{k: s[k] for k in ("map_sha256", "scenario_sha256")} for s in specs]}
    batch_id = config["name"] + "-" + digest_json(identity)[:16]
    batch_dir = path_from_root(config.get("output_root", "experiments/runs"), root) / batch_id
    if dry_run:
        print(json.dumps({"batch_dir": str(batch_dir), "runs": len(specs), "specs": specs}, indent=2))
        return batch_dir, 0
    if batch_dir.exists():
        if not resume:
            raise ValueError(f"batch already exists: {batch_dir}; use --resume (and --retry-failed if needed)")
        existing = json.loads((batch_dir / "batch.json").read_text())
        if existing["identity"] != identity:
            raise ValueError("existing batch identity differs; refusing resume")
    else:
        batch_dir.mkdir(parents=True, exist_ok=False)
        (batch_dir / "runs").mkdir()
        (batch_dir / "config.json").write_bytes(Path(config_path).read_bytes())
        atomic_json(batch_dir / "batch.json", {"schema_version": 1, "created_at": timestamp(),
                    "config_path": str(Path(config_path).resolve()), "config": config, "config_sha256": config_hash,
                    "identity": identity, "environment": environment, "git": git, "source_git": source_git,
                    "planned_runs": len(specs), "run_order": [digest_json(s) for s in specs]})
    failures = 0
    for index, spec in enumerate(specs, 1):
        if sha256(binary) != environment["binary_sha256"]:
            raise ValueError("binary changed during this batch; refusing to mix builds")
        if any(sha256(spec[key]) != spec[key + "_sha256"] for key in ("map", "scenario")):
            raise ValueError("input changed during this batch; refusing to mix instances")
        run_git, run_source_git = git_metadata(root), git_metadata(source_dir)
        if config.get("require_clean_build", False):
            validation = validate_clean_build(binary, source_dir, config, root, environment, run_git, run_source_git)
            if validation != environment["clean_build_validation"]:
                raise ValueError("require_clean_build: build provenance changed during this batch")
        run_id = digest_json(spec)[:20]
        run_root = batch_dir / "runs" / run_id
        attempts = sorted(run_root.glob("attempt-*/manifest.json"))
        if attempts:
            previous = json.loads(attempts[-1].read_text())
            if previous["status"] == "succeeded":
                prior_dir = attempts[-1].parent
                for name, expected in previous.get("output_sha256", {}).items():
                    if not (prior_dir / name).is_file() or sha256(prior_dir / name) != expected:
                        raise ValueError(f"archived artifact changed: {prior_dir / name}; refusing to resume corrupted results")
                print(f"[{index}/{len(specs)}] resume: {spec['variant']} n={spec['agent_count']} seed={spec['seed']}", flush=True)
                continue
            if not retry_failed:
                failures += 1
                print(f"[{index}/{len(specs)}] {previous['status']}: use --retry-failed to create another attempt", flush=True)
                continue
        attempt = len(attempts) + 1
        run_dir = run_root / f"attempt-{attempt:04d}"
        run_dir.mkdir(parents=True, exist_ok=False)
        command = [str(binary), "--map", spec["map"], "--agents", spec["scenario"],
                   "--agentNum", str(spec["agent_count"]), "--seed", str(spec["seed"]),
                   "--cutoffTime", str(spec["time_limit_seconds"]), "--maxIterations", str(spec["max_iterations"]),
                   *config.get("common_args", []), *spec["extra_args"],
                   "--output", str(run_dir / "results"), "--stats", str(run_dir / "iterations"),
                   "--outputPaths", str(run_dir / "paths.txt")]
        if config.get("decision_log", False):
            command += ["--cfDecisionLog", str(run_dir / "decisions.csv")]
        cwd = path_from_root(config.get("working_directory", str(source_dir)), root)
        record = {"schema_version": 1, "run_id": run_id, "run_dir": str(run_dir), "attempt": attempt,
                  "status": "running", "started_at": timestamp(), "spec": spec, "command": command,
                  "command_shell_display_only": shlex.join(command), "cwd": str(cwd),
                  "config_sha256": config_hash, "environment": environment,
                  "git": run_git, "source_git": run_source_git}
        manifest = run_dir / "manifest.json"
        atomic_json(manifest, record)
        print(f"[{index}/{len(specs)}] {spec['variant']} n={spec['agent_count']} seed={spec['seed']} → {run_dir}", flush=True)
        started = time.monotonic()
        timeout = config.get("watchdog_seconds", max(120, spec["time_limit_seconds"] * 5))
        try:
            # argv execution prevents shell interpolation of paths or user-supplied arguments.
            with (run_dir / "stdout.txt").open("wb") as stdout, (run_dir / "stderr.txt").open("wb") as stderr:
                result = subprocess.run(command, cwd=cwd, stdout=stdout, stderr=stderr, timeout=timeout)
            record["returncode"] = result.returncode
            if result.returncode:
                record["status"] = "process_failed"
            else:
                try:
                    metrics, raw = extract_metrics(run_dir, spec)
                    diagnostic_file = run_dir / "results.diagnostics.json"
                    if diagnostic_file.is_file():
                        diagnostics = json.loads(diagnostic_file.read_text())
                        record["diagnostics"] = diagnostics
                        metrics.update({"diagnostic_" + key: value for key, value in diagnostics.items()
                                        if isinstance(value, (str, int, float)) or value is None})
                    record.update(metrics=metrics, raw_result=raw)
                    paths = run_dir / "paths.txt"
                    content = paths.read_text() if paths.is_file() else ""
                    path_agents = re.findall(r"^Agent\s+(\d+)\s*:\s*\(", content, flags=re.MULTILINE)
                    stdout_content = (run_dir / "stdout.txt").read_text(errors="replace")
                    final_cost = metrics.get("final_flowtime")
                    feasible = (final_cost is not None and final_cost >= 0 and
                                (metrics["final_delay"] is None or metrics["final_delay"] >= 0) and
                                set(map(int, path_agents)) == set(range(spec["agent_count"])) and
                                len(path_agents) == spec["agent_count"] and
                                "Failed to find an initial solution" not in stdout_content)
                    record["status"] = "succeeded" if feasible else "no_solution"
                    record["solution_check"] = {"path_agents": len(path_agents),
                        "method": "exit code + finite nonnegative final cost + nonempty paths for every agent; solver validates paths before writing"}
                except (ValueError, OSError, csv.Error) as exc:
                    record.update(status="invalid_output", error=str(exc))
        except subprocess.TimeoutExpired:
            record.update(status="watchdog_timeout", returncode=None, error=f"outer watchdog {timeout} seconds exceeded")
        except KeyboardInterrupt:
            record.update(status="interrupted", returncode=None)
            raise
        except OSError as exc:
            record.update(status="launch_failed", returncode=None, error=str(exc))
        finally:
            record.update(ended_at=timestamp(), wall_seconds=time.monotonic() - started)
            record["output_sha256"] = {p.name: sha256(p) for p in run_dir.iterdir()
                                      if p.is_file() and p.name != "manifest.json"}
            atomic_json(manifest, record)
        failures += record["status"] != "succeeded"
    print(f"Batch: {batch_dir}\nNon-successful latest attempts: {failures}", flush=True)
    return batch_dir, failures


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--resume", action="store_true")
    parser.add_argument("--retry-failed", action="store_true", help="with --resume, create a new attempt; never overwrite")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    if args.retry_failed and not args.resume:
        parser.error("--retry-failed requires --resume")
    try:
        _, failures = run_batch(args.config, args.root, args.resume, args.retry_failed, args.dry_run)
    except (ValueError, OSError) as exc:
        parser.exit(2, f"error: {exc}\n")
    sys.exit(1 if failures else 0)
