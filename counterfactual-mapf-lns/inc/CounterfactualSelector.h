#pragma once

#include "CounterfactualMemory.h"
#include <limits>
#include <ostream>
#include <random>

// Selects between an already sampled Thompson proposal and the observational
// intent. It neither samples the proposal nor changes memory preparation.
class CounterfactualSelector
{
public:
    enum class Mode { Thompson, SupportedGate, RandomMix };
    struct Moments
    {
        double alpha, beta, evidence, mean, variance;
        explicit Moments(const CounterfactualMemory::Cell& cell)
            : alpha(cell.alpha), beta(cell.beta)
        {
            const double total = alpha + beta;
            evidence = total - 2;
            mean = alpha / total;
            variance = alpha * beta / (total * total * (total + 1));
        }
        Moments() : alpha(NAN), beta(NAN), evidence(NAN), mean(NAN), variance(NAN) {}
    };
    struct Decision
    {
        bool valid = false, eligible = false, support_mass_pass = false, supported = false;
        bool proposal_branch = false, actual_intervention = false;
        bool feedback_recorded = false, repair_called = false, improved = false;
        int intent = -1, proposal = -1, executed = -1;
        int intent_rank = -1, proposal_rank = -1, executed_rank = -1;
        Moments proposal_cell, intent_cell;
        double advantage = NAN, required_margin = NAN, uniform = NAN;
        double branch_probability = 0;
        std::uint64_t delay_gain = 0;
        std::string branch = "outside";
    };
    struct Stats
    {
        std::uint64_t eligible_queries = 0, outside_queries = 0;
        std::uint64_t different_proposals = 0, support_mass_passes = 0, supported_proposals = 0;
        std::uint64_t gate_supported_uses = 0, explore_uses = 0, mix_uses = 0;
        std::uint64_t thompson_uses = 0, fallbacks = 0, actual_interventions = 0;
        std::uint64_t control_draws = 0;
        double expected_gate_overrides = 0;
        std::uint64_t eligible_repairs = 0, eligible_repair_wins = 0, eligible_repair_gain = 0;
        std::uint64_t intervention_repairs = 0, intervention_wins = 0, intervention_gain = 0;
        std::uint64_t intent_repairs = 0, intent_wins = 0, intent_gain = 0;
        std::uint64_t outside_repairs = 0, outside_wins = 0, outside_gain = 0;
        std::uint64_t eligible_no_repair = 0, outside_no_repair = 0;
    };

    static Mode parseMode(const std::string& name)
    {
        if (name == "thompson") return Mode::Thompson;
        if (name == "supported-gate") return Mode::SupportedGate;
        if (name == "random-mix") return Mode::RandomMix;
        throw std::invalid_argument("Unknown cfSelectionMode: " + name);
    }
    void configure(Mode mode, std::uint32_t seed, double min_evidence = 2,
                   double margin = 1, double explore = .1, double mix = .1)
    {
        if (stats_.eligible_queries || stats_.outside_queries)
            throw std::logic_error("Configure counterfactual selection before selecting");
        if (!std::isfinite(min_evidence) || min_evidence < 0 ||
            !std::isfinite(margin) || margin < 0 ||
            !std::isfinite(explore) || explore < 0 || explore > 1 ||
            !std::isfinite(mix) || mix < 0 || mix > 1)
            throw std::invalid_argument("cfGateMinEvidence/cfGateMargin must be finite and non-negative; cfExploreProbability/cfMixProbability must be in [0,1]");
        mode_ = mode;
        min_evidence_ = min_evidence;
        margin_ = margin;
        explore_ = explore;
        mix_ = mix;
        control_seed_ = seed ^ UINT32_C(0x9e3779b9);
        control_rng_.seed(control_seed_);
    }

    static bool supportedAdvantage(const Moments& proposal, const Moments& intent,
                                   bool different, double min_evidence, double margin)
    {
        return different && std::min(proposal.evidence, intent.evidence) >= min_evidence &&
            proposal.mean - intent.mean > margin * std::sqrt(proposal.variance + intent.variance);
    }

    Decision choose(const CounterfactualMemory& memory, std::size_t row, std::size_t proposal)
    {
        Decision result;
        result.valid = result.eligible = true;
        result.intent_rank = static_cast<int>(row);
        result.proposal_rank = static_cast<int>(proposal);
        result.intent = memory.ids().at(row);
        result.proposal = memory.ids().at(proposal);
        result.proposal_cell = Moments(memory.posterior(row, proposal));
        result.intent_cell = Moments(memory.posterior(row, row));
        result.advantage = result.proposal_cell.mean - result.intent_cell.mean;
        result.required_margin = margin_ * std::sqrt(result.proposal_cell.variance + result.intent_cell.variance);
        const bool different = proposal != row;
        result.support_mass_pass = different &&
            std::min(result.proposal_cell.evidence, result.intent_cell.evidence) >= min_evidence_;
        result.supported = supportedAdvantage(result.proposal_cell, result.intent_cell,
                                             different, min_evidence_, margin_);
        ++stats_.eligible_queries;
        if (different) ++stats_.different_proposals;
        if (result.support_mass_pass) ++stats_.support_mass_passes;
        if (result.supported) ++stats_.supported_proposals;
        if (different) stats_.expected_gate_overrides += result.supported ? 1 : explore_;

        // Exactly one separate 32-bit draw for every gate/mix eligible query,
        // also for J=I, a supported gate, and probability endpoints. The legacy
        // Thompson mode never consumes this stream or changes the proposal RNG.
        if (mode_ != Mode::Thompson)
        {
            result.uniform = static_cast<double>(control_rng_()) / 4294967296.0;
            ++stats_.control_draws;
        }
        if (mode_ == Mode::Thompson)
        {
            result.proposal_branch = true;
            result.branch_probability = 1;
            result.branch = "thompson";
            ++stats_.thompson_uses;
        }
        else if (mode_ == Mode::SupportedGate)
        {
            result.branch_probability = result.supported ? 1 : explore_;
            if (result.supported)
            {
                result.proposal_branch = true;
                result.branch = "supported";
                ++stats_.gate_supported_uses;
            }
            else if (result.uniform < explore_)
            {
                result.proposal_branch = true;
                result.branch = "explore";
                ++stats_.explore_uses;
            }
        }
        else
        {
            result.branch_probability = mix_;
            if (result.uniform < mix_)
            {
                result.proposal_branch = true;
                result.branch = "mix";
                ++stats_.mix_uses;
            }
        }
        if (!result.proposal_branch)
        {
            result.branch = "fallback";
            ++stats_.fallbacks;
        }
        result.executed_rank = result.proposal_branch ? result.proposal_rank : result.intent_rank;
        result.executed = memory.ids().at(result.executed_rank);
        result.actual_intervention = result.executed != result.intent;
        if (result.actual_intervention) ++stats_.actual_interventions;
        return result;
    }

    Decision outside(int intent)
    {
        Decision result;
        result.valid = true;
        result.intent = result.executed = intent;
        ++stats_.outside_queries;
        return result;
    }

    // Called in the old decision context, after the real repair has accepted or
    // rolled back. Never attach its reward to a rejected/unexecuted proposal.
    void observeRepair(CounterfactualMemory& memory, Decision& decision, bool improved, int gain)
    {
        if (!decision.valid) return;
        if (decision.feedback_recorded)
            throw std::logic_error("A counterfactual decision received two outcomes");
        if (gain < 0 || improved != (gain > 0))
            throw std::invalid_argument("Counterfactual feedback must describe strict improvement");
        decision.feedback_recorded = decision.repair_called = true;
        decision.improved = improved;
        decision.delay_gain = static_cast<std::uint64_t>(gain);
        if (decision.eligible)
        {
            memory.observe(decision.intent_rank, decision.executed_rank, improved);
            ++stats_.eligible_repairs;
            stats_.eligible_repair_wins += improved;
            stats_.eligible_repair_gain += gain;
            if (decision.actual_intervention)
            {
                ++stats_.intervention_repairs;
                stats_.intervention_wins += improved;
                stats_.intervention_gain += gain;
            }
            else
            {
                ++stats_.intent_repairs;
                stats_.intent_wins += improved;
                stats_.intent_gain += gain;
            }
        }
        else
        {
            ++stats_.outside_repairs;
            stats_.outside_wins += improved;
            stats_.outside_gain += gain;
        }
    }
    void recordNoRepair(Decision& decision)
    {
        if (!decision.valid) return;
        if (decision.feedback_recorded)
            throw std::logic_error("A counterfactual decision received two outcomes");
        decision.feedback_recorded = true;
        if (decision.eligible) ++stats_.eligible_no_repair;
        else ++stats_.outside_no_repair;
    }
    const Stats& stats() const { return stats_; }
    Mode mode() const { return mode_; }
    const char* modeName() const
    {
        switch (mode_)
        {
            case Mode::Thompson: return "thompson";
            case Mode::SupportedGate: return "supported-gate";
            case Mode::RandomMix: return "random-mix";
        }
        throw std::logic_error("Invalid counterfactual selection mode");
    }
    // Emits comma-terminated fields to embed in the existing diagnostics object.
    void writeDiagnosticsFields(std::ostream& output) const
    {
        output << "  \"cf_selection_mode\": \"" << modeName() << "\",\n"
               << "  \"cf_gate_min_evidence\": " << min_evidence_ << ",\n"
               << "  \"cf_gate_margin\": " << margin_ << ",\n"
               << "  \"cf_explore_probability\": " << explore_ << ",\n"
               << "  \"cf_mix_probability\": " << mix_ << ",\n"
               << "  \"cf_control_rng_seed\": " << control_seed_ << ",\n";
#define CF_FIELD(name) output << "  \"cf_" #name "\": " << stats_.name << ",\n"
        CF_FIELD(eligible_queries); CF_FIELD(outside_queries);
        CF_FIELD(different_proposals); CF_FIELD(support_mass_passes); CF_FIELD(supported_proposals);
        CF_FIELD(gate_supported_uses); CF_FIELD(explore_uses); CF_FIELD(mix_uses);
        CF_FIELD(thompson_uses); CF_FIELD(fallbacks); CF_FIELD(actual_interventions);
        CF_FIELD(control_draws); CF_FIELD(expected_gate_overrides);
        CF_FIELD(eligible_repairs); CF_FIELD(eligible_repair_wins); CF_FIELD(eligible_repair_gain);
        CF_FIELD(intervention_repairs); CF_FIELD(intervention_wins); CF_FIELD(intervention_gain);
        CF_FIELD(intent_repairs); CF_FIELD(intent_wins); CF_FIELD(intent_gain);
        CF_FIELD(outside_repairs); CF_FIELD(outside_wins); CF_FIELD(outside_gain);
        CF_FIELD(eligible_no_repair); CF_FIELD(outside_no_repair);
#undef CF_FIELD
    }

private:
    Mode mode_ = Mode::Thompson;
    double min_evidence_ = 2, margin_ = 1, explore_ = .1, mix_ = .1;
    std::uint32_t control_seed_ = UINT32_C(0x9e3779b9);
    std::mt19937 control_rng_{control_seed_};
    Stats stats_;
};
