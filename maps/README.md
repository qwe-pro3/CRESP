# MovingAI maps and scenarios

This folder is intentionally empty in the public repository. The Confirmation001 study uses public MovingAI MAPF benchmark files, which should be downloaded from:

https://movingai.com/benchmarks/mapf.html

Place the following files here (names must match) before replaying the 300-run protocol in `experiments/configs/confirmation001-time60-test.json`.

Maps:

- `random-32-32-20.map` (300 agents)
- `ost003d.map` (600 agents)
- `Paris_1_256.map` (1000 agents)
- `den520d.map` (700 agents)
- `warehouse-20-40-10-2-2.map` (1000 agents)

Scenarios (held-out start--goal assignments used in the paper):

- `random-32-32-20-random-6.scen` through `random-32-32-20-random-13.scen`
- `ost003d-random-6.scen` through `ost003d-random-13.scen`
- `Paris_1_256-random-6.scen` through `Paris_1_256-random-8.scen`
- `den520d-random-6.scen` through `den520d-random-8.scen`
- `warehouse-20-40-10-2-2-random-6.scen` through `warehouse-20-40-10-2-2-random-8.scen`

Do not add raw Confirmation001 solver traces to this folder. A small example map shipped with the upstream TACKLE code remains in `counterfactual-mapf-lns/` for a short smoke test.

The same maps and held-out scenarios are also used for the exploratory A-CRESP, 0.6-second repair-cap, and Stationary follow-ups.
