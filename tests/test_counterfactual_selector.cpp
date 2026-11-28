#include "CounterfactualSelector.h"
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>

void require(bool condition, const char* description)
{
    if (!condition) throw std::runtime_error(description);
}
void close(double actual, double expected, const char* description)
{
    require(std::abs(actual - expected) < 1e-12, description);
}

int main()
{
    using Selector = CounterfactualSelector;
    using Memory = CounterfactualMemory;
    Memory prior;
    prior.prepare({5, 9}, {});
    Selector::Moments p(prior.cell(0, 0));
    close(p.mean, .5, "Beta(1,1) mean");
    close(p.variance, 1.0 / 12, "Beta(1,1) variance");
    close(p.evidence, 0, "Prior is not observation evidence");
    require(!Selector::supportedAdvantage(p, p, true, 0, 0), "Margin comparison is strict");

    Memory boundary;
    boundary.configure(Memory::Mode::IdLocal, 1, .95);
    boundary.prepare({5, 9}, {});
    for (int i = 0; i < 2; ++i)
    {
        boundary.observe(0, 0, false);
        boundary.observe(0, 1, true);
    }
    require(Selector::supportedAdvantage(Selector::Moments(boundary.cell(0, 1)),
                Selector::Moments(boundary.cell(0, 0)), true, 2, 1),
            "Evidence exactly at threshold may pass");
    boundary.prepare({5, 9}, {5});
    require(!Selector::supportedAdvantage(Selector::Moments(boundary.cell(0, 1)),
                Selector::Moments(boundary.cell(0, 0)), true, 2, 1),
            "Discounted residual 1.9 must not be rounded into 2 observations");

    Memory supported;
    supported.prepare({5, 9}, {});
    for (int i = 0; i < 8; ++i)
    {
        supported.observe(0, 0, false);
        supported.observe(0, 1, true);
    }
    Selector gate, mix, thompson;
    gate.configure(Selector::Mode::SupportedGate, 17, 2, 1, 0, 0);
    mix.configure(Selector::Mode::RandomMix, 17, 2, 1, 0, 1);
    thompson.configure(Selector::Mode::Thompson, 17);
    for (std::size_t proposal : {1, 0, 1})
    {
        auto a = gate.choose(supported, 0, proposal);
        auto b = mix.choose(supported, 0, proposal);
        auto c = thompson.choose(supported, 0, proposal);
        close(a.uniform, b.uniform, "Gate and mix consume one identical independent draw per eligible query");
        require(std::isnan(c.uniform), "Legacy Thompson consumes no control RNG");
        require(a.executed == b.executed && b.executed == c.executed,
                "Supported proposal and J=I honor endpoint behavior");
        if (proposal == 0)
            require(!a.supported && !a.actual_intervention, "J=I is never supported or an override");
        else
            require(a.supported && a.actual_intervention, "Supported evidence selects actual override");
        gate.recordNoRepair(a); mix.recordNoRepair(b); thompson.recordNoRepair(c);
    }
    require(gate.stats().control_draws == 3 && mix.stats().control_draws == 3,
            "Supported/J=I/probability endpoint queries still draw");
    require(thompson.stats().control_draws == 0, "No hidden legacy control draws");
    require(gate.stats().supported_proposals == 2 && gate.stats().support_mass_passes == 2,
            "Evidence support funnel counts non-intent proposals only");
    require(gate.stats().gate_supported_uses == 2 && gate.stats().fallbacks == 1,
            "Supported and fallback branch partition");

    Selector fallback;
    fallback.configure(Selector::Mode::RandomMix, 17, 2, 1, .1, 0);
    auto f = fallback.choose(prior, 0, 1);
    require(f.executed == 5 && f.branch == "fallback", "p=0 executes observational intent");
    fallback.observeRepair(prior, f, false, 0);
    close(prior.cell(0, 0).beta, 2, "Rejected fallback repair labels diagonal zero");
    close(prior.cell(0, 1).beta, 1, "Unexecuted proposal receives no pseudo-label");
    close(prior.evidence(), 1, "Exactly one actual action is updated");
    require(fallback.stats().intent_repairs == 1 && fallback.stats().intervention_repairs == 0,
            "Intent execution is distinguished from branch use");
    bool rejected_duplicate = false;
    try { fallback.observeRepair(prior, f, false, 0); }
    catch (const std::logic_error&) { rejected_duplicate = true; }
    require(rejected_duplicate, "Duplicate feedback must fail");
    auto no_repair = fallback.choose(prior, 0, 1);
    fallback.recordNoRepair(no_repair);
    close(prior.evidence(), 1, "Neighborhood failure generates no observation");
    auto outside = fallback.outside(100);
    fallback.observeRepair(prior, outside, true, 7);
    close(prior.evidence(), 1, "Outside-topK outcome generates no represented observation");
    require(fallback.stats().outside_wins == 1 && fallback.stats().outside_gain == 7,
            "Outside repair is diagnosed without labeling memory");
    require(fallback.stats().control_draws == 2, "Outside intent consumes no control draw");

    Selector explore;
    explore.configure(Selector::Mode::SupportedGate, 17, 2, 1, 1, .1);
    auto e = explore.choose(prior, 0, 1);
    require(!e.supported && e.branch == "explore" && e.executed == 9,
            "Exploration may execute an unsupported proposal");
    explore.observeRepair(prior, e, true, 3);
    close(prior.cell(0, 1).alpha, 2, "Successful exploration updates its actual executed cell");
    close(prior.cell(0, 0).beta, 2, "Proposal outcome is not shared with intent");
    require(explore.stats().intervention_wins == 1 && explore.stats().eligible_repair_gain == 3,
            "Executed repair wins and gain match actual feedback");
    close(explore.stats().expected_gate_overrides, 1, "Calibration expected override includes exploration");

    Selector random_unsupported, random_supported;
    random_unsupported.configure(Selector::Mode::RandomMix, 99, 2, 1, .1, .35);
    random_supported.configure(Selector::Mode::RandomMix, 99, 2, 1, .1, .35);
    for (int i = 0; i < 20; ++i)
    {
        auto a = random_unsupported.choose(prior, 0, 1);
        auto b = random_supported.choose(supported, 0, 1);
        require(a.executed == b.executed && a.uniform == b.uniform,
                "Random mix decision must not depend on evidence or shadow gate");
        random_unsupported.recordNoRepair(a); random_supported.recordNoRepair(b);
    }
    const double bad[] = {-1, std::numeric_limits<double>::infinity(),
                          std::numeric_limits<double>::quiet_NaN()};
    for (double value : bad)
    {
        for (int field = 0; field < 4; ++field)
        {
            Selector invalid;
            double values[] = {2, 1, .1, .1}; values[field] = value;
            bool rejected = false;
            try { invalid.configure(Selector::Mode::SupportedGate, 0, values[0], values[1], values[2], values[3]); }
            catch (const std::invalid_argument&) { rejected = true; }
            require(rejected, "Nonfinite and negative gate parameters must be rejected");
        }
    }
    for (int field : {2, 3})
    {
        Selector invalid; double values[] = {2, 1, .1, .1}; values[field] = 1.01;
        bool rejected = false;
        try { invalid.configure(Selector::Mode::SupportedGate, 0, values[0], values[1], values[2], values[3]); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Probabilities above one must be rejected");
    }
    std::cout << "Counterfactual selector semantics passed\n";
}
