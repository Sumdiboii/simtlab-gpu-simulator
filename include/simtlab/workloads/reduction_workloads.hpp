#pragma once

#include <simtlab/isa/launch_geometry.hpp>
#include <simtlab/performance_stats.hpp>

#include <cstdint>
#include <vector>

namespace simtlab
{

struct ReductionWorkloadResult
{
    std::vector<std::uint32_t> blockSums;
    PerformanceStats statistics;
};

ReductionWorkloadResult runReduction(const std::vector<std::uint32_t>& values,
                                     Dim3 grid, Dim3 block);

} // namespace simtlab
