# Corrected baseline contract

This revision corrects the public upstream implementation before direction A is evaluated. The upstream reference is commit `02f091a3d3d4124c81bed2e0c173bba38fa43bf4`. These changes are shared by experimental treatments; their effects must not be reported as gains from the new algorithm.

## Repair feedback

`LNS::updateSeedReward(improved, improvement)` runs once after a PP, CBS, or EECBS repair has accepted its solution or restored the previous paths. A Bernoulli success requires both a completed repair and strictly lower neighborhood cost. Timeout, incomplete PP, no solution, rejected solution, and equal cost receive failure feedback. The initializer does not update the seed bandit. Previously PP updated before checking completeness, and CBS/EECBS did not update the seed bandit.

A failed neighborhood-generation attempt still receives no posterior update, preserving the original conditional learning target. It increments `num_of_neighbor_failures` and gets an unchanged-cost iteration record. `maxIterations` therefore bounds all LNS attempts, including those that cannot form a neighborhood. Selection indices are cleared before each attempt, preventing an unrelated attempt from updating an old selection. Old paths are saved for every repair backend.

## Selection and state

- Standalone roulette and TACKLE roulette use the same selector and `sum_of_costs - sum_of_distances`. A half-open random threshold gives zero-delay agents zero probability. A zero-delay solution ends the optimization loop.
- Random-walk expansion continues from the selected set element's actual agent ID, rather than its ordinal position.
- TACKLE tabu first selects exactly one positively delayed, non-tabu agent. Once a pass has exhausted such agents it clears the tabu set and starts a new pass. The selected agent falls back to its observational choice when outside top-K.
- Default TACKLE uses a per-instance top-K vector, a K-by-K rank-indexed table, and full reset when the ordered top-K IDs change. No local static state is shared between LNS instances. The upstream priority-queue tie behavior is retained.
- **The `tackle-*-stationary` legacy option now has an explicit, safe definition: rank-context sharing without reset.** Both posterior reads and writes use `(intent rank, action rank)`. It does not mean preservation by agent identity and must not be labeled as the ID-preservation ablation for direction A. The broken upstream combination of agent-ID reads and rank writes cannot support a meaningful comparison.
- K is validated as a nonnegative integer and capped at the actual agent count. TACKLE K=0 is a purely observational selector (constant intent falls back to the most delayed agent); ADDRESS and other top-K selectors require positive K. Loaded instance agent count, rather than the possibly omitted `--agentNum`, sizes internal arrays.

## Randomness and configuration

LNS stores a generator seeded by the CLI seed. ADDRESS/TACKLE Beta sampling and other existing C++ distribution draws reuse it; no per-call `random_device` is used. The C RNG used by the existing shuffle and walk code is also initialized from the CLI seed. The InitLNS adaptive generator uses `seed XOR 0x9e3779b9`. This provides seeded streams within the configured implementation; it does not promise identical random trajectories across different algorithms, platforms, or time-limited runs. The legacy PIBT family still constructs its own fixed seed zero generators.

`neighborSize` is honored and capped at the agent count. Adaptive size sampling is restored when `neighborCandidateSizes > 0`, with arms 2, 4, ..., capped at the agent count. Fixed RandomWalk does not sample these arms. Zero size arms preserve the configured fixed size. Candidate counts outside 0..9 and invalid sizes, time limits, iteration limits, K, and negative CLI seeds are rejected.

Corrected defaults are `algorithm=tackle-roulette`, `destroyStrategy=RandomWalk`, `k=32`, `neighborSize=8`, `neighborCandidateSizes=0`, and `maxIterations=INT_MAX`. Explicit `maxIterations=0` still runs only initialization; explicit `destroyStrategy=Adaptive,b=canonical` still selects the canonical ALNS behavior. Formal experiments must pass all settings explicitly. The raw imported upstream revision remains the route for reproducing uncorrected defaults and defects.

## Validation targets

Use complete solver runs to check: repeated fixed-iteration paths with identical seed; PP rejection and timeout rollback; seed posterior counts matching actual accepted repairs; standalone roulette versus observational TACKLE with K=0; stationary high-ID safety when K is small; tabu valid-ID fallback; K=0/K>m boundaries; zero-delay exit; `neighborSize` sweeps; and adaptive size arms. Check valid, collision-free paths and monotonic costs, not merely successful process exit. Fixed wall-time performance needs repeated seeds and separate measurement from deterministic semantic tests.

This change does not claim to audit or repair every upstream experimental selector (e.g. Normal/UCB or location-based policies). Their unrelated modeling and indexing behavior should be audited before research use.
