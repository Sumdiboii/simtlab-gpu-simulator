#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace simtlab
{

class ExecutionState;

class BlockSynchronization
{
public:
    // Bind every warp ID before stepping; this block-scoped object must outlive them.
    BlockSynchronization(std::uint32_t blockId, std::size_t warpCount);
    BlockSynchronization(const BlockSynchronization&) = delete;
    BlockSynchronization& operator=(const BlockSynchronization&) = delete;
    BlockSynchronization(BlockSynchronization&&) = delete;
    BlockSynchronization& operator=(BlockSynchronization&&) = delete;

    std::uint32_t blockId() const noexcept { return block_id_; }
    std::size_t warpCount() const noexcept { return participants_.size(); }

private:
    friend class ExecutionState;

    struct Participant
    {
        bool registered = false;
        bool retired = false;
        bool required = false;
        bool waiting = false;
        bool release_pending = false;
        std::uint64_t next_encounter = 0;
        std::uint64_t waiting_encounter = 0;
        std::uint32_t waiting_barrier_id = 0;
    };

    void validateWarp(std::size_t warpId) const;
    void registerWarp(std::size_t warpId, bool initiallyRetired);
    bool arrive(std::size_t warpId, std::uint32_t barrierId);
    bool resolveBarrier(std::size_t diagnosticWarpId);
    bool consumeRelease(std::size_t warpId) noexcept;
    bool releasePending(std::size_t warpId) const noexcept;
    bool isWaiting(std::size_t warpId) const noexcept;
    void retire(std::size_t warpId);
    [[noreturn]] void rejectPartialParticipation(
        std::size_t warpId, std::uint32_t barrierId) const;
    std::string barrierDiagnostic(const char* reason, std::size_t warpId,
                                  std::uint32_t barrierId) const;

    std::uint32_t block_id_;
    std::vector<Participant> participants_;
    std::optional<std::uint32_t> active_barrier_id_;
    std::uint64_t encounter_ = 0;
};

} // namespace simtlab
