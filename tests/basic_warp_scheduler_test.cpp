#include <simtlab/isa/basic_warp_scheduler.hpp>
#include <simtlab/isa/warp_readiness_tracker.hpp>

#include <array>
#include <iostream>
#include <stdexcept>

namespace
{

using simtlab::BasicWarpScheduler;

bool check(bool condition, const char* message)
{
    if (!condition)
        std::cerr << message << '\n';
    return condition;
}

bool constructionAndFirstSelection()
{
    BasicWarpScheduler scheduler(4);
    const std::array ready{true, false, true, true};
    const auto selected = scheduler.select(ready);

    return check(scheduler.residentWarpCount() == 4,
                 "resident warp count was not retained")
        && check(selected.has_value() && *selected == 0,
                 "first selection did not start at warp zero");
}

bool roundRobinProgressionAndWraparound()
{
    BasicWarpScheduler scheduler(4);
    const std::array ready{true, false, true, true};
    const auto first = scheduler.select(ready);
    const auto second = scheduler.select(ready);
    const auto third = scheduler.select(ready);
    const auto fourth = scheduler.select(ready);

    return check(first.has_value() && *first == 0, "wrong first warp")
        && check(second.has_value() && *second == 2, "wrong second warp")
        && check(third.has_value() && *third == 3, "wrong third warp")
        && check(fourth.has_value() && *fourth == 0,
                 "round-robin wraparound failed");
}

bool skipsUnreadyAndRepeatsReadyWarp()
{
    BasicWarpScheduler scheduler(4);
    const std::array only_third{false, false, true, false};
    const auto first = scheduler.select(only_third);
    const auto second = scheduler.select(only_third);

    return check(first.has_value() && *first == 2, "unready warps were not skipped")
        && check(second.has_value() && *second == 2,
                 "single ready warp was not selected repeatedly");
}

bool noSelectionLeavesCursorUnchanged()
{
    BasicWarpScheduler scheduler(4);
    const std::array none_ready{false, false, false, false};
    const std::array first_ready{false, true, false, false};

    const auto none = scheduler.select(none_ready);
    const auto selected = scheduler.select(first_ready);

    return check(!none.has_value(), "selected an unready warp")
        && check(selected.has_value() && *selected == 1,
                 "no-selection changed the round-robin cursor");
}

bool rejectsInvalidConstructionAndReadiness()
{
    bool zero_rejected = false;
    try
    {
        BasicWarpScheduler scheduler(0);
        (void)scheduler;
    }
    catch (const std::invalid_argument&)
    {
        zero_rejected = true;
    }

    BasicWarpScheduler scheduler(3);
    const std::array wrong_size{true, false};
    bool size_rejected = false;
    try
    {
        (void)scheduler.select(wrong_size);
    }
    catch (const std::invalid_argument&)
    {
        size_rejected = true;
    }

    return check(zero_rejected, "zero resident warps were accepted")
        && check(size_rejected, "readiness size mismatch was accepted");
}

bool selectedIdsRemainInRange()
{
    BasicWarpScheduler scheduler(5);
    const std::array all_ready{true, true, true, true, true};

    for (int selection = 0; selection < 20; ++selection)
    {
        const auto selected = scheduler.select(all_ready);
        if (!check(selected.has_value() && *selected < 5,
                   "scheduler selected an out-of-range warp"))
            return false;
    }
    return true;
}

bool trackerReadinessControlsSelection()
{
    BasicWarpScheduler scheduler(4);
    simtlab::WarpReadinessTracker readiness(4);
    const auto first = scheduler.select(readiness);

    readiness.markStalled(1);
    readiness.markStalled(2);
    const auto second = scheduler.select(readiness);

    return check(first.has_value() && *first == 0,
                 "tracker did not select the initial ready warp")
        && check(second.has_value() && *second == 3,
                 "stalled tracker warp was not skipped")
        && check(*second < scheduler.residentWarpCount(),
                 "tracker selected an out-of-range warp");
}

bool trackerRoundRobinReflectsChanges()
{
    BasicWarpScheduler scheduler(4);
    simtlab::WarpReadinessTracker readiness(4);
    readiness.markStalled(0);
    readiness.markStalled(2);

    const auto first = scheduler.select(readiness);
    readiness.markReady(2);
    const auto second = scheduler.select(readiness);
    readiness.markStalled(2);
    readiness.markStalled(1);
    readiness.markStalled(3);
    const auto none = scheduler.select(readiness);
    readiness.markReady(2);
    const auto resumed = scheduler.select(readiness);

    return check(first.has_value() && *first == 1,
                 "tracker round-robin first selection was wrong")
        && check(second.has_value() && *second == 2,
                 "readiness change was not reflected")
        && check(!none.has_value(),
                 "scheduler selected while every warp was stalled")
        && check(resumed.has_value() && *resumed == 2,
                 "selection did not resume after readiness changed");
}

bool trackerNoSelectionPreservesCursor()
{
    BasicWarpScheduler scheduler(3);
    simtlab::WarpReadinessTracker readiness(3);
    const auto first = scheduler.select(readiness);
    readiness.markStalled(0);
    readiness.markStalled(1);
    readiness.markStalled(2);
    const auto none = scheduler.select(readiness);
    readiness.markReady(1);
    const auto after_none = scheduler.select(readiness);

    return check(first.has_value() && *first == 0,
                 "cursor setup selection was wrong")
        && check(!none.has_value(), "stalled tracker produced a selection")
        && check(after_none.has_value() && *after_none == 1,
                 "no-selection did not preserve the cursor");
}

bool rejectsMismatchedTracker()
{
    BasicWarpScheduler scheduler(2);
    simtlab::WarpReadinessTracker readiness(3);
    bool rejected = false;
    try
    {
        (void)scheduler.select(readiness);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    return check(rejected, "mismatched readiness tracker was accepted");
}

} // namespace

int main()
{
    return constructionAndFirstSelection()
            && roundRobinProgressionAndWraparound()
            && skipsUnreadyAndRepeatsReadyWarp()
            && noSelectionLeavesCursorUnchanged()
            && rejectsInvalidConstructionAndReadiness()
            && selectedIdsRemainInRange()
            && trackerReadinessControlsSelection()
            && trackerRoundRobinReflectsChanges()
            && trackerNoSelectionPreservesCursor()
            && rejectsMismatchedTracker()
        ? 0
        : 1;
}
