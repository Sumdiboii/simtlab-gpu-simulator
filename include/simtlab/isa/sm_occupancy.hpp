#pragma once

#include <simtlab/isa/sm_block_resource_usage.hpp>
#include <simtlab/isa/sm_resource_limits.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace simtlab
{

// Simplified whole-block occupancy estimate for identical blocks on one SM.
// This is a deterministic simulator estimate, not a hardware occupancy model.
class SmOccupancy
{
public:
    using Count = std::uint64_t;

    SmOccupancy(const SmResourceLimits& limits,
                const SmBlockResourceUsage& block)
        : resident_blocks_(residentBlockLimit(limits, block)),
          active_blocks_(resident_blocks_),
          active_warps_(checkedMultiply(active_blocks_, block.warpsRequired())),
          occupancy_percent_(active_warps_ == 0
                  ? 0.0
                  : static_cast<double>(active_warps_)
                      / static_cast<double>(limits.maxResidentWarps()) * 100.0)
    {
    }

    Count residentBlocks() const noexcept { return resident_blocks_; }
    Count activeBlocks() const noexcept { return active_blocks_; }
    Count activeWarps() const noexcept { return active_warps_; }
    double occupancyPercent() const noexcept { return occupancy_percent_; }

private:
    static constexpr Count unconstrained = std::numeric_limits<Count>::max();

    static Count residentBlockLimit(const SmResourceLimits& limits,
                                    const SmBlockResourceUsage& block)
    {
        const Count warp_limit = limits.maxResidentWarps()
            / block.warpsRequired();
        const Count thread_limit = limits.maxResidentThreads()
            / block.threadsPerBlock();
        const Count register_limit = block.registerDemand() == 0
            ? unconstrained
            : limits.registerCapacity() / block.registerDemand();
        const Count shared_memory_limit = block.sharedMemoryBytes() == 0
            ? unconstrained
            : limits.sharedMemoryCapacity() / block.sharedMemoryBytes();

        return std::min({static_cast<Count>(limits.maxResidentBlocks()),
                         warp_limit,
                         thread_limit,
                         register_limit,
                         shared_memory_limit});
    }

    static Count checkedMultiply(Count left, Count right)
    {
        if (right != 0 && left > std::numeric_limits<Count>::max() / right)
            throw std::overflow_error("active warp count overflows 64 bits");
        return left * right;
    }

    Count resident_blocks_;
    Count active_blocks_;
    Count active_warps_;
    double occupancy_percent_;
};

} // namespace simtlab
