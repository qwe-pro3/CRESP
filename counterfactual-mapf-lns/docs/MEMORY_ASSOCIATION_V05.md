# v0.5: temporal occupancy association for local forgetting

This prototype changes only the set of IDs used by the existing local-forgetting mask.
It is an occupancy heuristic, not an observed change in an agent's repair reward or a demonstrated improvement.

## Interface and compatibility

`--memoryAssociation=endpoint|temporal1` defaults to `endpoint`.
`temporal1` requires `--solver=LNS`, an actual non-stationary TACKLE seed algorithm, and `--memoryMode=id-local`.
The existing global/local retention validation remains in force; the association option does not bind their values.
The development treatment uses global retention 1 and local retention .9, with fixed RandomWalk neighborhoods of size 8.
The CLI does not restrict neighborhood size, K, or destroy strategy further.

Endpoint mode retains the prior accepted-ID mask, takes no path snapshots and consumes no additional RNG draws.
It adds inexpensive mask diagnostics, so fixed-time throughput is not asserted identical to v0.4.
The Beta storage, migration, reward, observation target, selector, repair and acceptance code are unchanged.

## Event and mask semantics

Let C be the distinct agent IDs whose accepted paths actually changed since the last TACKLE preparation.
Every changed agent produces a value-owned pair of old/new vertex sequences in temporal1 mode.
An agent can have several records if multiple accepted changes occur before the next preparation.
Equal-cost CBS acceptance can produce a change event; rejected/rolled-back repairs and initialization cannot.

At the next actual preparation, T is the current top-K ID set and A initially contains C intersect T.
For each other i in T, add i if its current incumbent path shares a vertex with any stored old/new path of an agent in C at path timesteps differing by at most 1.
Both paths remain at their goals after arrival. The helper checks offsets -1, 0 and +1 through one step beyond the later arrival; later occupancy is constant.
Only actual C supplies source paths, including sources outside T. Added candidates do not propagate the expansion.
Both old and new paths matter: the old path can expose released occupancy constraints absent from the new path.

The caller passes C union A to the unchanged memory preparation. Actual C is retained even if C intersect T and A are empty, preserving the existing global-discount event.
ID migration occurs first; local retention then applies once to each cell with either endpoint in A.
Two affected endpoints do not square the retention factor. Multiple pending records are unioned into one consumed event.
Unmarked cells retain the existing global retention factor.

Pending IDs and records clear immediately after preparation, even when the observational intent is outside top-K or neighborhood generation later fails.
No-repair decisions create no learning label. Termination does not force a final preparation.
The full-neighborhood shortcut can repair without calling the TACKLE selector; its accepted records accumulate until a future preparation or remain pending at termination.

## Diagnostics, schema 5

All earlier fields remain. Actual `path_change_events` and `pending_changed_agents` retain their original meanings.

| Field | Meaning |
|---|---|
| `memory_association_mode` | `endpoint` or `temporal1` |
| `association_events` | Preparations consuming nonempty actual C |
| `association_candidates` | Sum of current K over those events |
| `association_changed_candidates` | Sum of the sizes of C intersect T |
| `association_affected_candidates` | Sum of the sizes of A |
| `association_added_candidates` | Affected minus changed candidate totals |
| `association_masked_cells` | Sum of structural OR-mask sizes 2Ka-a², where a is the size of A |
| `association_runtime` | Mask construction/counting time, included in `selection_runtime` |
| `association_snapshot_runtime` | Accepted-path snapshot copying time, included in total search time but outside selection/repair timers |
| `pending_association_records` | Unconsumed old/new pairs; may exceed distinct pending actual IDs |

Endpoint diagnostics describe the structural accepted-ID mask even under hard-reset or retention controls; they do not assert those modes applied a local discount.
Endpoint added candidates, snapshot time and pending record count are zero.
Non-TACKLE controls report endpoint and zero association counters/timers.
Structural masked cells include prior-only cells and are not the number of positive-evidence cells actually discounted.
Association timing excludes the existing memory migration/discount work; the selection timer already includes both.

The reference implementation scans O(K c H) positions in the worst case, with early exit after association is found.
Here c counts pending records and H bounds their/current path lengths. Snapshot storage is proportional to the retained old/new lengths.
No claim of negligible overhead, causal dependency, or stationary reward outside the mask follows from these diagnostics.

## Focused validation

`test_path_change_association` covers a collision-free 2x4 old-path witness, new occupancy, legal following, goal residence, one-hop expansion, outside-C sources, snapshot ownership, accumulated records, empty events, migration and once-only two-axis forgetting.
`tests/test_association_solver.py` checks default/explicit endpoint compatibility with frozen v0.4 across all four memory modes, legacy stationary, ADDRESS and Roulette; temporal repeatability and actual added-mask coverage; initialization/full-neighborhood pending behavior; K=0 consumption without labels; and invalid CLI combinations.
The tests use temporary small maps and independently validate final paths. Their success establishes implementation behavior, not benchmark benefit.
