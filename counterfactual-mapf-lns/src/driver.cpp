#include <boost/program_options.hpp>
#include <boost/tokenizer.hpp>
#include "LNS.h"
#include "AnytimeBCBS.h"
#include "AnytimeEECBS.h"
#include "PIBT/pibt.h"
#include <limits>
#include <stdexcept>
#include <cmath>


/* Main function */
int main(int argc, char** argv)
try
{
	namespace po = boost::program_options;
	// Declare the supported options.
	po::options_description desc("Allowed options");
	desc.add_options()
		("help", "produce help message")

		// params for the input instance and experiment settings
		("map,m", po::value<string>()->required(), "input file for map")
		("agents,a", po::value<string>()->required(), "input file for agents")
		("agentNum", po::value<int>()->default_value(0), "number of agents")
        ("output,o", po::value<string>(), "output file name (no extension)")
        ("outputPaths", po::value<string>(), "output file for paths")
        ("cutoffTime,t", po::value<double>()->default_value(7200), "cutoff time (seconds)")
		("screen,s", po::value<int>()->default_value(0),
		        "screen option (0: none; 1: LNS results; 2:LNS detailed results; 3:MAPF detailed results)")
		("stats", po::value<string>(), "output stats file")
        ("banditAlgo", po::value<string>()->default_value("Random"), "Bandit algorithm for Adaptive LNS (Random, Roulette, UCB1, Thompson)")

		// solver
		("solver", po::value<string>()->default_value("LNS"), "solver (LNS, A-BCBS, A-EECBS)")
		("sipp", po::value<bool>()->default_value(true), "Use SIPP as the single-agent solver")
		("seed", po::value<int>()->default_value(0), "Random seed")


        //custom
        ("algorithm", po::value<string>()->default_value("tackle-roulette"), "seed selector (e.g. tackle-roulette, bernoulie, roulette, canonical); stationary TACKLE shares rank contexts")
        ("epsilon", po::value<double>()->default_value(0), "epsilon value if algorithm = epsilon, decay-epsilon, topk-epsilon, topk-decay-epsilon")
        ("decay", po::value<double>()->default_value(0), "magnitude of decay if used")
        ("k", po::value<int>()->default_value(32), "candidate seed count (clamped to agent count; TACKLE K=0 is observational)")
        ("memoryMode", po::value<string>()->default_value("hard-reset"), "TACKLE memory: hard-reset, id-retain, id-decay, id-local, id-mass-matched, id-capped-recovery, id-mean-preserving, id-mp-concentration-control, id-decision-anchor, id-anchor-component-control")
        ("memoryDecay", po::value<double>()->default_value(0.95), "global evidence retention [0,1]; mass-matched/recovery/MP/anchor modes require explicit 1")
        ("memoryLocalDecay", po::value<double>()->default_value(0.5), "local evidence retention target [0,1]")
        ("memoryRecoveryCap", po::value<double>()->default_value(2), "maximum same-pair discounted evidence restored by id-capped-recovery")
        ("memoryAssociation", po::value<string>()->default_value("endpoint"), "forgetting association: endpoint (required by mass-matched/recovery/MP/anchor); temporal1/delta1 require TACKLE id-local")
        ("cfSelectionMode", po::value<string>()->default_value("thompson"), "TACKLE proposal execution: thompson, supported-gate, random-mix")
        ("cfGateMinEvidence", po::value<double>()->default_value(2), "minimum residual evidence in both compared cells")
        ("cfGateMargin", po::value<double>()->default_value(1), "mean advantage must exceed this multiplier of sqrt(variance sum)")
        ("cfExploreProbability", po::value<double>()->default_value(0.1), "unsupported-gate proposal probability [0,1]")
        ("cfMixProbability", po::value<double>()->default_value(0.1), "state-independent random-mix proposal probability [0,1]")
        ("cfDecisionLog", po::value<string>()->default_value(""), "optional per-decision CSV path; empty disables logging")
        ("regions", po::value<int>()->default_value(0), "number of regions")
        ("b", po::value<string>()->default_value("canonical"), "what to include in roulette wheel: canonical (ranodmwalk, random, intersection), add (_,_,_,bernoulie), replace(bernoulie, intersection, random)")


        // params for LNS
        ("initLNS", po::value<bool>()->default_value(true),
             "use LNS to find initial solutions if the initial sovler fails")
        ("neighborSize", po::value<int>()->default_value(8), "Size of the neighborhood")
        ("neighborCandidateSizes", po::value<int>()->default_value(0), "adaptive size arms: 0 keeps neighborSize; 1..9 selects 2,4,... (Adaptive only)")
        ("maxIterations", po::value<int>()->default_value(std::numeric_limits<int>::max()), "maximum LNS attempts (0 runs only the initializer)")
        ("repairTimeLimit", po::value<double>()->default_value(0), "LNS repair soft time limit in seconds (0: legacy cutoffTime/100; positive: explicit cap; initialization unchanged)")
        ("acrespLambda", po::value<double>()->default_value(0.2), "A-CRESP EMA step size lambda in (0,1]; not for test-set tuning")
        ("acrespEpsilon", po::value<double>()->default_value(0.1), "A-CRESP epsilon-greedy exploration probability in [0,1]; not for test-set tuning")
        ("initAlgo", po::value<string>()->default_value("PP"),
                "MAPF algorithm for finding the initial solution (EECBS, PP, PPS, CBS, PIBT, winPIBT)")
        ("replanAlgo", po::value<string>()->default_value("PP"),
                "MAPF algorithm for replanning (EECBS, CBS, PP)")
        ("destroyStrategy", po::value<string>()->default_value("RandomWalk"),
                "Heuristics for finding subgroups (Random, RandomWalk, Intersection, Adaptive)")
        ("pibtWindow", po::value<int>()->default_value(5),
             "window size for winPIBT")
        ("winPibtSoftmode", po::value<bool>()->default_value(true),
             "winPIBT soft mode")

         // params for initLNS
         ("initDestroyStrategy", po::value<string>()->default_value("Adaptive"),
          "Heuristics for finding subgroups (Target, Collision, Random, Adaptive)")
		;
	po::variables_map vm;
	po::store(po::parse_command_line(argc, argv, desc), vm);

	if (vm.count("help")) {
		cout << desc << endl;
		return 1;
	}

    PIBTPPS_option pipp_option;
    pipp_option.windowSize = vm["pibtWindow"].as<int>();
    pipp_option.winPIBTSoft = vm["winPibtSoftmode"].as<bool>();

    po::notify(vm);

    const string memory_association = vm["memoryAssociation"].as<string>();
    const auto association_mode = PathChangeAssociation::parseMode(memory_association);
    if (association_mode != PathChangeAssociation::Mode::Endpoint && vm["solver"].as<string>() != "LNS")
        throw std::invalid_argument(memory_association + " memoryAssociation requires solver LNS");
    const string memory_mode = vm["memoryMode"].as<string>();
    if (memory_mode == "id-mass-matched" || memory_mode == "id-capped-recovery" ||
        memory_mode == "id-mean-preserving" ||
        memory_mode == "id-mp-concentration-control" ||
        memory_mode == "id-decision-anchor" ||
        memory_mode == "id-anchor-component-control")
    {
        if (vm["solver"].as<string>() != "LNS")
            throw std::invalid_argument("This memoryMode requires solver LNS");
        if (association_mode != PathChangeAssociation::Mode::Endpoint)
            throw std::invalid_argument("This memoryMode requires memoryAssociation=endpoint");
        if (vm["memoryDecay"].as<double>() != 1.0)
            throw std::invalid_argument("This memoryMode requires memoryDecay=1; set --memoryDecay=1 explicitly");
        if ((memory_mode == "id-decision-anchor" ||
             memory_mode == "id-anchor-component-control") &&
            vm["memoryLocalDecay"].as<double>() != 0.9)
            throw std::invalid_argument("Decision-anchor memoryMode requires memoryLocalDecay=0.9");
    }
    const double recovery_cap = vm["memoryRecoveryCap"].as<double>();
    if (!std::isfinite(recovery_cap) || recovery_cap < 0)
        throw std::invalid_argument("memoryRecoveryCap must be finite and non-negative");

	if (vm["seed"].as<int>() < 0)
        throw std::invalid_argument("seed must be non-negative");
    if (vm["algorithm"].as<string>() == "a-cresp" && memory_mode != "id-retain")
        throw std::invalid_argument("algorithm a-cresp requires memoryMode=id-retain");
    const double repair_time_limit = vm["repairTimeLimit"].as<double>();
    if (!std::isfinite(repair_time_limit) || repair_time_limit < 0)
        throw std::invalid_argument("repairTimeLimit must be finite and non-negative (0 uses cutoffTime/100)");
    srand(vm["seed"].as<int>());

	Instance instance(vm["map"].as<string>(), vm["agents"].as<string>(),
		vm["agentNum"].as<int>());
    double time_limit = vm["cutoffTime"].as<double>();
    int screen = vm["screen"].as<int>();
	srand(vm["seed"].as<int>());

	if (vm["solver"].as<string>() == "LNS")
    {
        int n = instance.getDefaultNumberOfAgents();
        LNS lns(instance, time_limit,
                vm["initAlgo"].as<string>(),
                vm["replanAlgo"].as<string>(),
                vm["destroyStrategy"].as<string>(),
                vm["neighborSize"].as<int>(),
                vm["maxIterations"].as<int>(),
                vm["initLNS"].as<bool>(),
                vm["initDestroyStrategy"].as<string>(),
                vm["sipp"].as<bool>(),
                screen, pipp_option, vm["banditAlgo"].as<string>(), vm["neighborCandidateSizes"].as<int>(),
                n,
                vm["algorithm"].as<string>(),
                vm["epsilon"].as<double>(),
                vm["decay"].as<double>(),
                vm["k"].as<int>(),
                vm["regions"].as<int>(),
                vm["b"].as<string>(),
                static_cast<unsigned int>(vm["seed"].as<int>())
                );
        lns.configureRepairTimeLimit(repair_time_limit);
        lns.configureMemory(memory_mode, vm["memoryDecay"].as<double>(),
                            vm["memoryLocalDecay"].as<double>(), recovery_cap);
        lns.configureMemoryAssociation(memory_association);
        lns.configureCounterfactualSelection(vm["cfSelectionMode"].as<string>(),
            vm["cfGateMinEvidence"].as<double>(), vm["cfGateMargin"].as<double>(),
            vm["cfExploreProbability"].as<double>(), vm["cfMixProbability"].as<double>(),
            vm["cfDecisionLog"].as<string>());
        if (vm["algorithm"].as<string>() == "a-cresp")
            lns.configureAdaptiveCresp(vm["acrespLambda"].as<double>(),
                                       vm["acrespEpsilon"].as<double>());
        bool succ = lns.run();
        if (succ)
        {
            lns.validateSolution();
            if (vm.count("outputPaths"))
                lns.writePathsToFile(vm["outputPaths"].as<string>());
        }
        if (vm.count("output"))
        {
            lns.writeResultToFile(vm["output"].as<string>());
            lns.writeDiagnostics(vm["output"].as<string>() + ".diagnostics.json");
        }
        if (vm.count("stats"))
            lns.writeIterStatsToFile(vm["stats"].as<string>());
    }
    else if (vm["solver"].as<string>() == "A-BCBS") // anytime BCBS(w, 1)
    {
        AnytimeBCBS bcbs(instance, time_limit, screen);
        bcbs.run();
        bcbs.validateSolution();
        if (vm.count("output"))
            bcbs.writeResultToFile(vm["output"].as<string>() + ".csv");
        if (vm.count("stats"))
            bcbs.writeIterStatsToFile(vm["stats"].as<string>());
    }
    else if (vm["solver"].as<string>() == "A-EECBS") // anytime EECBS
    {
        AnytimeEECBS eecbs(instance, time_limit, screen);
        eecbs.run();
        eecbs.validateSolution();
        if (vm.count("output"))
            eecbs.writeResultToFile(vm["output"].as<string>() + ".csv");
        if (vm.count("stats"))
            eecbs.writeIterStatsToFile(vm["stats"].as<string>());
    }
	else
    {
	    cerr << "Solver " << vm["solver"].as<string>() << " does not exist!" << endl;
	    exit(-1);
    }
	return 0;

}

catch (const std::exception& error)
{
    std::cerr << "Error: " << error.what() << std::endl;
    return 2;
}
