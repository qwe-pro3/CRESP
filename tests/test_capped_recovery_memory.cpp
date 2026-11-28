#include "CounterfactualMemory.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace
{
using Memory = CounterfactualMemory;

void require(bool value, const std::string& message)
{
    if (!value) throw std::runtime_error(message);
}

void close(double actual, double expected, const std::string& message)
{
    if (!std::isfinite(actual) || std::abs(actual - expected) > 1e-10)
        throw std::runtime_error(message + ": got " + std::to_string(actual) +
                                 ", expected " + std::to_string(expected));
}

void observe(Memory& memory, std::size_t row, std::size_t col, int successes, int failures)
{
    for (int n = 0; n < successes; ++n) memory.observe(row, col, true);
    for (int n = 0; n < failures; ++n) memory.observe(row, col, false);
}

void dual_channel_cap_is_per_pair()
{
    Memory memory;
    memory.configure(Memory::Mode::IdCappedRecovery, 1, .5, 2);
    memory.prepare({5, 9}, {});
    observe(memory, 0, 1, 4, 2);
    memory.prepare({5, 9}, {5});

    const auto& local = memory.cell(0, 1);
    close(local.alpha, 3, "Local channel halves success residual");
    close(local.beta, 2, "Local channel halves failure residual");
    close(local.retain_alpha, 5, "Retain channel keeps success residual");
    close(local.retain_beta, 3, "Retain channel keeps failure residual");
    const auto effective = memory.posterior(0, 1);
    close(effective.alpha, 3 + 4.0 / 3.0, "cap restores success in gap proportion");
    close(effective.beta, 2 + 2.0 / 3.0, "cap restores failure in gap proportion");
    close(effective.alpha + effective.beta - 2, 5, "effective evidence is Local plus cap");
    close(memory.recoveryGapSuccess(), 2, "success gap is explicit");
    close(memory.recoveryGapFailure(), 1, "failure gap is explicit");
    require(memory.recoveryInvariantViolations() == 0, "R >= L must hold per component");

    memory.recordSelection(0, 1);
    const auto& stats = memory.stats();
    require(stats.recovery_capped_queries == 1 && stats.recovery_full_queries == 0 &&
            stats.recovery_gap_zero_queries == 0, "chosen query must exercise the capped branch");
    close(stats.recovery_borrowed_success, 4.0 / 3.0, "borrowed success is recorded");
    close(stats.recovery_borrowed_failure, 2.0 / 3.0, "borrowed failure is recorded");
    close(memory.evidence() + stats.discarded_evidence + stats.discounted_evidence,
          stats.observations, "Local ledger conserves every observation");
    close(memory.retainSuccessEvidence() + memory.retainFailureEvidence() +
              stats.recovery_retain_discarded_success + stats.recovery_retain_discarded_failure,
          stats.observations, "Retain ledger conserves every observation");
}

void full_recovery_and_zero_gap_are_distinguished()
{
    Memory memory;
    memory.configure(Memory::Mode::IdCappedRecovery, 1, .5, 2);
    memory.prepare({3}, {});
    memory.recordSelection(0, 0);
    require(memory.stats().recovery_gap_zero_queries == 1, "prior-only query has zero gap");
    observe(memory, 0, 0, 1, 1);
    memory.prepare({3}, {3});
    const auto effective = memory.posterior(0, 0);
    close(effective.alpha, 2, "gap below cap fully restores success");
    close(effective.beta, 2, "gap below cap fully restores failure");
    memory.recordSelection(0, 0);
    require(memory.stats().recovery_full_queries == 1, "nonzero gap below cap is full recovery");
}

void tiny_positive_gap_is_not_erased()
{
    Memory memory;
    memory.configure(Memory::Mode::IdCappedRecovery, 1, 1.0 - 5e-11,
                     std::numeric_limits<double>::infinity());
    memory.prepare({3}, {});
    memory.observe(0, 0, true);
    memory.prepare({3}, {3});
    require(memory.cell(0, 0).alpha < memory.cell(0, 0).retain_alpha,
            "fixture must create a positive sub-tolerance gap");
    require(memory.posterior(0, 0).alpha == memory.cell(0, 0).retain_alpha,
            "infinite cap must exactly recover every positive gap");
    memory.recordSelection(0, 0);
    require(memory.stats().recovery_full_queries == 1 &&
            memory.stats().recovery_gap_zero_queries == 0,
            "a positive sub-tolerance gap is a full-recovery query");
}

void compare_visible(const Memory& expected, const Memory& recovery, const std::string& label)
{
    require(expected.ids() == recovery.ids(), label + " IDs differ");
    for (std::size_t i = 0; i < expected.ids().size(); ++i)
        for (std::size_t j = 0; j < expected.ids().size(); ++j)
        {
            const auto actual = recovery.posterior(i, j);
            close(actual.alpha, expected.cell(i, j).alpha, label + " alpha endpoint differs");
            close(actual.beta, expected.cell(i, j).beta, label + " beta endpoint differs");
            require(actual.last_observed_prepare == expected.cell(i, j).last_observed_prepare,
                    label + " observation age differs");
        }
}

void run_shared_history(Memory& reference, Memory& recovery, const std::string& label)
{
    reference.prepare({5, 9, 2}, {});
    recovery.prepare({5, 9, 2}, {});
    for (Memory* memory : {&reference, &recovery})
    {
        observe(*memory, 0, 1, 3, 1);
        observe(*memory, 2, 0, 0, 4);
    }
    reference.prepare({9, 5, 7}, {5, 2});
    recovery.prepare({9, 5, 7}, {5, 2});
    compare_visible(reference, recovery, label + " after migration/discount");
    for (Memory* memory : {&reference, &recovery}) observe(*memory, 0, 1, 1, 2);
    reference.prepare({5, 9, 7}, {9});
    recovery.prepare({5, 9, 7}, {9});
    compare_visible(reference, recovery, label + " after second event");
}

void exact_policy_endpoints()
{
    Memory local, recovery_zero;
    local.configure(Memory::Mode::IdLocal, 1, .5);
    recovery_zero.configure(Memory::Mode::IdCappedRecovery, 1, .5, 0);
    run_shared_history(local, recovery_zero, "kappa zero vs Local");

    Memory retain, recovery_infinite;
    retain.configure(Memory::Mode::IdRetain, 1, .5);
    recovery_infinite.configure(Memory::Mode::IdCappedRecovery, 1, .5,
                                std::numeric_limits<double>::infinity());
    run_shared_history(retain, recovery_infinite, "kappa infinity vs Retain");
}

void eviction_drops_both_channels()
{
    Memory memory;
    memory.configure(Memory::Mode::IdCappedRecovery, 1, .5, 2);
    memory.prepare({1, 2}, {});
    observe(memory, 0, 0, 3, 2);
    memory.prepare({2, 3}, {1});
    close(memory.evidence(), 0, "evicted Local pair cannot survive reentry");
    close(memory.retainSuccessEvidence() + memory.retainFailureEvidence(), 0,
          "evicted Retain pair cannot survive reentry");
    close(memory.stats().discarded_evidence, 5, "Local eviction mass is recorded");
    close(memory.stats().recovery_retain_discarded_success, 3,
          "Retain success eviction mass is recorded");
    close(memory.stats().recovery_retain_discarded_failure, 2,
          "Retain failure eviction mass is recorded");
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t j = 0; j < 2; ++j)
        {
            close(memory.cell(i, j).retain_alpha, 1, "fresh Retain success is prior-only");
            close(memory.cell(i, j).retain_beta, 1, "fresh Retain failure is prior-only");
        }
}

void parameter_contract()
{
    require(Memory::parseMode("id-capped-recovery") == Memory::Mode::IdCappedRecovery,
            "CLI name must resolve");
    Memory valid;
    valid.configure(Memory::Mode::IdCappedRecovery, 1, .9, 2);
    require(valid.modeName() == "id-capped-recovery", "diagnostic mode name differs");
    close(valid.recoveryCap(), 2, "configured cap is preserved");
    for (double invalid : {-1.0, std::numeric_limits<double>::quiet_NaN()})
    {
        bool rejected = false;
        try { Memory memory; memory.configure(Memory::Mode::IdCappedRecovery, 1, .9, invalid); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "negative/NaN recovery cap must be rejected");
    }
    bool rejected = false;
    try { Memory memory; memory.configure(Memory::Mode::IdCappedRecovery, .9, .9, 2); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "recovery requires global retention one");
}
} // namespace

int main()
try
{
    dual_channel_cap_is_per_pair();
    full_recovery_and_zero_gap_are_distinguished();
    tiny_positive_gap_is_not_erased();
    exact_policy_endpoints();
    eviction_drops_both_channels();
    parameter_contract();
    std::cout << "Capped recovery memory semantic checks passed\n";
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
