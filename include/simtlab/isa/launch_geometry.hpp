#pragma once

#include <simtlab/isa/warp.hpp>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace simtlab
{

// Coordinate and dimension components are kept to the 32-bit values exposed
// by SREG. Products and linear IDs use 64 bits and are checked.
struct Dim3
{
    std::uint32_t x = 1;
    std::uint32_t y = 1;
    std::uint32_t z = 1;
};

struct Coordinate3
{
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t z = 0;
    friend bool operator==(Coordinate3, Coordinate3) = default;
};

struct WarpLaneIndex
{
    std::uint64_t warp_id;
    std::uint32_t lane_id;
};

// Validated launch dimensions. Coordinates linearize x-fastest, then y, then z.
class LaunchGeometry
{
public:
    LaunchGeometry(Dim3 grid, Dim3 block)
        : grid_(grid), block_(block), block_count_(checkedProduct(grid)),
          thread_count_(checkedProduct(block))
    {
    }

    Dim3 gridDim() const noexcept { return grid_; }
    Dim3 blockDim() const noexcept { return block_; }
    std::uint64_t blockCount() const noexcept { return block_count_; }
    std::uint64_t threadsPerBlock() const noexcept { return thread_count_; }
    std::uint64_t warpsPerBlock() const noexcept
    {
        return thread_count_ / WARP_SIZE + (thread_count_ % WARP_SIZE != 0 ? 1 : 0);
    }

    std::uint64_t blockId(Coordinate3 coordinate) const
    {
        validate(coordinate, grid_, "block");
        return linearize(coordinate, grid_);
    }

    Coordinate3 blockCoordinates(std::uint64_t id) const
    {
        if (id >= block_count_) throw std::out_of_range("linear block ID is outside the grid");
        return delinearize(id, grid_);
    }

    std::uint64_t threadId(Coordinate3 coordinate) const
    {
        validate(coordinate, block_, "thread");
        return linearize(coordinate, block_);
    }

    Coordinate3 threadCoordinates(std::uint64_t id) const
    {
        if (id >= thread_count_)
            throw std::out_of_range("linear thread ID is outside the block");
        return delinearize(id, block_);
    }

    WarpLaneIndex warpLane(std::uint64_t threadId) const
    {
        if (threadId >= thread_count_)
            throw std::out_of_range("linear thread ID is outside the block");
        return {threadId / WARP_SIZE,
                static_cast<std::uint32_t>(threadId % WARP_SIZE)};
    }

    // Initial active mask for one warp in a block; high lanes in the final
    // partial warp are inactive. Warp IDs are block-local.
    std::uint32_t initialActiveMask(std::uint64_t warpId) const
    {
        if (warpId >= warpsPerBlock()) throw std::out_of_range("warp ID is outside the block");
        const std::uint64_t firstThread = warpId * WARP_SIZE;
        const std::uint64_t liveLanes =
            thread_count_ - firstThread < WARP_SIZE ? thread_count_ - firstThread : WARP_SIZE;
        if (liveLanes == WARP_SIZE) return ~std::uint32_t{0};
        return (std::uint32_t{1} << liveLanes) - 1;
    }

private:
    static std::uint64_t checkedProduct(Dim3 dimensions)
    {
        if (dimensions.x == 0 || dimensions.y == 0 || dimensions.z == 0)
            throw std::invalid_argument("launch dimensions must be positive");
        constexpr auto max = UINT64_MAX;
        std::uint64_t product = dimensions.x;
        if (product > max / dimensions.y)
            throw std::overflow_error("launch dimension product overflows 64 bits");
        product *= dimensions.y;
        if (product > max / dimensions.z)
            throw std::overflow_error("launch dimension product overflows 64 bits");
        return product * dimensions.z;
    }

    static void validate(Coordinate3 coordinate, Dim3 dimensions, const char* kind)
    {
        if (coordinate.x >= dimensions.x || coordinate.y >= dimensions.y
            || coordinate.z >= dimensions.z)
            throw std::out_of_range(std::string(kind) + " coordinate is outside its dimensions");
    }

    static std::uint64_t linearize(Coordinate3 coordinate, Dim3 dimensions) noexcept
    {
        return (static_cast<std::uint64_t>(coordinate.z) * dimensions.y + coordinate.y)
                * dimensions.x
            + coordinate.x;
    }

    static Coordinate3 delinearize(std::uint64_t id, Dim3 dimensions) noexcept
    {
        Coordinate3 result;
        result.x = static_cast<std::uint32_t>(id % dimensions.x);
        id /= dimensions.x;
        result.y = static_cast<std::uint32_t>(id % dimensions.y);
        result.z = static_cast<std::uint32_t>(id / dimensions.y);
        return result;
    }

    Dim3 grid_;
    Dim3 block_;
    std::uint64_t block_count_;
    std::uint64_t thread_count_;
};

// Immutable metadata for one warp. It owns no memory or synchronization
// objects and can be copied into an ExecutionState independently of bindings.
class WarpLaunchContext
{
public:
    WarpLaunchContext(const LaunchGeometry& geometry, std::uint64_t blockId,
                      std::uint64_t warpId)
        : grid_(geometry.gridDim()), block_(geometry.blockDim()),
          block_id_(blockId), block_coordinate_(geometry.blockCoordinates(blockId)),
          warp_id_(warpId), warp_count_(geometry.warpsPerBlock()),
          active_mask_(geometry.initialActiveMask(warpId))
    {
    }

    Dim3 gridDim() const noexcept { return grid_; }
    Dim3 blockDim() const noexcept { return block_; }
    std::uint64_t blockId() const noexcept { return block_id_; }
    Coordinate3 blockCoordinates() const noexcept { return block_coordinate_; }
    std::uint64_t warpId() const noexcept { return warp_id_; }
    std::uint64_t warpsPerBlock() const noexcept { return warp_count_; }
    std::uint32_t initialActiveMask() const noexcept { return active_mask_; }

private:
    const Dim3 grid_;
    const Dim3 block_;
    const std::uint64_t block_id_;
    const Coordinate3 block_coordinate_;
    const std::uint64_t warp_id_;
    const std::uint64_t warp_count_;
    const std::uint32_t active_mask_;
};

} // namespace simtlab
