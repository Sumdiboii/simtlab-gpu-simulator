#include <simtlab/isa/warp_readiness_tracker.hpp>

#include <iostream>
#include <stdexcept>

namespace
{

using simtlab::WarpReadinessTracker;
using simtlab::WarpState;

bool check(bool condition, const char* message)
{
    if (!condition)
        std::cerr << message << '\n';
    return condition;
}

bool invariant(const WarpReadinessTracker& tracker)
{
    return tracker.readyWarpCount() + tracker.stalledWarpCount()
        == tracker.residentWarpCount();
}

bool constructionStartsReady()
{
    WarpReadinessTracker tracker(4);
    return check(tracker.residentWarpCount() == 4,
                 "resident warp count was not retained")
        && check(tracker.readyWarpCount() == 4,
                 "warps did not start ready")
        && check(tracker.stalledWarpCount() == 0,
                 "initial stalled count was not zero")
        && check(tracker.isReady(0), "warp zero did not start ready")
        && check(tracker.state(3) == WarpState::Ready,
                 "last warp did not start ready")
        && check(invariant(tracker), "initial state violated the invariant");
}

bool transitionsAndRepeatedAssignments()
{
    WarpReadinessTracker tracker(3);
    tracker.markStalled(1);
    const bool after_stall = tracker.readyWarpCount() == 2
        && tracker.stalledWarpCount() == 1
        && tracker.state(1) == WarpState::Stalled;

    tracker.markStalled(1);
    const bool after_repeated_stall = tracker.readyWarpCount() == 2
        && tracker.stalledWarpCount() == 1;

    tracker.markReady(1);
    const bool after_ready = tracker.readyWarpCount() == 3
        && tracker.stalledWarpCount() == 0
        && tracker.isReady(1);

    tracker.markReady(1);
    return check(after_stall, "stall transition counts were incorrect")
        && check(after_repeated_stall,
                 "repeated stalled assignment corrupted counts")
        && check(after_ready, "ready transition counts were incorrect")
        && check(tracker.readyWarpCount() == 3
                     && tracker.stalledWarpCount() == 0,
                 "repeated ready assignment corrupted counts")
        && check(invariant(tracker), "transition violated the invariant");
}

bool multipleTransitionsPreserveInvariant()
{
    WarpReadinessTracker tracker(5);
    tracker.markStalled(0);
    tracker.markStalled(2);
    tracker.markStalled(4);
    const bool stalled = tracker.readyWarpCount() == 2
        && tracker.stalledWarpCount() == 3;

    tracker.markReady(2);
    tracker.markStalled(1);
    const bool mixed = tracker.readyWarpCount() == 2
        && tracker.stalledWarpCount() == 3;

    return check(stalled, "multiple stall transitions were incorrect")
        && check(mixed, "mixed transitions were incorrect")
        && check(invariant(tracker), "multiple transitions violated invariant");
}

bool rejectsInvalidInputs()
{
    bool zero_rejected = false;
    try
    {
        WarpReadinessTracker tracker(0);
        (void)tracker;
    }
    catch (const std::invalid_argument&)
    {
        zero_rejected = true;
    }

    WarpReadinessTracker tracker(2);
    bool query_rejected = false;
    bool ready_rejected = false;
    bool stalled_rejected = false;
    try
    {
        (void)tracker.state(2);
    }
    catch (const std::out_of_range&)
    {
        query_rejected = true;
    }
    try
    {
        tracker.markReady(2);
    }
    catch (const std::out_of_range&)
    {
        ready_rejected = true;
    }
    try
    {
        tracker.markStalled(2);
    }
    catch (const std::out_of_range&)
    {
        stalled_rejected = true;
    }

    return check(zero_rejected, "zero resident warps were accepted")
        && check(query_rejected, "out-of-range state query was accepted")
        && check(ready_rejected, "out-of-range ready update was accepted")
        && check(stalled_rejected,
                 "out-of-range stalled update was accepted")
        && check(invariant(tracker), "invalid inputs changed tracker state");
}

} // namespace

int main()
{
    return constructionStartsReady()
            && transitionsAndRepeatedAssignments()
            && multipleTransitionsPreserveInvariant()
            && rejectsInvalidInputs()
        ? 0
        : 1;
}
