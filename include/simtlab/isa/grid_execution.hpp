#pragma once

#include <simtlab/isa/block_execution.hpp>
#include <simtlab/performance_stats.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace simtlab
{

// CPU-hosted execution of all blocks in one grid, in ascending linear block-ID
// order. Blocks own their shared memory and synchronization; global memory is
// borrowed from the caller.
class GridExecutionState
{
public:
    GridExecutionState(Program program, const LaunchGeometry& geometry,
                       std::size_t sharedMemoryCapacity,
                       GlobalMemory* globalMemory = nullptr,
                       PerformanceStats* performanceStats = nullptr);

    GridExecutionState(const GridExecutionState&) = delete;
    GridExecutionState& operator=(const GridExecutionState&) = delete;
    GridExecutionState(GridExecutionState&&) = delete;
    GridExecutionState& operator=(GridExecutionState&&) = delete;

    std::size_t blockCount() const noexcept { return blocks_.size(); }
    BlockExecutionState& blockState(std::size_t blockId) { return *blocks_.at(blockId); }
    const BlockExecutionState& blockState(std::size_t blockId) const
    {
        return *blocks_.at(blockId);
    }

    bool terminated() const noexcept;
    void run();

private:
    static std::size_t checkedBlockCount(const LaunchGeometry& geometry);

    std::vector<std::unique_ptr<BlockExecutionState>> blocks_;
};

} // namespace simtlab
