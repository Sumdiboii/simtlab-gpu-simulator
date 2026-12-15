#pragma once

#include <simtlab/isa/warp_readiness_tracker.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>

namespace simtlab
{

// Deterministic round-robin selection over caller-owned warp readiness.
class BasicWarpScheduler
{
public:
    using WarpId = std::uint32_t;

    explicit BasicWarpScheduler(WarpId residentWarpCount)
        : resident_warp_count_(residentWarpCount)
    {
        if (residentWarpCount == 0)
            throw std::invalid_argument("resident warp count must be positive");
    }

    std::optional<WarpId> select(std::span<const bool> ready)
    {
        if (ready.size() != resident_warp_count_)
            throw std::invalid_argument(
                "readiness size must match resident warp count");

        for (WarpId offset = 0; offset < resident_warp_count_; ++offset)
        {
            const std::uint64_t candidate =
                (static_cast<std::uint64_t>(next_warp_) + offset)
                % resident_warp_count_;
            if (ready[static_cast<std::size_t>(candidate)])
            {
                const WarpId selected = static_cast<WarpId>(candidate);
                next_warp_ = static_cast<WarpId>(
                    (static_cast<std::uint64_t>(selected) + 1)
                    % resident_warp_count_);
                return selected;
            }
        }

        return std::nullopt;
    }

    std::optional<WarpId> select(const WarpReadinessTracker& readiness)
    {
        if (readiness.residentWarpCount() != resident_warp_count_)
            throw std::invalid_argument(
                "readiness tracker size must match resident warp count");

        for (WarpId offset = 0; offset < resident_warp_count_; ++offset)
        {
            const std::uint64_t candidate =
                (static_cast<std::uint64_t>(next_warp_) + offset)
                % resident_warp_count_;
            const WarpId candidate_id = static_cast<WarpId>(candidate);
            if (readiness.isReady(candidate_id))
            {
                next_warp_ = static_cast<WarpId>(
                    (candidate + 1) % resident_warp_count_);
                return candidate_id;
            }
        }

        return std::nullopt;
    }

    WarpId residentWarpCount() const noexcept { return resident_warp_count_; }

private:
    WarpId resident_warp_count_;
    WarpId next_warp_ = 0;
};

} // namespace simtlab
