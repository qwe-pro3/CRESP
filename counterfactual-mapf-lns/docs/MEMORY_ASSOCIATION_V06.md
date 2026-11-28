# v0.6: Delta1 occupancy sources for local forgetting

Delta1 narrows the source positions used by Temporal1. It changes the association mask only; Beta storage, two-ID migration, feedback, selection, retention factors, repair and acceptance remain unchanged. It is a structural heuristic, not a demonstrated improvement or an exact constraint-dependency detector.

## Interface

`--memoryAssociation=endpoint|temporal1|delta1` defaults to `endpoint`.
Both scanning modes require actual solver LNS, a TACKLE algorithm and `--memoryMode=id-local`, following the v0.5 validation rules. They do not bind the existing global/local retention values, K, neighborhood size or destroy strategy.
Endpoint takes no old/new snapshots and adds no path scanning or RNG draws. Temporal1 retains its original matching rule. Delta1 reuses the same accepted old/new snapshots; it introduces no extra random draws.

## Definition

For any nonempty path p, write p(t)=p[min(t, length(p)−1)] for every nonnegative integer timestep t, so the goal remains occupied indefinitely.
Each pending accepted-change record r contains its true agent ID and old/new paths, oᵣ and nᵣ. For each current top-K candidate i not already in the actual changed-ID set C, Delta1 adds i iff some record whose ID is in C and some u≥0 satisfy

```
o_r(u) != n_r(u)
and there is t >= 0 with |t-u| <= 1
and p_i(t) is either o_r(u) or n_r(u).
```

Both the released old vertex and the added new vertex matter. Compare old and new **at the same timestep** before matching the candidate; subtracting their spatial vertex sets would incorrectly remove timing shifts.
Shared prefixes, suffixes, intermediate occupancy and permanent common goals cannot be sources at timesteps where old and new agree. A candidate can still match a vertex appearing elsewhere in both paths if its occupancy changed at the particular source timestep.
The implementation scans source u from 0 through H inclusive, with H=max(length(pᵢ), length(oᵣ), length(nᵣ)), and checks candidate u, u+1 and u−1 when nonnegative. Beyond this finite horizon all three occupancies are constant; any later witness already appears in the scanned range. The bound also supports generic component-test paths with different old/new goals, although accepted paths for one MAPF agent share a goal.

Actual candidates in C remain affected regardless of whether their old/new infinite occupancies differ. This preserves v0.5's actual-path-change identity semantics, including changed sequence lengths. Only actual C supplies source records; an added candidate never becomes a second-hop source.

For the **same candidate paths and pending records**, every Delta1 witness is a Temporal1 witness using the same old or new source, hence

```
(C intersect top-K) subset Delta1 affected IDs subset Temporal1 affected IDs.
```

The same-state row-or-column mask and lost residual mass therefore cannot increase under Delta1. This is not a monotonic statement about separate solver runs: changed decisions can alter later paths, observations and events.

## Unchanged event and feedback semantics

The [v0.5 event contract](MEMORY_ASSOCIATION_V05.md) remains in force. Feedback from a real repair is assigned to the old executed-cell context before changed paths are recorded. Initialization and neighborhood-generation failure create no labels. Equal-cost CBS acceptance can create actual path-change records despite a zero improvement label.
Every accepted old/new pair is retained by value until the next actual preparation. Repeated changes, including A→B→A, are evaluated per record and unioned; they are not collapsed into the net first-old/last-new difference.
Pass actual C union affected candidates to the existing memory preparation. Keep actual nonempty C even if the expanded candidate set is empty or all changed IDs are outside top-K. ID migration precedes the existing local/global discount, and a cell incident to two affected IDs receives its local factor once.
Clear pending IDs and records only after this preparation, including outside-top-K intents or decisions whose neighborhood later fails. Full-neighborhood bypass can accumulate records. Termination does not force their consumption. Delta1 changes none of these operations.

## Diagnostics and cost

Schema 6 permits `memory_association_mode="delta1"`; all earlier fields and denominators are retained. Delta1 has the same event, snapshot, pending-record, mask-count and timer semantics as Temporal1, documented in v0.5. No new counters are introduced.
`association_affected_candidates` includes actual changed candidates; `association_added_candidates` excludes them. Structural `association_masked_cells` counts 2Ka−a² even for prior-only cells. It is not the amount of evidence actually discounted.
Mask construction is included in `selection_runtime`; accepted snapshot copying is included in total search time and recorded separately as `association_snapshot_runtime`.
Worst-case matching remains O(K c H), where c is the number of pending records, with early exit per candidate. Snapshot storage is proportional to all pending old/new path lengths. No claim of zero overhead, complete affected-constraint detection or stationary unmarked rewards follows.

## Focused checks

`tests/test_path_change_association.cpp` retains prior tests and adds old-only/new-only changed occupancy, common occupancy exclusion, pure timing shifts, goal clamping, one-hop expansion, repeated records, outside-top-K sources and actual endpoint preservation. Independent timestep-pair enumeration checks 2,000 deterministic arbitrary path triples; 500 generated full masks check the oracle union, candidate order, actual-source restriction and Temporal1 subset relation. Arbitrary occupancy sequences test the helper's general definition; separate legal MAPF fixtures test solver paths.
`tests/test_delta_association_solver.py` checks frozen-v0.5 compatibility for original endpoint memory modes, stationary TACKLE, Roulette, ADDRESS and Temporal1; repeated Delta1 paths/counters; a real nonempty expansion and evidence discount; the first shared event's same-state mask relation; K=0, initialization and full-neighborhood pending accounting; and CLI rejection. Reports retain commands, parsed traces/paths, diagnostics, source hashes and binary/build identity.
These checks establish semantics and compatibility, not performance. Development validation uses small temporary fixtures and does not substitute for a frozen experimental protocol.
