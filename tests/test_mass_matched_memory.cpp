#include "CounterfactualMemory.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

// Prepared during Confirmation001 timing; not yet compiled or executed.
// This is a component test of residual-mass matching, not planner performance.
namespace
{
using Memory = CounterfactualMemory;

void require(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

void close(double actual, double expected, const char* message)
{
    require(std::isfinite(actual) && std::abs(actual - expected) < 1e-10, message);
}

void observe(Memory& memory, std::size_t row, std::size_t col, int wins, int losses)
{
    for (int n = 0; n < wins; ++n) memory.observe(row, col, true);
    for (int n = 0; n < losses; ++n) memory.observe(row, col, false);
}

void conserve(const Memory& memory)
{
    const auto& stats = memory.stats();
    close(memory.evidence() + stats.discarded_evidence + stats.discounted_evidence,
          static_cast<double>(stats.observations), "evidence must be retained, discarded, or discounted once");
    require(stats.successes <= stats.observations, "successes must be real observations");
}

double residual_mass(const Memory& memory, bool success)
{
    double result = 0;
    for (std::size_t i = 0; i < memory.ids().size(); ++i)
        for (std::size_t j = 0; j < memory.ids().size(); ++j)
            result += (success ? memory.cell(i, j).alpha : memory.cell(i, j).beta) - 1;
    return result;
}

void prior(const Memory::Cell& cell)
{
    close(cell.alpha, 1, "success prior must remain one");
    close(cell.beta, 1, "failure prior must remain one");
}

void weighted_table(Memory& memory)
{
    memory.prepare({5, 9}, {});
    // Residual masses [[3, 2], [1, 4]], mixing success and failure evidence.
    observe(memory, 0, 0, 2, 1);
    observe(memory, 0, 1, 0, 2);
    observe(memory, 1, 0, 1, 0);
    observe(memory, 1, 1, 3, 1);
    close(memory.evidence(), 10, "fixture must contain ten empirical observations");
}

void same_loss_different_allocation()
{
    // In both the integer and fractional prestates, M=10s and A=6s.
    // Local retains A/2 plus the unmasked 4s; matching retains .7 in every cell.
    for (double scale : {1.0, 0.5})
    {
        Memory local, matched;
        local.configure(Memory::Mode::IdLocal, 1, .5);
        matched.configure(Memory::Mode::IdMassMatched, 1, .5);
        for (Memory* memory : {&local, &matched})
        {
            weighted_table(*memory);
            if (scale == .5) memory->prepare({5, 9}, {5, 9});
        }
        for (std::size_t i = 0; i < 2; ++i)
            for (std::size_t j = 0; j < 2; ++j)
            {
                close(local.cell(i, j).alpha, matched.cell(i, j).alpha, "prestate success evidence must agree");
                close(local.cell(i, j).beta, matched.cell(i, j).beta, "prestate failure evidence must agree");
            }
        const double prior_loss = matched.stats().discounted_evidence;
        local.prepare({9, 5}, {5});
        matched.prepare({9, 5}, {5});
        close(local.evidence(), 7 * scale, "Local loses three scaled residual units");
        close(matched.evidence(), 7 * scale, "matched mode must remove the same mass from the same prestate");
        close(matched.stats().discounted_evidence - prior_loss, 3 * scale, "matched event loss is three scaled units");
        close(local.stats().discounted_evidence, matched.stats().discounted_evidence, "event loss agrees with Local");
        close(local.cell(0, 0).alpha, 1 + 3 * scale, "Local leaves the unaffected pair intact");
        close(matched.cell(0, 0).alpha, 1 + 2.1 * scale, "matching redistributes forgetting to an unaffected pair");
        close(matched.cell(0, 0).beta, 1 + .7 * scale, "uniform factor also applies to failure residuals");
        close(local.cell(1, 1).alpha, 1 + scale, "Local halves affected success residuals");
        close(matched.cell(1, 1).alpha, 1 + 1.4 * scale, "matched affected cell is less discounted than Local");
        close(matched.cell(1, 1).beta, 1 + .7 * scale, "matched prior is not multiplied by the factor");
        close(matched.cell(1, 0).beta, 1 + 1.4 * scale, "failure-only cell follows both ID axes");
        close(matched.cell(0, 1).alpha, 1 + .7 * scale, "success-only cell follows both ID axes");
        require(matched.stats().discounted_cells == local.stats().discounted_cells + 1,
                "equal evidence loss need not imply equal discounted-cell counts");
        // Only total residual mass is matched: affected evidence contains 3s
        // successes and 3s failures, while the complete table contains 6s/4s.
        // Local removes 1.5s of each; matching removes 1.8s/1.2s instead.
        close(residual_mass(local, true), 4.5 * scale, "Local retains a different success mass");
        close(residual_mass(matched, true), 4.2 * scale, "matching does not separately match successes");
        close(residual_mass(local, false), 2.5 * scale, "Local retains a different failure mass");
        close(residual_mass(matched, false), 2.8 * scale, "matching does not separately match failures");
        require(matched.stats().observations == 10 && matched.stats().successes == 6,
                "matching must not manufacture feedback");
        require(matched.cell(1, 0).last_observed_prepare == 1, "matching must preserve observation metadata");
        const double retained = matched.evidence();
        matched.prepare({5, 9}, {});
        close(matched.evidence(), retained, "reordering without a changed-path event must not discount again");
        conserve(local);
        conserve(matched);
    }
}

void empty_mass_and_unaffected_events()
{
    Memory memory;
    memory.configure(Memory::Mode::IdMassMatched, 1, .5);
    memory.prepare({}, {5});
    memory.prepare({5, 9}, {5});
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t j = 0; j < 2; ++j) prior(memory.cell(i, j));
    close(memory.evidence(), 0, "M=0 must remain finite and prior-only");
    require(memory.stats().discounted_cells == 0, "M=0 has no discounted empirical cells");
    observe(memory, 1, 1, 2, 1);
    memory.prepare({5, 9}, {999});
    close(memory.evidence(), 3, "outside-C event has A=0 and no uniform discount");
    memory.prepare({5, 9}, {5});
    close(memory.evidence(), 3, "a mask containing only prior cells still has A=0");
    require(memory.stats().discounted_cells == 0, "A=0 must not record phantom discounts");
    close(memory.stats().discounted_evidence, 0, "A=0 does not remove evidence");
    conserve(memory);
}

void full_mask_and_retention_endpoints()
{
    for (double factor : {0.0, .1, 1.0})
    {
        Memory memory;
        memory.configure(Memory::Mode::IdMassMatched, 1, factor);
        weighted_table(memory);
        memory.prepare({9, 5}, {5, 9});
        close(memory.evidence(), 10 * factor, "full mask must reduce to the requested local factor");
        close(memory.cell(1, 1).alpha, 1 + 2 * factor, "full-mask success residual shrinks around prior");
        close(memory.cell(1, 1).beta, 1 + factor, "full-mask failure residual shrinks around prior");
        close(memory.cell(1, 0).beta, 1 + 2 * factor, "full-mask cross-cell preserves ID alignment");
        close(memory.stats().discounted_evidence, 10 * (1 - factor), "full-mask loss is conserved");
        require(memory.stats().discounted_cells == (factor < 1 ? 4u : 0u),
                "only positive empirical cells that shrink count as discounted");
        conserve(memory);
    }
}

void two_endpoints_and_duplicates_are_one_union()
{
    Memory unique, duplicate;
    for (Memory* memory : {&unique, &duplicate})
    {
        memory->configure(Memory::Mode::IdMassMatched, 1, .5);
        memory->prepare({5, 9, 2}, {});
        observe(*memory, 0, 1, 2, 2); // Both endpoints changed: mass four counted once.
        observe(*memory, 0, 0, 2, 0);
        observe(*memory, 2, 2, 0, 6); // Unmasked mass six.
    }
    unique.prepare({5, 9, 2}, {5, 9});
    duplicate.prepare({5, 9, 2}, {9, 5, 9, 5});
    // M=12, OR-mask A=6; half of A is removed, giving uniform factor .75.
    for (Memory* memory : {&unique, &duplicate})
    {
        close(memory->evidence(), 9, "two affected endpoints must not count a cross-cell twice");
        close(memory->cell(0, 1).alpha, 2.5, "OR mask gives .75 success retention");
        close(memory->cell(0, 1).beta, 2.5, "OR mask gives .75 failure retention");
        close(memory->cell(2, 2).beta, 5.5, "same factor must reach the unmasked empirical cell");
        close(memory->stats().discounted_evidence, 3, "duplicate changed IDs cannot increase loss");
        require(memory->stats().discounted_cells == 3, "prior-only mask cells do not count as discounted");
        conserve(*memory);
    }
}

void migrate_before_matching_and_initialize_new_ids()
{
    Memory local, matched;
    local.configure(Memory::Mode::IdLocal, 1, .5);
    matched.configure(Memory::Mode::IdMassMatched, 1, .5);
    for (Memory* memory : {&local, &matched})
    {
        memory->prepare({5, 9, 2}, {});
        observe(*memory, 0, 0, 2, 0);
        observe(*memory, 0, 1, 0, 1);
        observe(*memory, 1, 1, 3, 0);
        observe(*memory, 2, 2, 4, 0);
        observe(*memory, 2, 0, 0, 5);
        observe(*memory, 1, 2, 6, 0);
        // Evict ID2, insert ID7, and reorder both surviving axes. The new ID7
        // and evicted ID2 in C contribute no surviving empirical mask mass.
        memory->prepare({9, 7, 5}, {5, 2, 7});
        close(memory->stats().discarded_evidence, 15, "evicted evidence must be accounted before matching");
        close(memory->stats().discounted_evidence, 1.5, "survivor M=6 and A=3 imply loss 1.5");
        close(memory->evidence(), 4.5, "survivor mass must not use evicted cells in its denominator");
        require(memory->stats().migrated_cells == 4 && memory->stats().new_cells == 14,
                "only the two-axis survivor intersection migrates");
        for (std::size_t i = 0; i < 3; ++i)
        {
            prior(memory->cell(1, i));
            prior(memory->cell(i, 1));
        }
        conserve(*memory);
    }
    close(matched.cell(0, 0).alpha, 3.25, "surviving unaffected mass receives factor .75");
    close(matched.cell(2, 2).alpha, 2.5, "surviving affected success mass receives factor .75");
    close(matched.cell(2, 0).beta, 1.75, "surviving affected failure mass receives factor .75");
    matched.observe(1, 1, false);
    close(matched.cell(1, 1).beta, 2, "feedback to a fresh ID must add one full observation");
    conserve(matched);

    Memory evicted_event;
    evicted_event.configure(Memory::Mode::IdMassMatched, 1, .5);
    weighted_table(evicted_event);
    evicted_event.prepare({9, 7}, {5});
    close(evicted_event.evidence(), 4, "event affecting only an evicted ID cannot discount survivors");
    close(evicted_event.stats().discarded_evidence, 6, "eviction is not matching loss");
    close(evicted_event.stats().discounted_evidence, 0, "post-migration A=0 must give factor one");
    conserve(evicted_event);
}

void parameter_contract()
{
    require(Memory::parseMode("id-mass-matched") == Memory::Mode::IdMassMatched, "new CLI name must resolve");
    Memory valid;
    valid.configure(Memory::Mode::IdMassMatched, 1, .9);
    require(valid.modeName() == "id-mass-matched", "diagnostic name must preserve the actual mode");
    close(valid.decay(), 1, "mass matching requires global retention one");
    close(valid.localDecay(), .9, "mass-matched target is the configured local retention");
    const double infinity = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (double global : {0.0, .9, std::nextafter(1.0, 0.0), 1.1, infinity, nan})
    {
        bool rejected = false;
        try { Memory bad; bad.configure(Memory::Mode::IdMassMatched, global, .5); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "global retention must be finite and exactly one");
    }
    for (double local : {-0.1, 1.1, infinity, nan})
    {
        bool rejected = false;
        try { Memory bad; bad.configure(Memory::Mode::IdMassMatched, 1, local); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "local retention must be finite and in the closed unit interval");
    }
    valid.prepare({5}, {});
    bool rejected = false;
    try { valid.configure(Memory::Mode::IdMassMatched, 1, .5); }
    catch (const std::logic_error&) { rejected = true; }
    require(rejected, "a prepared memory cannot change policy midstream");
}
} // namespace

int main()
{
    same_loss_different_allocation();
    empty_mass_and_unaffected_events();
    full_mask_and_retention_endpoints();
    two_endpoints_and_duplicates_are_one_union();
    migrate_before_matching_and_initialize_new_ids();
    parameter_contract();
    std::cout << "Mass-matched memory semantic checks passed\n";
}
