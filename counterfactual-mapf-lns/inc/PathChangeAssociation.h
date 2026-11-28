#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

// Occupancy association only: no planner, posterior, reward, clock, or RNG.
// Records are accepted old/new paths, owned by value until the next prepare.
class PathChangeAssociation
{
public:
    enum class Mode { Endpoint, Temporal1, Delta1 };
    static Mode parseMode(const std::string& name)
    {
        if (name == "endpoint") return Mode::Endpoint;
        if (name == "temporal1") return Mode::Temporal1;
        if (name == "delta1") return Mode::Delta1;
        throw std::invalid_argument("memoryAssociation must be endpoint, temporal1 or delta1");
    }
    static const char* modeName(Mode mode)
    {
        switch (mode)
        {
            case Mode::Endpoint: return "endpoint";
            case Mode::Temporal1: return "temporal1";
            case Mode::Delta1: return "delta1";
        }
        throw std::logic_error("Invalid memory association mode");
    }
    struct Change
    {
        int id;
        std::vector<int> before, after;
    };
    struct Mask
    {
        std::vector<int> affected;
        std::size_t changed_candidates = 0;
        std::uint64_t masked_cells = 0;
    };

    template<class Path, class Location>
    void record(int id, const Path& before, const Path& after, Location location)
    {
        if (id < 0 || before.empty() || after.empty())
            throw std::invalid_argument("Accepted association paths must be nonempty with a valid ID");
        Change change{id, {}, {}};
        change.before.reserve(before.size());
        change.after.reserve(after.size());
        for (const auto& entry : before) change.before.push_back(location(entry));
        for (const auto& entry : after) change.after.push_back(location(entry));
        changes_.push_back(std::move(change));
    }

    // Same vertex at path timesteps differing by <=1. Both goals remain occupied
    // forever. Once both paths have arrived, later comparisons add no new case.
    template<class Path, class Location>
    static bool temporal1(const Path& path, const std::vector<int>& other, Location location)
    {
        if (path.empty() || other.empty()) return false;
        const std::size_t horizon = std::max(path.size(), other.size());
        for (std::size_t t = 0; t <= horizon; ++t)
        {
            const int vertex = location(path[std::min(t, path.size() - 1)]);
            if (vertex == other[std::min(t, other.size() - 1)] ||
                vertex == other[std::min(t + 1, other.size() - 1)] ||
                (t > 0 && vertex == other[std::min(t - 1, other.size() - 1)]))
                return true;
        }
        return false;
    }

    // Source only a changed occupancy at its original timestep, retaining both
    // its released and added vertex. Common occupancy is not a change source.
    // All three paths have constant occupancy after this finite horizon, also
    // for generic test records with different old/new goals.
    template<class Path, class Location>
    static bool delta1(const Path& path, const std::vector<int>& before,
                       const std::vector<int>& after, Location location)
    {
        if (path.empty() || before.empty() || after.empty()) return false;
        const std::size_t horizon = std::max(path.size(), std::max(before.size(), after.size()));
        for (std::size_t u = 0; u <= horizon; ++u)
        {
            const int old_vertex = before[std::min(u, before.size() - 1)];
            const int new_vertex = after[std::min(u, after.size() - 1)];
            if (old_vertex == new_vertex) continue;
            const auto matches = [&](std::size_t t) {
                const int vertex = location(path[std::min(t, path.size() - 1)]);
                return vertex == old_vertex || vertex == new_vertex;
            };
            if (matches(u) || matches(u + 1) || (u > 0 && matches(u - 1))) return true;
        }
        return false;
    }

    // Only actual changed IDs source the expansion; added IDs never propagate.
    // Endpoint mode does not call get_path and does not inspect path records.
    template<class GetPath, class Location, class ChangedSet = std::unordered_set<int>>
    Mask mask(const std::vector<int>& candidates, const ChangedSet& changed,
              Mode mode, GetPath get_path, Location location) const
    {
        Mask result;
        if (changed.empty()) return result;
        for (int id : candidates)
        {
            bool affected = changed.count(id) > 0;
            if (affected) ++result.changed_candidates;
            else if (mode != Mode::Endpoint)
            {
                const auto& path = get_path(id);
                for (const auto& change : changes_)
                    if (changed.count(change.id) &&
                        (mode == Mode::Temporal1
                            ? temporal1(path, change.before, location) || temporal1(path, change.after, location)
                            : delta1(path, change.before, change.after, location)))
                    {
                        affected = true;
                        break;
                    }
            }
            if (affected) result.affected.push_back(id);
        }
        const std::uint64_t count = candidates.size(), affected = result.affected.size();
        result.masked_cells = 2 * count * affected - affected * affected;
        return result;
    }

    std::size_t pendingRecords() const { return changes_.size(); }
    void clear() { changes_.clear(); }

private:
    std::vector<Change> changes_;
};
