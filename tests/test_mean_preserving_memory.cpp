#include "CounterfactualMemory.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
using Memory = CounterfactualMemory;

void require(bool value, const std::string& message)
{
    if (!value) throw std::runtime_error(message);
}

void close(double actual, double expected, const std::string& message, double tolerance = 1e-10)
{
    if (!std::isfinite(actual) || std::abs(actual - expected) > tolerance)
        throw std::runtime_error(message + ": got " + std::to_string(actual) +
                                 ", expected " + std::to_string(expected));
}

double mean(const Memory::Cell& cell)
{
    return cell.alpha / (cell.alpha + cell.beta);
}

double variance(const Memory::Cell& cell)
{
    const double concentration = cell.alpha + cell.beta;
    return cell.alpha * cell.beta /
        (concentration * concentration * (concentration + 1));
}

void observe(Memory& memory, std::size_t row, std::size_t col, int successes, int failures)
{
    for (int n = 0; n < successes; ++n) memory.observe(row, col, true);
    for (int n = 0; n < failures; ++n) memory.observe(row, col, false);
}

void exact_unbalanced_example_and_matched_control()
{
    Memory mped, control;
    mped.configure(Memory::Mode::IdMeanPreserving, 1, .9);
    control.configure(Memory::Mode::IdMPConcentrationControl, 1, .9);
    for (Memory* memory : {&mped, &control})
    {
        memory->prepare({7}, {});
        observe(*memory, 0, 0, 6, 2); // Beta(7,3)
        memory->prepare({7}, {7});
    }
    close(mped.cell(0, 0).alpha, 6.44, "MPED alpha");
    close(mped.cell(0, 0).beta, 2.76, "MPED beta");
    close(control.cell(0, 0).alpha, 6.4, "matched-control alpha");
    close(control.cell(0, 0).beta, 2.8, "matched-control beta");
    close(mped.cell(0, 0).alpha + mped.cell(0, 0).beta,
          control.cell(0, 0).alpha + control.cell(0, 0).beta,
          "same-input concentrations must match");
    close(mped.cell(0, 0).alpha /
              (mped.cell(0, 0).alpha + mped.cell(0, 0).beta),
          .7, "MPED posterior mean");

    const auto& ms = mped.stats();
    const auto& cs = control.stats();
    for (const auto* stats : {&ms, &cs})
    {
        close(stats->mp_requested_removal, .8, "requested removal");
        close(stats->mp_realized_removal, .8, "realized removal");
        close(stats->mp_floor_shortfall, 0, "interior update has no floor shortfall");
        close(stats->discounted_evidence, .8, "discounted total matches realized removal");
        require(stats->mp_nontrivial_decay_cells == 1, "one nontrivial decay expected");
        require(stats->mp_distinguishing_cells == 1, "unbalanced update must distinguish modes");
        require(stats->mp_invariant_violations == 0, "algebraic invariant failed");
    }
    close(ms.discounted_success_evidence, .56, "MPED removed success");
    close(ms.discounted_failure_evidence, .24, "MPED removed failure");
    close(cs.discounted_success_evidence, .6, "control removed success");
    close(cs.discounted_failure_evidence, .2, "control removed failure");
    close(ms.mp_actual_mean_shift_max, 0, "MPED actual mean shift");
    require(cs.mp_actual_mean_shift_max > 0, "control must move an unbalanced mean");

    mped.recordSelection(0, 0);
    control.recordSelection(0, 0);
    for (const auto* stats : {&mped.stats(), &control.stats()})
    {
        require(stats->mp_warm_two_sided_queries == 1 &&
                stats->mp_warm_one_sided_queries == 0,
                "treated cell must be a warm two-sided query");
        require(stats->mp_treated_chosen_queries == 1 &&
                stats->mp_distinguishing_treated_chosen_queries == 1,
                "query-weighted mechanism metadata was not retained");
    }
}

void balanced_and_one_sided_boundaries()
{
    for (auto mode : {Memory::Mode::IdMeanPreserving,
                      Memory::Mode::IdMPConcentrationControl})
    {
        Memory balanced;
        balanced.configure(mode, 1, .9);
        balanced.prepare({2}, {});
        observe(balanced, 0, 0, 4, 4); // Beta(5,5)
        balanced.prepare({2}, {2});
        close(balanced.cell(0, 0).alpha, 4.6, "balanced alpha equals Local");
        close(balanced.cell(0, 0).beta, 4.6, "balanced beta equals Local");
        require(balanced.stats().mp_balanced_cells == 1 &&
                balanced.stats().mp_distinguishing_cells == 0,
                "balanced update must not distinguish the modes");

        Memory one_sided;
        one_sided.configure(mode, 1, .9);
        one_sided.prepare({3}, {});
        observe(one_sided, 0, 0, 9, 0); // Beta(10,1)
        one_sided.prepare({3}, {3});
        one_sided.prepare({3}, {3});
        close(one_sided.cell(0, 0).alpha, 10, "one-sided success stays unchanged");
        close(one_sided.cell(0, 0).beta, 1, "one-sided floor stays unchanged");
        close(one_sided.stats().mp_requested_removal, 1.8,
              "two one-sided events request decay");
        close(one_sided.stats().mp_realized_removal, 0,
              "one-sided events realize no decay");
        close(one_sided.stats().mp_floor_shortfall, 1.8,
              "floor accounts for all one-sided requested removal");
        require(one_sided.stats().mp_floor_limited_cells == 2 &&
                one_sided.stats().mp_one_sided_noop_cells == 2,
                "one-sided floor/no-op counters differ");
        one_sided.recordSelection(0, 0);
        require(one_sided.stats().mp_warm_one_sided_queries == 1 &&
                one_sided.stats().mp_treated_chosen_queries == 0,
                "one-sided no-op must not become a treated query");
    }
}

void maximal_decay_reaches_floor_and_stays_there()
{
    Memory mped, control;
    mped.configure(Memory::Mode::IdMeanPreserving, 1, 0);
    control.configure(Memory::Mode::IdMPConcentrationControl, 1, 0);
    for (Memory* memory : {&mped, &control})
    {
        memory->prepare({4}, {});
        observe(*memory, 0, 0, 6, 2); // Beta(7,3), mean .7
        memory->prepare({4}, {4});
    }
    close(mped.cell(0, 0).alpha, 7.0 / 3.0, "gamma zero MPED alpha floor");
    close(mped.cell(0, 0).beta, 1, "gamma zero MPED beta floor");
    close(control.cell(0, 0).alpha + control.cell(0, 0).beta,
          mped.cell(0, 0).alpha + mped.cell(0, 0).beta,
          "gamma zero matched concentration");
    require(mped.stats().mp_floor_limited_cells == 1,
            "maximal decay must record its feasible floor");
    const double first_requested = mped.stats().mp_requested_removal;
    const double first_realized = mped.stats().mp_realized_removal;
    mped.prepare({4}, {4});
    close(mped.cell(0, 0).alpha, 7.0 / 3.0, "repeated floor alpha");
    close(mped.cell(0, 0).beta, 1, "repeated floor beta");
    require(mped.stats().mp_requested_removal > first_requested,
            "repeated floor event must remain visible as requested removal");
    close(mped.stats().mp_realized_removal, first_realized,
          "repeated floor event must realize no extra removal");
}

void integer_and_fractional_property_grid()
{
    const int residuals[] = {0, 1, 2, 6, 13};
    const double gammas[] = {0, .1, .37, .9, 1};
    for (int successes : residuals)
        for (int failures : residuals)
            for (double gamma : gammas)
            {
                if (successes == 0 && failures == 0) continue;
                Memory mped, control;
                mped.configure(Memory::Mode::IdMeanPreserving, 1, gamma);
                control.configure(Memory::Mode::IdMPConcentrationControl, 1, gamma);
                for (Memory* memory : {&mped, &control})
                {
                    memory->prepare({11}, {});
                    observe(*memory, 0, 0, successes, failures);
                }
                const auto before = mped.cell(0, 0);
                const double before_concentration = before.alpha + before.beta;
                const double before_mean = mean(before);
                const double before_variance = variance(before);
                mped.prepare({11}, {11});
                control.prepare({11}, {11});
                const auto candidate = mped.cell(0, 0);
                const auto matched = control.cell(0, 0);
                const double after_concentration = candidate.alpha + candidate.beta;

                require(candidate.alpha >= 1 && candidate.beta >= 1 &&
                        matched.alpha >= 1 && matched.beta >= 1,
                        "property grid crossed the Beta(1,1) parameter floor");
                require(after_concentration >= 2 - 1e-10 &&
                        after_concentration <= before_concentration + 1e-10,
                        "property grid concentration is outside [2,c]");
                close(mean(candidate), before_mean,
                      "property grid MPED mean preservation");
                require(variance(candidate) + 1e-12 >= before_variance,
                        "property grid MPED variance decreased");
                close(matched.alpha + matched.beta, after_concentration,
                      "property grid same-input matched concentration");
                close(mped.stats().mp_requested_removal,
                      (1 - gamma) * (successes + failures),
                      "property grid requested removal");
                close(mped.stats().mp_requested_removal,
                      mped.stats().mp_realized_removal +
                          mped.stats().mp_floor_shortfall,
                      "property grid requested=realized+floor");
                close(mped.stats().mp_realized_removal,
                      mped.stats().discounted_success_evidence +
                          mped.stats().discounted_failure_evidence,
                      "property grid removal components");
                close(mped.stats().mp_realized_removal,
                      control.stats().mp_realized_removal,
                      "property grid matched total removal");
                require(mped.stats().mp_invariant_violations == 0 &&
                        control.stats().mp_invariant_violations == 0,
                        "property grid invariant violation");

                // Repeated events exercise fractional MPED inputs after the
                // first nontrivial update, without resetting the cell.
                for (int repeat = 0; repeat < 3; ++repeat)
                {
                    const auto previous = mped.cell(0, 0);
                    const double previous_mean = mean(previous);
                    const double previous_variance = variance(previous);
                    const double previous_concentration = previous.alpha + previous.beta;
                    mped.prepare({11}, {11});
                    const auto current = mped.cell(0, 0);
                    require(current.alpha >= 1 && current.beta >= 1,
                            "fractional repeat crossed the parameter floor");
                    close(mean(current), previous_mean,
                          "fractional repeat changed MPED mean");
                    require(current.alpha + current.beta <=
                            previous_concentration + 1e-10,
                            "fractional repeat increased concentration");
                    require(variance(current) + 1e-12 >= previous_variance,
                            "fractional repeat decreased variance");
                }
                close(mped.stats().mp_requested_removal,
                      mped.stats().mp_realized_removal +
                          mped.stats().mp_floor_shortfall,
                      "fractional cumulative requested=realized+floor");
            }

    // Both policies first reach the same fractional balanced state, then
    // receive identical unequal labels.  Their next update therefore checks
    // concentration matching from an exactly shared fractional input.
    Memory mped, control;
    mped.configure(Memory::Mode::IdMeanPreserving, 1, .9);
    control.configure(Memory::Mode::IdMPConcentrationControl, 1, .9);
    for (Memory* memory : {&mped, &control})
    {
        memory->prepare({12}, {});
        observe(*memory, 0, 0, 4, 4); // Beta(5,5)
        memory->prepare({12}, {12});  // shared Beta(4.6,4.6)
        observe(*memory, 0, 0, 2, 1); // shared Beta(6.6,5.6)
    }
    close(mped.cell(0, 0).alpha, control.cell(0, 0).alpha,
          "fractional shared-input alpha");
    close(mped.cell(0, 0).beta, control.cell(0, 0).beta,
          "fractional shared-input beta");
    const double fractional_mean = mean(mped.cell(0, 0));
    mped.prepare({12}, {12});
    control.prepare({12}, {12});
    close(mean(mped.cell(0, 0)), fractional_mean,
          "fractional shared-input mean preservation");
    close(mped.cell(0, 0).alpha + mped.cell(0, 0).beta,
          control.cell(0, 0).alpha + control.cell(0, 0).beta,
          "fractional shared-input matched concentration");
}

void large_legal_cell_uses_mass_scaled_invariant_tolerance()
{
    Memory control;
    control.configure(Memory::Mode::IdMPConcentrationControl, 1, .9);
    control.prepare({21}, {});
    // Beta(185523,600588): 786109 observations, below the frozen one-million
    // iteration ceiling.  Its concentration identity differs by one ULP on
    // this platform, slightly above 1e-10, while the policy update is legal.
    observe(control, 0, 0, 185522, 600587);
    control.prepare({21}, {21});
    require(control.stats().mp_invariant_violations == 0,
            "one-ULP mass residual was misclassified as an algorithm violation");
    require(control.stats().mp_matched_concentration_error_max <= 1e-8,
            "large legal cell exceeded the mass-scaled invariant bound");
    require(control.stats().mp_mean_preservation_error_max <= 1e-10,
            "large legal cell exceeded the dimensionless mean bound");
    close(control.stats().mp_requested_removal,
          control.stats().mp_realized_removal +
              control.stats().mp_floor_shortfall,
          "large legal cell requested=realized+floor", 1e-8);
}

void gamma_one_is_exact_retain_endpoint()
{
    Memory retain, mped, control;
    retain.configure(Memory::Mode::IdRetain, 1, 1);
    mped.configure(Memory::Mode::IdMeanPreserving, 1, 1);
    control.configure(Memory::Mode::IdMPConcentrationControl, 1, 1);
    for (Memory* memory : {&retain, &mped, &control})
    {
        memory->prepare({5, 9, 2}, {});
        observe(*memory, 0, 1, 3, 1);
        observe(*memory, 2, 0, 0, 4);
        memory->prepare({9, 5, 7}, {5, 2});
        observe(*memory, 0, 1, 1, 2);
        memory->prepare({5, 9, 7}, {9});
    }
    for (Memory* memory : {&mped, &control})
    {
        require(memory->ids() == retain.ids(), "gamma one endpoint IDs differ");
        for (std::size_t i = 0; i < retain.ids().size(); ++i)
            for (std::size_t j = 0; j < retain.ids().size(); ++j)
            {
                close(memory->cell(i, j).alpha, retain.cell(i, j).alpha,
                      "gamma one endpoint alpha differs");
                close(memory->cell(i, j).beta, retain.cell(i, j).beta,
                      "gamma one endpoint beta differs");
            }
        close(memory->stats().mp_requested_removal, 0,
              "gamma one must request no removal");
        close(memory->stats().mp_realized_removal, 0,
              "gamma one must realize no removal");
    }
}

void migration_and_eviction_preserve_then_drop_metadata()
{
    Memory memory;
    memory.configure(Memory::Mode::IdMeanPreserving, 1, .9);
    memory.prepare({1, 2}, {});
    observe(memory, 0, 1, 6, 2);
    memory.prepare({1, 2}, {1});
    require(memory.cell(0, 1).mp_nontrivial_decays == 1 &&
            memory.cell(0, 1).mp_distinguishing_decays == 1,
            "fixture must create treated metadata");
    memory.prepare({2, 1}, {});
    require(memory.cell(1, 0).mp_nontrivial_decays == 1 &&
            memory.cell(1, 0).mp_distinguishing_decays == 1,
            "two-axis migration lost mechanism metadata");
    memory.recordSelection(1, 0);
    require(memory.stats().mp_distinguishing_treated_chosen_queries == 1,
            "migrated metadata did not reach query diagnostics");

    memory.prepare({2, 3}, {});
    close(memory.evidence(), 0, "evicted pair evidence survived");
    close(memory.stats().discarded_success_evidence +
              memory.stats().discounted_success_evidence,
          memory.stats().successes, "success ledger after eviction");
    close(memory.stats().discarded_failure_evidence +
              memory.stats().discounted_failure_evidence,
          memory.stats().observations - memory.stats().successes,
          "failure ledger after eviction");
    memory.prepare({1, 2}, {});
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t j = 0; j < 2; ++j)
            require(memory.cell(i, j).mp_nontrivial_decays == 0 &&
                    memory.cell(i, j).mp_distinguishing_decays == 0,
                    "re-entered pair inherited stale mechanism metadata");
}

void parameter_contract()
{
    require(Memory::parseMode("id-mean-preserving") == Memory::Mode::IdMeanPreserving,
            "MPED CLI name must resolve");
    require(Memory::parseMode("id-mp-concentration-control") ==
            Memory::Mode::IdMPConcentrationControl,
            "matched-control CLI name must resolve");
    for (auto mode : {Memory::Mode::IdMeanPreserving,
                      Memory::Mode::IdMPConcentrationControl})
    {
        Memory valid;
        valid.configure(mode, 1, .9);
        bool rejected = false;
        try { Memory invalid; invalid.configure(mode, .9, .9); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "MP modes require global retention one");
    }
}
} // namespace

int main()
try
{
    exact_unbalanced_example_and_matched_control();
    balanced_and_one_sided_boundaries();
    maximal_decay_reaches_floor_and_stays_there();
    integer_and_fractional_property_grid();
    large_legal_cell_uses_mass_scaled_invariant_tolerance();
    gamma_one_is_exact_retain_endpoint();
    migration_and_eviction_preserve_then_drop_metadata();
    parameter_contract();
    std::cout << "Mean-preserving memory semantic checks passed\n";
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
