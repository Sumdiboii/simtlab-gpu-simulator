#include <simtlab/workloads/reduction_workloads.hpp>
#include <simtlab/performance_stats.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{

using namespace simtlab;

bool check(bool condition, const char* message)
{
    if (!condition) std::cerr << message << '\n';
    return condition;
}

bool runReduction(std::size_t length, std::size_t threadsPerBlock,
                  std::vector<std::uint32_t> values,
                  std::vector<std::uint32_t>& results,
                  PerformanceStats& stats)
{
    const auto result = simtlab::runReduction(values, {
        static_cast<std::uint32_t>((length + threadsPerBlock - 1) / threadsPerBlock), 1, 1},
        {static_cast<std::uint32_t>(threadsPerBlock), 1, 1});
    results = result.blockSums;
    stats = result.statistics;
    return true;
}

std::vector<std::uint32_t> expectedBlockSums(
    const std::vector<std::uint32_t>& values, std::size_t threadsPerBlock)
{
    const std::size_t blockCount =
        (values.size() + threadsPerBlock - 1) / threadsPerBlock;
    std::vector<std::uint32_t> expected(blockCount);
    for (std::size_t block = 0; block < blockCount; ++block)
    {
        const auto begin = block * threadsPerBlock;
        const auto end = std::min(begin + threadsPerBlock, values.size());
        for (std::size_t index = begin; index < end; ++index)
            expected[block] += values[index];
    }
    return expected;
}

bool matches(const std::vector<std::uint32_t>& actual,
             const std::vector<std::uint32_t>& expected)
{
    return actual == expected;
}

bool rejectsInvalidReduction(const std::vector<std::uint32_t>& values,
                             Dim3 grid, Dim3 block)
{
    try
    {
        simtlab::runReduction(values, grid, block);
    }
    catch (const std::invalid_argument&)
    {
        return true;
    }
    return false;
}

bool invalidProductionInputs()
{
    const std::vector<std::uint32_t> values = {1, 2};
    return check(rejectsInvalidReduction({}, {1, 1, 1}, {2, 1, 1}),
                 "empty reduction input was accepted")
        && check(rejectsInvalidReduction(values, {1, 1, 1}, {0, 1, 1}),
                 "zero reduction block dimension was accepted")
        && check(rejectsInvalidReduction(values, {1, 2, 1}, {2, 1, 1}),
                 "non-unit grid y dimension was accepted")
        && check(rejectsInvalidReduction(values, {1, 1, 2}, {2, 1, 1}),
                 "non-unit grid z dimension was accepted")
        && check(rejectsInvalidReduction(values, {1, 1, 1}, {2, 2, 1}),
                 "non-unit block y dimension was accepted")
        && check(rejectsInvalidReduction(values, {1, 1, 1}, {2, 1, 2}),
                 "non-unit block z dimension was accepted")
        && check(rejectsInvalidReduction(values, {0, 1, 1}, {2, 1, 1}),
                 "undersized reduction grid was accepted")
        && check(rejectsInvalidReduction(values, {2, 1, 1}, {2, 1, 1}),
                 "oversized reduction grid was accepted")
        && check(rejectsInvalidReduction({1}, {1, 1, 1}, {1025, 1, 1}),
                 "reduction block exceeding 32 warps was accepted");
}

bool oneWarpFullReduction()
{
    std::vector<std::uint32_t> values(32);
    for (std::size_t index = 0; index < values.size(); ++index)
        values[index] = static_cast<std::uint32_t>(index + 1);
    PerformanceStats stats;
    std::vector<std::uint32_t> results;
    const auto expected = expectedBlockSums(values, 32);
    if (!runReduction(values.size(), 32, values, results, stats)) return false;
    return check(matches(results, expected), "full warp reduction was incorrect")
        && check(stats.globalLoadInstructions == 1,
                 "full warp reduction load count was incorrect")
        && check(stats.globalStoreInstructions == 1,
                 "full warp reduction store count was incorrect")
        && check(stats.sharedLoadInstructions > 0
                     && stats.sharedStoreInstructions > 0,
                 "full warp reduction shared traffic was missing");
}

bool partialAndNonPowerOfTwoReduction()
{
    std::vector<std::uint32_t> values(19);
    for (std::size_t index = 0; index < values.size(); ++index)
        values[index] = index % 4 == 0 ? 0u : static_cast<std::uint32_t>(index + 2);
    PerformanceStats stats;
    std::vector<std::uint32_t> results;
    const auto expected = expectedBlockSums(values, 32);
    if (!runReduction(values.size(), 32, values, results, stats)) return false;
    return check(matches(results, expected),
                 "partial non-power-of-two reduction was incorrect")
        && check(stats.laneExecutions > 0 && stats.warpActiveLaneUtilizationPercent() > 0.0,
                 "partial reduction statistics were missing");
}

bool multiWarpBlockReductions()
{
    const auto runCase = [](std::size_t threadsPerBlock) {
        std::vector<std::uint32_t> values(threadsPerBlock);
        for (std::size_t index = 0; index < values.size(); ++index)
            values[index] = index % 7 == 0 ? 0u : static_cast<std::uint32_t>(index + 1);
        PerformanceStats stats;
        std::vector<std::uint32_t> results;
        const auto expected = expectedBlockSums(values, threadsPerBlock);
        if (!runReduction(values.size(), threadsPerBlock, values, results, stats)) return false;
        return matches(results, expected)
            && stats.sharedLoadInstructions > 0
            && stats.sharedStoreInstructions > 0
            && stats.sharedMemoryBankConflicts == 0
            && stats.globalStoreInstructions == 1;
    };

    return check(runCase(64), "two-warp block reduction was incorrect")
        && check(runCase(65), "three-warp block reduction was incorrect");
}

bool multipleBlocks()
{
    constexpr std::size_t threadsPerBlock = 65;
    std::vector<std::uint32_t> values(131);
    for (std::size_t index = 0; index < values.size(); ++index)
        values[index] = static_cast<std::uint32_t>((index * 3) % 11);
    PerformanceStats stats;
    std::vector<std::uint32_t> results;
    const auto expected = expectedBlockSums(values, threadsPerBlock);
    if (!runReduction(values.size(), threadsPerBlock, values, results, stats)) return false;
    return check(matches(results, expected), "multi-block reduction was incorrect")
        && check(results.size() == 3, "multi-block output count was incorrect")
        && check(stats.globalStoreInstructions == 3,
                 "multi-block output stores were not aggregated")
        && check(stats.instructionsExecuted > 0 && stats.simulatedCycles > 0,
                 "multi-block statistics were not aggregated")
        && check(stats.sharedMemoryBankAccesses > 0,
                 "multi-block shared-memory statistics were missing");
}

bool seventeenWarpReduction()
{
    constexpr std::size_t threadsPerBlock = 17 * WARP_SIZE;
    std::vector<std::uint32_t> values(threadsPerBlock, 1);
    values[16 * WARP_SIZE] = 97;
    PerformanceStats stats;
    std::vector<std::uint32_t> results;
    const auto expected = expectedBlockSums(values, threadsPerBlock);
    if (!runReduction(values.size(), threadsPerBlock, values, results, stats)) return false;
    return check(matches(results, expected),
                 "seventeen-warp block reduction was incorrect")
        && check(results[0] == 17 * 32 + 96,
                 "seventeen-warp lane-16 contribution was lost");
}

bool thirtyTwoWarpBoundaryReduction()
{
    constexpr std::size_t threadsPerBlock = 32 * WARP_SIZE;
    std::vector<std::uint32_t> values(threadsPerBlock);
    for (std::size_t index = 0; index < values.size(); ++index)
        values[index] = static_cast<std::uint32_t>((index * 7) % 19 + 1);

    PerformanceStats stats;
    std::vector<std::uint32_t> results;
    const auto expected = expectedBlockSums(values, threadsPerBlock);
    if (!runReduction(values.size(), threadsPerBlock, values, results, stats)) return false;
    return check(matches(results, expected),
                 "thirty-two-warp boundary reduction was incorrect");
}

} // namespace

int main()
{
    if (!invalidProductionInputs()) return 1;
    if (!oneWarpFullReduction()) return 2;
    if (!partialAndNonPowerOfTwoReduction()) return 3;
    if (!multiWarpBlockReductions()) return 4;
    if (!multipleBlocks()) return 5;
    if (!seventeenWarpReduction()) return 6;
    if (!thirtyTwoWarpBoundaryReduction()) return 7;
    return 0;
}
