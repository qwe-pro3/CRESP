#include "LNS.h"
#include "ECBS.h"
#include <queue>
#include <random>
#include <algorithm>
#include <limits>
#include <map>
#include <cmath>
#include <boost/random/beta_distribution.hpp>
#include <boost/random/mersenne_twister.hpp>
#include <stdexcept>
#include <iomanip>

LNS::LNS(const Instance& instance, double time_limit, const string & init_algo_name, const string & replan_algo_name,
         const string & destroy_name, int neighbor_size, int num_of_iterations, bool use_init_lns,
         const string & init_destroy_name, bool use_sipp, int screen, PIBTPPS_option pipp_option, 
         const string & bandit_algorithm_name, int neighborhoodSizes,
         int num_agent,
         string algorithm, double epsilon, double decay, double k, int regions, string b, unsigned int seed)  :
         BasicLNS(instance, time_limit, neighbor_size, screen, bandit_algorithm_name, neighborhoodSizes, DESTROY_COUNT),
         init_algo_name(init_algo_name),  replan_algo_name(replan_algo_name), num_of_iterations(num_of_iterations),
         use_init_lns(use_init_lns),init_destroy_name(init_destroy_name),
         path_table(instance.map_size), pipp_option(pipp_option), num_agent(instance.getDefaultNumberOfAgents()), random_seed(seed)
{
    num_agent = this->num_agent;
    if (num_agent <= 0 || neighbor_size <= 0 || num_of_iterations < 0 ||
        !std::isfinite(time_limit) || time_limit <= 0 || !std::isfinite(k) || k < 0 ||
        std::floor(k) != k || neighborhoodSizes < 0 || neighborhoodSizes > 9 || regions < 0)
        throw std::invalid_argument("Invalid agent count, neighborhood size, iteration/time limit, K, or regions");
    if (k > num_agent)
        cerr << "K=" << k << " exceeds agent count; using K=" << num_agent << endl;
    k = std::min(k, static_cast<double>(num_agent));
    this->neighbor_size = std::min(neighbor_size, num_agent);
    setRandomSeed(seed);
    cf_selector.configure(CounterfactualSelector::Mode::Thompson, seed);
    q_values = new std::vector<int>(num_agent, INT_MAX-1);
    frequency = new std::vector<int>(num_agent, 0);
    location_frequency = new std::vector<int>();
    location_q_values = new std::vector<double>();
    start_time = Time::now();
    replan_time_limit = time_limit / 100;
    // Handel different ALNS options:
    if (destroy_name == "Adaptive")
    {
        if (b == "canonical"){
            alns_bernoulie = BCANONICAL;
            algorithm = "canonical";
        }
        else if (b == "add"){
            alns_bernoulie = ADD;
        }
        else if (b == "replace"){
            alns_bernoulie = REPLACE;
        }
        int numHeuristics = b == "add" ? DESTROY_COUNT+1 : DESTROY_COUNT;
        ALNS = true;
        heuristicBanditStats.destroy_weights.assign(numHeuristics, 1);
        heuristicBanditStats.destroy_weights_squared.assign(numHeuristics, 1);
        heuristicBanditStats.destroy_counts.assign(numHeuristics, 0);
        decay_factor = 0;
        reaction_factor = 0;
        if(numberOfNeighborhoodSizeCandidates > 0)
        {
            for(int index = 0; index < numHeuristics; index++)
            {
                neighborhoodBanditStats.push_back(new BanditStats());
                neighborhoodBanditStats[index]->destroy_weights.assign(numberOfNeighborhoodSizeCandidates, 1);
                neighborhoodBanditStats[index]->destroy_weights_squared.assign(numberOfNeighborhoodSizeCandidates, 1);
                neighborhoodBanditStats[index]->destroy_counts.assign(numberOfNeighborhoodSizeCandidates, 0);
            }
        }
    }
    else if (destroy_name == "RandomWalk")
        destroy_strategy = RANDOMWALK;
    else if (destroy_name == "Intersection")
        destroy_strategy = INTERSECTION;
    else if (destroy_name == "Random")
        destroy_strategy = RANDOMAGENTS;
    else
    {
        cerr << "Destroy heuristic " << destroy_name << " does not exists. " << endl;
        exit(-1);
    }
     this->epsilon = epsilon;
    this->decay = decay;
    this->k = k;
    // Handel different bandit implementations:
    if (algorithm == "canonical"){
        algo = CANONICAL;
    }
    else if (algorithm == "greedy"){
        this->epsilon = 0;
        algo = GREEDY;
    } else if (algorithm == "epsilon"){
        algo = EPSILON;
    } else if (algorithm == "decay"){
        algo = EPSILON_DECAY;
    } else if (algorithm == "ucb"){
        algo = UCB;
    } else if (algorithm == "topk-greedy"){
        this->epsilon = 0;
        algo = TOPK_EPSILON;
    } else if (algorithm == "topk-epsilon"){
        algo = TOPK_EPSILON;
    } else if (algorithm == "topk-decay"){
        algo = TOP_EPSILON_DECAY;
    } else if (algorithm == "topk-ucb"){
        algo = TOPK_UCB;
    } else if (algorithm == "bernoulie"){
        algo = BERNOULIE;
    } else if (algorithm == "random"){
        algo = RANDOM_SEED;
    } else if (algorithm == "roulette"){
        algo = ROULETTE_SEED;
    } else if (algorithm == "normal"){
        algo = NORMAL;
    } else if (algorithm == "tackle-tabu"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::TABU_INTENT_BASED;
        nonStationaryBandits = true;
    } else if (algorithm == "tackle-roulette"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::ROULETTE_INTENT_BASED;
        nonStationaryBandits = true;
    } else if (algorithm == "tackle-greedy"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::GREEDY_INTENT_BASED;
        nonStationaryBandits = true;
    } else if (algorithm == "tackle-random"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::RANDOM_INTENT_BASED;
        nonStationaryBandits = true;
    } else if (algorithm == "tackle-constant"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::CONSTANT_INTENT_BASED;
        nonStationaryBandits = true;
    } else if (algorithm == "tackle-tabu-stationary"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::TABU_INTENT_BASED;
        nonStationaryBandits = false;
    } else if (algorithm == "tackle-roulette-stationary"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::ROULETTE_INTENT_BASED;
        nonStationaryBandits = false;
    } else if (algorithm == "tackle-greedy-stationary"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::GREEDY_INTENT_BASED;
        nonStationaryBandits = false;
    } else if (algorithm == "tackle-random-stationary"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::RANDOM_INTENT_BASED;
        nonStationaryBandits = false;
    } else if (algorithm == "tackle-constant-stationary"){
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::CONSTANT_INTENT_BASED;
        nonStationaryBandits = false;
    } else if (algorithm == "a-cresp"){
        // Adaptive CRESP: epsilon-greedy mix of ID Retain and delay-proportional Roulette
        // on the shared TACKLE backend. Lambda/epsilon are set via configureAdaptiveCresp.
        algo = TACKLE_SMALL;
        intentStrategy = intent_strategy::ROULETTE_INTENT_BASED;
        nonStationaryBandits = true;
        adaptive_cresp = true;
    }
    else
        throw std::invalid_argument("Unknown algorithm: " + algorithm);

    if (k == 0 && (algo == BERNOULIE || algo == NORMAL || algo == TOPK_GREEDY ||
        algo == TOPK_EPSILON || algo == TOP_EPSILON_DECAY || algo == TOPK_UCB ||
        (ALNS && alns_bernoulie != BCANONICAL)))
        throw std::invalid_argument("This algorithm requires K >= 1");

    if (algo == TACKLE_SMALL && !nonStationaryBandits)
        cf_memory.configure(CounterfactualMemory::Mode::RankRetain);
    
    this->regions = regions;

    alpha = std::vector<int>(num_agent, 1);
    beta = std::vector<int>(num_agent, 1);
    location_alpha = std::vector<int>(regions, 1);
    location_beta = std::vector<int>(regions, 1);
    mu = std::vector<double>(num_agent, 0.0);
    sigma2 = std::vector<double>(num_agent, 1.0);
    location_mu = std::vector<double>();
    location_sigma2 = std::vector<double>();
    int N = instance.getDefaultNumberOfAgents();
    agents.reserve(N);
    for (int i = 0; i < N; i++)
        agents.emplace_back(instance, i, use_sipp);
    preprocessing_time = ((fsec)(Time::now() - start_time)).count();
    if (screen >= 2)
        cout << "Pre-processing time = " << preprocessing_time << " seconds." << endl;
}

void LNS::configureMemory(const string& mode, double global_decay, double local_decay,
                          double recovery_cap)
{
    auto selected = CounterfactualMemory::parseMode(mode);
    if (selected == CounterfactualMemory::Mode::RankRetain)
        throw std::invalid_argument("Use a stationary TACKLE algorithm for legacy rank-retain memory");
    if ((algo != TACKLE_SMALL || !nonStationaryBandits) && selected != CounterfactualMemory::Mode::HardReset)
        throw std::invalid_argument("ID memory modes require a non-stationary TACKLE algorithm");
    if ((selected == CounterfactualMemory::Mode::IdMassMatched ||
         selected == CounterfactualMemory::Mode::IdCappedRecovery ||
         selected == CounterfactualMemory::Mode::IdMeanPreserving ||
         selected == CounterfactualMemory::Mode::IdMPConcentrationControl ||
         selected == CounterfactualMemory::Mode::IdDecisionAnchor ||
         selected == CounterfactualMemory::Mode::IdAnchorComponentControl) &&
        memory_association != PathChangeAssociation::Mode::Endpoint)
        throw std::invalid_argument("This memory mode requires memoryAssociation=endpoint");
    if ((selected == CounterfactualMemory::Mode::IdDecisionAnchor ||
         selected == CounterfactualMemory::Mode::IdAnchorComponentControl) &&
        local_decay != 0.9)
        throw std::invalid_argument("Decision-anchor memory requires memoryLocalDecay=0.9");
    if (algo == TACKLE_SMALL && !nonStationaryBandits)
        selected = CounterfactualMemory::Mode::RankRetain;
    cf_memory.configure(selected, global_decay, local_decay, recovery_cap);
}

void LNS::configureRepairTimeLimit(double seconds)
{
    if (!std::isfinite(seconds) || seconds < 0)
        throw std::invalid_argument("repairTimeLimit must be finite and non-negative (0 uses cutoffTime/100)");
    if (!iteration_stats.empty())
        throw std::logic_error("Configure the repair time limit before running LNS");
    requested_repair_time_limit = seconds;
    replan_time_limit = seconds > 0 ? seconds : time_limit / 100;
}

void LNS::configureAdaptiveCresp(double lambda, double epsilon)
{
    if (!adaptive_cresp)
        throw std::invalid_argument("configureAdaptiveCresp requires --algorithm=a-cresp");
    if (!iteration_stats.empty())
        throw std::logic_error("Configure A-CRESP before running LNS");
    if (!std::isfinite(lambda) || lambda <= 0.0 || lambda > 1.0)
        throw std::invalid_argument("acrespLambda must be in (0, 1]");
    if (!std::isfinite(epsilon) || epsilon < 0.0 || epsilon > 1.0)
        throw std::invalid_argument("acrespEpsilon must be in [0, 1]");
    if (cf_memory.modeName() != "id-retain")
        throw std::invalid_argument("a-cresp requires memoryMode=id-retain");
    acresp_lambda = lambda;
    acresp_epsilon = epsilon;
}

void LNS::updateAdaptiveCrespReward(double dt, int delay_delta)
{
    if (!adaptive_cresp)
        return;
    const double reward = static_cast<double>(delay_delta) / std::max(dt, acresp_dt_floor);
    double& q = acresp_used_roulette ? acresp_q_roulette : acresp_q_retain;
    q = (1.0 - acresp_lambda) * q + acresp_lambda * reward;
}


/**
 * @brief ADDRESS: agent-based priority-queue comparator.
 * 
 */
struct AgentComparator {
    bool operator()(const std::pair<int, int>& a, const std::pair<int, int>& b) const {
        return a.first < b.first;
    }
};

void LNS::prepareCounterfactualMemory()
{
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;
    for (const Agent& agent : agents)
        queue.emplace(agent.getNumOfDelays(), agent.id);
    std::vector<int> candidates;
    candidates.reserve(k);
    for (int rank = 0; rank < k && !queue.empty(); ++rank)
    {
        candidates.push_back(queue.top().second);
        queue.pop();
    }
    const auto& pending_changed_agents = decision_anchor_tracker.pendingChanged();
    const auto& pending_anchor_agents = decision_anchor_tracker.pendingAnchors();
    std::vector<int> changed_for_prepare(pending_changed_agents.begin(), pending_changed_agents.end());
    std::vector<int> anchors_for_prepare(pending_anchor_agents.begin(), pending_anchor_agents.end());
    if (!pending_changed_agents.empty())
    {
        const auto association_start = Time::now();
        const auto mask = path_association.mask(candidates, pending_changed_agents, memory_association,
            [&](int id) -> const Path& { return agents[id].path; },
            [](const PathEntry& entry) { return entry.location; });
        ++association_events;
        association_candidates += candidates.size();
        association_changed_candidates += mask.changed_candidates;
        association_affected_candidates += mask.affected.size();
        association_added_candidates += mask.affected.size() - mask.changed_candidates;
        association_masked_cells += mask.masked_cells;
        if (memory_association != PathChangeAssociation::Mode::Endpoint)
            for (int id : mask.affected)
                if (!pending_changed_agents.count(id)) changed_for_prepare.push_back(id);
        association_runtime += ((fsec)(Time::now() - association_start)).count();
    }
    cf_memory.prepare(candidates, changed_for_prepare, anchors_for_prepare);
    decision_anchor_tracker.clearPending();
    path_association.clear();
}

int LNS::selectAdaptiveCrespSeed()
{
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    bool use_roulette;
    if (unit(generator) < acresp_epsilon)
        use_roulette = unit(generator) < 0.5;
    else if (acresp_q_roulette > acresp_q_retain)
        use_roulette = true;
    else if (acresp_q_retain > acresp_q_roulette)
        use_roulette = false;
    else
        use_roulette = unit(generator) < 0.5;
    acresp_used_roulette = use_roulette;
    if (use_roulette)
    {
        ++acresp_roulette_selections;
        // Keep the ID Retain table identity-aligned, but do not observe this
        // Roulette decision into the table (on-policy updates only).
        prepareCounterfactualMemory();
        current_index = intent_index = counterfactual_index = -1;
        cf_decision = CounterfactualSelector::Decision();
        current_index = roulette();
        return current_index;
    }
    ++acresp_retain_selections;
    return tackle_small();
}

void LNS::configureMemoryAssociation(const string& mode)
{
    const auto selected = PathChangeAssociation::parseMode(mode);
    if (!iteration_stats.empty())
        throw std::logic_error("Configure memory association before running LNS");
    if (selected != PathChangeAssociation::Mode::Endpoint &&
        (cf_memory.modeName() == "id-mass-matched" ||
         cf_memory.modeName() == "id-capped-recovery" ||
         cf_memory.modeName() == "id-mean-preserving" ||
         cf_memory.modeName() == "id-mp-concentration-control" ||
         cf_memory.modeName() == "id-decision-anchor" ||
         cf_memory.modeName() == "id-anchor-component-control"))
        throw std::invalid_argument("This memory mode requires memoryAssociation=endpoint");
    if (selected != PathChangeAssociation::Mode::Endpoint &&
        (algo != TACKLE_SMALL || cf_memory.modeName() != "id-local"))
        throw std::invalid_argument(mode + " memoryAssociation requires TACKLE with id-local memory");
    memory_association = selected;
}

void LNS::configureCounterfactualSelection(const string& mode, double min_evidence, double margin,
                                          double explore, double mix, const string& decision_log)
{
    const auto selected = CounterfactualSelector::parseMode(mode);
    if (selected != CounterfactualSelector::Mode::Thompson && algo != TACKLE_SMALL)
        throw std::invalid_argument("Non-default cfSelectionMode requires a TACKLE seed algorithm");
    if (!iteration_stats.empty())
        throw std::logic_error("Configure counterfactual selection before running LNS");
    cf_selector.configure(selected, random_seed, min_evidence, margin, explore, mix);
    if (!decision_log.empty())
    {
        cf_decision_log.open(decision_log);
        if (!cf_decision_log) throw std::runtime_error("Cannot write cfDecisionLog: " + decision_log);
        cf_decision_log << "attempt,query,selection_mode,eligible,intent,proposal,executed,intent_rank,proposal_rank,executed_rank,"
            "proposal_alpha,proposal_beta,proposal_evidence,proposal_mean,proposal_variance,"
            "intent_alpha,intent_beta,intent_evidence,intent_mean,intent_variance,mean_advantage,required_margin,"
            "support_mass_pass,supported,control_uniform,branch_probability,branch,actual_intervention,repair_called,repair_improved,"
            "delay_gain,selection_runtime,repair_runtime,attempt_end_runtime\n";
    }
}

void LNS::writeDecisionLog(double selection_elapsed, double repair_elapsed)
{
    if (!cf_decision_log.is_open() || !cf_decision.valid) return;
    const auto& d = cf_decision;
    if (!d.feedback_recorded) throw std::logic_error("Counterfactual decision has no repair/no-repair outcome");
    cf_decision_log << std::setprecision(17) << iteration_stats.size() << ',' << cf_select_calls << ','
                    << cf_selector.modeName() << ',' << d.eligible << ',' << d.intent << ','
                    << d.proposal << ',' << d.executed << ',' << d.intent_rank << ','
                    << d.proposal_rank << ',' << d.executed_rank << ',';
    const auto value = [&](double number) {
        if (std::isfinite(number)) cf_decision_log << number;
        cf_decision_log << ',';
    };
    for (const auto* cell : {&d.proposal_cell, &d.intent_cell})
    {
        value(cell->alpha); value(cell->beta); value(cell->evidence);
        value(cell->mean); value(cell->variance);
    }
    value(d.advantage); value(d.required_margin);
    cf_decision_log << d.support_mass_pass << ',' << d.supported << ',';
    value(d.uniform); value(d.branch_probability);
    cf_decision_log << d.branch << ',' << d.actual_intervention << ',' << d.repair_called << ',';
    if (d.repair_called) cf_decision_log << d.improved;
    cf_decision_log << ',';
    if (d.repair_called) cf_decision_log << d.delay_gain;
    cf_decision_log << ',' << selection_elapsed << ',' << repair_elapsed << ',' << runtime << '\n';
    if (!cf_decision_log) throw std::runtime_error("Failed writing cfDecisionLog");
}

void LNS::writeDiagnostics(const string& file_name) const
{
    std::ofstream output(file_name);
    if (!output) throw std::runtime_error("Cannot write diagnostics: " + file_name);
    const auto& stats = cf_memory.stats();
    const auto& anchor_events = decision_anchor_tracker.stats();
    output << std::setprecision(17)
           << "{\n  \"schema_version\": "
           << (cf_memory.usesDecisionAnchorDecay() ? 9 :
               (cf_memory.usesMeanPreservingDecay() ? 8 :
               (cf_memory.usesCappedRecovery() ? 7 : 6))) << ",\n";
    cf_selector.writeDiagnosticsFields(output);
    output << "  \"cf_decision_log_enabled\": " << (cf_decision_log.is_open() ? "true" : "false") << ",\n"
           << "  \"memory_mode\": \"" << cf_memory.modeName() << "\",\n"
           << "  \"memory_decay\": " << cf_memory.decay() << ",\n"
           << "  \"memory_local_decay\": " << cf_memory.localDecay() << ",\n"
           << "  \"memory_recovery_cap\": " << cf_memory.recoveryCap() << ",\n"
           << "  \"memory_association_mode\": \"" << PathChangeAssociation::modeName(memory_association) << "\",\n"
           << "  \"association_events\": " << association_events << ",\n"
           << "  \"association_candidates\": " << association_candidates << ",\n"
           << "  \"association_changed_candidates\": " << association_changed_candidates << ",\n"
           << "  \"association_affected_candidates\": " << association_affected_candidates << ",\n"
           << "  \"association_added_candidates\": " << association_added_candidates << ",\n"
           << "  \"association_masked_cells\": " << association_masked_cells << ",\n"
           << "  \"association_runtime\": " << association_runtime << ",\n"
           << "  \"association_snapshot_runtime\": " << association_snapshot_runtime << ",\n"
           << "  \"pending_association_records\": " << path_association.pendingRecords() << ",\n"
           << "  \"uses_counterfactual_memory\": " << (algo == TACKLE_SMALL ? "true" : "false") << ",\n"
           << "  \"seed\": " << random_seed << ",\n"
           << "  \"k\": " << k << ",\n"
           << "  \"neighbor_size\": " << neighbor_size << ",\n"
           << "  \"repair_time_limit_requested\": " << requested_repair_time_limit << ",\n"
           << "  \"repair_time_limit_effective\": " << replan_time_limit << ",\n"
           << "  \"repair_time_limit_mode\": \"" << (requested_repair_time_limit > 0 ? "explicit" : "legacy_ratio") << "\",\n"
           << "  \"attempts\": " << (iteration_stats.empty() ? 0 : iteration_stats.size() - 1) << ",\n"
           << "  \"accepted_repairs\": " << accepted_repairs << ",\n"
           << "  \"path_change_events\": " << path_change_events << ",\n"
           << "  \"pending_changed_agents\": "
           << decision_anchor_tracker.pendingChanged().size() << ",\n"
           << "  \"neighbor_failures\": " << num_of_neighbor_failures << ",\n"
           << "  \"select_calls\": " << cf_select_calls << ",\n"
           << "  \"interventions\": " << cf_interventions << ",\n"
           << "  \"mean_coverage\": " << (cf_select_calls ? coverage_sum / cf_select_calls : 0) << ",\n"
           << "  \"selection_runtime\": " << selection_runtime << ",\n"
           << "  \"repair_runtime\": " << repair_runtime << ",\n"
           << "  \"repair_calls\": " << repair_calls << ",\n"
           << "  \"repair_failures\": " << repair_calls - accepted_repairs << ",\n"
           << "  \"repair_success_runtime\": " << repair_success_runtime << ",\n"
           << "  \"repair_failure_runtime\": " << repair_failure_runtime << ",\n"
           << "  \"improvement_total\": " << improvement_total << ",\n"
           << "  \"pp_repair_calls\": " << pp_repair_calls << ",\n"
           << "  \"pp_stop_improved\": " << pp_stop_improved << ",\n"
           << "  \"pp_stop_cost_bound\": " << pp_stop_cost_bound << ",\n"
           << "  \"pp_stop_path_search_failed\": " << pp_stop_path_search_failed << ",\n"
           << "  \"pp_stop_deadline_before_agent\": " << pp_stop_deadline_before_agent << ",\n"
           << "  \"pp_budget_checks\": " << pp_budget_checks << ",\n"
           << "  \"pp_global_budget_limited_calls\": " << pp_global_budget_limited_calls << ",\n"
           << "  \"pp_loop_exit_after_budget\": " << pp_loop_exit_after_budget << ",\n"
           << "  \"pp_improved_after_budget\": " << pp_improved_after_budget << ",\n"
           << "  \"prepares\": " << stats.prepares << ",\n"
           << "  \"rank_changes\": " << stats.rank_changes << ",\n"
           << "  \"pure_rank_reorders\": " << stats.pure_rank_reorders << ",\n"
           << "  \"membership_changes\": " << stats.membership_changes << ",\n"
           << "  \"hard_resets\": " << stats.hard_resets << ",\n"
           << "  \"migrated_cells\": " << stats.migrated_cells << ",\n"
           << "  \"new_cells\": " << stats.new_cells << ",\n"
           << "  \"discounted_cells\": " << stats.discounted_cells << ",\n"
           << "  \"observations\": " << stats.observations << ",\n"
           << "  \"successes\": " << stats.successes << ",\n"
           << "  \"selection_queries\": " << stats.selection_queries << ",\n"
           << "  \"warm_evidence_threshold\": " << CounterfactualMemory::warmEvidenceThreshold() << ",\n"
           << "  \"warm_row_queries\": " << stats.warm_row_queries << ",\n"
           << "  \"warm_chosen_cells\": " << stats.warm_chosen_cells << ",\n"
           << "  \"reused_chosen_cells\": " << stats.reused_chosen_cells << ",\n"
           << "  \"row_evidence_sum\": " << stats.row_evidence_sum << ",\n"
           << "  \"chosen_cell_evidence_sum\": " << stats.chosen_cell_evidence_sum << ",\n"
           << "  \"mean_row_evidence\": " << (stats.selection_queries ? stats.row_evidence_sum / stats.selection_queries : 0) << ",\n"
           << "  \"mean_chosen_cell_evidence\": " << (stats.selection_queries ? stats.chosen_cell_evidence_sum / stats.selection_queries : 0) << ",\n"
           << "  \"chosen_cell_age_sum\": " << stats.chosen_cell_age_sum << ",\n"
           << "  \"chosen_cell_age_max\": " << stats.chosen_cell_age_max << ",\n"
           << "  \"mean_reused_chosen_cell_age\": " << (stats.reused_chosen_cells ? static_cast<double>(stats.chosen_cell_age_sum) / stats.reused_chosen_cells : 0) << ",\n"
           << "  \"current_evidence\": " << cf_memory.evidence() << ",\n"
           << "  \"discarded_evidence\": " << stats.discarded_evidence << ",\n"
           << "  \"discounted_evidence\": " << stats.discounted_evidence;
    if (cf_memory.usesCappedRecovery())
    {
        const double retain_success = cf_memory.retainSuccessEvidence();
        const double retain_failure = cf_memory.retainFailureEvidence();
        const double gap_success = cf_memory.recoveryGapSuccess();
        const double gap_failure = cf_memory.recoveryGapFailure();
        output << ",\n  \"local_current_success_evidence\": " << cf_memory.successEvidence()
               << ",\n  \"local_current_failure_evidence\": " << cf_memory.failureEvidence()
               << ",\n  \"local_discarded_success_evidence\": " << stats.discarded_success_evidence
               << ",\n  \"local_discarded_failure_evidence\": " << stats.discarded_failure_evidence
               << ",\n  \"local_discounted_success_evidence\": " << stats.discounted_success_evidence
               << ",\n  \"local_discounted_failure_evidence\": " << stats.discounted_failure_evidence
               << ",\n  \"retain_current_success_evidence\": " << retain_success
               << ",\n  \"retain_current_failure_evidence\": " << retain_failure
               << ",\n  \"retain_discarded_success_evidence\": " << stats.recovery_retain_discarded_success
               << ",\n  \"retain_discarded_failure_evidence\": " << stats.recovery_retain_discarded_failure
               << ",\n  \"recovery_gap_success\": " << gap_success
               << ",\n  \"recovery_gap_failure\": " << gap_failure
               << ",\n  \"recovery_gap_total\": " << gap_success + gap_failure
               << ",\n  \"recovery_gap_zero_queries\": " << stats.recovery_gap_zero_queries
               << ",\n  \"recovery_full_queries\": " << stats.recovery_full_queries
               << ",\n  \"recovery_capped_queries\": " << stats.recovery_capped_queries
               << ",\n  \"recovery_borrowed_success\": " << stats.recovery_borrowed_success
               << ",\n  \"recovery_borrowed_failure\": " << stats.recovery_borrowed_failure
               << ",\n  \"recovery_borrowed_total\": "
               << stats.recovery_borrowed_success + stats.recovery_borrowed_failure
               << ",\n  \"recovery_rho_sum\": " << stats.recovery_rho_sum
               << ",\n  \"recovery_rho_min\": "
               << (stats.selection_queries ? stats.recovery_rho_min : 0)
               << ",\n  \"recovery_rho_max\": " << stats.recovery_rho_max
               << ",\n  \"recovery_invariant_violations\": " << cf_memory.recoveryInvariantViolations()
               << ",\n  \"recovery_max_invariant_violation\": " << cf_memory.recoveryMaxInvariantViolation();
    }
    if (cf_memory.usesMeanPreservingDecay())
    {
        output << ",\n  \"mp_current_success_evidence\": " << cf_memory.successEvidence()
               << ",\n  \"mp_current_failure_evidence\": " << cf_memory.failureEvidence()
               << ",\n  \"mp_discarded_success_evidence\": " << stats.discarded_success_evidence
               << ",\n  \"mp_discarded_failure_evidence\": " << stats.discarded_failure_evidence
               << ",\n  \"mp_removed_success_evidence\": " << stats.discounted_success_evidence
               << ",\n  \"mp_removed_failure_evidence\": " << stats.discounted_failure_evidence
               << ",\n  \"mp_requested_removal\": " << stats.mp_requested_removal
               << ",\n  \"mp_realized_removal\": " << stats.mp_realized_removal
               << ",\n  \"mp_floor_shortfall\": " << stats.mp_floor_shortfall
               << ",\n  \"mp_affected_evidence_cells\": " << stats.mp_affected_evidence_cells
               << ",\n  \"mp_nontrivial_decay_cells\": " << stats.mp_nontrivial_decay_cells
               << ",\n  \"mp_floor_limited_cells\": " << stats.mp_floor_limited_cells
               << ",\n  \"mp_one_sided_noop_cells\": " << stats.mp_one_sided_noop_cells
               << ",\n  \"mp_balanced_cells\": " << stats.mp_balanced_cells
               << ",\n  \"mp_distinguishing_cells\": " << stats.mp_distinguishing_cells
               << ",\n  \"mp_shadow_mean_shift_sum\": " << stats.mp_shadow_mean_shift_sum
               << ",\n  \"mp_shadow_mean_shift_max\": " << stats.mp_shadow_mean_shift_max
               << ",\n  \"mp_actual_mean_shift_sum\": " << stats.mp_actual_mean_shift_sum
               << ",\n  \"mp_actual_mean_shift_max\": " << stats.mp_actual_mean_shift_max
               << ",\n  \"mp_mean_preservation_error_max\": " << stats.mp_mean_preservation_error_max
               << ",\n  \"mp_matched_concentration_error_max\": " << stats.mp_matched_concentration_error_max
               << ",\n  \"mp_matched_removal_error_max\": " << stats.mp_matched_removal_error_max
               << ",\n  \"mp_warm_one_sided_queries\": " << stats.mp_warm_one_sided_queries
               << ",\n  \"mp_warm_two_sided_queries\": " << stats.mp_warm_two_sided_queries
               << ",\n  \"mp_treated_chosen_queries\": " << stats.mp_treated_chosen_queries
               << ",\n  \"mp_distinguishing_treated_chosen_queries\": "
               << stats.mp_distinguishing_treated_chosen_queries
               << ",\n  \"mp_invariant_violations\": " << stats.mp_invariant_violations
               << ",\n  \"mp_invariant_max_error\": " << stats.mp_invariant_max_error;
    }
    if (cf_memory.usesDecisionAnchorDecay())
    {
        output << ",\n  \"pending_anchor_agents\": "
               << decision_anchor_tracker.pendingAnchors().size()
               << ",\n  \"failures\": " << stats.observations - stats.successes
               << ",\n  \"anchor_decision_events\": " << anchor_events.decision_events
               << ",\n  \"anchor_zero_id_events\": " << anchor_events.zero_id_events
               << ",\n  \"anchor_one_id_events\": " << anchor_events.one_id_events
               << ",\n  \"anchor_two_id_events\": " << anchor_events.two_id_events
               << ",\n  \"anchor_changed_ids\": " << anchor_events.changed_ids
               << ",\n  \"anchor_ids\": " << anchor_events.anchor_ids
               << ",\n  \"anchor_bystander_ids\": " << anchor_events.bystander_ids
               << ",\n  \"anchor_strict_subset_events\": "
               << anchor_events.strict_subset_events
               << ",\n  \"anchor_current_success_evidence\": " << cf_memory.successEvidence()
               << ",\n  \"anchor_current_failure_evidence\": " << cf_memory.failureEvidence()
               << ",\n  \"anchor_discarded_success_evidence\": "
               << stats.discarded_success_evidence
               << ",\n  \"anchor_discarded_failure_evidence\": "
               << stats.discarded_failure_evidence
               << ",\n  \"anchor_removed_success_evidence\": "
               << stats.discounted_success_evidence
               << ",\n  \"anchor_removed_failure_evidence\": "
               << stats.discounted_failure_evidence
               << ",\n  \"anchor_update_events\": " << stats.anchor_update_events
               << ",\n  \"anchor_strict_subset_updates\": "
               << stats.anchor_strict_subset_updates
               << ",\n  \"anchor_affected_evidence_cells\": "
               << stats.anchor_affected_evidence_cells
               << ",\n  \"anchor_full_affected_evidence_cells\": "
               << stats.anchor_full_affected_evidence_cells
               << ",\n  \"anchor_nontrivial_decay_cells\": "
               << stats.anchor_nontrivial_decay_cells
               << ",\n  \"anchor_distinguishing_cells\": "
               << stats.anchor_distinguishing_cells
               << ",\n  \"anchor_treated_chosen_queries\": "
               << stats.anchor_treated_chosen_queries
               << ",\n  \"anchor_distinguishing_treated_chosen_queries\": "
               << stats.anchor_distinguishing_treated_chosen_queries
               << ",\n  \"anchor_mask_success_evidence\": "
               << stats.anchor_mask_success_evidence
               << ",\n  \"anchor_mask_failure_evidence\": "
               << stats.anchor_mask_failure_evidence
               << ",\n  \"anchor_full_mask_success_evidence\": "
               << stats.anchor_full_mask_success_evidence
               << ",\n  \"anchor_full_mask_failure_evidence\": "
               << stats.anchor_full_mask_failure_evidence
               << ",\n  \"anchor_requested_removed_success\": "
               << stats.anchor_requested_removed_success
               << ",\n  \"anchor_requested_removed_failure\": "
               << stats.anchor_requested_removed_failure
               << ",\n  \"anchor_requested_removed_total\": "
               << stats.anchor_requested_removed_success +
                    stats.anchor_requested_removed_failure
               << ",\n  \"anchor_realized_removed_success\": "
               << stats.anchor_realized_removed_success
               << ",\n  \"anchor_realized_removed_failure\": "
               << stats.anchor_realized_removed_failure
               << ",\n  \"anchor_realized_removed_total\": "
               << stats.anchor_realized_removed_success +
                    stats.anchor_realized_removed_failure
               << ",\n  \"anchor_shadow_control_removed_success\": "
               << stats.anchor_shadow_control_removed_success
               << ",\n  \"anchor_shadow_control_removed_failure\": "
               << stats.anchor_shadow_control_removed_failure
               << ",\n  \"anchor_eta_success_sum\": " << stats.anchor_eta_success_sum
               << ",\n  \"anchor_eta_failure_sum\": " << stats.anchor_eta_failure_sum
               << ",\n  \"anchor_eta_success_min\": "
               << (stats.anchor_update_events ? stats.anchor_eta_success_min : 0)
               << ",\n  \"anchor_eta_success_max\": " << stats.anchor_eta_success_max
               << ",\n  \"anchor_eta_failure_min\": "
               << (stats.anchor_update_events ? stats.anchor_eta_failure_min : 0)
               << ",\n  \"anchor_eta_failure_max\": " << stats.anchor_eta_failure_max
               << ",\n  \"anchor_component_match_error_max\": "
               << stats.anchor_component_match_error_max
               << ",\n  \"anchor_invariant_violations\": "
               << stats.anchor_invariant_violations
               << ",\n  \"anchor_invariant_max_error\": "
               << stats.anchor_invariant_max_error;
    }
    output << ",\n  \"adaptive_cresp\": " << (adaptive_cresp ? "true" : "false")
           << ",\n  \"acresp_lambda\": " << acresp_lambda
           << ",\n  \"acresp_epsilon\": " << acresp_epsilon
           << ",\n  \"acresp_q_retain\": " << acresp_q_retain
           << ",\n  \"acresp_q_roulette\": " << acresp_q_roulette
           << ",\n  \"acresp_retain_selections\": " << acresp_retain_selections
           << ",\n  \"acresp_roulette_selections\": " << acresp_roulette_selections;
    output << "\n}\n";
}

bool LNS::run()
{
    // only for statistic analysis, and thus is not included in runtime
    sum_of_distances = 0;
    for (const auto & agent : agents)
    {
        sum_of_distances += agent.path_planner->my_heuristic[agent.path_planner->start_location];
    }

    initial_solution_runtime = 0;
    start_time = Time::now();
    bool succ = getInitialSolution();
    initial_solution_runtime = ((fsec)(Time::now() - start_time)).count();
    if (!succ && initial_solution_runtime < time_limit)
    {
        if (use_init_lns)
        {
            init_lns = new InitLNS(instance, agents, time_limit - initial_solution_runtime,
                    replan_algo_name,init_destroy_name, neighbor_size, screen, bandit_algorithm_name, numberOfNeighborhoodSizeCandidates);
            init_lns->setRandomSeed(random_seed ^ 0x9e3779b9U);
            succ = init_lns->run();
            if (succ) // accept new paths
            {
                path_table.reset();
                for (const auto & agent : agents)
                {
                    path_table.insertPath(agent.id, agent.path);
                }
                init_lns->clear();
                initial_sum_of_costs = init_lns->sum_of_costs;
                sum_of_costs = initial_sum_of_costs;
            }
            initial_solution_runtime = ((fsec)(Time::now() - start_time)).count();
        }
        else // use random restart
        {
            while (!succ && initial_solution_runtime < time_limit)
            {
                succ = getInitialSolution();
                initial_solution_runtime = ((fsec)(Time::now() - start_time)).count();
                restart_times++;
            }
        }
    }

    int searchSuccess = succ? 1 : 0;
    string weights = "";
    iteration_stats.emplace_back(neighbor.agents.size(),
                                 initial_sum_of_costs, initial_solution_runtime, init_algo_name, weights , 0, 0, searchSuccess);
    runtime = initial_solution_runtime;
    if (succ)
    {
        if (screen >= 1)
            cout << "Initial solution cost = " << initial_sum_of_costs << ", "
                 << "runtime = " << initial_solution_runtime << endl;
    }
    else
    {
        cout << "Failed to find an initial solution in "
             << runtime << " seconds after  " << restart_times << " restarts" << endl;
        return false; // terminate because no initial solution is found
    }

    while (runtime < time_limit && iteration_stats.size() <= static_cast<size_t>(num_of_iterations) &&
           sum_of_costs > sum_of_distances)
    {
        runtime =((fsec)(Time::now() - start_time)).count();
        if (runtime >= time_limit)
            break;
        current_index = intent_index = counterfactual_index = -1;
        cf_decision = CounterfactualSelector::Decision();
        neighbor.agents.clear();
        if(screen >= 1)
            validateSolution();
        if (ALNS)
        {
            chooseDestroyHeuristicbyALNS();
        }
        const auto selection_start = Time::now();
        switch (destroy_strategy)
        {
            case RANDOMWALK:
                succ = generateNeighborByRandomWalk(0);
                break;
            case INTERSECTION:
                succ = generateNeighborByIntersection();
                break;
            case RANDOMAGENTS:
                neighbor.agents.resize(agents.size());
                for (int i = 0; i < (int)agents.size(); i++)
                    neighbor.agents[i] = i;
                if (neighbor.agents.size() > neighbor_size)
                {
                    std::random_shuffle(neighbor.agents.begin(), neighbor.agents.end());
                    neighbor.agents.resize(neighbor_size);
                }
                assert(neighbor.agents.size() > 0);
                succ = true;
                break;
            case DESTROY_COUNT:
                succ = generateNeighborByRandomWalk(1);
                break;
            default:
                cerr << "Wrong neighbor generation strategy" << endl;
                exit(-1);
        }
        const double selection_elapsed = ((fsec)(Time::now() - selection_start)).count();
        selection_runtime += selection_elapsed;
        searchSuccess = succ? 1 : 0;
        if(!succ || neighbor.agents.empty())
        {
            // Preserve the upstream learning target: no repair means no update.
            ++num_of_neighbor_failures;
            cf_selector.recordNoRepair(cf_decision);
            runtime = ((fsec)(Time::now() - start_time)).count();
            updateAdaptiveCrespReward(selection_elapsed, 0);
            writeDecisionLog(selection_elapsed, 0);
            iteration_stats.emplace_back(neighbor.agents.size(), sum_of_costs, runtime,
                                         replan_algo_name, weights, 0, 0, 0);
            continue;
        }

        // store the neighbor information
        neighbor.old_paths.resize(neighbor.agents.size());
        neighbor.old_sum_of_costs = 0;
        for (int i = 0; i < (int)neighbor.agents.size(); i++)
        {
            neighbor.old_paths[i] = agents[neighbor.agents[i]].path;
            path_table.deletePath(neighbor.agents[i], agents[neighbor.agents[i]].path);
            neighbor.old_sum_of_costs += agents[neighbor.agents[i]].path.size() - 1;
        }

        const auto repair_start = Time::now();
        if (replan_algo_name == "EECBS")
            succ = runEECBS();
        else if (replan_algo_name == "CBS")
            succ = runCBS();
        else if (replan_algo_name == "PP")
            succ = runPP();
        else
        {
            cerr << "Wrong replanning strategy" << endl;
            exit(-1);
        }
        const double repair_elapsed = ((fsec)(Time::now() - repair_start)).count();
        repair_runtime += repair_elapsed;
        ++repair_calls;
        const bool improved = succ && neighbor.sum_of_costs < neighbor.old_sum_of_costs;
        updateSeedReward(improved, improved ? neighbor.old_sum_of_costs - neighbor.sum_of_costs : 0);
        if (improved)
        {
            ++accepted_repairs;
            repair_success_runtime += repair_elapsed;
            improvement_total += neighbor.old_sum_of_costs - neighbor.sum_of_costs;
        }
        else repair_failure_runtime += repair_elapsed;
        // A rejected repair has already rolled back. Equal-cost CBS acceptance
        // may still change paths, so structural changes are independent of reward.
        if (succ && algo == TACKLE_SMALL)
        {
            bool changed = false;
            std::unordered_set<int> event_changed_agents;
            for (size_t i = 0; i < neighbor.agents.size(); ++i)
            {
                const auto& before = neighbor.old_paths[i];
                const auto& after = agents[neighbor.agents[i]].path;
                bool same = before.size() == after.size();
                for (size_t t = 0; same && t < before.size(); ++t)
                    same = before[t].location == after[t].location;
                if (!same)
                {
                    event_changed_agents.insert(neighbor.agents[i]);
                    if (memory_association != PathChangeAssociation::Mode::Endpoint)
                    {
                        const auto snapshot_start = Time::now();
                        path_association.record(neighbor.agents[i], before, after,
                            [](const PathEntry& entry) { return entry.location; });
                        association_snapshot_runtime += ((fsec)(Time::now() - snapshot_start)).count();
                    }
                    changed = true;
                }
            }
            if (changed)
            {
                ++path_change_events;
                // A legal counterfactual choice supplies the intent/executed
                // decision roles.  Intersect within this event before the
                // tracker unions pending IDs across events.
                decision_anchor_tracker.record(event_changed_agents, cf_decision.eligible,
                                               cf_decision.intent, cf_decision.executed);
            }
        }
        searchSuccess = improved ? 1 : 0;
        if (ALNS) // update destroy heuristics
        {
            const bool condition = neighbor.old_sum_of_costs > neighbor.sum_of_costs;
            double value = (neighbor.old_sum_of_costs - neighbor.sum_of_costs);//
            if(neighbor.agents.size())
            {
                value /= neighbor.agents.size();
            }
            updateDestroyAndNeighborhoodWeights(value, condition);
        }
        runtime = ((fsec)(Time::now() - start_time)).count();
        const int delay_before = sum_of_costs - sum_of_distances;
        sum_of_costs += neighbor.sum_of_costs - neighbor.old_sum_of_costs;
        updateAdaptiveCrespReward(selection_elapsed + repair_elapsed,
                                  delay_before - (sum_of_costs - sum_of_distances));
        if (screen >= 1)
            cout << "Iteration " << iteration_stats.size() << ", "
                 << "group size = " << neighbor.agents.size() << ", "
                 << "solution cost = " << sum_of_costs << ", "
                 << "remaining time = " << time_limit - runtime << endl;

        double weightSum = 0;
        for (size_t i = 0; i < neighborhoodBanditStats.size(); ++i) {
            for (int j = 0; j < neighborhoodBanditStats[i]->destroy_weights.size(); j++){
                weightSum += neighborhoodBanditStats[i]->destroy_weights[j];
            }
        }
        writeDecisionLog(selection_elapsed, repair_elapsed);
        iteration_stats.emplace_back(neighbor.agents.size(), sum_of_costs, runtime, replan_algo_name, weights, 0, 0, searchSuccess);
    }


    average_group_size = - iteration_stats.front().num_of_agents;
    for (const auto& data : iteration_stats)
        average_group_size += data.num_of_agents;
    if (average_group_size > 0)
        average_group_size /= (double)(iteration_stats.size() - 1);

    cout << getSolverName() << ": "
         << "runtime = " << runtime << ", "
         << "iterations = " << iteration_stats.size() << ", "
         << "solution cost = " << sum_of_costs << ", "
         << "initial solution cost = " << initial_sum_of_costs << ", "
         << "failed iterations = " << num_of_failures << endl;
    return true;
}


bool LNS::getInitialSolution()
{
    neighbor.agents.resize(agents.size());
    for (int i = 0; i < (int)agents.size(); i++)
        neighbor.agents[i] = i;
    neighbor.old_sum_of_costs = MAX_COST;
    neighbor.sum_of_costs = 0;
    bool succ = false;
    if (init_algo_name == "EECBS")
        succ = runEECBS();
    else if (init_algo_name == "PP")
        succ = runPP();
    else if (init_algo_name == "PIBT")
        succ = runPIBT();
    else if (init_algo_name == "PPS")
        succ = runPPS();
    else if (init_algo_name == "winPIBT")
        succ = runWinPIBT();
    else if (init_algo_name == "CBS")
        succ = runCBS();
    else
    {
        cerr <<  "Initial MAPF solver " << init_algo_name << " does not exist!" << endl;
        exit(-1);
    }
    if (succ)
    {
        initial_sum_of_costs = neighbor.sum_of_costs;
        sum_of_costs = neighbor.sum_of_costs;
        return true;
    }
    else
    {
        return false;
    }

}

bool LNS::runEECBS()
{
    vector<SingleAgentSolver*> search_engines;
    search_engines.reserve(neighbor.agents.size());
    for (int i : neighbor.agents)
    {
        search_engines.push_back(agents[i].path_planner);
    }

    ECBS ecbs(search_engines, screen - 1, &path_table);
    ecbs.setPrioritizeConflicts(true);
    ecbs.setDisjointSplitting(false);
    ecbs.setBypass(true);
    ecbs.setRectangleReasoning(true);
    ecbs.setCorridorReasoning(true);
    ecbs.setHeuristicType(heuristics_type::WDG, heuristics_type::GLOBAL);
    ecbs.setTargetReasoning(true);
    ecbs.setMutexReasoning(false);
    ecbs.setConflictSelectionRule(conflict_selection::EARLIEST);
    ecbs.setNodeSelectionRule(node_selection::NODE_CONFLICTPAIRS);
    ecbs.setSavingStats(false);
    double w;
    if (iteration_stats.empty())
        w = 5; // initial run
    else
        w = 1.1; // replan
    ecbs.setHighLevelSolver(high_level_solver_type::EES, w);
    runtime = ((fsec)(Time::now() - start_time)).count();
    double T = time_limit - runtime;
    if (!iteration_stats.empty()) // replan
        T = min(T, replan_time_limit);
    bool succ = ecbs.solve(T, 0);
    if (succ && ecbs.solution_cost < neighbor.old_sum_of_costs) // accept new paths
    {
        auto id = neighbor.agents.begin();
        for (size_t i = 0; i < neighbor.agents.size(); i++)
        {
            agents[*id].path = *ecbs.paths[i];
            path_table.insertPath(agents[*id].id, agents[*id].path);
            ++id;
        }
        neighbor.sum_of_costs = ecbs.solution_cost;
        if (sum_of_costs_lowerbound < 0)
            sum_of_costs_lowerbound = ecbs.getLowerBound();
    }
    else // stick to old paths
    {
        if (!neighbor.old_paths.empty())
        {
            for (int id : neighbor.agents)
            {
                path_table.insertPath(agents[id].id, agents[id].path);
            }
            neighbor.sum_of_costs = neighbor.old_sum_of_costs;
        }
        if (!succ)
            num_of_failures++;
    }
    return succ;
}
bool LNS::runCBS()
{
    if (screen >= 2)
        cout << "old sum of costs = " << neighbor.old_sum_of_costs << endl;
    vector<SingleAgentSolver*> search_engines;
    search_engines.reserve(neighbor.agents.size());
    for (int i : neighbor.agents)
    {
        search_engines.push_back(agents[i].path_planner);
    }

    CBS cbs(search_engines, screen - 1, &path_table);
    cbs.setPrioritizeConflicts(true);
    cbs.setDisjointSplitting(false);
    cbs.setBypass(true);
    cbs.setRectangleReasoning(true);
    cbs.setCorridorReasoning(true);
    cbs.setHeuristicType(heuristics_type::WDG, heuristics_type::ZERO);
    cbs.setTargetReasoning(true);
    cbs.setMutexReasoning(false);
    cbs.setConflictSelectionRule(conflict_selection::EARLIEST);
    cbs.setNodeSelectionRule(node_selection::NODE_CONFLICTPAIRS);
    cbs.setSavingStats(false);
    cbs.setHighLevelSolver(high_level_solver_type::ASTAR, 1);
    runtime = ((fsec)(Time::now() - start_time)).count();
    double T = time_limit - runtime; // time limit
    if (!iteration_stats.empty()) // replan
        T = min(T, replan_time_limit);
    bool succ = cbs.solve(T, 0);
    if (succ && cbs.solution_cost <= neighbor.old_sum_of_costs) // accept new paths
    {
        auto id = neighbor.agents.begin();
        for (size_t i = 0; i < neighbor.agents.size(); i++)
        {
            agents[*id].path = *cbs.paths[i];
            path_table.insertPath(agents[*id].id, agents[*id].path);
            ++id;
        }
        neighbor.sum_of_costs = cbs.solution_cost;
        if (sum_of_costs_lowerbound < 0)
            sum_of_costs_lowerbound = cbs.getLowerBound();
    }
    else // stick to old paths
    {
        if (!neighbor.old_paths.empty())
        {
            for (int id : neighbor.agents)
            {
                path_table.insertPath(agents[id].id, agents[id].path);
            }
            neighbor.sum_of_costs = neighbor.old_sum_of_costs;

        }
        if (!succ)
            num_of_failures++;
    }
    return succ;
}
bool LNS::runPP()
{
    const bool is_repair = !iteration_stats.empty();
    enum class StopReason { Improved, CostBound, PathSearchFailed, DeadlineBeforeAgent };
    StopReason stop_reason = StopReason::CostBound;
    auto shuffled_agents = neighbor.agents;
    std::random_shuffle(shuffled_agents.begin(), shuffled_agents.end());
    if (screen >= 2) {
        for (auto id : shuffled_agents)
            cout << id << "(" << agents[id].path_planner->my_heuristic[agents[id].path_planner->start_location] <<
                "->" << agents[id].path.size() - 1 << "), ";
        cout << endl;
    }
    int remaining_agents = (int)shuffled_agents.size();
    auto p = shuffled_agents.begin();
    neighbor.sum_of_costs = 0;
    runtime = ((fsec)(Time::now() - start_time)).count();
    double T = time_limit - runtime; // time limit
    if (is_repair)
    {
        ++pp_repair_calls;
        if (T < replan_time_limit) ++pp_global_budget_limited_calls;
        T = min(T, replan_time_limit);
    }
    auto time = Time::now();
    ConstraintTable constraint_table(instance.num_of_cols, instance.map_size, &path_table);
    while (p != shuffled_agents.end())
    {
        // Preserve the old before-agent soft deadline and one clock read per
        // check. No deadline is introduced inside SIPP/SpaceTimeAStar.
        const double elapsed = ((fsec)(Time::now() - time)).count();
        if (is_repair) ++pp_budget_checks;
        if (!(elapsed < T))
        {
            stop_reason = StopReason::DeadlineBeforeAgent;
            break;
        }
        int id = *p;
        if (screen >= 3)
            cout << "Remaining agents = " << remaining_agents <<
                 ", remaining time = " << T - ((fsec)(Time::now() - time)).count() << " seconds. " << endl
                 << "Agent " << agents[id].id << endl;
        agents[id].path = agents[id].path_planner->findPath(constraint_table);
        if (agents[id].path.empty())
        {
            stop_reason = StopReason::PathSearchFailed;
            break;
        }
        neighbor.sum_of_costs += (int)agents[id].path.size() - 1;
        if (neighbor.sum_of_costs >= neighbor.old_sum_of_costs)
        {
            stop_reason = StopReason::CostBound;
            break;
        }
        remaining_agents--;
        path_table.insertPath(agents[id].id, agents[id].path);
        ++p;
    }
    if (remaining_agents == 0 && neighbor.sum_of_costs < neighbor.old_sum_of_costs)
        stop_reason = StopReason::Improved;
    if (is_repair)
    {
        // An observed overrun is separate from the mutually exclusive reason.
        // A completed last search can still be accepted after the soft budget.
        const bool reached_budget = ((fsec)(Time::now() - time)).count() >= T;
        if (reached_budget) ++pp_loop_exit_after_budget;
        switch (stop_reason)
        {
            case StopReason::Improved:
                ++pp_stop_improved;
                if (reached_budget) ++pp_improved_after_budget;
                break;
            case StopReason::CostBound: ++pp_stop_cost_bound; break;
            case StopReason::PathSearchFailed: ++pp_stop_path_search_failed; break;
            case StopReason::DeadlineBeforeAgent: ++pp_stop_deadline_before_agent; break;
        }
    }
    if (remaining_agents == 0 && neighbor.sum_of_costs <= neighbor.old_sum_of_costs) // accept new paths
    {
        return true;
    }
    else // stick to old paths
    {
        if (p != shuffled_agents.end())
            num_of_failures++;
        auto p2 = shuffled_agents.begin();
        while (p2 != p)
        {
            int a = *p2;
            path_table.deletePath(agents[a].id, agents[a].path);
            ++p2;
        }
        if (!neighbor.old_paths.empty())
        {
            p2 = neighbor.agents.begin();
            for (int i = 0; i < (int)neighbor.agents.size(); i++)
            {
                int a = *p2;
                agents[a].path = neighbor.old_paths[i];
                path_table.insertPath(agents[a].id, agents[a].path);
                ++p2;
            }
            neighbor.sum_of_costs = neighbor.old_sum_of_costs;
        }
        return false;
    }
}
void LNS::updateSeedReward(bool improved, int improvement)
{
    if (destroy_strategy == RANDOMWALK || destroy_strategy == DESTROY_COUNT)
    {
        if (current_index < 0)
            return;
        // DESTROY_COUNT invokes ADDRESS even when the configured seed algorithm differs.
        if (algo == BERNOULIE || destroy_strategy == DESTROY_COUNT)
        {
            (improved ? alpha : beta)[current_index]++;
        }
        else if (algo == TACKLE_SMALL)
        {
            cf_selector.observeRepair(cf_memory, cf_decision, improved, improvement);
        }
        else if (algo == NORMAL)
        {
            const double reward = sum_of_costs;
            const double n = (*frequency)[current_index];
            const double old_mu = mu[current_index];
            const double new_mu = old_mu + (reward - old_mu) / n;
            sigma2[current_index] = ((n - 1) * sigma2[current_index] +
                (reward - old_mu) * (reward - new_mu)) / n;
            mu[current_index] = new_mu;
        }
    }
    else if (destroy_strategy == INTERSECTION && algo != CANONICAL && current_index >= 0)
    {
        const double n = (*location_frequency)[current_index];
        (*location_q_values)[current_index] =
            ((*location_q_values)[current_index] * (n - 1) + improvement) / n;
        if (algo == BERNOULIE)
            (improved ? location_alpha : location_beta)[current_index]++;
        else if (algo == NORMAL)
        {
            const double reward = sum_of_costs;
            const double old_mu = location_mu[current_index];
            const double new_mu = old_mu + (reward - old_mu) / n;
            location_sigma2[current_index] = ((n - 1) * location_sigma2[current_index] +
                (reward - old_mu) * (reward - new_mu)) / n;
            location_mu[current_index] = new_mu;
        }
    }
}

bool LNS::runPPS(){
    auto shuffled_agents = neighbor.agents;
    std::random_shuffle(shuffled_agents.begin(), shuffled_agents.end());

    MAPF P = preparePIBTProblem(shuffled_agents);
    P.setTimestepLimit(pipp_option.timestepLimit);

    // seed for solver
    auto* MT_S = new std::mt19937(0);
    PPS solver(&P,MT_S);
    solver.setTimeLimit(time_limit);
    bool result = solver.solve();
    if (result)
        updatePIBTResult(P.getA(),shuffled_agents);
    return result;
}
bool LNS::runPIBT(){
    auto shuffled_agents = neighbor.agents;
     std::random_shuffle(shuffled_agents.begin(), shuffled_agents.end());

    MAPF P = preparePIBTProblem(shuffled_agents);

    // seed for solver
    auto MT_S = new std::mt19937(0);
    PIBT solver(&P,MT_S);
    solver.setTimeLimit(time_limit);
    bool result = solver.solve();
    if (result)
        updatePIBTResult(P.getA(),shuffled_agents);
    return result;
}
bool LNS::runWinPIBT(){
    auto shuffled_agents = neighbor.agents;
    std::random_shuffle(shuffled_agents.begin(), shuffled_agents.end());

    MAPF P = preparePIBTProblem(shuffled_agents);
    P.setTimestepLimit(pipp_option.timestepLimit);

    // seed for solver
    auto MT_S = new std::mt19937(0);
    winPIBT solver(&P,pipp_option.windowSize,pipp_option.winPIBTSoft,MT_S);
    solver.setTimeLimit(time_limit);
    bool result = solver.solve();
    if (result)
        updatePIBTResult(P.getA(),shuffled_agents);
    return result;
}

MAPF LNS::preparePIBTProblem(vector<int>& shuffled_agents){

    // seed for problem and graph
    auto MT_PG = new std::mt19937(0);
    Graph* G = new SimpleGrid(instance.getMapFile());

    std::vector<Task*> T;
    PIBT_Agents A;

    for (int i : shuffled_agents){
        assert(G->existNode(agents[i].path_planner->start_location));
        assert(G->existNode(agents[i].path_planner->goal_location));
        auto a = new PIBT_Agent(G->getNode( agents[i].path_planner->start_location));
        A.push_back(a);
        Task* tau = new Task(G->getNode( agents[i].path_planner->goal_location));


        T.push_back(tau);
        if(screen>=5){
            cout<<"Agent "<<i<<" start: " <<a->getNode()->getPos()<<" goal: "<<tau->getG().front()->getPos()<<endl;
        }
    }

    return MAPF(G, A, T, MT_PG);

}

void LNS::updatePIBTResult(const PIBT_Agents& A, vector<int>& shuffled_agents){
    int soc = 0;
    for (int i=0; i<A.size();i++){
        int a_id = shuffled_agents[i];

        agents[a_id].path.resize(A[i]->getHist().size());
        int last_goal_visit = 0;
        if(screen>=2)
            std::cout<<A[i]->logStr()<<std::endl;
        for (int n_index = 0; n_index < A[i]->getHist().size(); n_index++){
            auto n = A[i]->getHist()[n_index];
            agents[a_id].path[n_index] = PathEntry(n->v->getId());

            //record the last time agent reach the goal from a non-goal vertex.
            if(agents[a_id].path_planner->goal_location == n->v->getId()
                && n_index - 1>=0
                && agents[a_id].path_planner->goal_location !=  agents[a_id].path[n_index - 1].location)
                last_goal_visit = n_index;

        }
        //resize to last goal visit time
        agents[a_id].path.resize(last_goal_visit + 1);
        if(screen>=2)
            std::cout<<" Length: "<< agents[a_id].path.size() <<std::endl;
        if(screen>=5){
            cout <<"Agent "<<a_id<<":";
            for (auto loc : agents[a_id].path){
                cout <<loc.location<<",";
            }
            cout<<endl;
        }
        path_table.insertPath(agents[a_id].id, agents[a_id].path);
        soc += (int)agents[a_id].path.size()-1;
    }

    neighbor.sum_of_costs =soc;
}

void LNS::chooseDestroyHeuristicbyALNS()
{
    sampleDestroyHeuristicAndNeighborhoodSize();
    if (alns_bernoulie == BCANONICAL ){
        switch (selected_neighbor)
        {
            case 0 : destroy_strategy = RANDOMWALK;cout << "randomwalk" << endl;break;
            case 1 : destroy_strategy = INTERSECTION; cout << "intersection" << endl;break;
            case 2 : destroy_strategy = RANDOMAGENTS; cout << "random" << endl;break;
            default : cerr << "ERROR" << endl; exit(-1);
        }
    }
    else if (alns_bernoulie == REPLACE){
        switch (selected_neighbor)
        {
            // Replace random walk with bernoulie
            case 0 : destroy_strategy = DESTROY_COUNT;cout << "bernoulie" << endl;break;
            case 1 : destroy_strategy = INTERSECTION; cout << "intersection" << endl;break;
            case 2 : destroy_strategy = RANDOMAGENTS; cout << "random" << endl;break;
            default : cerr << "ERROR" << endl; exit(-1);
        }
    }
    else {
        switch (selected_neighbor)
        {
            // Add bernoulie as the 4th option
            case 0 : destroy_strategy = RANDOMWALK;cout << "randomwalk" << endl;break;
            case 1 : destroy_strategy = INTERSECTION; cout << "intersection" << endl;break;
            case 2 : destroy_strategy = RANDOMAGENTS; cout << "random" << endl;break;
            case 3 : destroy_strategy = DESTROY_COUNT; cout << "bernoulie" << endl;break;
            default : cerr << "ERROR" << endl; exit(-1);
        }
    }
    
}

bool LNS::generateNeighborByIntersection()
{   
    
    set<int> neighbors_set;
    if (intersections.empty())
    {
        for (int i = 0; i < instance.map_size; i++)
        {
            if (!instance.isObstacle(i) && instance.getDegree(i) > 2)
                intersections.push_back(i);
                num_valid_spaces++;
        }
        for (int i = 0; i < regions; i++){
            (*location_q_values).push_back(INT_MAX-1);
            (*location_frequency).push_back(0); 
            (location_mu).push_back(0.0);
            (location_sigma2).push_back(1.0);
        }
    }
    int location = 0;
    // The wrapper dynamically chosses the bandit implementation:
    int region = location_wrapper();
    if (region == -1){
        auto pt = intersections.begin();
        std::advance(pt, rand() % intersections.size());
        location = *pt;
    } else {
        int start = region * (num_valid_spaces / regions);
        int end = start + (num_valid_spaces / regions);
        auto pt = intersections.begin();
        int num_step = 20;
        std::advance(pt, start+(rand() % end));
        location = *pt;
    }
    

    path_table.get_agents(neighbors_set, neighbor_size, location);
    if (neighbors_set.size() < neighbor_size)
    {
        set<int> closed;
        closed.insert(location);
        std::queue<int> open;
        open.push(location);
        while (!open.empty() && (int) neighbors_set.size() < neighbor_size)
        {
            int curr = open.front();
            open.pop();
            for (auto next : instance.getNeighbors(curr))
            {
                if (closed.count(next) > 0)
                    continue;
                open.push(next);
                closed.insert(next);
                if (instance.getDegree(next) >= 3)
                {
                    path_table.get_agents(neighbors_set, neighbor_size, next);
                    if ((int) neighbors_set.size() == neighbor_size)
                        break;
                }
            }
        }
    }
    neighbor.agents.assign(neighbors_set.begin(), neighbors_set.end());
    if (neighbor.agents.size() > neighbor_size)
    {
        std::random_shuffle(neighbor.agents.begin(), neighbor.agents.end());
        neighbor.agents.resize(neighbor_size);
    }
    if (screen >= 2)
        cout << "Generate " << neighbor.agents.size() << " neighbors by intersection " << location << endl;
    return true;
}

bool LNS::generateNeighborByRandomWalk(int b)
{
    if (neighbor_size >= (int)agents.size())
    {
        neighbor.agents.resize(agents.size());
        for (int i = 0; i < (int)agents.size(); i++)
            neighbor.agents[i] = i;
        return true;
    }
    int a = -1;
    if (b){
        a = bernoulie();
    }
    else {
        a = wrapper();
    }
    if (a < 0) {
        return false;
    }
    
    set<int> neighbors_set;
    neighbors_set.insert(a);
    randomWalk(a, agents[a].path[0].location, 0, neighbors_set, neighbor_size, (int) agents[a].path.size() - 1);
    int count = 0;
    while (neighbors_set.size() < neighbor_size && count < 10)
    {
        int t = rand() % agents[a].path.size();
        randomWalk(a, agents[a].path[t].location, t, neighbors_set, neighbor_size, (int) agents[a].path.size() - 1);
        count++;
        // select the next agent randomly
        int idx = rand() % neighbors_set.size();
        int i = 0;
        for (auto n : neighbors_set)
        {
            if (i == idx)
            {
                a = n;
                break;
            }
            i++;
        }
    }
    if (neighbors_set.size() < 2){
        return false;
    }
    neighbor.agents.assign(neighbors_set.begin(), neighbors_set.end());
    if (screen >= 2)
        cout << "Generate " << neighbor.agents.size() << " neighbors by random walks of agent " << a
             << "(" << agents[a].path_planner->my_heuristic[agents[a].path_planner->start_location]
             << "->" << agents[a].path.size() - 1 << ")" << endl;
    return true;
}

/**
 * @brief ADDRESS: a wrapper for various bandit sampeling methods. 
 * Returns the selected agent index and sets global variables. 
 * 
 * @return int 
 */
int LNS::wrapper(){
    switch(algo){
        case CANONICAL:
            return findMostDelayedAgent();
            break;
        case GREEDY:
            return greedy();
            break;
        case RANDOM_SEED:
            return random();
            break;
        case ROULETTE_SEED:
            return roulette();
            break;
        case EPSILON:
            return epsilonGreedy();
            break;
        case EPSILON_DECAY:
            return decayEpsilonGreedy();
            break;
        case UCB:
            return ucb();
            break;
        case TOPK_GREEDY:
            return topKEpsilonGreedy();
            break;
        case TOPK_EPSILON:
            return topKEpsilonGreedy();
            break;
        case TOP_EPSILON_DECAY:
            return topKDecayEpsilonGreedy();
            break;
        case TOPK_UCB:
            return topKUCB();
            break;
        case BERNOULIE :
            return bernoulie();
            break;
        case TACKLE_SMALL :
            return adaptive_cresp ? selectAdaptiveCrespSeed() : tackle_small();
            break;
        case NORMAL :
            return normal();
            break;
    }
}

/**
 * @brief ADDRESS: wrapper for location-based various Bandit sampeling methods.
 * Returns an integer indicating the region paritition that is selected. 
 * 
 * @return int 
 */
int LNS::location_wrapper(){
    switch(algo){
        case CANONICAL:
            return -1;
            break;
        case GREEDY:
            return location_greedy();
            break;
        case EPSILON:
            return location_epsilonGreedy();
            break;
        case EPSILON_DECAY:
            return location_decay_epsilonGreedy();
            break;
        case UCB:
            return location_UCB();
            break;
        case BERNOULIE:
            return location_bernoulie();
            break;
        case NORMAL:
            return location_normal();
            break;
        default:
            cout << "Error algorithm not implemented" << endl;
            exit(0);
    }
}

/**
 * @brief ADDRESS: location-based greedy bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::location_greedy(){
    double min = INT_MAX;
    int index = 0;
    for (int i =0 ; i < location_q_values->size(); i++){
        if ((*location_q_values)[i] < min ){
            index = i;
            min = (*location_q_values)[i];
        }
    }
    (*location_frequency)[index]++;
    current_index = index;
    return index;
}

/**
 * @brief ADDRESS: location-based epsilon-greedy bandit sampeling implementation. 
 * 
 * @return int 
 */
int LNS::location_epsilonGreedy(){
    auto& rng = generator;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //if the first selection or epsilon explore
    if (dist(rng) < epsilon) {
        //random arm 
        std::uniform_int_distribution<int> dist2(0, location_q_values->size() - 1);
        int rand = dist2(rng);
        (*location_frequency)[rand]++;
        current_index = rand;
        return rand;
    }
    else{
        //best estimate 
        double max = INT_MIN;
        int index = 0;
        for (int i =0 ; i < location_q_values->size(); i++){
            if ((*location_q_values)[i] > max ){
                index = i;
                max = (*location_q_values)[i];
            }
        }
        (*location_frequency)[index]++;
        current_index = index;
        return index;
    }
}

/**
 * @brief ADDRESS: location-based decay-epsilon-greedy bandit sampeling implementation
 * 
 * @return int 
 */
int LNS::location_decay_epsilonGreedy(){
    auto& rng = generator;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    if (epsilon >= 0){
        epsilon -= decay;
    }
    //if the first selection or epsilon explore
    if (dist(rng) < epsilon|| std::all_of(location_frequency->begin(), location_frequency->end(), [](int i){ return i == 0; })) {
        //random arm 
        std::uniform_int_distribution<int> dist2(0, location_q_values->size() - 1);
        int rand = dist2(rng);
        (*location_frequency)[rand]++;
        current_index = rand;
        return rand;
    }
    else{
        //best estimate 
        double max = INT_MIN;
        int index = 0;
        for (int i =0 ; i < location_q_values->size(); i++){
            if ((*location_q_values)[i] >= max ){
                index = i;
                max = (*location_q_values)[i];
            }
        }
        (*location_frequency)[index]++;
        current_index = index;
        return index;
    }
}

/**
 * @brief ADDRESS: location-based bernoulie bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::location_bernoulie(){
    auto& gen = generator;
    std::vector<double> samples(regions);
    // Sample from the Beta distribution for each agent
    for (int i = 0 ; i < regions ; i++) {
        boost::random::beta_distribution<> beta_dist(location_alpha[i], location_beta[i]);
        samples[i] = beta_dist(gen);
    }

    // Find the agent with the highest sample value
    int index = std::distance(samples.begin(), std::max_element(samples.begin(), samples.end()));
    (*location_frequency)[index]++;
    current_index = index;
    return index;
}

/**
 * @brief ADDRESS: location priority-queue comparator implementation.
 * 
 */
struct LocationComparator{
    bool operator()(const std::pair<int, int>& a, const std::pair<int, int>& b) const {
        return a.first < b.first;
    }
};

int LNS::findMostDelayedAgent()
{
    int a = -1;
    current_index = a;
    int max_delays = -1;
    for (int i = 0; i < agents.size(); i++)
    {
        if (tabu_list.find(i) != tabu_list.end())
            continue;
        int delays = agents[i].getNumOfDelays();
        if (max_delays < delays)
        {
            a = i;
            max_delays = delays;
        }
    }
    if (max_delays == 0)
    {
        tabu_list.clear();
        return -1;
    }
    tabu_list.insert(a);
    if (tabu_list.size() == agents.size())
        tabu_list.clear();
    current_index = a;
    return a;
}

/**
 * @brief agent-based epsilon greedy bandit sampling implementation. 
 * 
 * @return int 
 */
int LNS::epsilonGreedy()
{
    auto& rng = generator;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //if the first selection or epsilon explore
        if (dist(rng) < epsilon || std::all_of(frequency->begin(), frequency->end(), [](int i){ return i == 0; })) {
            //random arm 
            std::uniform_int_distribution<int> dist2(0, q_values->size() - 1);
            int rand = dist2(rng);
            (*frequency)[rand]++;
            current_index = rand;
            return rand;
        }
        else{
            //best estimate 
            int min = INT_MAX;
            int index = 0;
            for (int i =0 ; i < q_values->size(); i++){
                if ((*q_values)[i] < min ){
                    index = i;
                    min = (*q_values)[i];
                }
            }
            (*frequency)[index]++;
            current_index = index;
            return index;
        }
}

/**
 * @brief ADDRESS: agent-based greedy bandit sampling implementation.
 * 
 * @return int 
 */
int LNS::greedy()
{
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;
    for (const Agent& agent : agents) {
        int delay = agent.getNumOfDelays();
        int id = agent.id;
        queue.push(std::make_pair(delay, id));
    }
    return queue.top().second;
}

int LNS::random()
{
    return rand() % num_agent;
}

int LNS::roulette()
{
    const int total_delay = sum_of_costs - sum_of_distances;
    if (total_delay <= 0)
        return -1;
    // A half-open draw avoids selecting a zero-delay first agent at r == 0.
    const double target = (static_cast<double>(rand()) / (RAND_MAX + 1.0)) * total_delay;
    int cumulative_delay = 0;
    int last_delayed_agent = -1;
    for (const Agent& agent : agents)
    {
        const int delay = agent.getNumOfDelays();
        if (delay > 0)
            last_delayed_agent = agent.id;
        cumulative_delay += delay;
        if (target < cumulative_delay)
            return agent.id;
    }
    return last_delayed_agent;
}

/**
 * @brief ADDRESS: agent-based bernoulie bandit sampeling implementation.
 * This Bernoulie Bandit is the choice bandit for ADDRESS. 
 * 
 * @return int 
 */
int LNS::bernoulie() {
    auto& gen = generator;
    std::vector<double> samples(k);
    //build the top k of most delayed
    
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;

    // Add all agents to the priority queue
    for (const Agent& agent : agents) {
        int delay = agent.getNumOfDelays();
        int id = agent.id;
        queue.push(std::make_pair(delay, id));
    }

    // Extract the top 10 agents
    std::vector<int> topAgents;
    for (int i = 0; i < k && !queue.empty(); i++) {
        topAgents.push_back(queue.top().second);
        queue.pop();
    }
    // Sample from the Beta distribution for each agent
    int counter = 0;
    for (int i : topAgents) {
        boost::random::beta_distribution<> beta_dist(alpha[i], beta[i]);
        samples[counter] = beta_dist(gen);
        counter++;
    }

    // Find the agent with the highest sample value
    int best_index = std::distance(samples.begin(), std::max_element(samples.begin(), samples.end()));
    int best_agent = topAgents[best_index];
    (*frequency)[best_agent]++;
    current_index = best_agent;
    return best_agent;
}

int LNS::tackle_small()
{
    current_index = intent_index = counterfactual_index = -1;
    if (sum_of_costs <= sum_of_distances)
        return -1;
    ++cf_select_calls;

    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;
    for (const Agent& agent : agents)
        queue.emplace(agent.getNumOfDelays(), agent.id);

    // Select a single real observational agent before locating its top-K rank.
    int intent_candidate = -1;
    switch (intentStrategy)
    {
        case ROULETTE_INTENT_BASED: intent_candidate = roulette(); break;
        case GREEDY_INTENT_BASED: intent_candidate = queue.top().second; break;
        case RANDOM_INTENT_BASED: intent_candidate = random(); break;
        case CONSTANT_INTENT_BASED: intent_candidate = queue.top().second; break;
        case TABU_INTENT_BASED:
        {
            // Restart a tabu pass when no positively delayed candidate remains.
            for (int pass = 0; pass < 2 && intent_candidate < 0; ++pass)
            {
                int largest_delay = 0;
                for (const Agent& agent : agents)
                    if (tabu_list.count(agent.id) == 0 && agent.getNumOfDelays() > largest_delay)
                    {
                        largest_delay = agent.getNumOfDelays();
                        intent_candidate = agent.id;
                    }
                if (intent_candidate < 0)
                    tabu_list.clear();
            }
            if (intent_candidate >= 0)
                tabu_list.insert(intent_candidate);
            break;
        }
    }

    std::vector<int> candidates;
    candidates.reserve(k);
    double covered_delay = 0;
    for (int rank = 0; rank < k && !queue.empty(); ++rank)
    {
        covered_delay += queue.top().first;
        candidates.push_back(queue.top().second);
        queue.pop();
        if (candidates.back() == intent_candidate)
            intent_index = rank;
    }
    if (intentStrategy == CONSTANT_INTENT_BASED && !candidates.empty())
        intent_index = 0;

    coverage_sum += covered_delay / (sum_of_costs - sum_of_distances);
    const auto& pending_changed_agents = decision_anchor_tracker.pendingChanged();
    const auto& pending_anchor_agents = decision_anchor_tracker.pendingAnchors();
    std::vector<int> changed_for_prepare(pending_changed_agents.begin(), pending_changed_agents.end());
    std::vector<int> anchors_for_prepare(pending_anchor_agents.begin(), pending_anchor_agents.end());
    if (!pending_changed_agents.empty())
    {
        const auto association_start = Time::now();
        const auto mask = path_association.mask(candidates, pending_changed_agents, memory_association,
            [&](int id) -> const Path& { return agents[id].path; },
            [](const PathEntry& entry) { return entry.location; });
        ++association_events;
        association_candidates += candidates.size();
        association_changed_candidates += mask.changed_candidates;
        association_affected_candidates += mask.affected.size();
        association_added_candidates += mask.affected.size() - mask.changed_candidates;
        association_masked_cells += mask.masked_cells;
        if (memory_association != PathChangeAssociation::Mode::Endpoint)
            for (int id : mask.affected)
                if (!pending_changed_agents.count(id)) changed_for_prepare.push_back(id);
        association_runtime += ((fsec)(Time::now() - association_start)).count();
    }
    // Preserve nonempty actual C even when no current top-K endpoint is affected:
    // the existing global discount event must still occur in this case.
    cf_memory.prepare(candidates, changed_for_prepare, anchors_for_prepare);
    // Consume accepted-path changes exactly once, also for top-K-external intents.
    decision_anchor_tracker.clearPending();
    path_association.clear();
    const auto& top_agents = cf_memory.ids();

    current_index = intent_candidate;
    if (intent_index >= 0)
    {
        ++cf_interventions;
        double best_sample = -1;
        for (int rank = 0; rank < static_cast<int>(top_agents.size()); ++rank)
        {
            const auto cell = cf_memory.posterior(intent_index, rank);
            boost::random::beta_distribution<> distribution(cell.alpha, cell.beta);
            const double sample = distribution(generator);
            if (sample > best_sample)
            {
                best_sample = sample;
                counterfactual_index = rank;
                current_index = top_agents[rank];
            }
        }
        cf_decision = cf_selector.choose(cf_memory, intent_index, counterfactual_index);
        counterfactual_index = cf_decision.executed_rank;
        current_index = cf_decision.executed;
        (*frequency)[current_index]++;
        cf_memory.recordSelection(intent_index, counterfactual_index);
    }
    else cf_decision = cf_selector.outside(intent_candidate);
    return current_index;
}

/**
 * @brief ADDRESS: agent-based normal bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::normal() {
    auto& gen = generator;
    std::vector<double> samples(k);

    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;

    // Add all agents to the priority queue
    for (const Agent& agent : agents) {
        int delay = agent.getNumOfDelays();
        int id = agent.id;
        queue.push(std::make_pair(delay, id));
    }

    // Extract the top 10 agents
    std::vector<int> topAgents;
    for (int i = 0; i < k && !queue.empty(); i++) {
        topAgents.push_back(queue.top().second);
        queue.pop();
    }

    // Sample from the Gaussian distribution for each agent
    for (int i = 0 ; i < k ; i++) {
        std::normal_distribution<double> normal_dist(mu[i], std::sqrt(sigma2[i]));
        samples[i] = normal_dist(gen);
    }

    // Find the agent with the minimum sample value
    int best_index = std::distance(samples.begin(), std::min_element(samples.begin(), samples.end()));
    int best_agent = topAgents[best_index];
    (*frequency)[best_agent]++;
    current_index = best_agent;
    return best_agent;
}

/**
 * @brief ADDRESS: location-based normal bandit sampling implementation.
 * 
 * @return int 
 */
int LNS::location_normal() {
    auto& gen = generator;
    std::vector<double> samples(regions);

    // Sample from the Gaussian distribution for each agent
    for (int i = 0 ; i < regions ; i++) {
        std::normal_distribution<double> normal_dist(location_mu[i], std::sqrt(location_sigma2[i]));
        samples[i] = normal_dist(gen);
    }

    // Find the agent with the minimum sample value
    int best_index = std::distance(samples.begin(), std::min_element(samples.begin(), samples.end()));
    (*location_frequency)[best_index]++;
    current_index = best_index;
    return best_index;
}

/**
 * @brief ADDRESS: agent-based epsilon greedy bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::topKEpsilonGreedy()
{
    auto& rng = generator;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //build the top k of most delayed
    
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;

    // Add all agents to the priority queue
    for (const Agent& agent : agents) {
        int delay = agent.getNumOfDelays();
        int id = agent.id;
        queue.push(std::make_pair(delay, id));
    }

    // Extract the top 10 agents
    std::vector<int> topAgents;
    for (int i = 0; i < k && !queue.empty(); i++) {
        topAgents.push_back(queue.top().second);
        queue.pop();
    }
    cout << topAgents.size() << endl;
    //if the first selection or epsilon explore
    double i = dist(rng);
    if (dist(rng) < epsilon) {
        //random arm 
        std::uniform_int_distribution<int> dist2(0, topAgents.size() - 1);
        int t = dist2(rng);
        int rand = topAgents[t];
        (*frequency)[rand]++;
        current_index = rand;
        return rand;
    }
    //best estimate among top k agents
    int min = INT_MAX;
    int index = 0;
    for (auto i : topAgents){
        if ((*q_values)[i] < min || (*frequency)[i] == 0 ){
            index = i;
            min = (*q_values)[i];
        }
    }
    (*frequency)[index]++;
    current_index = index;
    return index;
}

/**
 * @brief ADDRESS: agent-based decay epsilon greedy sampeling implementation.
 * 
 * @return int 
 */
int LNS::topKDecayEpsilonGreedy()
{
    auto& rng = generator;
    if (epsilon >= 0){
        epsilon -= decay;
    }
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //build the top k of most delayed
    
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;

    // Add all agents to the priority queue
    for (const Agent& agent : agents) {
        int delay = agent.getNumOfDelays();
        int id = agent.id;
        queue.push(std::make_pair(delay, id));
    }

    // Extract the top 10 agents
    std::vector<int> topAgents;
    for (int i = 0; i < k && !queue.empty(); i++) {
        topAgents.push_back(queue.top().second);
        queue.pop();
    }
    //if the first selection or epsilon explore
    if (dist(rng) < epsilon) {
        //random arm 
        std::uniform_int_distribution<int> dist2(0, topAgents.size() - 1);
        int rand = topAgents[dist2(rng)];
        (*frequency)[rand]++;
        current_index = rand;
        return rand;
    }
    //best estimate among top k agents
    int min = INT_MAX;
    int index = 0;
    for (auto i : topAgents){
        if ((*q_values)[i] < min || (*frequency)[i] == 0 ){
            index = i;
            min = (*q_values)[i];
        }
    }
    (*frequency)[index]++;
    current_index = index;
    return index;
}

/**
 * @brief ADDRESS: location-based UCB-1 bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::location_UCB()
{
    auto& rng = generator;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //build the top k of most delayed
    //first explore everything
    for (int i = 0; i < location_frequency->size(); i++){
        if ((*location_frequency)[i] == 0){
            (*location_frequency)[i]++;
            current_index = i;
            return i;
        }
    }
    
    double min = 0;
    int index = 0;
    for (int i = 0 ; i < location_frequency->size(); i++){
        double sqrt = std::sqrt((2*log(10)) / (*location_frequency)[i]);
        double ucb = (*location_q_values)[i] + (*location_q_values)[i]*sqrt;
        if (ucb < min || min == 0){
            index = i;
            min = ucb;
        }
    }
    (*location_frequency)[index]++;
    current_index = index;
    return index;
}

/**
 * @brief ADDRESS: agent-based UCB-1 bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::topKUCB()
{
    auto& rng = generator;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //build the top k of most delayed
    //first explore everything
    for (int i = 0; i < frequency->size(); i++){
        if ((*frequency)[i] == 0){
            (*frequency)[i]++;
            current_index = i;
            return i;
        }
    }
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, AgentComparator> queue;

    // Add all agents to the priority queue
    for (const Agent& agent : agents) {
        int delay = agent.getNumOfDelays();
        int id = agent.id;
        queue.push(std::make_pair(delay, id));
    }

    // Extract the top 10 agents
    std::vector<int> topAgents;
    for (int i = 0; i < 10 && !queue.empty(); i++) {
        topAgents.push_back(queue.top().second);
        queue.pop();
    }

    double min = 0;
    int index = 0;
    for (auto i : topAgents){
        double sqrt = std::sqrt((2*log(10)) / (*frequency)[i]);
        double ucb = (*q_values)[i] + initial_sum_of_costs*sqrt;
        if (ucb < min || min == 0){
            index = i;
            min = ucb;
        }
    }
    (*frequency)[index]++;
    current_index = index;
    return index;
}

/**
 * @brief ADDRESS: agent-based epsilon-greedy bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::decayEpsilonGreedy()
{
    auto& rng = generator;
    cout << "epsilon value : " << epsilon << endl;
    if (epsilon >= 0){
        epsilon -= decay;
    }
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //if the first selection or epsilon explore
        if (dist(rng) < epsilon || std::all_of(frequency->begin(), frequency->end(), [](int i){ return i == 0; })) {
            //random arm 
            std::uniform_int_distribution<int> dist2(0, q_values->size() - 1);
            int rand = dist2(rng);
            (*frequency)[rand]++;
            current_index = rand;
            return rand;
        }
        else{
            //best estimate 
             int min = INT_MAX;
            int index = 0;
            for (int i =0 ; i < q_values->size(); i++){
                if ((*q_values)[i] < min ){
                    index = i;
                    min = (*q_values)[i];
                }
            }
            (*frequency)[index]++;
            current_index = index;
            return index;
        }
}

/**
 * @brief ADDRESS: agent-based epsilon decay bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::epsilonDelay(){
    auto& rng = generator;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    //if the first selection or epsilon explore
        if (dist(rng) < epsilon || std::all_of(frequency->begin(), frequency->end(), [](int i){ return i == 0; })) {
            //random arm 
            std::uniform_int_distribution<int> dist(0, q_values->size() - 1);
            int rand = dist(rng);
            (*frequency)[rand]++;
            current_index = rand;
            return rand;
        }
        else{
            //best estimate 
            int index = findMostDelayedAgent();
            (*frequency)[index]++;
            current_index = index;
            return index;
        }
}

/**
 * @brief ADDRESS: agent-based UCB-1 bandit sampeling implementation.
 * 
 * @return int 
 */
int LNS::ucb()
{   
    int max = 0;
    //must explore every agent once 
    for (int i = 0; i < frequency->size(); i++){
        if ((*frequency)[i] == 0){
            (*frequency)[i]++;
            current_index = i;
            return i;
        }
    }
    double min = 0;
    int index = 0;
    for (int i =0 ; i < q_values->size(); i++){
        double sqrt = std::sqrt((2*log(10)) / (*frequency)[i]);
        double ucb = (*q_values)[i] + initial_sum_of_costs * sqrt;
        if (ucb < min || min == 0){
            index = i;
            min = ucb;
        }
    }
    (*frequency)[index]++;
    current_index = index;
    return index;

}

int LNS::findRandomAgent() const
{
    int a = 0;
    int pt = rand() % (sum_of_costs - sum_of_distances) + 1;
    int sum = 0;
    for (; a < (int) agents.size(); a++)
    {
        sum += agents[a].getNumOfDelays();
        if (sum >= pt)
            break;
    }
    assert(sum >= pt);
    return a;
}

// a random walk with path that is shorter than upperbound and has conflicting with neighbor_size agents
void LNS::randomWalk(int agent_id, int start_location, int start_timestep,
                     set<int>& conflicting_agents, int neighbor_size, int upperbound)
{
    int loc = start_location;
    for (int t = start_timestep; t < upperbound; t++)
    {
        auto next_locs = instance.getNeighbors(loc);
        next_locs.push_back(loc);
        while (!next_locs.empty())
        {
            int step = rand() % next_locs.size();
            auto it = next_locs.begin();
            advance(it, step);
            int next_h_val = agents[agent_id].path_planner->my_heuristic[*it];
            if (t + 1 + next_h_val < upperbound) // move to this location
            {
                path_table.getConflictingAgents(agent_id, conflicting_agents, loc, *it, t + 1);
                loc = *it;
                break;
            }
            next_locs.erase(it);
        }
        if (next_locs.empty() || conflicting_agents.size() >= neighbor_size)
            break;
    }
}

void LNS::validateSolution() const
{
    int sum = 0;
    for (const auto& a1_ : agents)
    {
        if (a1_.path.empty())
        {
            cerr << "No solution for agent " << a1_.id << endl;
            exit(-1);
        }
        else if (a1_.path_planner->start_location != a1_.path.front().location)
        {
            cerr << "The path of agent " << a1_.id << " starts from location " << a1_.path.front().location
                << ", which is different from its start location " << a1_.path_planner->start_location << endl;
            exit(-1);
        }
        else if (a1_.path_planner->goal_location != a1_.path.back().location)
        {
            cerr << "The path of agent " << a1_.id << " ends at location " << a1_.path.back().location
                 << ", which is different from its goal location " << a1_.path_planner->goal_location << endl;
            exit(-1);
        }
        for (int t = 1; t < (int) a1_.path.size(); t++ )
        {
            if (!instance.validMove(a1_.path[t - 1].location, a1_.path[t].location))
            {
                cerr << "The path of agent " << a1_.id << " jump from "
                     << a1_.path[t - 1].location << " to " << a1_.path[t].location
                     << " between timesteps " << t - 1 << " and " << t << endl;
                exit(-1);
            }
        }
        sum += (int) a1_.path.size() - 1;
        for (const auto  & a2_: agents)
        {
            if (a1_.id >= a2_.id || a2_.path.empty())
                continue;
            const auto & a1 = a1_.path.size() <= a2_.path.size()? a1_ : a2_;
            const auto & a2 = a1_.path.size() <= a2_.path.size()? a2_ : a1_;
            int t = 1;
            for (; t < (int) a1.path.size(); t++)
            {
                if (a1.path[t].location == a2.path[t].location) // vertex conflict
                {
                    cerr << "Find a vertex conflict between agents " << a1.id << " and " << a2.id <<
                            " at location " << a1.path[t].location << " at timestep " << t << endl;
                    exit(-1);
                }
                else if (a1.path[t].location == a2.path[t - 1].location &&
                        a1.path[t - 1].location == a2.path[t].location) // edge conflict
                {
                    cerr << "Find an edge conflict between agents " << a1.id << " and " << a2.id <<
                         " at edge (" << a1.path[t - 1].location << "," << a1.path[t].location <<
                         ") at timestep " << t << endl;
                    exit(-1);
                }
            }
            int target = a1.path.back().location;
            for (; t < (int) a2.path.size(); t++)
            {
                if (a2.path[t].location == target)  // target conflict
                {
                    cerr << "Find a target conflict where agent " << a2.id << " (of length " << a2.path.size() - 1<<
                         ") traverses agent " << a1.id << " (of length " << a1.path.size() - 1<<
                         ")'s target location " << target << " at timestep " << t << endl;
                    exit(-1);
                }
            }
        }
    }
    if (sum_of_costs != sum)
    {
        cerr << "The computed sum of costs " << sum_of_costs <<
             " is different from the sum of the paths in the solution " << sum << endl;
        exit(-1);
    }
}

void LNS::writeIterStatsToFile(const string & file_name) const
{
    if (init_lns != nullptr)
    {
        init_lns->writeIterStatsToFile(file_name + "-initLNS.csv");
    }
    if (iteration_stats.size() <= 1)
        return;
    string name = file_name;
    if (use_init_lns or num_of_iterations > 0)
        name += "-LNS.csv";
    else
        name += "-" + init_algo_name + ".csv";
    std::ofstream output;
    output.open(name);
    // header
    cout << "======"<< ALNS << "=======" << endl;
    if (1 > 0){
        output << "num of agents," <<
            "sum of costs," <<
            "weights," << 
            "runtime," <<
            "cost lowerbound," <<
            "sum of distances," <<
            "MAPF algorithm" << endl;
            for (const auto &data : iteration_stats)
            {
                output << data.num_of_agents << "," <<
                    data.sum_of_costs << "," << data.weights << "," << data.runtime << "," <<
                    max(sum_of_costs_lowerbound, sum_of_distances) << "," <<
                    sum_of_distances << "," <<
                    data.algorithm << endl;
            }
    }
    else {
        output << "num of agents," <<
            "sum of costs," <<
            "runtime," <<
            "cost lowerbound," <<
            "sum of distances," <<
            "MAPF algorithm" << endl;
        for (const auto &data : iteration_stats)
        {
            output << data.num_of_agents << "," <<
                data.sum_of_costs << "," <<
                data.runtime << "," <<
                max(sum_of_costs_lowerbound, sum_of_distances) << "," <<
                sum_of_distances << "," <<
                data.algorithm << endl;
        }
    }
    
    output.close();
}

void LNS::writeResultToFile(const string & file_name) const
{
    if (init_lns != nullptr)
    {
        init_lns->writeResultToFile(file_name + "-initLNS.csv", sum_of_distances, preprocessing_time);
    }
    string name = file_name;
    if (use_init_lns or num_of_iterations > 0)
        name += "-LNS.csv";
    else
        name += "-" + init_algo_name + ".csv";
    std::ifstream infile(name);
    bool exist = infile.good();
    infile.close();
    if (!exist)
    {
        ofstream addHeads(name);
        addHeads << "runtime,solution cost,initial solution cost,lower bound,sum of distance," <<
                 "iterations," <<
                 "group size," <<
                 "runtime of initial solution,restart times,area under curve," <<
                 "LL expanded nodes,LL generated,LL reopened,LL runs," <<
                 "preprocessing runtime,solver name,instance name,success,selected_neighbor,neighbor_size" << endl;
        addHeads.close();
    }
    uint64_t num_LL_expanded = 0, num_LL_generated = 0, num_LL_reopened = 0, num_LL_runs = 0;
    for (auto & agent : agents)
    {
        agent.path_planner->reset();
        num_LL_expanded += agent.path_planner->accumulated_num_expanded;
        num_LL_generated += agent.path_planner->accumulated_num_generated;
        num_LL_reopened += agent.path_planner->accumulated_num_reopened;
        num_LL_runs += agent.path_planner->num_runs;
    }
    double auc = 0;
    if (!iteration_stats.empty())
    {
        auto prev = iteration_stats.begin();
        auto curr = prev;
        ++curr;
        while (curr != iteration_stats.end() && curr->runtime < time_limit)
        {
            auc += (prev->sum_of_costs - sum_of_distances) * (curr->runtime - prev->runtime);
            prev = curr;
            ++curr;
        }
        auc += (prev->sum_of_costs - sum_of_distances) * (time_limit - prev->runtime);
    }
    ofstream stats(name, std::ios::app);
    stats << runtime << "," << sum_of_costs << "," << initial_sum_of_costs << "," <<
          sum_of_costs_lowerbound << "," << sum_of_distances << "," <<
          iteration_stats.size() << "," << average_group_size << "," <<
          initial_solution_runtime << "," << restart_times << "," << auc << "," <<
          num_LL_expanded << "," << num_LL_generated << "," << num_LL_reopened << "," << num_LL_runs << "," <<
          preprocessing_time << "," << getSolverName() << "," << instance.getInstanceName() << "," << iteration_stats.back().success << "," << selected_neighbor << "," << neighbor_size << endl;
    stats.close();
}

void LNS::writePathsToFile(const string & file_name) const
{
    std::ofstream output;
    output.open(file_name);

    for (const auto &agent : agents)
    {
        output << "Agent " << agent.id << ":";
        for (const auto &state : agent.path)
            output << "(" << instance.getRowCoordinate(state.location) << "," <<
                            instance.getColCoordinate(state.location) << ")->";
        output << endl;
    }
    output.close();
}
