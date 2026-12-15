#pragma once

#include <simtlab/isa/warp.hpp>

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace simtlab
{

// Resource demand for one block in the simplified SM model. Register demand
// is measured in 32-bit register words; shared-memory demand is measured in
// bytes. Zero registers per thread and zero shared-memory demand are valid.
class SmBlockResourceUsage
{
public:
    using Count = std::uint64_t;

    SmBlockResourceUsage(Count threadsPerBlock,
                         Count registersPerThread,
                         Count sharedMemoryBytes)
        : threads_per_block_(threadsPerBlock),
          warps_required_(threadsPerBlock / WARP_SIZE
              + (threadsPerBlock % WARP_SIZE != 0 ? 1 : 0)),
          registers_per_thread_(registersPerThread),
          register_demand_(checkedRegisterDemand(
              registersPerThread, threadsPerBlock)),
          shared_memory_bytes_(sharedMemoryBytes)
    {
        if (threadsPerBlock == 0)
            throw std::invalid_argument("block thread count must be positive");
    }

    Count threadsPerBlock() const noexcept { return threads_per_block_; }
    Count warpsRequired() const noexcept { return warps_required_; }
    Count registersPerThread() const noexcept { return registers_per_thread_; }
    Count registerDemand() const noexcept { return register_demand_; }
    Count sharedMemoryBytes() const noexcept { return shared_memory_bytes_; }

private:
    static Count checkedRegisterDemand(Count registersPerThread,
                                       Count threadsPerBlock)
    {
        if (threadsPerBlock == 0)
            throw std::invalid_argument("block thread count must be positive");
        if (registersPerThread > std::numeric_limits<Count>::max() / threadsPerBlock)
            throw std::overflow_error("block register demand overflows 64 bits");
        return registersPerThread * threadsPerBlock;
    }

    Count threads_per_block_;
    Count warps_required_;
    Count registers_per_thread_;
    Count register_demand_;
    Count shared_memory_bytes_;
};

} // namespace simtlab
