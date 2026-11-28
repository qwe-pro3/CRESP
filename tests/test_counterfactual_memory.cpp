#include "CounterfactualMemory.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}
void close(double actual, double expected, const char* message)
{
    require(std::abs(actual - expected) < 1e-10, message);
}
void conserve(const CounterfactualMemory& memory)
{
    const auto& stats = memory.stats();
    close(memory.evidence() + stats.discarded_evidence + stats.discounted_evidence,
          static_cast<double>(stats.observations),
          "every observation must remain, be evicted, or be discounted exactly once");
    require(stats.successes <= stats.observations, "successes cannot exceed observations");
}

int main()
{
    using Memory = CounterfactualMemory;
    Memory retained;
    retained.configure(Memory::Mode::IdRetain);
    retained.prepare({5, 9, 2}, {});
    retained.observe(2, 0, true); // (intent 2, action 5)
    retained.observe(0, 1, false); // (intent 5, action 9)
    retained.prepare({9, 5, 2}, {5});
    close(retained.cell(2, 1).alpha, 2, "both axes must follow IDs");
    close(retained.cell(1, 0).beta, 2, "failure evidence must follow IDs");
    close(retained.cell(2, 0).alpha, 1, "rank slot must not inherit wrong identity");
    retained.prepare({9, 7, 2}, {});
    close(retained.evidence(), 0, "pairs containing evicted IDs must be discarded");
    close(retained.cell(1, 1).alpha, 1, "new ID uses prior");

    Memory hard;
    hard.prepare({5, 9}, {});
    hard.observe(0, 1, true);
    hard.prepare({5, 9}, {5});
    close(hard.evidence(), 1, "hard baseline ignores changed paths if ranks unchanged");
    hard.prepare({9, 5}, {});
    close(hard.evidence(), 0, "hard baseline resets on rank change");
    require(hard.stats().hard_resets == 1, "initial allocation is not a reset");

    Memory local;
    local.configure(Memory::Mode::IdLocal, .9, .25);
    local.prepare({5, 9}, {});
    local.observe(0, 1, true);
    local.observe(1, 0, false);
    local.observe(1, 1, true);
    local.prepare({5, 9}, {});
    close(local.evidence(), 3, "failed repair must not cause structural forgetting");
    local.prepare({9, 5}, {5});
    close(local.cell(1, 0).alpha, 1.25, "affected intent gets local decay after remapping");
    close(local.cell(0, 1).beta, 1.25, "affected action gets local decay after remapping");
    close(local.cell(0, 0).alpha, 1.9, "unaffected pair uses global decay");
    close(local.stats().discounted_evidence, 1.6, "evidence loss accounting");
    local.prepare({9, 5}, {});
    close(local.evidence(), 1.4, "caller clearing the event prevents another discount");

    Memory uniform;
    uniform.configure(Memory::Mode::IdDecay, .5);
    uniform.prepare({5, 9}, {});
    uniform.observe(1, 1, true);
    uniform.prepare({5, 9}, {100});
    close(uniform.cell(1, 1).alpha, 1.5, "global context change also discounts surviving pairs");

    Memory rank;
    rank.configure(Memory::Mode::RankRetain);
    rank.prepare({5, 9}, {});
    rank.observe(0, 1, true);
    rank.prepare({9, 5}, {});
    close(rank.cell(0, 1).alpha, 2, "legacy stationary is explicitly rank based");

    Memory empty;
    empty.prepare({}, {});
    close(empty.evidence(), 0, "K=0 has no evidence");
    empty.prepare({42}, {});
    empty.observe(0, 0, true);
    empty.prepare({}, {});
    close(empty.evidence(), 0, "shrinking candidate set remains safe");

    // Candidate count changes retain only the intersection of both ID axes.
    // A returning candidate starts fresh; this class deliberately has no cache
    // of evicted identities.
    Memory resized;
    resized.configure(Memory::Mode::IdRetain);
    resized.prepare({5, 9}, {});
    resized.observe(0, 0, true);
    resized.observe(0, 0, true);
    resized.observe(0, 1, false);
    resized.observe(1, 1, true);
    conserve(resized);
    resized.prepare({7, 9, 5}, {});
    close(resized.cell(2, 2).alpha, 3, "growing K preserves self-pair success evidence");
    close(resized.cell(2, 1).beta, 2, "growing K preserves cross-pair failure evidence");
    close(resized.cell(1, 1).alpha, 2, "unchanged ID survives candidate growth");
    for (std::size_t index = 0; index < resized.ids().size(); ++index)
    {
        close(resized.cell(0, index).alpha, 1, "new intent row has a fresh success prior");
        close(resized.cell(0, index).beta, 1, "new intent row has a fresh failure prior");
        close(resized.cell(index, 0).alpha, 1, "new action column has a fresh success prior");
        close(resized.cell(index, 0).beta, 1, "new action column has a fresh failure prior");
    }
    require(resized.stats().new_cells == 9, "2-to-3 growth creates five additional cells");
    require(resized.stats().migrated_cells == 4, "2-to-3 growth retains four cells");
    conserve(resized);
    resized.prepare({5, 7}, {});
    close(resized.cell(0, 0).alpha, 3, "shrinking K keeps surviving evidence by ID");
    close(resized.evidence(), 2, "shrinking K discards only evicted pairs");
    close(resized.stats().discarded_evidence, 2, "eviction counts success and failure evidence");
    conserve(resized);
    resized.observe(0, 1, false);
    resized.prepare({9, 7, 5}, {});
    close(resized.cell(0, 0).alpha, 1, "returning ID must not recover evicted evidence");
    close(resized.cell(2, 0).beta, 1, "returning action must not recover old failures");
    close(resized.cell(2, 1).beta, 2, "newer evidence survives another two-axis migration");
    close(resized.evidence(), 3, "regrowth retains surviving evidence without duplication");
    require(resized.stats().new_cells == 14, "returning ID allocates five fresh cells");
    require(resized.stats().migrated_cells == 12, "migration counts retained cells across resizes");
    require(resized.stats().observations == 5 && resized.stats().successes == 3,
            "migration must not add observations or successes");
    conserve(resized);
    resized.prepare({}, {});
    close(resized.stats().discarded_evidence, 5, "K=0 accounts for all remaining evidence");
    require(resized.stats().rank_changes == 4 && resized.stats().hard_resets == 0,
            "ID resizing changes candidate vectors without hard resets");
    conserve(resized);

    // The endpoints describe interpretable ablations: lambda=0 removes all
    // empirical evidence, while lambda=1 performs identity migration alone.
    for (auto mode : {Memory::Mode::IdDecay, Memory::Mode::IdLocal})
        for (double factor : {0.0, 1.0})
        {
            Memory endpoint;
            endpoint.configure(mode, factor, factor);
            endpoint.prepare({5, 9}, {});
            endpoint.observe(0, 0, true);
            endpoint.observe(1, 0, false);
            endpoint.observe(1, 1, false);
            endpoint.prepare({5, 9}, {});
            close(endpoint.evidence(), 3, "even zero retention must wait for a changed state");
            endpoint.prepare({9, 5}, {5, 9});
            close(endpoint.cell(1, 1).alpha, 1 + factor, "endpoint success evidence after migration");
            close(endpoint.cell(0, 1).beta, 1 + factor, "endpoint failure evidence after migration");
            close(endpoint.evidence(), 3 * factor, "endpoint total retained evidence");
            close(endpoint.stats().discounted_evidence, 3 * (1 - factor), "endpoint lost evidence");
            const auto expected_discounts = factor == 0 ? 3u : 0u;
            require(endpoint.stats().discounted_cells == expected_discounts,
                    "only cells with evidence and actual forgetting count as discounted");
            endpoint.prepare({9, 5}, {5, 9});
            require(endpoint.stats().discounted_cells == expected_discounts,
                    "prior-only cells and lambda=1 must not accumulate phantom discounts");
            conserve(endpoint);
        }

    Memory selective;
    selective.configure(Memory::Mode::IdLocal, 1, 0);
    selective.prepare({5, 9}, {});
    for (std::size_t row = 0; row < 2; ++row)
        for (std::size_t col = 0; col < 2; ++col)
            selective.observe(row, col, true);
    selective.prepare({5, 9}, {5});
    close(selective.cell(1, 1).alpha, 2, "global lambda=1 fully retains unaffected evidence");
    close(selective.evidence(), 1, "local lambda=0 removes the union of affected row and column");
    require(selective.stats().discounted_cells == 3, "affected diagonal must be discounted once");
    conserve(selective);

    Memory duplicate_ids, unique_ids;
    for (Memory* memory : {&duplicate_ids, &unique_ids})
    {
        memory->configure(Memory::Mode::IdLocal, .8, .3);
        memory->prepare({5, 9}, {});
        memory->observe(0, 0, true);
        memory->observe(0, 1, false);
        memory->observe(1, 0, true);
        memory->observe(1, 1, false);
    }
    duplicate_ids.prepare({9, 5}, {5, 5, 5});
    unique_ids.prepare({9, 5}, {5});
    for (std::size_t row = 0; row < 2; ++row)
        for (std::size_t col = 0; col < 2; ++col)
        {
            close(duplicate_ids.cell(row, col).alpha, unique_ids.cell(row, col).alpha,
                  "duplicate changed IDs must not multiply success forgetting");
            close(duplicate_ids.cell(row, col).beta, unique_ids.cell(row, col).beta,
                  "duplicate changed IDs must not multiply failure forgetting");
        }
    require(duplicate_ids.stats().discounted_cells == unique_ids.stats().discounted_cells,
            "duplicate changed IDs must not inflate discounted-cell counts");
    close(duplicate_ids.stats().discounted_evidence, unique_ids.stats().discounted_evidence,
          "duplicate changed IDs must not inflate discounted evidence");
    conserve(duplicate_ids);
    conserve(unique_ids);

    // Conservation also holds when prior discounts and subsequent eviction are
    // combined, including a transition to an empty candidate set.
    Memory lifecycle;
    lifecycle.configure(Memory::Mode::IdLocal, .8, .3);
    lifecycle.prepare({5, 9, 2}, {});
    lifecycle.observe(0, 1, true);
    lifecycle.observe(1, 2, false);
    lifecycle.observe(2, 2, true);
    lifecycle.prepare({2, 5, 9}, {5});
    conserve(lifecycle);
    lifecycle.observe(0, 1, false);
    lifecycle.prepare({5, 2, 7}, {9});
    require(lifecycle.stats().discarded_evidence > 0 && lifecycle.stats().discounted_evidence > 0,
            "lifecycle must exercise both eviction and forgetting");
    conserve(lifecycle);
    lifecycle.prepare({}, {});
    conserve(lifecycle);

    for (const Memory* memory : {&retained, &hard, &local, &uniform, &rank, &empty})
        conserve(*memory);

    // Candidate-vector changes are partitioned without altering table semantics.
    require(retained.stats().pure_rank_reorders == 1 && retained.stats().membership_changes == 1,
            "a permutation and a replacement must be counted separately");
    require(resized.stats().pure_rank_reorders == 0 && resized.stats().membership_changes == 4,
            "growth, shrinkage, replacement, and emptying are membership changes");
    for (const Memory* memory : {&retained, &hard, &local, &uniform, &rank, &empty, &resized})
        require(memory->stats().rank_changes == memory->stats().pure_rank_reorders + memory->stats().membership_changes,
                "rank change diagnostics must form an exact partition");

    // Query diagnostics see the posterior after migration/discount and before
    // the next repair. A fractional posterior is reused but is not a warm cell.
    Memory diagnostics;
    diagnostics.configure(Memory::Mode::IdLocal, 1, .5);
    diagnostics.prepare({5, 9}, {}); // selection epoch 1
    diagnostics.recordSelection(0, 1); // fresh prior
    diagnostics.observe(0, 1, true);
    diagnostics.observe(0, 0, false);
    diagnostics.prepare({9, 5}, {5}); // epoch 2; both observed pairs retain .5
    diagnostics.recordSelection(1, 0);
    close(diagnostics.stats().row_evidence_sum, 1, "selection sees discounted row evidence");
    close(diagnostics.stats().chosen_cell_evidence_sum, .5, "selection sees discounted cell evidence");
    require(diagnostics.stats().warm_row_queries == 1 && diagnostics.stats().warm_chosen_cells == 0,
            "one effective observation warms a row; half an observation does not warm a cell");
    require(diagnostics.stats().reused_chosen_cells == 1 && diagnostics.stats().chosen_cell_age_sum == 1,
            "fractional reuse and age must survive ID migration");
    diagnostics.prepare({9, 5}, {}); // epoch 3, no new observation
    diagnostics.recordSelection(1, 0);
    require(diagnostics.stats().chosen_cell_age_sum == 3 && diagnostics.stats().chosen_cell_age_max == 2,
            "age is measured since observation in selection epochs, not since last reuse");
    close(diagnostics.evidence(), 1, "reading diagnostics must not alter the posterior");
    require(diagnostics.stats().observations == 2 && diagnostics.stats().selection_queries == 3,
            "queries and observations are distinct events");
    close(diagnostics.decay(), 1, "global retention diagnostic matches configuration");
    close(diagnostics.localDecay(), .5, "local retention diagnostic matches configuration");
    conserve(diagnostics);

    Memory reset_diagnostics;
    reset_diagnostics.prepare({5, 9}, {});
    reset_diagnostics.observe(0, 1, true);
    reset_diagnostics.recordSelection(0, 1);
    require(reset_diagnostics.stats().warm_chosen_cells == 1, "exactly one observation is warm");
    reset_diagnostics.prepare({9, 5}, {});
    reset_diagnostics.recordSelection(1, 0);
    require(reset_diagnostics.cell(1, 0).last_observed_prepare == 0,
            "hard reset clears posterior observation metadata");
    require(reset_diagnostics.stats().reused_chosen_cells == 1,
            "a reset prior must not count as reused evidence");
    conserve(reset_diagnostics);

    Memory zero_diagnostics;
    zero_diagnostics.configure(Memory::Mode::IdDecay, 0);
    zero_diagnostics.prepare({5}, {});
    zero_diagnostics.observe(0, 0, false);
    zero_diagnostics.prepare({5}, {5});
    zero_diagnostics.recordSelection(0, 0);
    require(zero_diagnostics.stats().reused_chosen_cells == 0,
            "fully forgotten evidence is not reuse, even if an old observation timestamp exists");
    conserve(zero_diagnostics);

    bool rejected = false;
    try { Memory bad; bad.configure(Memory::Mode::IdLocal, .2, .8); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "stronger local retention than global must be rejected");
    rejected = false;
    try { Memory bad; bad.prepare({1, 1}, {}); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "duplicate IDs must be rejected");
    std::cout << "Counterfactual memory semantic checks passed\n";
}
