#include "CounterfactualMemory.h"
#include "DecisionAnchorTracker.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

namespace
{
using Memory = CounterfactualMemory;

void require(bool value, const std::string& message)
{
    if (!value) throw std::runtime_error(message);
}

void close(double actual, double expected, const std::string& message,
           double tolerance = 1e-10)
{
    if (!std::isfinite(actual) || std::abs(actual - expected) > tolerance)
        throw std::runtime_error(message + ": got " + std::to_string(actual) +
                                 ", expected " + std::to_string(expected));
}

void observe(Memory& memory, std::size_t row, std::size_t col,
             int successes, int failures)
{
    for (int n = 0; n < successes; ++n) memory.observe(row, col, true);
    for (int n = 0; n < failures; ++n) memory.observe(row, col, false);
}

void populate_two_by_two(Memory& memory)
{
    memory.prepare({1, 2}, {});
    observe(memory, 0, 0, 6, 2);
    observe(memory, 0, 1, 2, 4);
    observe(memory, 1, 0, 1, 3);
    observe(memory, 1, 1, 9, 1);
}

void exact_component_matched_example()
{
    Memory daf, control;
    daf.configure(Memory::Mode::IdDecisionAnchor, 1, .9);
    control.configure(Memory::Mode::IdAnchorComponentControl, 1, .9);
    for (Memory* memory : {&daf, &control}) populate_two_by_two(*memory);

    // C={1,2} covers all cells while A={1} excludes only cell (2,2).
    // Anchor masses are success=9/failure=9; full masses are 18/10.
    // DAF removes .9 from each component, giving eta+=(.95), eta-=(.91).
    daf.prepare({1, 2}, {1, 2}, {1});
    control.prepare({1, 2}, {1, 2}, {1});

    close(daf.cell(0, 0).alpha, 6.4, "DAF anchor alpha");
    close(daf.cell(0, 0).beta, 2.8, "DAF anchor beta");
    close(daf.cell(1, 1).alpha, 10, "DAF bystander alpha");
    close(daf.cell(1, 1).beta, 2, "DAF bystander beta");
    close(control.cell(0, 0).alpha, 6.7, "control alpha factor");
    close(control.cell(0, 0).beta, 2.82, "control beta factor");
    close(control.cell(1, 1).alpha, 9.55, "control spreads success removal");
    close(control.cell(1, 1).beta, 1.91, "control spreads failure removal");

    for (const Memory* memory : {&daf, &control})
    {
        const auto& stats = memory->stats();
        close(stats.anchor_mask_success_evidence, 9, "anchor success mass");
        close(stats.anchor_mask_failure_evidence, 9, "anchor failure mass");
        close(stats.anchor_full_mask_success_evidence, 18, "full success mass");
        close(stats.anchor_full_mask_failure_evidence, 10, "full failure mass");
        close(stats.anchor_requested_removed_success, .9, "requested success removal");
        close(stats.anchor_requested_removed_failure, .9, "requested failure removal");
        close(stats.anchor_realized_removed_success, .9, "realized success removal");
        close(stats.anchor_realized_removed_failure, .9, "realized failure removal");
        close(stats.anchor_shadow_control_removed_success, .9,
              "shadow control success removal");
        close(stats.anchor_shadow_control_removed_failure, .9,
              "shadow control failure removal");
        close(stats.anchor_eta_success_min, .95, "eta success");
        close(stats.anchor_eta_failure_min, .91, "eta failure");
        require(stats.anchor_strict_subset_updates == 1,
                "strict active subset was not counted");
        require(stats.anchor_distinguishing_cells == 4,
                "all four cells must distinguish concentration placement");
        require(stats.anchor_invariant_violations == 0 &&
                stats.anchor_component_match_error_max <= 1e-8,
                "component matching invariant failed");
        close(stats.discounted_success_evidence, .9, "success removal ledger");
        close(stats.discounted_failure_evidence, .9, "failure removal ledger");
    }

    daf.recordSelection(0, 0);
    daf.recordSelection(1, 1);
    control.recordSelection(0, 0);
    require(daf.stats().anchor_treated_chosen_queries == 1,
            "DAF query treatment metadata is wrong");
    require(daf.stats().anchor_distinguishing_treated_chosen_queries == 2,
            "DAF query distinguishing metadata is wrong");
    require(control.stats().anchor_treated_chosen_queries == 1 &&
            control.stats().anchor_distinguishing_treated_chosen_queries == 1,
            "control query metadata is wrong");
}

void empty_equal_and_gamma_one_endpoints()
{
    // Empty A is a Retain no-op even when the full changed mask is nonempty.
    for (auto mode : {Memory::Mode::IdDecisionAnchor,
                      Memory::Mode::IdAnchorComponentControl})
    {
        Memory memory;
        memory.configure(mode, 1, .9);
        populate_two_by_two(memory);
        const auto before = memory.cell(0, 0);
        memory.prepare({1, 2}, {1, 2}, {});
        close(memory.cell(0, 0).alpha, before.alpha, "empty anchor alpha no-op");
        close(memory.cell(0, 0).beta, before.beta, "empty anchor beta no-op");
        close(memory.stats().anchor_requested_removed_success, 0,
              "empty anchor requested success");
        close(memory.stats().anchor_requested_removed_failure, 0,
              "empty anchor requested failure");
    }

    // A=C makes both anchor modes exactly the existing Endpoint Local update.
    Memory daf, control, local;
    daf.configure(Memory::Mode::IdDecisionAnchor, 1, .9);
    control.configure(Memory::Mode::IdAnchorComponentControl, 1, .9);
    local.configure(Memory::Mode::IdLocal, 1, .9);
    for (Memory* memory : {&daf, &control, &local}) populate_two_by_two(*memory);
    daf.prepare({1, 2}, {1}, {1});
    control.prepare({1, 2}, {1}, {1});
    local.prepare({1, 2}, {1});
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t j = 0; j < 2; ++j)
            for (const Memory* memory : {&daf, &control})
            {
                close(memory->cell(i, j).alpha, local.cell(i, j).alpha,
                      "A=C alpha differs from Endpoint Local");
                close(memory->cell(i, j).beta, local.cell(i, j).beta,
                      "A=C beta differs from Endpoint Local");
            }

    // Gamma one is exact ID-Retain for either allocation.
    Memory retain, daf_one, control_one;
    retain.configure(Memory::Mode::IdRetain, 1, 1);
    daf_one.configure(Memory::Mode::IdDecisionAnchor, 1, 1);
    control_one.configure(Memory::Mode::IdAnchorComponentControl, 1, 1);
    for (Memory* memory : {&retain, &daf_one, &control_one}) populate_two_by_two(*memory);
    retain.prepare({2, 1}, {1, 2});
    daf_one.prepare({2, 1}, {1, 2}, {1});
    control_one.prepare({2, 1}, {1, 2}, {1});
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t j = 0; j < 2; ++j)
            for (const Memory* memory : {&daf_one, &control_one})
            {
                close(memory->cell(i, j).alpha, retain.cell(i, j).alpha,
                      "gamma one alpha differs from Retain");
                close(memory->cell(i, j).beta, retain.cell(i, j).beta,
                      "gamma one beta differs from Retain");
            }
}

void zero_components_no_evidence_and_external_ids()
{
    for (auto mode : {Memory::Mode::IdDecisionAnchor,
                      Memory::Mode::IdAnchorComponentControl})
    {
        Memory failure_only;
        failure_only.configure(mode, 1, .9);
        failure_only.prepare({1, 2}, {});
        observe(failure_only, 0, 0, 0, 3);
        observe(failure_only, 1, 1, 0, 7);
        failure_only.prepare({1, 2}, {1, 2}, {1});
        close(failure_only.stats().anchor_eta_success_min, 1,
              "zero success denominator must use eta+=1");
        close(failure_only.stats().anchor_requested_removed_success, 0,
              "failure-only fixture removed success mass");
        require(failure_only.cell(0, 0).alpha == 1 &&
                failure_only.cell(1, 1).alpha == 1,
                "zero success component moved off the prior");

        Memory success_only;
        success_only.configure(mode, 1, .9);
        success_only.prepare({1, 2}, {});
        observe(success_only, 0, 0, 3, 0);
        observe(success_only, 1, 1, 7, 0);
        success_only.prepare({1, 2}, {1, 2}, {1});
        close(success_only.stats().anchor_eta_failure_min, 1,
              "zero failure denominator must use eta-=1");
        close(success_only.stats().anchor_requested_removed_failure, 0,
              "success-only fixture removed failure mass");
        require(success_only.cell(0, 0).beta == 1 &&
                success_only.cell(1, 1).beta == 1,
                "zero failure component moved off the prior");

        Memory no_evidence;
        no_evidence.configure(mode, 1, .9);
        no_evidence.prepare({1, 2}, {});
        no_evidence.prepare({1, 2}, {1, 2}, {1});
        close(no_evidence.evidence(), 0, "prior-only table gained evidence");
        close(no_evidence.stats().anchor_eta_success_min, 1,
              "no-evidence success eta");
        close(no_evidence.stats().anchor_eta_failure_min, 1,
              "no-evidence failure eta");

        Memory external;
        external.configure(mode, 1, .9);
        populate_two_by_two(external);
        const double before = external.evidence();
        external.prepare({1, 2}, {9}, {9});
        close(external.evidence(), before, "top-K external anchor changed active state");
    }
}

void tracker_intersects_per_event_before_union()
{
    DecisionAnchorTracker tracker;
    tracker.record({8}, false);                 // no legal decision endpoints
    tracker.record({1, 9}, true, 1, 1);         // I=J and changed
    tracker.record({3, 7}, true, 2, 3);         // only J changed
    tracker.record({2, 7}, true, 2, 3);         // only I changed
    tracker.record({4, 5, 6}, true, 4, 5);      // both changed
    tracker.record({10}, true, 11, 12);         // neither changed
    const auto& stats = tracker.stats();
    require(stats.decision_events == 5 && stats.zero_id_events == 1 &&
            stats.one_id_events == 3 && stats.two_id_events == 1,
            "anchor event partition is wrong");
    require(stats.changed_ids == 10 && stats.anchor_ids == 5 &&
            stats.bystander_ids == 5 && stats.strict_subset_events == 4,
            "anchor event attribution totals are wrong");
    for (int id : {1, 2, 3, 4, 5})
        require(tracker.pendingAnchors().count(id), "expected anchor missing");
    require(tracker.pendingChanged().count(8),
            "changed ID without endpoints was not retained for the full mask");

    // A cross-event union/intersection would falsely add ID 2 here:
    // C1={1}, endpoints1={2}; C2={2}, endpoints2={3}.
    DecisionAnchorTracker cross_event;
    cross_event.record({1}, true, 2, 2);
    cross_event.record({2}, true, 3, 3);
    require(cross_event.pendingAnchors().empty(),
            "cross-event endpoint created a false anchor");
    require(cross_event.pendingChanged().size() == 2,
            "cross-event changed union is wrong");
    cross_event.clearPending();
    require(cross_event.pendingChanged().empty() &&
            cross_event.pendingAnchors().empty(),
            "pending event state was not consumed together");
}

void migration_eviction_and_ledgers()
{
    Memory memory;
    memory.configure(Memory::Mode::IdDecisionAnchor, 1, .9);
    memory.prepare({1, 2}, {});
    observe(memory, 0, 1, 6, 2);
    observe(memory, 1, 1, 3, 4);
    memory.prepare({1, 2}, {1, 2}, {1});
    require(memory.cell(0, 1).anchor_nontrivial_decays == 1 &&
            memory.cell(0, 1).anchor_distinguishing_decays == 1,
            "fixture did not create anchor metadata");
    memory.prepare({2, 1}, {}, {});
    require(memory.cell(1, 0).anchor_nontrivial_decays == 1 &&
            memory.cell(1, 0).anchor_distinguishing_decays == 1,
            "two-axis migration lost anchor metadata");
    memory.recordSelection(1, 0);
    require(memory.stats().anchor_treated_chosen_queries == 1 &&
            memory.stats().anchor_distinguishing_treated_chosen_queries == 1,
            "migrated anchor metadata did not reach query diagnostics");

    memory.prepare({2, 3}, {}, {});
    close(memory.successEvidence() + memory.stats().discarded_success_evidence +
              memory.stats().discounted_success_evidence,
          memory.stats().successes, "success component ledger after eviction");
    close(memory.failureEvidence() + memory.stats().discarded_failure_evidence +
              memory.stats().discounted_failure_evidence,
          memory.stats().observations - memory.stats().successes,
          "failure component ledger after eviction");
    memory.prepare({1, 2}, {}, {});
    require(memory.cell(0, 1).anchor_nontrivial_decays == 0 &&
            memory.cell(0, 1).anchor_distinguishing_decays == 0,
            "re-entered ID pair inherited stale anchor metadata");
}

void parameter_and_subset_contract()
{
    require(Memory::parseMode("id-decision-anchor") ==
            Memory::Mode::IdDecisionAnchor, "DAF CLI name must resolve");
    require(Memory::parseMode("id-anchor-component-control") ==
            Memory::Mode::IdAnchorComponentControl,
            "anchor control CLI name must resolve");
    for (auto mode : {Memory::Mode::IdDecisionAnchor,
                      Memory::Mode::IdAnchorComponentControl})
    {
        bool rejected_decay = false;
        try { Memory invalid; invalid.configure(mode, .9, .9); }
        catch (const std::invalid_argument&) { rejected_decay = true; }
        require(rejected_decay, "anchor mode accepted global decay below one");

        Memory invalid_subset;
        invalid_subset.configure(mode, 1, .9);
        invalid_subset.prepare({1, 2}, {});
        bool rejected_subset = false;
        try { invalid_subset.prepare({1, 2}, {1}, {2}); }
        catch (const std::invalid_argument&) { rejected_subset = true; }
        require(rejected_subset, "anchor outside changed IDs was accepted");
    }
}

void invalid_input_preserves_all_state()
{
    DecisionAnchorTracker tracker;
    tracker.record({7}, true, 7, 7);
    const auto tracker_pending_changed = tracker.pendingChanged();
    const auto tracker_pending_anchors = tracker.pendingAnchors();
    const auto tracker_stats = tracker.stats();
    bool rejected_endpoints = false;
    try { tracker.record({1, 2}, true, -1, 2); }
    catch (const std::invalid_argument&) { rejected_endpoints = true; }
    require(rejected_endpoints, "tracker accepted an invalid decision endpoint");
    require(tracker.pendingChanged() == tracker_pending_changed &&
            tracker.pendingAnchors() == tracker_pending_anchors,
            "tracker invalid input changed pending state");
    const auto& after_tracker_stats = tracker.stats();
    require(after_tracker_stats.decision_events == tracker_stats.decision_events &&
            after_tracker_stats.zero_id_events == tracker_stats.zero_id_events &&
            after_tracker_stats.one_id_events == tracker_stats.one_id_events &&
            after_tracker_stats.two_id_events == tracker_stats.two_id_events &&
            after_tracker_stats.changed_ids == tracker_stats.changed_ids &&
            after_tracker_stats.anchor_ids == tracker_stats.anchor_ids &&
            after_tracker_stats.bystander_ids == tracker_stats.bystander_ids &&
            after_tracker_stats.strict_subset_events == tracker_stats.strict_subset_events,
            "tracker invalid input changed counters");

    Memory memory;
    memory.configure(Memory::Mode::IdDecisionAnchor, 1, .9);
    populate_two_by_two(memory);
    const auto before_ids = memory.ids();
    const auto before_stats = memory.stats();
    std::vector<Memory::Cell> before_cells;
    for (std::size_t i = 0; i < before_ids.size(); ++i)
        for (std::size_t j = 0; j < before_ids.size(); ++j)
            before_cells.push_back(memory.cell(i, j));

    bool rejected_subset = false;
    try { memory.prepare({2, 3}, {1}, {2}); }
    catch (const std::invalid_argument&) { rejected_subset = true; }
    require(rejected_subset, "memory accepted an anchor outside the changed set");
    require(memory.ids() == before_ids, "memory invalid input changed active IDs");
    const auto& after_stats = memory.stats();
    require(after_stats.prepares == before_stats.prepares &&
            after_stats.rank_changes == before_stats.rank_changes &&
            after_stats.pure_rank_reorders == before_stats.pure_rank_reorders &&
            after_stats.membership_changes == before_stats.membership_changes &&
            after_stats.migrated_cells == before_stats.migrated_cells &&
            after_stats.new_cells == before_stats.new_cells &&
            after_stats.discarded_evidence == before_stats.discarded_evidence &&
            after_stats.discarded_success_evidence == before_stats.discarded_success_evidence &&
            after_stats.discarded_failure_evidence == before_stats.discarded_failure_evidence &&
            after_stats.anchor_update_events == before_stats.anchor_update_events,
            "memory invalid input changed prepare diagnostics");
    std::size_t cell_index = 0;
    for (std::size_t i = 0; i < before_ids.size(); ++i)
        for (std::size_t j = 0; j < before_ids.size(); ++j, ++cell_index)
        {
            const auto& before = before_cells[cell_index];
            const auto& after = memory.cell(i, j);
            require(after.alpha == before.alpha && after.beta == before.beta &&
                    after.retain_alpha == before.retain_alpha &&
                    after.retain_beta == before.retain_beta &&
                    after.last_observed_prepare == before.last_observed_prepare &&
                    after.mp_nontrivial_decays == before.mp_nontrivial_decays &&
                    after.mp_distinguishing_decays == before.mp_distinguishing_decays &&
                    after.anchor_nontrivial_decays == before.anchor_nontrivial_decays &&
                    after.anchor_distinguishing_decays == before.anchor_distinguishing_decays,
                    "memory invalid input changed a cell");
        }
}
} // namespace

int main()
try
{
    exact_component_matched_example();
    empty_equal_and_gamma_one_endpoints();
    zero_components_no_evidence_and_external_ids();
    tracker_intersects_per_event_before_union();
    migration_eviction_and_ledgers();
    parameter_and_subset_contract();
    invalid_input_preserves_all_state();
    std::cout << "Decision-anchor memory semantic checks passed\n";
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
