#include <simtlab/isa/sm_resource_limits.hpp>

#include <stdexcept>

using namespace simtlab;

int main()
{
    const SmResourceLimits defaults;
    if (defaults.maxResidentBlocks() != SmResourceLimits::defaultMaxResidentBlocks
        || defaults.maxResidentWarps() != SmResourceLimits::defaultMaxResidentWarps
        || defaults.maxResidentThreads() != SmResourceLimits::defaultMaxResidentThreads
        || defaults.registerCapacity() != SmResourceLimits::defaultRegisterCapacity
        || defaults.sharedMemoryCapacity() != SmResourceLimits::defaultSharedMemoryCapacity)
        return 1;

    const SmResourceLimits custom(3, 12, 384, 49152, 24576);
    if (custom.maxResidentBlocks() != 3
        || custom.maxResidentWarps() != 12
        || custom.maxResidentThreads() != 384
        || custom.registerCapacity() != 49152
        || custom.sharedMemoryCapacity() != 24576)
        return 2;

    const auto rejectsZero = [](auto&& construct)
    {
        try
        {
            construct();
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    if (!rejectsZero([] { SmResourceLimits(0, 1, 1, 1, 1); })
        || !rejectsZero([] { SmResourceLimits(1, 0, 1, 1, 1); })
        || !rejectsZero([] { SmResourceLimits(1, 1, 0, 1, 1); })
        || !rejectsZero([] { SmResourceLimits(1, 1, 1, 0, 1); })
        || !rejectsZero([] { SmResourceLimits(1, 1, 1, 1, 0); }))
        return 3;

    return 0;
}
