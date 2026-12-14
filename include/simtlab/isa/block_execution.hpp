#pragma once

#include <simtlab/isa/block_synchronization.hpp>
#include <simtlab/isa/execution_state.hpp>
#include <simtlab/isa/launch_geometry.hpp>
#include <simtlab/memory/global_memory.hpp>
#include <simtlab/memory/shared_memory.hpp>
#include <simtlab/performance_stats.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace simtlab
{

// CPU-hosted execution of all warps in one block, in ascending warp-ID order.
// Global memory is borrowed; shared memory and synchronization are block-owned.
class BlockExecutionState
{
public:
    BlockExecutionState(Program program, const LaunchGeometry& geometry,
                        std::uint64_t blockId, std::size_t sharedMemoryCapacity,
                        GlobalMemory* globalMemory = nullptr,
                        PerformanceStats* performanceStats = nullptr);

    BlockExecutionState(const BlockExecutionState&) = delete;
    BlockExecutionState& operator=(const BlockExecutionState&) = delete;
    BlockExecutionState(BlockExecutionState&&) = delete;
    BlockExecutionState& operator=(BlockExecutionState&&) = delete;

    std::size_t warpCount() const noexcept { return warps_.size(); }
    ExecutionState& warpState(std::size_t warpId) { return warps_.at(warpId); }
    const ExecutionState& warpState(std::size_t warpId) const { return warps_.at(warpId); }
    SharedMemory& sharedMemory() noexcept { return shared_memory_; }
    const SharedMemory& sharedMemory() const noexcept { return shared_memory_; }

    bool terminated() const noexcept;

    // Execute at most one instruction for each runnable warp, in warp-ID order.
    // Returns false when no warp was runnable.
    bool stepRound();

    // Run rounds until all warps terminate; fail if live warps cannot progress.
    void run();

private:
    static std::uint32_t checkedBlockId(const LaunchGeometry& geometry,
                                        std::uint64_t blockId);
    static std::size_t checkedWarpCount(const LaunchGeometry& geometry);

    const LaunchGeometry geometry_;
    const std::uint32_t block_id_;
    const std::size_t warp_count_;
    GlobalMemory* global_memory_;
    SharedMemory shared_memory_;
    BlockSynchronization synchronization_;
    std::vector<ExecutionState> warps_;
};

} // namespace simtlab
