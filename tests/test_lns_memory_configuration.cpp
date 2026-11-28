#include "LNS.h"
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

#ifndef TACKLE_TEST_FIXTURE_DIR
#error "TACKLE_TEST_FIXTURE_DIR must name the checked-in test fixture directory"
#endif

namespace
{
void require(bool value, const std::string& message)
{
    if (!value) throw std::runtime_error(message);
}

template <typename Configure>
void requireInvalidArgument(Configure configure, const std::string& message)
{
    bool rejected = false;
    try
    {
        configure();
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    require(rejected, message);
}

std::unique_ptr<LNS> makeLNS(const Instance& instance)
{
    PIBTPPS_option pibt_options{};
    pibt_options.windowSize = 5;
    pibt_options.winPIBTSoft = true;
    pibt_options.timestepLimit = 0;
    return std::unique_ptr<LNS>(new LNS(
        instance, 1.0, "PP", "PP", "RandomWalk", 1, 0, false,
        "Adaptive", true, 0, pibt_options, "Random", 0,
        instance.getDefaultNumberOfAgents(), "tackle-roulette", 0, 0,
        1, 0, "canonical", 1));
}

void endpointIsLegalInBothOrders(const Instance& instance, const std::string& memory_mode)
{
    auto memory_first = makeLNS(instance);
    memory_first->configureMemory(memory_mode, 1, .9);
    memory_first->configureMemoryAssociation("endpoint");

    auto association_first = makeLNS(instance);
    association_first->configureMemoryAssociation("endpoint");
    association_first->configureMemory(memory_mode, 1, .9);
}

void nonEndpointIsRejectedInBothOrders(const Instance& instance, const std::string& memory_mode,
                                       const std::string& association_mode)
{
    auto memory_first = makeLNS(instance);
    memory_first->configureMemory(memory_mode, 1, .9);
    requireInvalidArgument(
        [&]() { memory_first->configureMemoryAssociation(association_mode); },
        "association setter accepted " + association_mode + " after " + memory_mode);

    // A non-endpoint association itself requires id-local. Establish that
    // valid precondition so this order reaches configureMemory's symmetric
    // id-mass-matched guard instead of failing early in the association setter.
    auto association_first = makeLNS(instance);
    association_first->configureMemory("id-local", 1, .9);
    association_first->configureMemoryAssociation(association_mode);
    requireInvalidArgument(
        [&]() { association_first->configureMemory(memory_mode, 1, .9); },
        "memory setter accepted " + memory_mode + " after " + association_mode + " association");
}
} // namespace

int main()
try
{
    const std::string fixture_dir = TACKLE_TEST_FIXTURE_DIR;
    const Instance instance(fixture_dir + "/memory-configuration.map",
                            fixture_dir + "/memory-configuration.scen", 1);
    for (const std::string memory_mode : {"id-mass-matched", "id-capped-recovery",
                                          "id-mean-preserving",
                                          "id-mp-concentration-control",
                                          "id-decision-anchor",
                                          "id-anchor-component-control"})
    {
        endpointIsLegalInBothOrders(instance, memory_mode);
        nonEndpointIsRejectedInBothOrders(instance, memory_mode, "temporal1");
        nonEndpointIsRejectedInBothOrders(instance, memory_mode, "delta1");
    }
    for (const std::string memory_mode : {"id-decision-anchor",
                                          "id-anchor-component-control"})
    {
        auto lns = makeLNS(instance);
        requireInvalidArgument(
            [&]() { lns->configureMemory(memory_mode, 1, .8); },
            memory_mode + " accepted a non-protocol local retention");
    }
    std::cout << "LNS memory/association setter-order checks passed\n";
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
