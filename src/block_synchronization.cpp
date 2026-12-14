#include <simtlab/isa/block_synchronization.hpp>

#include <limits>
#include <sstream>
#include <stdexcept>

namespace simtlab
{

BlockSynchronization::BlockSynchronization(std::uint32_t blockId, std::size_t warpCount)
    : block_id_(blockId), participants_(warpCount)
{
    if (warpCount == 0)
        throw std::invalid_argument("block synchronization requires at least one warp");
}

void BlockSynchronization::validateWarp(std::size_t warpId) const
{
    if (warpId >= participants_.size())
        throw std::out_of_range("warp ID is outside the block synchronization participant set");
}

void BlockSynchronization::registerWarp(std::size_t warpId, bool initiallyRetired)
{
    validateWarp(warpId);
    auto& participant = participants_[warpId];
    if (participant.registered)
        throw std::invalid_argument("warp ID is already bound to block synchronization");
    if (initiallyRetired && active_barrier_id_)
        throw std::runtime_error(barrierDiagnostic(
            "barrier deadlock: required warp has no live lanes", warpId,
            *active_barrier_id_));
    participant.registered = true;
    participant.retired = initiallyRetired;
}

std::string BlockSynchronization::barrierDiagnostic(
    const char* reason, std::size_t warpId, std::uint32_t barrierId) const
{
    std::ostringstream message;
    message << reason << " in block " << block_id_ << " at barrier " << barrierId
            << " encounter " << encounter_ << "; warp " << warpId;
    if (active_barrier_id_)
        message << "; expected barrier " << *active_barrier_id_;

    bool hasWaitingWarp = false;
    message << "; waiting warps:";
    for (std::size_t index = 0; index < participants_.size(); ++index)
    {
        if (!participants_[index].waiting) continue;
        message << (hasWaitingWarp ? "," : " ") << index;
        hasWaitingWarp = true;
    }
    if (!hasWaitingWarp) message << " none";
    bool hasMissingWarp = false;
    message << "; missing/conflicting warps:";
    const auto expectedBarrierId = active_barrier_id_.value_or(barrierId);
    for (std::size_t index = 0; index < participants_.size(); ++index)
    {
        const auto& member = participants_[index];
        const bool conflictingWait = member.waiting
            && (member.waiting_barrier_id != expectedBarrierId
                || member.waiting_encounter != encounter_);
        const bool missingRequired = member.required && !member.waiting;
        if (member.registered && !conflictingWait && !missingRequired) continue;
        message << (hasMissingWarp ? "," : " ") << index;
        hasMissingWarp = true;
    }
    if (!hasMissingWarp) message << " none";
    return message.str();
}

bool BlockSynchronization::arrive(std::size_t warpId, std::uint32_t barrierId)
{
    validateWarp(warpId);
    auto& participant = participants_[warpId];
    if (participant.retired)
        throw std::runtime_error(barrierDiagnostic(
            "retired warp cannot participate in barrier", warpId, barrierId));
    if (!participant.registered)
        throw std::runtime_error("warp is not registered with block synchronization");
    for (const auto& member : participants_)
        if (!member.registered)
            throw std::runtime_error(barrierDiagnostic(
                "incomplete block warp registration", warpId, barrierId));
    if (participant.release_pending)
        throw std::logic_error("released barrier must be consumed before the next arrival");
    if (participant.waiting)
        return false;
    if (active_barrier_id_
        && (barrierId != *active_barrier_id_
            || participant.next_encounter != encounter_))
        throw std::runtime_error(barrierDiagnostic(
            "inconsistent barrier participation", warpId, barrierId));
    if (!active_barrier_id_ && participant.next_encounter != encounter_)
        throw std::runtime_error(barrierDiagnostic(
            "inconsistent barrier encounter", warpId, barrierId));

    if (!active_barrier_id_)
    {
        active_barrier_id_ = barrierId;
        for (auto& member : participants_)
            member.required = member.registered && !member.retired;
    }

    participant.waiting = true;
    participant.waiting_barrier_id = barrierId;
    participant.waiting_encounter = participant.next_encounter;
    return resolveBarrier(warpId);
}

bool BlockSynchronization::resolveBarrier(std::size_t diagnosticWarpId)
{
    std::size_t runnableCount = 0;
    std::size_t retiredCount = 0;
    bool inconsistentEncounter = false;
    for (const auto& member : participants_)
    {
        if (!member.required) continue;
        if (member.retired)
        {
            ++retiredCount;
            continue;
        }
        if (!member.waiting)
        {
            ++runnableCount;
            continue;
        }
        if (member.waiting_barrier_id != *active_barrier_id_
            || member.waiting_encounter != encounter_)
            inconsistentEncounter = true;
    }

    if (runnableCount != 0) return false;
    const auto diagnosticBarrierId = participants_[diagnosticWarpId].waiting
        ? participants_[diagnosticWarpId].waiting_barrier_id : *active_barrier_id_;
    if (retiredCount != 0)
        throw std::runtime_error(barrierDiagnostic(
            "barrier deadlock: required warp exited before arrival", diagnosticWarpId,
            diagnosticBarrierId));
    if (inconsistentEncounter)
        throw std::runtime_error(barrierDiagnostic(
            "barrier deadlock: inconsistent barrier participation", diagnosticWarpId,
            diagnosticBarrierId));
    if (encounter_ == std::numeric_limits<std::uint64_t>::max())
        throw std::overflow_error("block barrier encounter counter exhausted");

    for (auto& member : participants_)
    {
        if (!member.required) continue;
        member.required = false;
        member.waiting = false;
        member.release_pending = true;
    }
    active_barrier_id_.reset();
    ++encounter_;
    return true;
}

bool BlockSynchronization::consumeRelease(std::size_t warpId) noexcept
{
    if (warpId >= participants_.size()) return false;
    auto& participant = participants_[warpId];
    if (!participant.release_pending) return false;
    participant.release_pending = false;
    ++participant.next_encounter;
    return true;
}

bool BlockSynchronization::releasePending(std::size_t warpId) const noexcept
{
    return warpId < participants_.size()
        && participants_[warpId].release_pending;
}

bool BlockSynchronization::isWaiting(std::size_t warpId) const noexcept
{
    return warpId < participants_.size() && participants_[warpId].waiting;
}

void BlockSynchronization::retire(std::size_t warpId)
{
    validateWarp(warpId);
    auto& participant = participants_[warpId];
    if (participant.retired)
        throw std::runtime_error("warp is already retired from block synchronization");
    if (!participant.registered)
        throw std::runtime_error("warp is not registered with block synchronization");
    if (participant.waiting || participant.release_pending)
        throw std::logic_error("barrier participant cannot retire before resuming");
    if (active_barrier_id_ && participant.required)
        throw std::runtime_error(barrierDiagnostic(
            "barrier deadlock: required warp exited before arrival", warpId,
            *active_barrier_id_));
    participant.retired = true;
}

void BlockSynchronization::rejectPartialParticipation(
    std::size_t warpId, std::uint32_t barrierId) const
{
    validateWarp(warpId);
    const char* reason = active_barrier_id_
        ? "inconsistent barrier participation: warp has partially retired lanes"
        : "invalid barrier participation: warp has partially retired lanes";
    throw std::runtime_error(barrierDiagnostic(reason, warpId, barrierId));
}

} // namespace simtlab
