# CRESP: Evaluating Experience Retention for Collaborative Multi-Robot Path Repair

This repository accompanies the CSCWD 2027 short paper:

**CRESP: Evaluating Experience Retention for Collaborative Multi-Robot Path Repair**

Feng Miao, Junwen Ding, and Zhipeng Lü\*  
School of Computer Science and Technology, Huazhong University of Science and Technology, Luoyu Road 1037, 430074, Wuhan, China  
\* Corresponding author: Zhipeng Lü (zhipeng.lv@hust.edu.cn)

CRESP is not a new MAPF solver. It is an empirical evaluation of experience-retention and seed-selection policies on a shared, corrected anytime LNS backend. The compared policies are: ordered-list reset (Reset), identity-aligned retention (ID Retain), two path-triggered discounting rules (Uniform and Local), the published ADDRESS selector, a table-free delay-proportional sampler (Roulette), a no-reset rank-index control (Stationary), and an exploratory adaptive mix of ID Retain and Roulette (A-CRESP). Local is an ablation and is not recommended as a default. Stationary in this package uses rank-index table updates in the shared corrected framework; it is not a bit-exact reproduction of official TACKLE Stationary. A-CRESP uses fixed λ = 0.2 and ε = 0.1, chosen a priori and not tuned on the test set.

Repository: https://github.com/qwe-pro3/CRESP

Public instances: https://movingai.com/benchmarks/mapf.html

## Layout

- `paper/` — IEEE conference manuscript (`main.tex`), bibliography, compiled `main.pdf`, TikZ/PDF figures, and frozen summary tables in `paper/data/`
- `counterfactual-mapf-lns/` — C++ source for the shared corrected backend and the CRESP seed policies (built as `tackle`)
- `scripts/` — dependency bootstrap, build helpers, and the experiment runner
- `tests/` — C++ unit tests for table migration, selectors, and configuration order
- `experiments/configs/` — protocols for the frozen 300-run Confirmation001 study and the exploratory follow-ups (A-CRESP, 0.6-second repair cap, Stationary)
- `experiments/reports/` — supplementary summary files used to produce the paper's tables and intervals (raw multi-GB solver traces are not included)
- `maps/` — place MovingAI map and scenario files here (see `maps/README.md`); the files themselves are not redistributed

Figures and tables in the paper can be inspected from `paper/data/` and the compiled `paper/main.pdf`.

## Build the paper PDF

From `paper/`:

```bash
bash build.sh
```

Requirements: `pdflatex`, `bibtex`, IEEEtran, TikZ, `algorithm`/`algpseudocode`, and Python 3 with matplotlib.

To regenerate the single-column relative \(D(60)\) chart from the frozen summary tables:

```bash
python3 make_figures.py
```

By default this does **not** regenerate Fig. 2, the frozen anytime-plus-inventory figure. Pass `--rebuild-anytime` only if you intentionally want to rebuild that figure (the bytes may change even if the layout does not).

## Build the solver

The solver needs CMake, a C++14 compiler, Boost 1.81.0 (`program_options`, `filesystem`, `system`), and Eigen 3.4.0 (bundled under `counterfactual-mapf-lns/inc/eigen3`). The helper scripts download pinned CMake/Boost versions into `.deps/`:

```bash
bash scripts/bootstrap.sh
bash scripts/build.sh
./build/tackle --help
```

See `scripts/BUILD.md` for options. You can also configure CMake yourself against a system Boost, using `-DTACKLE_USE_BUNDLED_EIGEN=ON` (the default).

A short smoke test, using the example map shipped with the upstream code:

```bash
./build/tackle \
  -m counterfactual-mapf-lns/Paris_1_256.map \
  -a counterfactual-mapf-lns/Paris_1_256-random-1.scen \
  --agentNum=100 -t 5 --seed=0 --maxIterations=1000000 \
  --solver=LNS --initAlgo=PP --replanAlgo=PP --sipp=1 \
  --destroyStrategy=RandomWalk --k=32 --neighborSize=8 \
  --repairTimeLimit=0.05 --initLNS=1 --neighborCandidateSizes=0 \
  --algorithm=roulette --memoryAssociation=endpoint
```

## Policies and experiment protocols

All policies in the paper share the common backend flags:

```
--solver=LNS --initAlgo=PP --replanAlgo=PP --sipp=1
--destroyStrategy=RandomWalk --k=32 --neighborSize=8
--screen=0 --initLNS=1 --neighborCandidateSizes=0
```

The initial 300-run study uses `--repairTimeLimit=0.05`. A follow-up uses `--repairTimeLimit=0.6`. The 0.6-second cap is the published-TACKLE-like setting under this shared corrected backend (official TACKLE uses a budget-proportional cap of `time_limit/100`). It is not a reproduction of the official unmodified TACKLE binary. Reset in this package is a corrected hard-reset baseline, not a reproduction of the published TACKLE numbers.

Policy-specific flags:

| Paper name | `--algorithm` | Memory flags |
|---|---|---|
| Reset | `tackle-roulette` | `--memoryMode=hard-reset --cfSelectionMode=thompson --memoryAssociation=endpoint` |
| ID Retain | `tackle-roulette` | `--memoryMode=id-retain --cfSelectionMode=thompson --memoryAssociation=endpoint` |
| Uniform | `tackle-roulette` | `--memoryMode=id-decay --memoryDecay=0.9 --cfSelectionMode=thompson --memoryAssociation=endpoint` |
| Local | `tackle-roulette` | `--memoryMode=id-local --memoryDecay=1 --memoryLocalDecay=0.9 --cfSelectionMode=thompson --memoryAssociation=endpoint` |
| ADDRESS | `bernoulie` | `--memoryAssociation=endpoint` |
| Roulette | `roulette` | `--memoryAssociation=endpoint` |
| Stationary | `tackle-roulette-stationary` | `--cfSelectionMode=thompson --memoryAssociation=endpoint` |
| A-CRESP | `a-cresp` | `--memoryMode=id-retain --cfSelectionMode=thompson --memoryAssociation=endpoint --acrespLambda=0.2 --acrespEpsilon=0.1` |

Experiment protocols (60-second wall-clock budget, including initialization; two solver seeds `{0,1}`; the same 25 held-out MovingAI assignments):

- `experiments/configs/confirmation001-time60-test.json` — 300 frozen runs of the six base policies at the 0.05-second repair cap
- `experiments/configs/cscwd2027-acresp-time60-cap005-test.json` — 50 exploratory A-CRESP runs at the 0.05-second cap
- `experiments/configs/cscwd2027-stationary-cap005-time60-test.json` — 50 exploratory Stationary runs at the 0.05-second cap
- `experiments/configs/cscwd2027-cap06-time60-test.json` — 200 exploratory runs of Reset, ID Retain, Roulette, and A-CRESP at the 0.6-second cap

Maps and scenarios must be downloaded from MovingAI and placed under `maps/` as described in `maps/README.md`. Replaying the 600 runs requires a complete local build and is not needed to inspect the paper's tables and figures. The runner is `scripts/run_experiments.py`.

## License

This reproduction package is released under the MIT License (see `LICENSE`). The solver is based on the public MAPF-LNS implementation and on the TACKLE / ADDRESS research code; Eigen 3.4.0 headers are bundled for a pinned build.
