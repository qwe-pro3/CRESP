#include "PathChangeAssociation.h"
#include "CounterfactualMemory.h"
#include <cmath>
#include <iostream>
#include <map>
#include <random>
#include <stdexcept>

using Path = std::vector<int>;
using AssociationMode = PathChangeAssociation::Mode;
const auto location = [](int vertex) { return vertex; };
void require(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}
void close(double value, double expected, const char* message)
{
    require(std::abs(value - expected) < 1e-10, message);
}
bool associates(const Path& a, const Path& b)
{
    return PathChangeAssociation::temporal1(a, b, location);
}
bool delta(const Path& path, const Path& before, const Path& after)
{
    return PathChangeAssociation::delta1(path, before, after, location);
}
// Independent finite representation of the infinite-occupancy definition:
// enumerate candidate/source timestep pairs, rather than implementing offsets.
bool deltaOracle(Path path, Path before, Path after)
{
    if (path.empty() || before.empty() || after.empty()) return false;
    const std::size_t length = std::max(path.size(), std::max(before.size(), after.size())) + 4;
    path.resize(length, path.back());
    before.resize(length, before.back());
    after.resize(length, after.back());
    for (std::size_t u = 0; u < length; ++u)
        for (std::size_t t = 0; t < length; ++t)
            if (std::abs(static_cast<int>(u) - static_cast<int>(t)) <= 1 &&
                before[u] != after[u] && (path[t] == before[u] || path[t] == after[u])) return true;
    return false;
}
Path randomPath(std::mt19937& rng)
{
    Path result(1 + rng() % 8);
    for (auto& vertex : result) vertex = rng() % 12;
    return result;
}
// Separate feasibility check for the 2x4 witness: association is legal following,
// not an existing collision. Vertex labels are row*4+column.
void validJoint(const Path& a, const Path& b)
{
    for (const Path* p : {&a, &b})
        for (std::size_t i = 1; i < p->size(); ++i)
        {
            const int x = (*p)[i-1], y = (*p)[i];
            require(std::abs(x / 4 - y / 4) + std::abs(x % 4 - y % 4) <= 1, "witness must use legal moves");
        }
    for (std::size_t t = 0; t < std::max(a.size(), b.size()); ++t)
    {
        const int x = a[std::min(t, a.size()-1)], y = b[std::min(t, b.size()-1)];
        require(x != y, "witness has no same-time vertex collision");
        if (t > 0)
            require(!(x == b[std::min(t-1, b.size()-1)] && y == a[std::min(t-1, a.size()-1)]),
                    "witness has no opposite-edge collision");
    }
}

int main()
{
    const Path old_changed{2, 1, 5, 6, 7}, new_changed{2, 3, 7}, unchanged{0, 0, 1, 5, 6};
    validJoint(old_changed, unchanged);
    validJoint(new_changed, unchanged);
    require(associates(unchanged, old_changed), "old released occupancy must catch lag-one following");
    require(!associates(unchanged, new_changed), "new-only test misses this legal 2x4 witness");
    require(associates(old_changed, unchanged), "temporal association is symmetric");
    require(associates({0}, {9, 8, 7, 0}), "goal occupancy persists after path ends");
    require(associates({9, 8, 7, 0}, {0}), "both endpoints extend goal residence");
    require(!associates({1, 2, 3}, {8, 8, 8, 8, 1, 9}), "spatial overlap alone is insufficient");
    require(!associates({}, {0}) && !associates({0}, {}), "empty paths are not associated");

    PathChangeAssociation association;
    Path mutable_old = old_changed, mutable_new = new_changed;
    association.record(100, mutable_old, mutable_new, location);
    mutable_old.assign(1, 90); mutable_new.assign(1, 91);
    std::map<int, Path> current{{1, unchanged}, {2, {80, 81}}};
    const auto paths = [&](int id) -> const Path& { return current.at(id); };
    auto mask = association.mask({1, 2}, {100}, AssociationMode::Temporal1, paths, location);
    require(mask.affected == std::vector<int>{1} && mask.changed_candidates == 0,
            "outside-topK source and value-owned old snapshot must expand the mask");
    require(mask.masked_cells == 3, "one affected ID marks row OR column, including diagonal once");
    require(association.pendingRecords() == 1, "one accepted changed ID creates one old/new record");
    auto empty = association.mask({1, 2}, {}, AssociationMode::Temporal1, paths, location);
    require(empty.affected.empty() && empty.masked_cells == 0, "no actual pending event means no mask");
    auto endpoint = association.mask({1, 2}, {1, 100}, AssociationMode::Endpoint,
        [](int) -> const Path& { throw std::runtime_error("endpoint must not inspect any path"); }, location);
    require(endpoint.affected == std::vector<int>{1} && endpoint.changed_candidates == 1,
            "endpoint mask only intersects actual IDs with candidates");
    association.clear();
    require(association.pendingRecords() == 0, "pending records are consumed explicitly once");
    association.record(100, new_changed, old_changed, location);
    require(association.mask({1}, {100}, AssociationMode::Temporal1, paths, location).affected == std::vector<int>{1},
            "new occupancy is also an association source");

    PathChangeAssociation chain;
    chain.record(100, Path{10, 11}, Path{10, 11}, location);
    std::map<int, Path> chain_paths{{1, {20, 11, 21}}, {2, {30, 30, 21, 31}}};
    require(associates(chain_paths.at(1), chain_paths.at(2)), "chain witness has an indirect association");
    const auto get_chain = [&](int id) -> const Path& { return chain_paths.at(id); };
    require(chain.mask({1, 2}, {100}, AssociationMode::Temporal1, get_chain, location).affected == std::vector<int>{1},
            "associated candidate must never become a recursive source");

    PathChangeAssociation accumulated;
    accumulated.record(100, Path{10, 11}, Path{10, 12}, location);
    accumulated.record(100, Path{10, 12}, Path{10, 13}, location);
    std::map<int, Path> accumulated_paths{{1, {20, 11, 21}}, {2, {30, 13, 31}}};
    const auto get_accumulated = [&](int id) -> const Path& { return accumulated_paths.at(id); };
    mask = accumulated.mask({2, 1}, {100}, AssociationMode::Temporal1, get_accumulated, location);
    require(accumulated.pendingRecords() == 2 && mask.affected == std::vector<int>({2, 1}),
            "several accepted events retain both old/new pairs, then union at current topK");
    require(mask.masked_cells == 4, "two affected endpoints mark four cells, not eight");
    CounterfactualMemory memory;
    memory.configure(CounterfactualMemory::Mode::IdLocal, 1, .9);
    memory.prepare({1, 2}, {});
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t j = 0; j < 2; ++j) memory.observe(i, j, true);
    std::vector<int> event{100};
    event.insert(event.end(), mask.affected.begin(), mask.affected.end());
    memory.prepare({2, 1}, event);
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t j = 0; j < 2; ++j)
            close(memory.cell(i, j).alpha, 1.9, "both-axis union applies one .9 factor after ID migration");
    accumulated.clear();
    memory.prepare({2, 1}, {});
    close(memory.evidence(), 3.6, "next no-event prepare cannot repeat forgetting");
    close(memory.evidence() + memory.stats().discounted_evidence + memory.stats().discarded_evidence,
          memory.stats().observations, "association adds no feedback or pseudo-observation");

    CounterfactualMemory global;
    global.configure(CounterfactualMemory::Mode::IdLocal, .8, .5);
    global.prepare({1, 2}, {}); global.observe(0, 0, true);
    mask = accumulated.mask({1, 2}, {100}, AssociationMode::Temporal1, get_accumulated, location);
    require(mask.affected.empty(), "outside actual C can produce an empty associated mask");
    global.prepare({1, 2}, {100});
    close(global.cell(0, 0).alpha, 1.8, "nonempty actual outside C still triggers global event");
    require(accumulated.mask({}, {100}, AssociationMode::Temporal1, get_accumulated, location).masked_cells == 0,
            "K=0 still has a well-defined empty mask");

    require(delta(unchanged, old_changed, new_changed), "delta retains old-only released occupancy");
    require(delta(unchanged, new_changed, old_changed), "delta retains new-only added occupancy");
    const Path common_before{0, 1, 2, 3, 4}, common_after{0, 1, 9, 3, 4};
    const Path common_only{80, 80, 1, 80};
    require(associates(common_only, common_before), "common-prefix witness must activate original temporal mask");
    require(!delta(common_only, common_before, common_after), "unchanged common occupancy is excluded");
    require(!delta({90, 90, 90, 90, 4}, common_before, common_after),
            "common suffix and permanent common goal cannot create a delta source");
    require(delta({50, 50, 1, 51}, {0, 1, 2, 3}, {0, 0, 1, 2, 3}),
            "same visited vertex set with changed visit times is still a delta");
    require(delta({99, 98, 97, 96, 1}, {0, 1}, {0, 2}),
            "generic differing source goals require the candidate horizon as well");
    require(delta({2}, {0, 1, 2, 7}, {0, 1, 3, 7}), "candidate goal residence is clamped too");
    require(!delta({9, 9, 9, 9, 2}, {0, 1, 2}, {0, 3, 2}),
            "shared source goal remains excluded after unequal histories");
    require(!delta({0, 1}, {0, 1}, {0, 1, 1, 1}),
            "different stored lengths alone do not change infinite occupancy");
    require(!delta({}, {0}, {1}) && !delta({0}, {}, {1}) && !delta({0}, {1}, {}),
            "empty paths produce no delta association");
    require(association.mask({1}, {100}, AssociationMode::Delta1, paths, location).affected == std::vector<int>{1},
            "delta can be sourced by changed IDs outside current topK");
    require(association.mask({2}, {2}, AssociationMode::Delta1, paths, location).affected == std::vector<int>{2},
            "actual changed candidates remain marked without an associated record");
    require(association.mask({1}, {}, AssociationMode::Delta1, paths, location).affected.empty(),
            "delta never creates an event from records without actual pending IDs");
    PathChangeAssociation delta_chain;
    delta_chain.record(100, Path{10, 11}, Path{10, 12}, location);
    require(delta_chain.mask({1, 2}, {100}, AssociationMode::Delta1, get_chain, location).affected == std::vector<int>{1},
            "delta remains one-hop even when a selected candidate touches another candidate");
    delta_chain.record(100, Path{10, 12}, Path{10, 11}, location);
    std::map<int, Path> middle_paths{{1, {20, 12, 21}}, {2, {30, 30, 31}}};
    const auto get_middle = [&](int id) -> const Path& { return middle_paths.at(id); };
    require(delta_chain.pendingRecords() == 2 &&
            delta_chain.mask({1, 2}, {100}, AssociationMode::Delta1, get_middle, location).affected == std::vector<int>{1},
            "A-to-B-to-A records retain intermediate deltas instead of canceling to the net path");

    // Arbitrary occupancy sequences cover repeats, timing shifts, unequal lengths
    // and generic unequal goals; legal MAPF trajectories are checked above/integration.
    std::mt19937 rng(78231);
    for (int trial = 0; trial < 2000; ++trial)
    {
        const Path candidate = randomPath(rng), before = randomPath(rng), after = randomPath(rng);
        const bool result = delta(candidate, before, after);
        require(result == deltaOracle(candidate, before, after), "delta differs from independent timestep-pair oracle");
        require(!result || associates(candidate, before) || associates(candidate, after),
                "every delta witness must be a temporal witness on the same state");
    }
    for (int trial = 0; trial < 500; ++trial)
    {
        PathChangeAssociation generated;
        std::vector<PathChangeAssociation::Change> records;
        std::map<int, Path> generated_paths;
        const std::vector<int> ids{40, 10, 30, 20};
        const std::unordered_set<int> changed{20, 77};
        for (int id : ids) generated_paths[id] = randomPath(rng);
        for (int id : {77, 20, 77, 999})
        {
            Path before = randomPath(rng), after = rng() % 4 ? randomPath(rng) : before;
            generated.record(id, before, after, location);
            records.push_back({id, before, after});
        }
        const auto get_generated = [&](int id) -> const Path& { return generated_paths.at(id); };
        const auto narrow = generated.mask(ids, changed, AssociationMode::Delta1, get_generated, location);
        const auto broad = generated.mask(ids, changed, AssociationMode::Temporal1, get_generated, location);
        std::vector<int> expected;
        for (int id : ids)
        {
            bool affected = changed.count(id) > 0;
            for (const auto& record : records)
                if (changed.count(record.id) && deltaOracle(generated_paths.at(id), record.before, record.after)) affected = true;
            if (affected) expected.push_back(id);
        }
        require(narrow.affected == expected && narrow.changed_candidates == 1,
                "delta mask must equal oracle union in candidate order, using actual sources only");
        for (int id : narrow.affected)
            require(std::find(broad.affected.begin(), broad.affected.end(), id) != broad.affected.end(),
                    "whole delta mask must be a subset of the temporal mask");
        const auto a = narrow.affected.size();
        require(narrow.masked_cells == 2 * ids.size() * a - a * a && narrow.masked_cells <= broad.masked_cells,
                "delta uses the same once-only row-or-column mask count");
    }
    std::cout << "path association semantics passed\n";
}
