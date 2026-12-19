#pragma once

#include <simtlab/isa/launch_geometry.hpp>
#include <simtlab/performance_stats.hpp>

#include <cstdint>
#include <vector>

namespace simtlab
{

struct MatrixWorkloadResult
{
    std::vector<std::uint32_t> values;
    PerformanceStats statistics;
};

MatrixWorkloadResult runMatrixMul(const std::vector<std::uint32_t>& a,
                                  const std::vector<std::uint32_t>& b,
                                  std::uint64_t rows, std::uint64_t columns,
                                  std::uint64_t inner, Dim3 grid, Dim3 block);

} // namespace simtlab
