#pragma once

#include <cstdint>
#include <stdexcept>
#include <unordered_set>

// Accumulates path-change events until CounterfactualMemory::prepare consumes
// them.  Anchors are intersected with each event before they are unioned; this
// deliberately differs from intersecting unions, which can create a false
// match between one event's changed ID and another event's decision endpoint.
class DecisionAnchorTracker
{
public:
    struct Stats
    {
        std::uint64_t decision_events = 0;
        std::uint64_t zero_id_events = 0;
        std::uint64_t one_id_events = 0;
        std::uint64_t two_id_events = 0;
        std::uint64_t changed_ids = 0;
        std::uint64_t anchor_ids = 0;
        std::uint64_t bystander_ids = 0;
        std::uint64_t strict_subset_events = 0;
    };

    void record(const std::unordered_set<int>& changed, bool valid_decision,
                int intent = -1, int executed = -1)
    {
        for (int id : changed)
            if (id < 0) throw std::invalid_argument("Changed IDs must be non-negative");
        if (!changed.empty() && valid_decision && (intent < 0 || executed < 0))
            throw std::invalid_argument("Valid decision endpoints must be non-negative");

        // Validate the complete event before touching pending state or counters.
        // Invalid API input therefore has the strong exception guarantee.
        pending_changed_.insert(changed.begin(), changed.end());
        if (changed.empty() || !valid_decision) return;

        ++stats_.decision_events;
        stats_.changed_ids += changed.size();
        std::uint64_t anchors = 0;
        if (changed.count(intent))
        {
            pending_anchors_.insert(intent);
            ++anchors;
        }
        if (executed != intent && changed.count(executed))
        {
            pending_anchors_.insert(executed);
            ++anchors;
        }
        stats_.anchor_ids += anchors;
        stats_.bystander_ids += changed.size() - anchors;
        if (anchors == 0) ++stats_.zero_id_events;
        else if (anchors == 1) ++stats_.one_id_events;
        else ++stats_.two_id_events;
        if (anchors > 0 && anchors < changed.size()) ++stats_.strict_subset_events;
    }

    const std::unordered_set<int>& pendingChanged() const { return pending_changed_; }
    const std::unordered_set<int>& pendingAnchors() const { return pending_anchors_; }
    const Stats& stats() const { return stats_; }

    void clearPending()
    {
        pending_changed_.clear();
        pending_anchors_.clear();
    }

private:
    std::unordered_set<int> pending_changed_;
    std::unordered_set<int> pending_anchors_;
    Stats stats_;
};
