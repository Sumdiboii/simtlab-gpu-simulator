#pragma once

#include <simtlab/isa/launch_geometry.hpp>
#include <simtlab/performance_stats.hpp>

#include <cstdint>
#include <vector>

namespace simtlab
{

struct VectorWorkloadResult
{
    std::vector<std::uint32_t> values;
    PerformanceStats statistics;
};

VectorWorkloadResult runVectorAdd(const std::vector<std::uint32_t>& a,
                                  const std::vector<std::uint32_t>& b,
                                  Dim3 grid, Dim3 block);
VectorWorkloadResult runVectorMul(const std::vector<std::uint32_t>& a,
                                  const std::vector<std::uint32_t>& b,
                                  Dim3 grid, Dim3 block);

} // namespace simtlab
