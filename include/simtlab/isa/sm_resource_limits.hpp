#pragma once

#include <cstdint>
#include <stdexcept>

namespace simtlab
{

// Resource limits for one simplified SM. registerCapacity counts 32-bit
// register words. These defaults are illustrative simulator values, not
// hardware specifications.
class SmResourceLimits
{
public:
    using Count = std::uint32_t;
    using Capacity = std::uint64_t;

    static constexpr Count defaultMaxResidentBlocks = 8;
    static constexpr Count defaultMaxResidentWarps = 16;
    static constexpr Count defaultMaxResidentThreads = 512;
    static constexpr Capacity defaultRegisterCapacity = 32768;
    static constexpr Capacity defaultSharedMemoryCapacity = 16384;

    explicit SmResourceLimits(
        Count maxResidentBlocks = defaultMaxResidentBlocks,
        Count maxResidentWarps = defaultMaxResidentWarps,
        Count maxResidentThreads = defaultMaxResidentThreads,
        Capacity registerCapacity = defaultRegisterCapacity,
        Capacity sharedMemoryCapacity = defaultSharedMemoryCapacity)
        : max_resident_blocks_(maxResidentBlocks),
          max_resident_warps_(maxResidentWarps),
          max_resident_threads_(maxResidentThreads),
          register_capacity_(registerCapacity),
          shared_memory_capacity_(sharedMemoryCapacity)
    {
        if (maxResidentBlocks == 0
            || maxResidentWarps == 0
            || maxResidentThreads == 0
            || registerCapacity == 0
            || sharedMemoryCapacity == 0)
            throw std::invalid_argument("SM resource limits must be positive");
    }

    Count maxResidentBlocks() const noexcept { return max_resident_blocks_; }
    Count maxResidentWarps() const noexcept { return max_resident_warps_; }
    Count maxResidentThreads() const noexcept { return max_resident_threads_; }
    Capacity registerCapacity() const noexcept { return register_capacity_; }
    Capacity sharedMemoryCapacity() const noexcept { return shared_memory_capacity_; }

private:
    Count max_resident_blocks_;
    Count max_resident_warps_;
    Count max_resident_threads_;
    Capacity register_capacity_;
    Capacity shared_memory_capacity_;
};

} // namespace simtlab
