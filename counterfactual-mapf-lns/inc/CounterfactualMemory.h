#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// No planner/RNG dependency: identity migration and forgetting can be tested
// independently of Thompson samples and wall-clock termination.
class CounterfactualMemory
{
public:
    enum class Mode { HardReset, RankRetain, IdRetain, IdDecay, IdLocal, IdMassMatched,
                      IdCappedRecovery, IdMeanPreserving, IdMPConcentrationControl,
                      IdDecisionAnchor, IdAnchorComponentControl };
    struct Cell
    {
        double alpha = 1.0;
        double beta = 1.0;
        // IdCappedRecovery maintains a second, undiscounted channel for the
        // same active ID pair. Other modes leave these fields at the prior.
        double retain_alpha = 1.0;
        double retain_beta = 1.0;
        // Diagnostics only; copied/reset with its posterior, never used to select.
        std::uint64_t last_observed_prepare = 0;
        std::uint64_t mp_nontrivial_decays = 0;
        std::uint64_t mp_distinguishing_decays = 0;
        std::uint64_t anchor_nontrivial_decays = 0;
        std::uint64_t anchor_distinguishing_decays = 0;
    };
    struct Stats
    {
        std::uint64_t prepares = 0;
        std::uint64_t rank_changes = 0;
        std::uint64_t pure_rank_reorders = 0;
        std::uint64_t membership_changes = 0;
        std::uint64_t hard_resets = 0;
        std::uint64_t migrated_cells = 0;
        std::uint64_t new_cells = 0;
        std::uint64_t discounted_cells = 0;
        std::uint64_t observations = 0;
        std::uint64_t successes = 0;
        std::uint64_t selection_queries = 0;
        std::uint64_t warm_row_queries = 0;
        std::uint64_t warm_chosen_cells = 0;
        std::uint64_t reused_chosen_cells = 0;
        std::uint64_t chosen_cell_age_sum = 0;
        std::uint64_t chosen_cell_age_max = 0;
        double row_evidence_sum = 0.0;
        double chosen_cell_evidence_sum = 0.0;
        double discarded_evidence = 0.0;
        double discounted_evidence = 0.0;
        double discarded_success_evidence = 0.0;
        double discarded_failure_evidence = 0.0;
        double discounted_success_evidence = 0.0;
        double discounted_failure_evidence = 0.0;
        double recovery_retain_discarded_success = 0.0;
        double recovery_retain_discarded_failure = 0.0;
        std::uint64_t recovery_gap_zero_queries = 0;
        std::uint64_t recovery_full_queries = 0;
        std::uint64_t recovery_capped_queries = 0;
        double recovery_borrowed_success = 0.0;
        double recovery_borrowed_failure = 0.0;
        double recovery_rho_sum = 0.0;
        double recovery_rho_min = 1.0;
        double recovery_rho_max = 0.0;
        std::uint64_t mp_affected_evidence_cells = 0;
        std::uint64_t mp_nontrivial_decay_cells = 0;
        std::uint64_t mp_floor_limited_cells = 0;
        std::uint64_t mp_one_sided_noop_cells = 0;
        std::uint64_t mp_balanced_cells = 0;
        std::uint64_t mp_distinguishing_cells = 0;
        std::uint64_t mp_warm_one_sided_queries = 0;
        std::uint64_t mp_warm_two_sided_queries = 0;
        std::uint64_t mp_treated_chosen_queries = 0;
        std::uint64_t mp_distinguishing_treated_chosen_queries = 0;
        std::uint64_t mp_invariant_violations = 0;
        double mp_requested_removal = 0.0;
        double mp_realized_removal = 0.0;
        double mp_floor_shortfall = 0.0;
        double mp_shadow_mean_shift_sum = 0.0;
        double mp_shadow_mean_shift_max = 0.0;
        double mp_actual_mean_shift_sum = 0.0;
        double mp_actual_mean_shift_max = 0.0;
        double mp_mean_preservation_error_max = 0.0;
        double mp_matched_concentration_error_max = 0.0;
        double mp_matched_removal_error_max = 0.0;
        double mp_invariant_max_error = 0.0;
        std::uint64_t anchor_update_events = 0;
        std::uint64_t anchor_strict_subset_updates = 0;
        std::uint64_t anchor_affected_evidence_cells = 0;
        std::uint64_t anchor_full_affected_evidence_cells = 0;
        std::uint64_t anchor_nontrivial_decay_cells = 0;
        std::uint64_t anchor_distinguishing_cells = 0;
        std::uint64_t anchor_treated_chosen_queries = 0;
        std::uint64_t anchor_distinguishing_treated_chosen_queries = 0;
        std::uint64_t anchor_invariant_violations = 0;
        double anchor_mask_success_evidence = 0.0;
        double anchor_mask_failure_evidence = 0.0;
        double anchor_full_mask_success_evidence = 0.0;
        double anchor_full_mask_failure_evidence = 0.0;
        double anchor_requested_removed_success = 0.0;
        double anchor_requested_removed_failure = 0.0;
        double anchor_realized_removed_success = 0.0;
        double anchor_realized_removed_failure = 0.0;
        double anchor_shadow_control_removed_success = 0.0;
        double anchor_shadow_control_removed_failure = 0.0;
        double anchor_eta_success_sum = 0.0;
        double anchor_eta_failure_sum = 0.0;
        double anchor_eta_success_min = 1.0;
        double anchor_eta_success_max = 0.0;
        double anchor_eta_failure_min = 1.0;
        double anchor_eta_failure_max = 0.0;
        double anchor_component_match_error_max = 0.0;
        double anchor_invariant_max_error = 0.0;
    };

    static Mode parseMode(const std::string& name)
    {
        if (name == "hard-reset") return Mode::HardReset;
        if (name == "rank-retain") return Mode::RankRetain;
        if (name == "id-retain") return Mode::IdRetain;
        if (name == "id-decay") return Mode::IdDecay;
        if (name == "id-local") return Mode::IdLocal;
        if (name == "id-mass-matched") return Mode::IdMassMatched;
        if (name == "id-capped-recovery") return Mode::IdCappedRecovery;
        if (name == "id-mean-preserving") return Mode::IdMeanPreserving;
        if (name == "id-mp-concentration-control") return Mode::IdMPConcentrationControl;
        if (name == "id-decision-anchor") return Mode::IdDecisionAnchor;
        if (name == "id-anchor-component-control") return Mode::IdAnchorComponentControl;
        throw std::invalid_argument("Unknown memory mode: " + name);
    }

    void configure(Mode mode, double decay = 0.95, double local_decay = 0.5,
                   double recovery_cap = 2.0)
    {
        if (prepared_)
            throw std::logic_error("Configure memory before the first selection");
        if (!std::isfinite(decay) || !std::isfinite(local_decay) ||
            decay < 0 || decay > 1 || local_decay < 0 || local_decay > 1 ||
            (mode == Mode::IdLocal && local_decay > decay))
            throw std::invalid_argument("Memory decay must be in [0,1], local <= global for id-local");
        if ((mode == Mode::IdMassMatched || mode == Mode::IdCappedRecovery ||
             mode == Mode::IdMeanPreserving || mode == Mode::IdMPConcentrationControl ||
             mode == Mode::IdDecisionAnchor || mode == Mode::IdAnchorComponentControl) &&
            decay != 1.0)
            throw std::invalid_argument("This memory mode requires memoryDecay=1; set --memoryDecay=1 explicitly");
        if (std::isnan(recovery_cap) || recovery_cap < 0)
            throw std::invalid_argument("memoryRecoveryCap must be non-negative");
        mode_ = mode;
        decay_ = decay;
        local_decay_ = local_decay;
        recovery_cap_ = recovery_cap;
    }

    std::string modeName() const
    {
        switch (mode_)
        {
            case Mode::HardReset: return "hard-reset";
            case Mode::RankRetain: return "rank-retain";
            case Mode::IdRetain: return "id-retain";
            case Mode::IdDecay: return "id-decay";
            case Mode::IdLocal: return "id-local";
            case Mode::IdMassMatched: return "id-mass-matched";
            case Mode::IdCappedRecovery: return "id-capped-recovery";
            case Mode::IdMeanPreserving: return "id-mean-preserving";
            case Mode::IdMPConcentrationControl: return "id-mp-concentration-control";
            case Mode::IdDecisionAnchor: return "id-decision-anchor";
            case Mode::IdAnchorComponentControl: return "id-anchor-component-control";
        }
        throw std::logic_error("Invalid memory mode");
    }

    // changed_ids contains actual accepted path-change IDs and, when requested
    // by the caller, associated IDs that expand the local row/column mask.
    // IdMassMatched requires actual endpoint IDs only; LNS enforces this mode's
    // endpoint association so its reference mass is not an expanded mask.
    // Keep the actual IDs even outside top-K so a nonempty event stays nonempty.
    // Pass it once on the next selection, even if top-K order stayed unchanged.
    // A rejected/rolled-back repair passes an empty vector and causes no decay.
    // Decision-anchor modes additionally receive the event-wise-intersected
    // anchor union.  Every anchor must belong to the pending changed-ID union.
    void prepare(const std::vector<int>& ids, const std::vector<int>& changed_ids,
                 const std::vector<int>& anchor_ids = {})
    {
        std::unordered_set<int> unique;
        for (int id : ids)
            if (id < 0 || !unique.insert(id).second)
                throw std::invalid_argument("Candidate IDs must be distinct and non-negative");

        std::unordered_set<int> changed, anchors;
        if (usesDecisionAnchorDecay())
        {
            for (int id : changed_ids)
            {
                if (id < 0)
                    throw std::invalid_argument("Changed IDs must be non-negative");
                changed.insert(id);
            }
            for (int id : anchor_ids)
            {
                if (id < 0 || !changed.count(id))
                    throw std::invalid_argument("Anchor IDs must be a subset of changed IDs");
                anchors.insert(id);
            }
        }

        // All caller-controlled input has been validated before any memory or
        // diagnostic state is modified.
        ++stats_.prepares;
        const bool different = ids != ids_;
        if (prepared_ && different)
        {
            ++stats_.rank_changes;
            const bool same_membership = ids.size() == ids_.size() &&
                std::all_of(ids_.begin(), ids_.end(), [&](int id) { return unique.count(id) > 0; });
            if (same_membership) ++stats_.pure_rank_reorders;
            else ++stats_.membership_changes;
        }

        if (!prepared_ || (different && mode_ == Mode::HardReset))
        {
            if (prepared_)
            {
                ++stats_.hard_resets;
                stats_.discarded_evidence += evidence();
            }
            cells_.assign(ids.size(), std::vector<Cell>(ids.size()));
            stats_.new_cells += ids.size() * ids.size();
        }
        else if (different)
        {
            std::vector<std::vector<Cell>> next(ids.size(), std::vector<Cell>(ids.size()));
            const double previous_evidence = evidence();
            const bool recovery_mode = mode_ == Mode::IdCappedRecovery;
            const bool component_mode = recovery_mode || usesMeanPreservingDecay() ||
                usesDecisionAnchorDecay();
            const double previous_success = component_mode ? successEvidence() : 0;
            const double previous_failure = component_mode ? failureEvidence() : 0;
            const double previous_retain_success = recovery_mode ? retainSuccessEvidence() : 0;
            const double previous_retain_failure = recovery_mode ? retainFailureEvidence() : 0;
            double retained_evidence = 0, retained_success = 0, retained_failure = 0;
            double retained_retain_success = 0, retained_retain_failure = 0;
            std::unordered_map<int, std::size_t> old;
            for (std::size_t i = 0; i < ids_.size(); ++i) old.emplace(ids_[i], i);
            for (std::size_t i = 0; i < ids.size(); ++i)
                for (std::size_t j = 0; j < ids.size(); ++j)
                {
                    bool retained = false;
                    if (mode_ == Mode::RankRetain)
                    {
                        if (i < cells_.size() && j < cells_.size())
                        { next[i][j] = cells_[i][j]; retained = true; }
                    }
                    else
                    {
                        const auto row = old.find(ids[i]), col = old.find(ids[j]);
                        if (row != old.end() && col != old.end())
                        { next[i][j] = cells_[row->second][col->second]; retained = true; }
                    }
                    if (retained)
                    {
                        ++stats_.migrated_cells;
                        retained_evidence += cellEvidence(next[i][j]);
                        if (component_mode)
                        {
                            retained_success += cellSuccessEvidence(next[i][j]);
                            retained_failure += cellFailureEvidence(next[i][j]);
                        }
                        if (recovery_mode)
                        {
                            retained_retain_success += cellRetainSuccessEvidence(next[i][j]);
                            retained_retain_failure += cellRetainFailureEvidence(next[i][j]);
                        }
                    }
                    else ++stats_.new_cells;
                }
            stats_.discarded_evidence += std::max(0.0, previous_evidence - retained_evidence);
            if (component_mode)
            {
                stats_.discarded_success_evidence += std::max(0.0, previous_success - retained_success);
                stats_.discarded_failure_evidence += std::max(0.0, previous_failure - retained_failure);
            }
            if (recovery_mode)
            {
                stats_.recovery_retain_discarded_success +=
                    std::max(0.0, previous_retain_success - retained_retain_success);
                stats_.recovery_retain_discarded_failure +=
                    std::max(0.0, previous_retain_failure - retained_retain_failure);
            }
            cells_.swap(next);
        }
        ids_ = ids;
        prepared_ = true;

        if (usesDecisionAnchorDecay())
        {
            if (!changed.empty())
            {
                ++stats_.anchor_update_events;
                std::unordered_set<int> active_changed, active_anchors;
                for (int id : ids_)
                {
                    if (changed.count(id)) active_changed.insert(id);
                    if (anchors.count(id)) active_anchors.insert(id);
                }
                if (!active_anchors.empty() && active_anchors.size() < active_changed.size())
                    ++stats_.anchor_strict_subset_updates;

                double anchor_success = 0, anchor_failure = 0;
                double full_success = 0, full_failure = 0;
                for (std::size_t i = 0; i < ids_.size(); ++i)
                    for (std::size_t j = 0; j < ids_.size(); ++j)
                    {
                        const Cell& cell = cells_[i][j];
                        const bool anchor_affected = active_anchors.count(ids_[i]) ||
                            active_anchors.count(ids_[j]);
                        const bool full_affected = active_changed.count(ids_[i]) ||
                            active_changed.count(ids_[j]);
                        if (anchor_affected)
                        {
                            anchor_success += cellSuccessEvidence(cell);
                            anchor_failure += cellFailureEvidence(cell);
                            if (cellEvidence(cell) > 0)
                                ++stats_.anchor_affected_evidence_cells;
                        }
                        if (full_affected)
                        {
                            full_success += cellSuccessEvidence(cell);
                            full_failure += cellFailureEvidence(cell);
                            if (cellEvidence(cell) > 0)
                                ++stats_.anchor_full_affected_evidence_cells;
                        }
                    }

                const double requested_success = (1.0 - local_decay_) * anchor_success;
                const double requested_failure = (1.0 - local_decay_) * anchor_failure;
                const double eta_success = full_success > 0 ?
                    1.0 - requested_success / full_success : 1.0;
                const double eta_failure = full_failure > 0 ?
                    1.0 - requested_failure / full_failure : 1.0;
                stats_.anchor_mask_success_evidence += anchor_success;
                stats_.anchor_mask_failure_evidence += anchor_failure;
                stats_.anchor_full_mask_success_evidence += full_success;
                stats_.anchor_full_mask_failure_evidence += full_failure;
                stats_.anchor_requested_removed_success += requested_success;
                stats_.anchor_requested_removed_failure += requested_failure;
                stats_.anchor_eta_success_sum += eta_success;
                stats_.anchor_eta_failure_sum += eta_failure;
                stats_.anchor_eta_success_min =
                    std::min(stats_.anchor_eta_success_min, eta_success);
                stats_.anchor_eta_success_max =
                    std::max(stats_.anchor_eta_success_max, eta_success);
                stats_.anchor_eta_failure_min =
                    std::min(stats_.anchor_eta_failure_min, eta_failure);
                stats_.anchor_eta_failure_max =
                    std::max(stats_.anchor_eta_failure_max, eta_failure);

                double daf_removed_success = 0, daf_removed_failure = 0;
                double control_removed_success = 0, control_removed_failure = 0;
                double actual_removed_success = 0, actual_removed_failure = 0;
                double invariant_error = std::max({
                    0.0, local_decay_ - eta_success, eta_success - 1.0,
                    local_decay_ - eta_failure, eta_failure - 1.0
                });
                for (std::size_t i = 0; i < ids_.size(); ++i)
                    for (std::size_t j = 0; j < ids_.size(); ++j)
                    {
                        Cell& cell = cells_[i][j];
                        const bool anchor_affected = active_anchors.count(ids_[i]) ||
                            active_anchors.count(ids_[j]);
                        const bool full_affected = active_changed.count(ids_[i]) ||
                            active_changed.count(ids_[j]);
                        const double success = cellSuccessEvidence(cell);
                        const double failure = cellFailureEvidence(cell);
                        const double daf_success = anchor_affected && local_decay_ < 1.0 ?
                            local_decay_ * success : success;
                        const double daf_failure = anchor_affected && local_decay_ < 1.0 ?
                            local_decay_ * failure : failure;
                        const double control_success = full_affected && eta_success < 1.0 ?
                            eta_success * success : success;
                        const double control_failure = full_affected && eta_failure < 1.0 ?
                            eta_failure * failure : failure;
                        daf_removed_success += success - daf_success;
                        daf_removed_failure += failure - daf_failure;
                        control_removed_success += success - control_success;
                        control_removed_failure += failure - control_failure;

                        const bool treatment = mode_ == Mode::IdDecisionAnchor;
                        const double actual_success = treatment ? daf_success : control_success;
                        const double actual_failure = treatment ? daf_failure : control_failure;
                        const double removed_success = success - actual_success;
                        const double removed_failure = failure - actual_failure;
                        const double removed = removed_success + removed_failure;
                        actual_removed_success += removed_success;
                        actual_removed_failure += removed_failure;
                        const double difference = std::max(
                            std::abs(daf_success - control_success),
                            std::abs(daf_failure - control_failure));
                        const bool distinguishing = difference > anchorDistinguishingTolerance();
                        if (distinguishing)
                        {
                            ++stats_.anchor_distinguishing_cells;
                            ++cell.anchor_distinguishing_decays;
                        }
                        if (removed > 0)
                        {
                            ++stats_.discounted_cells;
                            ++stats_.anchor_nontrivial_decay_cells;
                            ++cell.anchor_nontrivial_decays;
                        }
                        invariant_error = std::max({
                            invariant_error,
                            0.0,
                            -actual_success,
                            -actual_failure,
                            actual_success - success,
                            actual_failure - failure
                        });
                        cell.alpha = 1.0 + actual_success;
                        cell.beta = 1.0 + actual_failure;
                    }

                const double component_error = std::max(
                    std::abs(daf_removed_success - control_removed_success),
                    std::abs(daf_removed_failure - control_removed_failure));
                invariant_error = std::max({
                    invariant_error,
                    component_error,
                    std::abs(daf_removed_success - requested_success),
                    std::abs(daf_removed_failure - requested_failure),
                    std::abs(actual_removed_success - requested_success),
                    std::abs(actual_removed_failure - requested_failure)
                });
                stats_.anchor_component_match_error_max = std::max(
                    stats_.anchor_component_match_error_max, component_error);
                stats_.anchor_invariant_max_error = std::max(
                    stats_.anchor_invariant_max_error, invariant_error);
                if (invariant_error > anchorMassTolerance())
                {
                    ++stats_.anchor_invariant_violations;
                    throw std::logic_error("Decision-anchor component invariant was violated");
                }
                stats_.anchor_realized_removed_success += actual_removed_success;
                stats_.anchor_realized_removed_failure += actual_removed_failure;
                stats_.anchor_shadow_control_removed_success += control_removed_success;
                stats_.anchor_shadow_control_removed_failure += control_removed_failure;
                stats_.discounted_success_evidence += actual_removed_success;
                stats_.discounted_failure_evidence += actual_removed_failure;
                stats_.discounted_evidence += actual_removed_success + actual_removed_failure;
            }
        }
        else if (!changed_ids.empty() && usesMeanPreservingDecay())
        {
            const std::unordered_set<int> changed(changed_ids.begin(), changed_ids.end());
            for (std::size_t i = 0; i < ids_.size(); ++i)
                for (std::size_t j = 0; j < ids_.size(); ++j)
                {
                    if (!changed.count(ids_[i]) && !changed.count(ids_[j])) continue;
                    Cell& cell = cells_[i][j];
                    if (cellEvidence(cell) <= 0) continue;
                    ++stats_.mp_affected_evidence_cells;
                    const auto update = meanPreservingUpdate(cell);
                    stats_.mp_requested_removal += update.requested_removal;
                    stats_.mp_realized_removal += update.realized_removal;
                    stats_.mp_floor_shortfall += update.floor_shortfall;
                    stats_.mp_shadow_mean_shift_sum += update.shadow_mean_shift;
                    stats_.mp_shadow_mean_shift_max =
                        std::max(stats_.mp_shadow_mean_shift_max, update.shadow_mean_shift);
                    stats_.mp_actual_mean_shift_sum += update.actual_mean_shift;
                    stats_.mp_actual_mean_shift_max =
                        std::max(stats_.mp_actual_mean_shift_max, update.actual_mean_shift);
                    stats_.mp_mean_preservation_error_max =
                        std::max(stats_.mp_mean_preservation_error_max,
                                 update.mean_preservation_error);
                    stats_.mp_matched_concentration_error_max =
                        std::max(stats_.mp_matched_concentration_error_max,
                                 update.matched_concentration_error);
                    stats_.mp_matched_removal_error_max =
                        std::max(stats_.mp_matched_removal_error_max,
                                 update.matched_removal_error);
                    stats_.mp_invariant_max_error =
                        std::max(stats_.mp_invariant_max_error, update.invariant_error);
                    if (update.floor_limited) ++stats_.mp_floor_limited_cells;
                    if (update.one_sided_noop) ++stats_.mp_one_sided_noop_cells;
                    if (update.balanced) ++stats_.mp_balanced_cells;
                    if (update.distinguishing) ++stats_.mp_distinguishing_cells;
                    if (update.mean_preservation_error > mpMeanTolerance() ||
                        update.invariant_error > mpMassTolerance())
                    {
                        ++stats_.mp_invariant_violations;
                        throw std::logic_error("Mean-preserving decay invariant was violated");
                    }
                    if (update.realized_removal > 0)
                    {
                        ++stats_.discounted_cells;
                        ++stats_.mp_nontrivial_decay_cells;
                        ++cell.mp_nontrivial_decays;
                    }
                    if (update.distinguishing) ++cell.mp_distinguishing_decays;
                    stats_.discounted_evidence += update.realized_removal;
                    stats_.discounted_success_evidence += update.removed_success;
                    stats_.discounted_failure_evidence += update.removed_failure;
                    cell.alpha = update.actual_alpha;
                    cell.beta = update.actual_beta;
                }
        }
        else if (!changed_ids.empty() && mode_ == Mode::IdMassMatched)
        {
            // Use the post-migration state. In exact arithmetic this removes
            // (1-local_decay_)*affected_evidence, as endpoint IdLocal with
            // global factor 1 would remove from this same state. The uniform
            // allocation differs; independent policies need not share states.
            const std::unordered_set<int> changed(changed_ids.begin(), changed_ids.end());
            double total_evidence = 0, affected_evidence = 0;
            for (std::size_t i = 0; i < ids_.size(); ++i)
                for (std::size_t j = 0; j < ids_.size(); ++j)
                {
                    const double mass = cellEvidence(cells_[i][j]);
                    total_evidence += mass;
                    if (changed.count(ids_[i]) || changed.count(ids_[j]))
                        affected_evidence += mass;
                }
            // Clamp only for accumulated floating-point roundoff. Empty/zero
            // evidence and changed IDs outside top-K both give factor 1.
            const double fraction = total_evidence > 0 ?
                std::max(0.0, std::min(1.0, affected_evidence / total_evidence)) : 0.0;
            const double factor = 1.0 - (1.0 - local_decay_) * fraction;
            if (factor < 1.0)
                for (auto& row : cells_)
                    for (auto& cell : row)
                    {
                        const double before = cellEvidence(cell);
                        if (before > 0)
                        {
                            cell.alpha = 1 + factor * (cell.alpha - 1);
                            cell.beta = 1 + factor * (cell.beta - 1);
                            ++stats_.discounted_cells;
                            stats_.discounted_evidence += before - cellEvidence(cell);
                        }
                    }
        }
        else if (!changed_ids.empty() &&
                 (mode_ == Mode::IdDecay || mode_ == Mode::IdLocal || mode_ == Mode::IdCappedRecovery))
        {
            const std::unordered_set<int> changed(changed_ids.begin(), changed_ids.end());
            for (std::size_t i = 0; i < ids_.size(); ++i)
                for (std::size_t j = 0; j < ids_.size(); ++j)
                {
                    Cell& cell = cells_[i][j];
                    const double before = cellEvidence(cell);
                    const bool affected = changed.count(ids_[i]) || changed.count(ids_[j]);
                    const double factor =
                        (mode_ == Mode::IdLocal || mode_ == Mode::IdCappedRecovery) && affected ?
                        local_decay_ : decay_;
                    if (before > 0 && factor < 1)
                    {
                        const double success_before = mode_ == Mode::IdCappedRecovery ?
                            cellSuccessEvidence(cell) : 0;
                        const double failure_before = mode_ == Mode::IdCappedRecovery ?
                            cellFailureEvidence(cell) : 0;
                        cell.alpha = 1 + factor * (cell.alpha - 1);
                        cell.beta = 1 + factor * (cell.beta - 1);
                        ++stats_.discounted_cells;
                        stats_.discounted_evidence += before - cellEvidence(cell);
                        if (mode_ == Mode::IdCappedRecovery)
                        {
                            stats_.discounted_success_evidence += success_before - cellSuccessEvidence(cell);
                            stats_.discounted_failure_evidence += failure_before - cellFailureEvidence(cell);
                        }
                    }
                }
        }
    }

    void observe(std::size_t row, std::size_t col, bool success)
    {
        Cell& cell = cells_.at(row).at(col);
        if (success) { ++cell.alpha; ++stats_.successes; }
        else ++cell.beta;
        if (mode_ == Mode::IdCappedRecovery)
        {
            if (success) ++cell.retain_alpha;
            else ++cell.retain_beta;
        }
        cell.last_observed_prepare = stats_.prepares;
        ++stats_.observations;
    }
    // One query is a sampled top-K row, including selections that later fail to
    // form a neighborhood. Record after prepare/sampling and before observe.
    // All memory modes execute this same diagnostic path; no RNG is consumed.
    void recordSelection(std::size_t row, std::size_t col)
    {
        double row_evidence = 0;
        for (std::size_t col_index = 0; col_index < cells_.at(row).size(); ++col_index)
            row_evidence += cellEvidence(posterior(row, col_index));
        const Cell& chosen = cells_.at(row).at(col);
        const Cell effective = posterior(row, col);
        const double chosen_evidence = cellEvidence(effective);
        ++stats_.selection_queries;
        stats_.row_evidence_sum += row_evidence;
        stats_.chosen_cell_evidence_sum += chosen_evidence;
        if (row_evidence >= warmEvidenceThreshold()) ++stats_.warm_row_queries;
        if (chosen_evidence >= warmEvidenceThreshold()) ++stats_.warm_chosen_cells;
        if (chosen_evidence > 0 && chosen.last_observed_prepare > 0)
        {
            ++stats_.reused_chosen_cells;
            const auto age = stats_.prepares - chosen.last_observed_prepare;
            stats_.chosen_cell_age_sum += age;
            stats_.chosen_cell_age_max = std::max(stats_.chosen_cell_age_max, age);
        }
        if (mode_ == Mode::IdCappedRecovery)
        {
            const auto recovery = recoveryFor(chosen);
            if (recovery.gap == 0) ++stats_.recovery_gap_zero_queries;
            else if (recovery.rho >= 1.0) ++stats_.recovery_full_queries;
            else ++stats_.recovery_capped_queries;
            stats_.recovery_borrowed_success += recovery.rho * recovery.success_gap;
            stats_.recovery_borrowed_failure += recovery.rho * recovery.failure_gap;
            stats_.recovery_rho_sum += recovery.rho;
            stats_.recovery_rho_min = std::min(stats_.recovery_rho_min, recovery.rho);
            stats_.recovery_rho_max = std::max(stats_.recovery_rho_max, recovery.rho);
        }
        if (usesMeanPreservingDecay())
        {
            if (chosen_evidence >= warmEvidenceThreshold())
            {
                if (std::min(chosen.alpha, chosen.beta) <= 1.0 + mpMeanTolerance())
                    ++stats_.mp_warm_one_sided_queries;
                else
                    ++stats_.mp_warm_two_sided_queries;
            }
            if (chosen.mp_nontrivial_decays > 0) ++stats_.mp_treated_chosen_queries;
            if (chosen.mp_distinguishing_decays > 0)
                ++stats_.mp_distinguishing_treated_chosen_queries;
        }
        if (usesDecisionAnchorDecay())
        {
            if (chosen.anchor_nontrivial_decays > 0)
                ++stats_.anchor_treated_chosen_queries;
            if (chosen.anchor_distinguishing_decays > 0)
                ++stats_.anchor_distinguishing_treated_chosen_queries;
        }
    }
    static double warmEvidenceThreshold() { return 1.0; }
    double decay() const { return decay_; }
    double localDecay() const { return local_decay_; }
    double recoveryCap() const { return recovery_cap_; }
    bool usesCappedRecovery() const { return mode_ == Mode::IdCappedRecovery; }
    bool usesMeanPreservingDecay() const
    {
        return mode_ == Mode::IdMeanPreserving || mode_ == Mode::IdMPConcentrationControl;
    }
    bool usesDecisionAnchorDecay() const
    {
        return mode_ == Mode::IdDecisionAnchor || mode_ == Mode::IdAnchorComponentControl;
    }
    const Cell& cell(std::size_t row, std::size_t col) const { return cells_.at(row).at(col); }
    Cell posterior(std::size_t row, std::size_t col) const
    {
        const Cell& stored = cells_.at(row).at(col);
        if (mode_ != Mode::IdCappedRecovery) return stored;
        const auto recovery = recoveryFor(stored);
        Cell effective = stored;
        if (recovery.rho >= 1.0)
        {
            // Preserve the Retain endpoint bit-for-bit, including gaps that are
            // positive but smaller than the invariant-check tolerance.
            effective.alpha = stored.retain_alpha;
            effective.beta = stored.retain_beta;
        }
        else
        {
            effective.alpha += recovery.rho * recovery.success_gap;
            effective.beta += recovery.rho * recovery.failure_gap;
        }
        return effective;
    }
    const std::vector<int>& ids() const { return ids_; }
    const Stats& stats() const { return stats_; }
    double evidence() const
    {
        double total = 0;
        for (const auto& row : cells_) for (const auto& cell : row) total += cellEvidence(cell);
        return total;
    }
    double successEvidence() const
    {
        double total = 0;
        for (const auto& row : cells_) for (const auto& cell : row) total += cellSuccessEvidence(cell);
        return total;
    }
    double failureEvidence() const
    {
        double total = 0;
        for (const auto& row : cells_) for (const auto& cell : row) total += cellFailureEvidence(cell);
        return total;
    }
    double retainSuccessEvidence() const
    {
        double total = 0;
        for (const auto& row : cells_) for (const auto& cell : row) total += cellRetainSuccessEvidence(cell);
        return total;
    }
    double retainFailureEvidence() const
    {
        double total = 0;
        for (const auto& row : cells_) for (const auto& cell : row) total += cellRetainFailureEvidence(cell);
        return total;
    }
    double recoveryGapSuccess() const { return retainSuccessEvidence() - successEvidence(); }
    double recoveryGapFailure() const { return retainFailureEvidence() - failureEvidence(); }
    std::uint64_t recoveryInvariantViolations() const
    {
        std::uint64_t count = 0;
        for (const auto& row : cells_) for (const auto& cell : row)
            count += cell.alpha > cell.retain_alpha + recoveryTolerance() ||
                     cell.beta > cell.retain_beta + recoveryTolerance();
        return count;
    }
    double recoveryMaxInvariantViolation() const
    {
        double maximum = 0;
        for (const auto& row : cells_) for (const auto& cell : row)
            maximum = std::max(maximum, std::max(cell.alpha - cell.retain_alpha,
                                                 cell.beta - cell.retain_beta));
        return std::max(0.0, maximum);
    }

private:
    struct MeanPreservingUpdate
    {
        double actual_alpha = 1, actual_beta = 1;
        double requested_removal = 0, realized_removal = 0, floor_shortfall = 0;
        double removed_success = 0, removed_failure = 0;
        double shadow_mean_shift = 0, actual_mean_shift = 0;
        double mean_preservation_error = 0;
        double matched_concentration_error = 0, matched_removal_error = 0;
        double invariant_error = 0;
        bool floor_limited = false, one_sided_noop = false;
        bool balanced = false, distinguishing = false;
    };
    struct Recovery
    {
        double success_gap = 0, failure_gap = 0, gap = 0, rho = 0;
    };
    static double recoveryTolerance() { return 1e-10; }
    static double mpMeanTolerance() { return 1e-10; }
    // Evidence/concentration errors have the scale of the observation count.
    // This check never changes q, the max/floor branch, or the posterior.
    static double mpMassTolerance() { return 1e-8; }
    static double anchorDistinguishingTolerance() { return 1e-10; }
    static double anchorMassTolerance() { return 1e-8; }
    MeanPreservingUpdate meanPreservingUpdate(const Cell& cell) const
    {
        MeanPreservingUpdate result;
        const double alpha = cell.alpha, beta = cell.beta;
        const double concentration = alpha + beta;
        const double evidence = concentration - 2.0;
        result.actual_alpha = alpha;
        result.actual_beta = beta;
        if (alpha < 1.0 || beta < 1.0 || evidence <= 0)
        {
            result.invariant_error = std::max({0.0, 1.0 - alpha, 1.0 - beta, -evidence});
            return result;
        }

        const double mean = alpha / concentration;
        const double requested_concentration = 2.0 + local_decay_ * evidence;
        const double q_requested = requested_concentration / concentration;
        const double q_floor = 1.0 / std::min(alpha, beta);
        const double q = std::max(0.0, std::min(1.0, std::max(q_requested, q_floor)));

        double candidate_alpha = q * alpha, candidate_beta = q * beta;
        // When the feasible floor is active, set its limiting component exactly
        // to one and derive the other on the same alpha:beta ray.  This avoids a
        // negative residual caused only by the final multiplication's rounding.
        if (q_floor >= q_requested)
        {
            if (alpha <= beta)
            {
                candidate_alpha = 1.0;
                candidate_beta = beta / alpha;
            }
            else
            {
                candidate_alpha = alpha / beta;
                candidate_beta = 1.0;
            }
        }
        const double candidate_concentration = candidate_alpha + candidate_beta;
        const double target_realized = concentration - candidate_concentration;
        result.requested_removal = (1.0 - local_decay_) * evidence;
        const double raw_shortfall = result.requested_removal - target_realized;
        result.floor_shortfall = std::max(0.0, raw_shortfall);
        // This counter reports the policy branch, including arbitrarily small
        // positive shortfalls.  The numerical tolerance is reserved for
        // detecting invariant violations, not for redefining the mechanism.
        result.floor_limited = q_floor > q_requested;
        result.one_sided_noop = std::min(alpha, beta) == 1.0 &&
            result.requested_removal > 0.0 && target_realized == 0.0;
        result.balanced = std::abs(alpha - beta) <= mpMeanTolerance();

        const double lambda = evidence > 0 ?
            std::max(0.0, std::min(1.0, (candidate_concentration - 2.0) / evidence)) : 1.0;
        const double matched_alpha = 1.0 + lambda * (alpha - 1.0);
        const double matched_beta = 1.0 + lambda * (beta - 1.0);
        const double matched_concentration = matched_alpha + matched_beta;
        const double candidate_mean = candidate_alpha / candidate_concentration;
        const double matched_mean = matched_alpha / matched_concentration;
        result.shadow_mean_shift = std::abs(candidate_mean - matched_mean);
        result.distinguishing = result.shadow_mean_shift > mpMeanTolerance();
        result.mean_preservation_error = std::abs(candidate_mean - mean);
        result.matched_concentration_error =
            std::abs(matched_concentration - candidate_concentration);
        result.matched_removal_error =
            std::abs((concentration - matched_concentration) - target_realized);

        if (mode_ == Mode::IdMeanPreserving)
        {
            result.actual_alpha = candidate_alpha;
            result.actual_beta = candidate_beta;
        }
        else
        {
            result.actual_alpha = matched_alpha;
            result.actual_beta = matched_beta;
        }
        result.removed_success = alpha - result.actual_alpha;
        result.removed_failure = beta - result.actual_beta;
        result.realized_removal = result.removed_success + result.removed_failure;
        result.actual_mean_shift = std::abs(
            result.actual_alpha / (result.actual_alpha + result.actual_beta) - mean);

        result.invariant_error = std::max({
            0.0,
            1.0 - candidate_alpha,
            1.0 - candidate_beta,
            1.0 - matched_alpha,
            1.0 - matched_beta,
            candidate_concentration - concentration,
            -target_realized,
            target_realized - result.requested_removal,
            -raw_shortfall,
            result.mean_preservation_error,
            result.matched_concentration_error,
            result.matched_removal_error,
            std::abs(result.realized_removal - target_realized)
        });
        return result;
    }
    Recovery recoveryFor(const Cell& cell) const
    {
        const double raw_success = cell.retain_alpha - cell.alpha;
        const double raw_failure = cell.retain_beta - cell.beta;
        if (raw_success < -recoveryTolerance() || raw_failure < -recoveryTolerance())
            throw std::logic_error("Capped recovery invariant R >= L was violated");
        Recovery result;
        result.success_gap = std::max(0.0, raw_success);
        result.failure_gap = std::max(0.0, raw_failure);
        result.gap = result.success_gap + result.failure_gap;
        // Any positive gap is real recovery mass.  The tolerance above is only
        // for detecting impossible R < L roundoff, not for changing the policy.
        if (result.gap > 0)
            result.rho = std::isinf(recovery_cap_) ? 1.0 :
                std::min(1.0, recovery_cap_ / result.gap);
        return result;
    }
    static double cellEvidence(const Cell& cell) { return cell.alpha + cell.beta - 2; }
    static double cellSuccessEvidence(const Cell& cell) { return cell.alpha - 1; }
    static double cellFailureEvidence(const Cell& cell) { return cell.beta - 1; }
    static double cellRetainSuccessEvidence(const Cell& cell) { return cell.retain_alpha - 1; }
    static double cellRetainFailureEvidence(const Cell& cell) { return cell.retain_beta - 1; }
    Mode mode_ = Mode::HardReset;
    double decay_ = 0.95, local_decay_ = 0.5;
    double recovery_cap_ = 2.0;
    bool prepared_ = false;
    std::vector<int> ids_;
    std::vector<std::vector<Cell>> cells_;
    Stats stats_;
};
