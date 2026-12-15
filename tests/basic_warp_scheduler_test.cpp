#include <simtlab/isa/basic_warp_scheduler.hpp>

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

} // namespace

int main()
{
    return constructionAndFirstSelection()
            && roundRobinProgressionAndWraparound()
            && skipsUnreadyAndRepeatsReadyWarp()
            && noSelectionLeavesCursorUnchanged()
            && rejectsInvalidConstructionAndReadiness()
            && selectedIdsRemainInRange()
        ? 0
        : 1;
}
