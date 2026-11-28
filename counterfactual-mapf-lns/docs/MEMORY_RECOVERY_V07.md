# v0.7: capped same-pair history recovery

This prototype adds a finite recovery path between Endpoint Local memory and
ID-Retain.  It is an algorithm candidate, not a demonstrated performance
improvement.  The upstream snapshot and corrected baseline remain separate.

## Interface and admissible configuration

Select the candidate with `--memoryMode=id-capped-recovery` and set
`--memoryRecoveryCap` to a finite nonnegative value.  The development value is
fixed at `2`; it was not fitted to benchmark outcomes.  Recovery requires LNS,
a non-stationary TACKLE algorithm, endpoint association, and
`--memoryDecay=1`.  `memoryLocalDecay` supplies the Local channel's endpoint
retention and remains in `[0,1]`.

The mode introduces no random stream.  It changes the Beta parameters read by
the existing Thompson sampler.  Candidate construction, intent selection,
repair, accepted-path event timing, feedback labels, and top-K membership stay
unchanged.  Other memory modes keep their schema-6 numerical path.

## Two ledgers and effective posterior

For every active ordered identity pair `(i,j)`, the memory stores Local
residuals `L+`, `L-` and undiscounted Retain residuals `R+`, `R-`, all initially
zero outside the shared Beta(1,1) prior.  A completed repair writes the same
binary outcome to both ledgers.  ID migration, eviction, and re-entry act on
both together.  At the next preparation, an accepted endpoint event multiplies
the Local success and failure residuals of every incident row or column by the
configured local retention; it leaves Retain unchanged.  Consequently each
active component must satisfy `0 <= L <= R`.

For one queried pair, let `d+=R+-L+`, `d-=R--L-`, and `b=d++d-`.  Given cap
`kappa`, the recovered fraction is zero when `b=0` and otherwise
`rho=min(1,kappa/b)`.  Thompson sampling and selector diagnostics use

```
effective_success = L+ + rho*d+
effective_failure = L- + rho*d-
Beta(1 + effective_success, 1 + effective_failure).
```

Feedback still updates only the two source ledgers; no third effective table is
stored and no unexecuted action receives a label.  Recovery stays within the
same ordered identity pair and never preserves pairs after either endpoint has
left top-K.

`kappa=0` is exactly Endpoint Local under the same candidate/event/RNG history.
An infinite component-level cap, or a finite cap exceeding every encountered
gap, is exactly ID-Retain for selection.  The public CLI deliberately requires
a finite cap; semantic tests use the component endpoint directly and a very
large finite solver cap.  Fixed-iteration tests establish trajectory equality;
separate wall-time processes need not stop at the same iteration.

## Diagnostics and accounting

Recovery runs emit schema 7.  In addition to the earlier selection, repair,
association, timing, and Local aggregate fields, the record contains Local and
Retain success/failure current and discarded ledgers, Local discounted
components, current component gaps, borrowed components, and the sum/minimum/
maximum of query `rho`.  Query counts partition zero-gap, full-recovery
(`0<b<=kappa`), and genuinely capped (`b>kappa`) branches.  Invariant count and
maximum violation expose `R<L` errors.

The validator checks, separately by outcome,

```
observations = Local current + Local discarded + Local discounted
observations = Retain current + Retain discarded,
```

as well as gap identities, query partition, cap bounds, rho bounds, command
identity, endpoint association, and zero invariant violations.  A formal
mechanism claim requires positive borrowed evidence and at least one genuinely
capped query; full-recovery queries alone only show local Retain endpoints.

## Validation and claim limits

Component checks cover proportional restoration, fractional and tiny positive
gaps, exact endpoints, two-axis migration, eviction, re-entry, and configuration
errors.  Real-solver checks cover repeatability, ledger validation, nonzero
borrowing, a genuinely capped small-cap fixture, initializer/K=0 behavior, CLI
rejection, and fixed-iteration Local/Retain endpoint trajectories.  Legacy
Endpoint modes are compared with the frozen v0.4 binary.

These checks establish implementation semantics.  They do not show that
discounted history predicts later repair outcomes, that cost lies between the
two endpoint policies, or that the extra ledger improves wall-time performance.
