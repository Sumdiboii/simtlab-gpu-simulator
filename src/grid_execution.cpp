#include <simtlab/isa/grid_execution.hpp>

#include <limits>
#include <stdexcept>

namespace simtlab
{

std::size_t GridExecutionState::checkedBlockCount(const LaunchGeometry& geometry)
{
    if (geometry.blockCount() > std::numeric_limits<std::uint32_t>::max())
        throw std::out_of_range(
            "grid block count cannot be represented by block synchronization");
    if (geometry.blockCount() > std::numeric_limits<std::size_t>::max())
        throw std::length_error("grid block count cannot be represented by this host");
    return static_cast<std::size_t>(geometry.blockCount());
}

GridExecutionState::GridExecutionState(Program program, const LaunchGeometry& geometry,
                                       std::size_t sharedMemoryCapacity,
                                       GlobalMemory* globalMemory,
                                       PerformanceStats* performanceStats)
{
    const auto count = checkedBlockCount(geometry);
    blocks_.reserve(count);
    for (std::size_t blockId = 0; blockId < count; ++blockId)
    {
        blocks_.push_back(std::make_unique<BlockExecutionState>(
            program, geometry, static_cast<std::uint64_t>(blockId), sharedMemoryCapacity,
            globalMemory, performanceStats));
    }
}

bool GridExecutionState::terminated() const noexcept
{
    for (const auto& block : blocks_)
        if (!block->terminated()) return false;
    return true;
}

void GridExecutionState::run()
{
    for (auto& block : blocks_) block->run();
}

} // namespace simtlab
