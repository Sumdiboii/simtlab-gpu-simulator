#pragma once

#include <simtlab/memory/global_memory.hpp>
#include <simtlab/memory/shared_memory.hpp>
#include <simtlab/isa/block_synchronization.hpp>
#include <simtlab/isa/parser.hpp>
#include <simtlab/isa/launch_geometry.hpp>
#include <simtlab/isa/warp.hpp>
#include <simtlab/performance_stats.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace simtlab
{

class ExecutionState
{
    enum class DivergentPath
    {
        Taken,
        Deferred
    };

    struct DivergentRegion
    {
        std::size_t deferred_pc;
        std::size_t reconvergence_pc;
        std::uint32_t deferred_mask;
        std::uint32_t completed_taken_mask = 0;
        DivergentPath current_path = DivergentPath::Taken;
    };

public:
    // Copies snapshot execution state but do not duplicate block synchronization membership.
    // Move construction transfers state and empties the source; assignment is disabled.
    explicit ExecutionState(Program program)
        : program_(std::move(program))
    {
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    // Bind this single-warp state to one warp in a validated launch. This adds
    // launch SREG values and initializes inactive tail lanes; it does not create
    // or schedule the other warps or blocks.
    ExecutionState(Program program, const LaunchGeometry& geometry,
                   std::uint64_t blockId, std::uint64_t warpId,
                   PerformanceStats* performanceStats = nullptr)
        : ExecutionState(std::move(program), WarpLaunchContext(geometry, blockId, warpId),
                         nullptr, nullptr, nullptr, performanceStats)
    {
    }

    // The launch context is copied by value. Memory, synchronization, and
    // performance-statistics pointers are borrowed and must outlive this state.
    ExecutionState(Program program, WarpLaunchContext launch,
                   GlobalMemory* globalMemory = nullptr,
                   SharedMemory* sharedMemory = nullptr,
                   BlockSynchronization* blockSynchronization = nullptr,
                   PerformanceStats* performanceStats = nullptr)
        : program_(std::move(program)), global_memory_(globalMemory),
          shared_memory_(sharedMemory), block_synchronization_(blockSynchronization),
          performance_stats_(performanceStats), launch_(std::move(launch))
    {
        if (launch_->warpId() > std::numeric_limits<std::size_t>::max())
            throw std::out_of_range("warp ID cannot be represented by block synchronization");
        block_warp_id_ = static_cast<std::size_t>(launch_->warpId());
        if (block_synchronization_ != nullptr)
        {
            if (launch_->warpsPerBlock() > std::numeric_limits<std::size_t>::max()
                || block_synchronization_->warpCount()
                    != static_cast<std::size_t>(launch_->warpsPerBlock()))
                throw std::invalid_argument(
                    "launch warp count does not match block synchronization participant count");
            if (launch_->blockId() > std::numeric_limits<std::uint32_t>::max()
                || block_synchronization_->blockId()
                    != static_cast<std::uint32_t>(launch_->blockId()))
                throw std::invalid_argument(
                    "launch block ID does not match block synchronization ID");
            block_synchronization_->registerWarp(
                block_warp_id_, program_.instructions.empty());
        }
        warp_.active_mask_ = program_.instructions.empty() ? 0 : launch_->initialActiveMask();
    }

    // The caller-owned memory must outlive this execution state.
    ExecutionState(Program program, GlobalMemory& globalMemory)
        : program_(std::move(program)), global_memory_(&globalMemory)
    {
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    // The caller-owned shared memory must outlive this execution state.
    ExecutionState(Program program, SharedMemory& sharedMemory)
        : program_(std::move(program)), shared_memory_(&sharedMemory)
    {
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    ExecutionState(Program program, GlobalMemory& globalMemory, SharedMemory& sharedMemory)
        : program_(std::move(program)), global_memory_(&globalMemory),
          shared_memory_(&sharedMemory)
    {
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    ExecutionState(Program program, BlockSynchronization& blockSynchronization,
                   std::size_t warpId)
        : program_(std::move(program)), block_synchronization_(&blockSynchronization),
          block_warp_id_(warpId)
    {
        block_synchronization_->registerWarp(block_warp_id_, program_.instructions.empty());
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    ExecutionState(Program program, GlobalMemory& globalMemory,
                   BlockSynchronization& blockSynchronization, std::size_t warpId)
        : program_(std::move(program)), global_memory_(&globalMemory),
          block_synchronization_(&blockSynchronization), block_warp_id_(warpId)
    {
        block_synchronization_->registerWarp(block_warp_id_, program_.instructions.empty());
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    ExecutionState(Program program, SharedMemory& sharedMemory,
                   BlockSynchronization& blockSynchronization, std::size_t warpId)
        : program_(std::move(program)), shared_memory_(&sharedMemory),
          block_synchronization_(&blockSynchronization), block_warp_id_(warpId)
    {
        block_synchronization_->registerWarp(block_warp_id_, program_.instructions.empty());
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    ExecutionState(Program program, GlobalMemory& globalMemory, SharedMemory& sharedMemory,
                   BlockSynchronization& blockSynchronization, std::size_t warpId)
        : program_(std::move(program)), global_memory_(&globalMemory),
          shared_memory_(&sharedMemory), block_synchronization_(&blockSynchronization),
          block_warp_id_(warpId)
    {
        block_synchronization_->registerWarp(block_warp_id_, program_.instructions.empty());
        if (program_.instructions.empty()) warp_.active_mask_ = 0;
    }

    ExecutionState(const ExecutionState& other)
        : program_(other.program_), pc_(other.pc()), warp_(other.warp_),
          global_memory_(other.global_memory_), shared_memory_(other.shared_memory_),
          performance_stats_(other.performance_stats_),
          divergent_region_(other.divergent_region_), launch_(other.launch_)
    {
    }
    ExecutionState& operator=(const ExecutionState&) = delete;

    ExecutionState(ExecutionState&& other) noexcept
        : program_(std::move(other.program_)), pc_(other.pc_), warp_(std::move(other.warp_)),
          global_memory_(other.global_memory_), shared_memory_(other.shared_memory_),
          block_synchronization_(other.block_synchronization_),
          performance_stats_(other.performance_stats_),
          block_warp_id_(other.block_warp_id_),
          divergent_region_(std::move(other.divergent_region_)),
          launch_(std::move(other.launch_))
    {
        other.resetMovedFrom();
    }

    ExecutionState& operator=(ExecutionState&&) = delete;

    const Program& program() const noexcept { return program_; }
    std::size_t pc() const noexcept
    {
        return pc_ + (block_synchronization_ != nullptr
                      && block_synchronization_->releasePending(block_warp_id_) ? 1 : 0);
    }
    std::array<LaneState, WARP_SIZE>& lanes() noexcept { return warp_.lanes; }
    const std::array<LaneState, WARP_SIZE>& lanes() const noexcept { return warp_.lanes; }
    std::uint32_t activeMask() const noexcept { return warp_.active_mask_; }
    bool terminated() const noexcept
    {
        if (warp_.active_mask_ != 0) return false;
        return !divergent_region_
            || (divergent_region_->deferred_mask == 0
                && divergent_region_->completed_taken_mask == 0);
    }
    bool barrierBlocked() const noexcept
    {
        return block_synchronization_ != nullptr
            && block_synchronization_->isWaiting(block_warp_id_);
    }

    const Instruction& currentInstruction() const;

    // Advance only the PC; callers handle instruction semantics separately.
    void advanceProgramCounter();

    void step();

private:
    void resetMovedFrom() noexcept
    {
        program_ = Program{};
        pc_ = 0;
        warp_ = Warp{};
        warp_.active_mask_ = 0;
        global_memory_ = nullptr;
        shared_memory_ = nullptr;
        block_synchronization_ = nullptr;
        performance_stats_ = nullptr;
        block_warp_id_ = 0;
        divergent_region_.reset();
        launch_.reset();
    }

    Program program_;
    std::size_t pc_ = 0;
    Warp warp_{};
    GlobalMemory* global_memory_ = nullptr;
    SharedMemory* shared_memory_ = nullptr;
    BlockSynchronization* block_synchronization_ = nullptr;
    PerformanceStats* performance_stats_ = nullptr;
    std::size_t block_warp_id_ = 0;
    std::optional<DivergentRegion> divergent_region_;
    std::optional<WarpLaunchContext> launch_;
    void executeInstruction(const Instruction& instruction);
    void advanceProgramCounterUnchecked();
};

} // namespace simtlab
