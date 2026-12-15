#include <simtlab/isa/sm_occupancy.hpp>

#include <cmath>
#include <iostream>

namespace
{

using simtlab::SmBlockResourceUsage;
using simtlab::SmOccupancy;
using simtlab::SmResourceLimits;

bool check(bool condition, const char* message)
{
    if (!condition)
        std::cerr << message << '\n';
    return condition;
}

bool approximatelyEqual(double left, double right)
{
    return std::fabs(left - right) < 1e-12;
}

bool limitedByEachResource()
{
    const SmBlockResourceUsage block(128, 1, 1);
    const SmOccupancy by_blocks(
        SmResourceLimits(3, 64, 1024, 100000, 100000), block);
    const SmOccupancy by_warps(
        SmResourceLimits(100, 5, 10000, 100000, 100000),
        SmBlockResourceUsage(64, 1, 1));
    const SmOccupancy by_threads(
        SmResourceLimits(100, 100, 100, 100000, 100000),
        SmBlockResourceUsage(64, 1, 1));
    const SmOccupancy by_registers(
        SmResourceLimits(100, 100, 10000, 100, 100000),
        SmBlockResourceUsage(10, 3, 1));
    const SmOccupancy by_shared_memory(
        SmResourceLimits(100, 100, 10000, 100000, 100),
        SmBlockResourceUsage(10, 1, 30));

    return check(by_blocks.residentBlocks() == 3, "block limit failed")
        && check(by_warps.residentBlocks() == 2, "warp limit failed")
        && check(by_threads.residentBlocks() == 1, "thread limit failed")
        && check(by_registers.residentBlocks() == 3, "register limit failed")
        && check(by_shared_memory.residentBlocks() == 3,
                  "shared-memory limit failed");
}

bool tiedLimitsAndDerivedValues()
{
    const SmOccupancy estimate(
        SmResourceLimits(2, 4, 128, 256, 64),
        SmBlockResourceUsage(64, 2, 32));

    return check(estimate.residentBlocks() == 2, "tied limit failed")
        && check(estimate.activeBlocks() == 2, "active block count failed")
        && check(estimate.activeWarps() == 4, "active warp count failed")
        && check(approximatelyEqual(estimate.occupancyPercent(), 100.0),
                  "occupancy percentage failed");
}

bool zeroDemandDoesNotConstrain()
{
    const SmOccupancy zero_registers(
        SmResourceLimits(10, 8, 1000, 1, 1000),
        SmBlockResourceUsage(64, 0, 100));
    const SmOccupancy zero_shared_memory(
        SmResourceLimits(10, 8, 1000, 1000, 1),
        SmBlockResourceUsage(64, 1, 0));

    return check(zero_registers.residentBlocks() == 4,
                  "zero register demand constrained residency")
        && check(zero_shared_memory.residentBlocks() == 4,
                  "zero shared-memory demand constrained residency");
}

bool exceedingCapacityProducesZero()
{
    const SmOccupancy estimate(
        SmResourceLimits(10, 10, 32, 10, 10),
        SmBlockResourceUsage(64, 1, 1));

    return check(estimate.residentBlocks() == 0,
                  "oversized block was admitted")
        && check(estimate.activeBlocks() == 0, "active blocks were nonzero")
        && check(estimate.activeWarps() == 0, "active warps were nonzero")
        && check(approximatelyEqual(estimate.occupancyPercent(), 0.0),
                  "zero occupancy was not reported");
}

} // namespace

int main()
{
    return limitedByEachResource()
            && tiedLimitsAndDerivedValues()
            && zeroDemandDoesNotConstrain()
            && exceedingCapacityProducesZero()
        ? 0
        : 1;
}
