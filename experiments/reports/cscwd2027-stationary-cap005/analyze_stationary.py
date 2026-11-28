#!/usr/bin/env python3
"""Analyze exploratory Stationary 0.05s follow-up vs Confirmation001 Reset and ID Retain."""
import csv, json, hashlib, statistics
from pathlib import Path
from collections import defaultdict

ROOT = Path(__file__).resolve().parents[3]
STAT_ROOT = ROOT / 'experiments/runs/cscwd2027-stationary-cap005'
CONF = ROOT / 'experiments/reports/confirmation-001/analysis/all-runs.csv'
OUT = ROOT / 'experiments/reports/cscwd2027-stationary-cap005/analysis'
BOOT_SEED = 20260920
BOOT_REPS = 10000
HORIZON = 60.0

MAPS = {
    'random-32-32-20.map': ('Random', 0),
    'ost003d.map': ('Ost', 1),
    'Paris_1_256.map': ('Paris', 2),
    'den520d.map': ('Den', 3),
    'warehouse-20-40-10-2-2.map': ('Warehouse', 4),
}

def mapname(p):
    return MAPS[Path(p).name][0]

def delay_at(series, tq):
    last = None
    for t, d in series:
        if t <= tq + 1e-12:
            last = d
        else:
            break
    return last

def auc_to(series, t1=HORIZON):
    first = series[0][0]
    a = first
    b = t1
    if b <= a:
        return 0.0
    # left-step
    d = series[0][1]
    prev = a
    total = 0.0
    for t, val in series:
        if t <= a + 1e-15:
            d = val
            continue
        if t >= b - 1e-15:
            total += d * (b - prev)
            return total
        if t > prev:
            total += d * (t - prev)
            prev = t
            d = val
    total += d * (b - prev)
    return total

def load_iter(path):
    pts = []
    for r in csv.DictReader(path.open()):
        t = float(r['runtime'])
        d = float(r['sum of costs']) - float(r['sum of distances'])
        pts.append((t, d))
    pts.sort()
    cleaned = []
    for t, d in pts:
        if cleaned and abs(cleaned[-1][0] - t) < 1e-15:
            cleaned[-1] = (t, d)
        else:
            cleaned.append((t, d))
    return cleaned

def load_stationary():
    rows = []
    for man in STAT_ROOT.rglob('manifest.json'):
        m = json.loads(man.read_text())
        if m.get('status') != 'succeeded':
            continue
        spec = m['spec']
        series = load_iter(man.parent / 'iterations-LNS.csv')
        diag = json.loads((man.parent / 'results.diagnostics.json').read_text())
        rows.append({
            'policy': 'stationary',
            'map': mapname(spec['map']),
            'scenario': Path(spec['scenario']).name,
            'seed': int(spec['seed']),
            'd15': delay_at(series, 15),
            'd30': delay_at(series, 30),
            'd60': delay_at(series, 60),
            'auc': auc_to(series, 60),
            'init_time': series[0][0],
            'init_delay': series[0][1],
            'memory_mode': diag.get('memory_mode'),
            'hard_resets': diag.get('hard_resets'),
            'path': str(man.parent),
        })
    return rows

def load_confirmation(policies=('base-hard-reset', 'id-retain')):
    # Prefer horizon from all-runs if present; else we will not invent.
    rows_in = list(csv.DictReader(CONF.open()))
    # discover delay columns
    cols = rows_in[0].keys()
    # common names
    cand = {c: c for c in cols}
    out = []
    for r in rows_in:
        if r['variant'] not in policies:
            continue
        # try several column conventions used in this repo
        def pick(*names):
            for n in names:
                if n in r and r[n] not in ('', 'NA', None):
                    return float(r[n])
            return None
        d60 = pick('delay_at_60', 'd60', 'delay_60', 'final_delay', 'sum_of_delays', 'delay')
        d15 = pick('delay_at_15', 'd15', 'delay_15')
        d30 = pick('delay_at_30', 'd30', 'delay_30')
        auc = pick('auc_60', 'auc', 'area_under_curve_delay')
        out.append({
            'policy': 'reset' if r['variant']=='base-hard-reset' else 'id-retain',
            'map': mapname(r['map']),
            'scenario': Path(r['scenario']).name,
            'seed': int(r['seed']),
            'd15': d15, 'd30': d30, 'd60': d60, 'auc': auc,
        })
    return out, list(cols)

def assignment_means(rows, metric):
    by = defaultdict(list)
    for r in rows:
        if r[metric] is None:
            continue
        by[(r['policy'], r['map'], r['scenario'])].append(r[metric])
    out = {}
    for k, vs in by.items():
        out[k] = statistics.mean(vs)
    return out

def map_means(asg, policy, maps_order=('Random','Ost','Paris','Den','Warehouse')):
    out = {}
    for mp in maps_order:
        vals = [v for (p,m,s), v in asg.items() if p==policy and m==mp]
        out[mp] = statistics.mean(vals) if vals else None
        out[mp+'_n'] = len(vals)
    return out

if __name__ == '__main__':
    stat = load_stationary()
    print('stationary succeeded runs', len(stat))
    modes = {r['memory_mode'] for r in stat}
    resets = {r['hard_resets'] for r in stat}
    print('memory_mode', modes, 'hard_resets set', resets)
    conf, cols = load_confirmation()
    print('confirmation cols mentioning delay/auc:')
    for c in cols:
        if any(k in c.lower() for k in ['delay','auc','cost','horizon']):
            print(' ', c)
    print('confirmation loaded', len(conf), 'd60 none', sum(1 for r in conf if r['d60'] is None))
    # If confirmation d60 missing, print a sample row keys only (already printed)
    if stat and all(r['d60'] is not None for r in stat):
        asg = assignment_means(stat, 'd60')
        mm = map_means(asg, 'stationary')
        print('Stationary map D(60) means:', {k: mm[k] for k in ['Random','Ost','Paris','Den','Warehouse']})
