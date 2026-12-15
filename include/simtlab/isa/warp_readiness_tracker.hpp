#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace simtlab
{

enum class WarpState
{
    Ready,
    Stalled
};

// Caller-directed ready/stalled state for a fixed resident warp range.
class WarpReadinessTracker
{
public:
    using WarpId = std::uint32_t;
    using Count = std::uint32_t;

    explicit WarpReadinessTracker(WarpId residentWarpCount)
        : states_(residentWarpCount, WarpState::Ready),
          ready_count_(residentWarpCount),
          stalled_count_(0)
    {
        if (residentWarpCount == 0)
            throw std::invalid_argument("resident warp count must be positive");
    }

    WarpId residentWarpCount() const noexcept
    {
        return static_cast<WarpId>(states_.size());
    }

    WarpState state(WarpId warpId) const
    {
        return states_.at(validatedIndex(warpId));
    }

    bool isReady(WarpId warpId) const
    {
        return state(warpId) == WarpState::Ready;
    }

    void markReady(WarpId warpId)
    {
        setState(warpId, WarpState::Ready);
    }

    void markStalled(WarpId warpId)
    {
        setState(warpId, WarpState::Stalled);
    }

    Count readyWarpCount() const noexcept { return ready_count_; }
    Count stalledWarpCount() const noexcept { return stalled_count_; }

private:
    std::size_t validatedIndex(WarpId warpId) const
    {
        if (warpId >= states_.size())
            throw std::out_of_range("warp ID is outside the resident range");
        return static_cast<std::size_t>(warpId);
    }

    void setState(WarpId warpId, WarpState newState)
    {
        const std::size_t index = validatedIndex(warpId);
        const WarpState oldState = states_[index];
        if (oldState == newState)
            return;

        states_[index] = newState;
        if (newState == WarpState::Ready)
        {
            ++ready_count_;
            --stalled_count_;
        }
        else
        {
            --ready_count_;
            ++stalled_count_;
        }
    }

    std::vector<WarpState> states_;
    Count ready_count_;
    Count stalled_count_;
};

} // namespace simtlab
