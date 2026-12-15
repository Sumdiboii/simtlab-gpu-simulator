#include <simtlab/isa/sm_block_resource_usage.hpp>

#include <cstdint>
#include <limits>
#include <stdexcept>

using namespace simtlab;

int main()
{
    const SmBlockResourceUsage basic(64, 8, 1024);
    if (basic.threadsPerBlock() != 64
        || basic.warpsRequired() != 2
        || basic.registersPerThread() != 8
        || basic.registerDemand() != 512
        || basic.sharedMemoryBytes() != 1024)
        return 1;

    const SmBlockResourceUsage partial(WARP_SIZE + 1, 3, 0);
    if (partial.threadsPerBlock() != WARP_SIZE + 1
        || partial.warpsRequired() != 2
        || partial.registerDemand() != 3 * (WARP_SIZE + 1)
        || partial.sharedMemoryBytes() != 0)
        return 2;

    const SmBlockResourceUsage zeroRegisters(1, 0, 0);
    if (zeroRegisters.registersPerThread() != 0
        || zeroRegisters.registerDemand() != 0
        || zeroRegisters.sharedMemoryBytes() != 0)
        return 3;

    try
    {
        SmBlockResourceUsage invalid(0, 1, 0);
        (void)invalid;
        return 4;
    }
    catch (const std::invalid_argument&)
    {
    }

    try
    {
        SmBlockResourceUsage overflow(
            2, std::numeric_limits<std::uint64_t>::max(), 0);
        (void)overflow;
        return 5;
    }
    catch (const std::overflow_error&)
    {
    }

    return 0;
}
