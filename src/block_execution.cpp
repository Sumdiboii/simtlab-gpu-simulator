#include <simtlab/isa/block_execution.hpp>

#include <limits>
#include <stdexcept>

namespace simtlab
{

std::uint32_t BlockExecutionState::checkedBlockId(
    const LaunchGeometry& geometry, std::uint64_t blockId)
{
    (void)geometry.blockCoordinates(blockId);
    if (blockId > std::numeric_limits<std::uint32_t>::max())
        throw std::out_of_range(
            "block ID cannot be represented by block synchronization");
    return static_cast<std::uint32_t>(blockId);
}

std::size_t BlockExecutionState::checkedWarpCount(const LaunchGeometry& geometry)
{
    const auto count = geometry.warpsPerBlock();
    if (count > std::numeric_limits<std::size_t>::max())
        throw std::length_error("block warp count cannot be represented by this host");
    return static_cast<std::size_t>(count);
}

BlockExecutionState::BlockExecutionState(Program program,
                                         const LaunchGeometry& geometry,
                                         std::uint64_t blockId,
                                         std::size_t sharedMemoryCapacity,
                                         GlobalMemory* globalMemory,
                                         PerformanceStats* performanceStats)
    : geometry_(geometry), block_id_(checkedBlockId(geometry_, blockId)),
      warp_count_(checkedWarpCount(geometry_)), global_memory_(globalMemory),
      shared_memory_(sharedMemoryCapacity),
      synchronization_(block_id_, warp_count_)
{
    warps_.reserve(warp_count_);
    for (std::size_t warpId = 0; warpId < warp_count_; ++warpId)
    {
        warps_.emplace_back(
            program,
            WarpLaunchContext(geometry_, block_id_, static_cast<std::uint64_t>(warpId)),
            global_memory_, &shared_memory_, &synchronization_, performanceStats);
    }
}

bool BlockExecutionState::terminated() const noexcept
{
    for (const auto& warp : warps_)
        if (!warp.terminated()) return false;
    return true;
}

bool BlockExecutionState::stepRound()
{
    bool stepped = false;
    for (auto& warp : warps_)
    {
        if (warp.terminated() || warp.barrierBlocked()) continue;
        warp.step();
        stepped = true;
    }
    return stepped;
}

void BlockExecutionState::run()
{
    while (!terminated())
    {
        if (!stepRound())
            throw std::runtime_error(
                "block execution deadlock: no runnable warps remain");
    }
}

} // namespace simtlab
