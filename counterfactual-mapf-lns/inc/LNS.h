#pragma once
#include "BasicLNS.h"
#include "InitLNS.h"
#include "CounterfactualMemory.h"
#include "CounterfactualSelector.h"
#include "PathChangeAssociation.h"
#include "DecisionAnchorTracker.h"
#include <mutex>
#include <sstream>

//pibt related
#include "simplegrid.h"
#include "pibt_agent.h"
#include "problem.h"
#include "mapf.h"
#include "pibt.h"
#include "pps.h"
#include "winpibt.h"

enum destroy_heuristic { RANDOMAGENTS, RANDOMWALK, INTERSECTION, DESTROY_COUNT };
enum algorithm { TACKLE_SMALL, RANDOM_SEED, ROULETTE_SEED, CANONICAL, GREEDY, EPSILON, EPSILON_DECAY, UCB, TOPK_GREEDY, TOPK_EPSILON, TOP_EPSILON_DECAY, TOPK_UCB, BERNOULIE, NORMAL };
enum b { BCANONICAL, ADD, REPLACE};
enum intent_strategy { CONSTANT_INTENT_BASED, ROULETTE_INTENT_BASED, GREEDY_INTENT_BASED, TABU_INTENT_BASED, RANDOM_INTENT_BASED };
// TODO: adaptively change the neighbor size, that is,
// increase it if no progress is made for a while
// decrease it if replanning fails to find any solutions for several times

class LNS : public BasicLNS
{
public:
    vector<Agent> agents;
    double preprocessing_time = 0;
    double initial_solution_runtime = 0;
    int initial_sum_of_costs = -1;
    int sum_of_costs_lowerbound = -1;
    int sum_of_distances = -1;
    int restart_times = 0;
    int num_of_neighbor_failures = 0;

    LNS(const Instance& instance, double time_limit,
        const string & init_algo_name, const string & replan_algo_name, const string & destroy_name,
        int neighbor_size, int num_of_iterations, bool init_lns, const string & init_destroy_name, bool use_sipp,
        int screen, PIBTPPS_option pipp_option, const string & bandit_algorithm_name, int neighborhoodSizes, int num_agent, string algorithm, double epsilon, double decay, double k, int regions
        , string b, unsigned int seed = 0);
    ~LNS()
    {
        delete init_lns;
        delete q_values;
        delete frequency;
        delete location_q_values;
        delete location_frequency;
    }
    bool getInitialSolution();
    bool run();
    void validateSolution() const;
    void writeIterStatsToFile(const string & file_name) const;
    void writeResultToFile(const string & file_name) const;
    void writePathsToFile(const string & file_name) const;
    void configureMemory(const string& mode, double global_decay, double local_decay,
                         double recovery_cap = 2.0);
    void configureMemoryAssociation(const string& mode);
    void configureRepairTimeLimit(double seconds);
    void configureCounterfactualSelection(const string& mode, double min_evidence, double margin,
                                         double explore, double mix, const string& decision_log);
    void configureAdaptiveCresp(double lambda, double epsilon);
    void writeDiagnostics(const string& file_name) const;
    string getSolverName() const override { return "LNS(" + init_algo_name + ";" + replan_algo_name + ")"; }
private:
    InitLNS* init_lns = nullptr;
    string init_algo_name;
    string replan_algo_name;
    bool use_init_lns; // use LNS to find initial solutions
    destroy_heuristic destroy_strategy = RANDOMWALK;
    algorithm algo = GREEDY;
    bool adaptive_cresp = false;
    double acresp_lambda = 0.2;
    double acresp_epsilon = 0.1;
    double acresp_q_retain = 0.0;
    double acresp_q_roulette = 0.0;
    bool acresp_used_roulette = false;
    std::uint64_t acresp_retain_selections = 0;
    std::uint64_t acresp_roulette_selections = 0;
    static constexpr double acresp_dt_floor = 1e-6;
    int num_of_iterations;
    string init_destroy_name;
    PIBTPPS_option pipp_option;
    int num_agent;
    double epsilon;
    b alns_bernoulie = BCANONICAL;
    double decay;
    int k;
    int num_valid_spaces = 0;
    double sub = 0.000025;
    int current_index = -1;
    int intent_index = -1;
    int counterfactual_index = -1;
    unsigned int random_seed = 0;
    CounterfactualMemory cf_memory;
    CounterfactualSelector cf_selector;
    CounterfactualSelector::Decision cf_decision;
    std::ofstream cf_decision_log;
    DecisionAnchorTracker decision_anchor_tracker;
    PathChangeAssociation::Mode memory_association = PathChangeAssociation::Mode::Endpoint;
    PathChangeAssociation path_association;
    std::uint64_t association_events = 0, association_candidates = 0;
    std::uint64_t association_changed_candidates = 0, association_affected_candidates = 0;
    std::uint64_t association_added_candidates = 0, association_masked_cells = 0;
    double association_runtime = 0, association_snapshot_runtime = 0;
    std::uint64_t cf_select_calls = 0, cf_interventions = 0;
    std::uint64_t accepted_repairs = 0, path_change_events = 0;
    std::uint64_t repair_calls = 0, improvement_total = 0;
    double coverage_sum = 0, selection_runtime = 0, repair_runtime = 0;
    double repair_success_runtime = 0, repair_failure_runtime = 0;
    double requested_repair_time_limit = 0;
    std::uint64_t pp_repair_calls = 0, pp_budget_checks = 0;
    std::uint64_t pp_stop_improved = 0, pp_stop_cost_bound = 0;
    std::uint64_t pp_stop_path_search_failed = 0, pp_stop_deadline_before_agent = 0;
    std::uint64_t pp_global_budget_limited_calls = 0;
    std::uint64_t pp_loop_exit_after_budget = 0, pp_improved_after_budget = 0;
    bool nonStationaryBandits = true;
    std::ofstream outFile;
    int regions;
    intent_strategy intentStrategy;
    
    std::vector<int>* q_values;
    std::vector<int>* frequency;

    std::vector<double>* location_q_values;
    std::vector<int>* location_frequency;

    std::vector<int> alpha;
    std::vector<int> beta;
    std::vector<int> location_alpha;
    std::vector<int> location_beta;

    std::vector<double> mu;
    std::vector<double> sigma2;
    std::vector<double> location_mu;
    std::vector<double> location_sigma2;

    PathTable path_table; // 1. stores the paths of all agents in a time-space table;
    // 2. avoid making copies of this variable as much as possible.
    unordered_set<int> tabu_list; // used by randomwalk strategy
    list<int> intersections;

    bool runEECBS();
    bool runCBS();
    bool runPP();
    bool runPIBT();
    bool runPPS();
    bool runWinPIBT();
    // Called exactly once per repair, after acceptance/rollback.
    void updateSeedReward(bool improved, int improvement);
    void writeDecisionLog(double selection_elapsed, double repair_elapsed);


    MAPF preparePIBTProblem(vector<int>& shuffled_agents);
    void updatePIBTResult(const PIBT_Agents& A, vector<int>& shuffled_agents);

    void chooseDestroyHeuristicbyALNS();

    bool generateNeighborByRandomWalk(int b);
    bool generateNeighborByIntersection();

    int wrapper();
    int selectAdaptiveCrespSeed();
    void prepareCounterfactualMemory();
    void updateAdaptiveCrespReward(double dt, int delay_delta);
    int location_wrapper();
    int findMostDelayedAgent();
    int greedy();
    int random();
    int roulette();
    int epsilonGreedy();
    int decayEpsilonGreedy();
    int ucb();
    int reverseDecay();
    int epsilonDelay();
    int topKEpsilonGreedy();
    int topKDecayEpsilonGreedy();
    int topKUCB();
    int findRandomAgent() const;
    int location_greedy();
    int location_epsilonGreedy();
    int location_decay_epsilonGreedy();
    int location_topk_epsilon_greedy();
    int location_topk_decay_epsilon_greedy();
    int location_topKUCB();
    int location_UCB();
    int bernoulie();
    int tackle_small();
    int location_bernoulie();
    int normal();
    int location_normal();
    void randomWalk(int agent_id, int start_location, int start_timestep,
                    set<int>& neighbor, int neighbor_size, int upperbound);
};
