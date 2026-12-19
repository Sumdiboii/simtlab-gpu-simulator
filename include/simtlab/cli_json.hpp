#pragma once

#include <simtlab/isa/launch_geometry.hpp>
#include <simtlab/performance_stats.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace simtlab
{

struct JsonRequest
{
    std::string workload;
    Dim3 grid;
    Dim3 block;
    std::uint64_t length = 0;
    std::uint64_t rows = 0;
    std::uint64_t columns = 0;
    std::uint64_t inner = 0;
    std::vector<std::uint32_t> a;
    std::vector<std::uint32_t> b;
    std::vector<std::uint32_t> values;
};

JsonRequest parseJsonRequest(std::string_view json);
std::string serializeSuccessResponse();
std::string serializeVectorSuccessResponse(std::string_view workload,
                                           const std::vector<std::uint32_t>& values,
                                           const PerformanceStats& stats);
std::string serializeReductionSuccessResponse(
    std::string_view workload, const std::vector<std::uint32_t>& blockSums,
    const PerformanceStats& stats);
std::string serializeErrorResponse(std::string_view code, std::string_view message,
                                   std::string_view field = {});
std::string serializeStatistics(const PerformanceStats& stats);

} // namespace simtlab
