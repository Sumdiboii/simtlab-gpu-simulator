#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>
#include <simtlab/memory/global_memory.hpp>
#include <simtlab/performance_stats.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace
{

using namespace simtlab;

bool check(bool condition, const char* message)
{
    if (!condition) std::cerr << message << '\n';
    return condition;
}

std::string reductionProgram()
{
    std::string program =
        "SREG r0, CTAID.X\n"
        "SREG r1, NTID.X\n"
        "MUL r0, r0, r1\n"
        "SREG r2, TID.X\n"
        "ADD r0, r0, r2\n"
        "SREG r1, WARPID\n"
        "SREG r3, LANEID\n"
        "SREG r30, CTAID.X\n"
        "MUL r31, r30, r13\n"
        "ADD r11, r11, r31\n"
        "MUL r4, r1, r14\n"
        "MUL r5, r3, r13\n"
        "ADD r4, r4, r5\n"
        "MUL r5, r0, r13\n"
        "ADD r5, r10, r5\n"
        "SETP.LT p0, r0, r12\n"
        "@p0 LDG r6, [r5], 4\n"
        "STS [r4], r6, 4\n"
        "BAR.SYNC 0\n";

    const struct Stage
    {
        int predicate;
        int addressOffset;
    } stages[] = {{16, 64}, {8, 32}, {4, 16}, {2, 8}, {1, 4}};

    for (const auto& stage : stages)
    {
        program += "SETP.LT p0, r3, " + std::string("r")
            + std::to_string(18 + (stage.predicate == 16 ? 0
                : stage.predicate == 8 ? 1
                : stage.predicate == 4 ? 2
                : stage.predicate == 2 ? 3 : 4)) + "\n";
        program += "@p0 LDS r7, [r4+" + std::to_string(stage.addressOffset)
            + "], 4\n"
                  "@p0 ADD r6, r6, r7\n"
                  "@p0 STS [r4], r6, 4\n"
                  "BAR.SYNC 0\n";
    }

    program +=
        "MUL r5, r1, r13\n"
        "ADD r5, r15, r5\n"
        "SETP.EQ p0, r3, r28\n"
        "@p0 STS [r5], r6, 4\n"
        "BAR.SYNC 0\n"
        "MUL r5, r3, r13\n"
        "ADD r4, r16, r5\n"
        "ADD r5, r15, r5\n"
        "ADD r6, r28, 0\n"
        "SETP.LT p0, r2, r29\n"
        "@p0 LDS r6, [r5], 4\n"
        "SETP.LT p0, r2, r17\n"
        "@p0 STS [r4], r6, 4\n"
        "BAR.SYNC 0\n";

    for (const auto& stage : stages)
    {
        program += "SETP.LT p0, r2, " + std::string("r")
            + std::to_string(18 + (stage.predicate == 16 ? 0
                : stage.predicate == 8 ? 1
                : stage.predicate == 4 ? 2
                : stage.predicate == 2 ? 3 : 4)) + "\n";
        program += "@p0 LDS r7, [r4+" + std::to_string(stage.addressOffset)
            + "], 4\n"
                  "@p0 ADD r6, r6, r7\n"
                  "@p0 STS [r4], r6, 4\n"
                  "BAR.SYNC 0\n";
    }

    program +=
        "SETP.EQ p0, r2, r28\n"
        "@p0 STG [r11], r6, 4\n"
        "EXIT\n";
    return program;
}

bool runReduction(std::size_t length, std::size_t threadsPerBlock,
                  std::vector<std::uint32_t> values,
                  std::vector<std::uint32_t>& results,
                  PerformanceStats& stats)
{
    const std::size_t blockCount =
        (length + threadsPerBlock - 1) / threadsPerBlock;
    const std::uint32_t warpCount = static_cast<std::uint32_t>(
        (threadsPerBlock + WARP_SIZE - 1) / WARP_SIZE);
    const std::size_t sharedCapacity =
        static_cast<std::size_t>(warpCount) * WARP_SIZE * 4
        + static_cast<std::size_t>(warpCount) * 4
        + WARP_SIZE * 4;

    GlobalMemory memory;
    const auto input = memory.allocate(length * sizeof(std::uint32_t));
    const auto output = memory.allocate(blockCount * sizeof(std::uint32_t));
    for (std::size_t index = 0; index < values.size(); ++index)
        memory.store(input.base + static_cast<GlobalAddress>(index * 4), values[index], 4);

    const LaunchGeometry geometry(
        {static_cast<std::uint32_t>(blockCount), 1, 1},
        {static_cast<std::uint32_t>(threadsPerBlock), 1, 1});
    GridExecutionState execution(
        parse(reductionProgram()), geometry, sharedCapacity,
        &memory, &stats);

    for (std::size_t block = 0; block < execution.blockCount(); ++block)
        for (std::size_t warp = 0;
             warp < execution.blockState(block).warpCount(); ++warp)
            for (auto& lane : execution.blockState(block).warpState(warp).lanes())
            {
                auto& registers = lane.general_purpose_registers;
                registers[10] = input.base;
                registers[11] = output.base;
                registers[12] = static_cast<std::uint32_t>(length);
                registers[13] = 4;
                registers[14] = 128;
                registers[15] = warpCount * 32u * 4u;
                registers[16] = registers[15] + warpCount * 4u;
                registers[17] = WARP_SIZE;
                registers[18] = 16;
                registers[19] = 8;
                registers[20] = 4;
                registers[21] = 2;
                registers[22] = 1;
                registers[28] = 0;
                registers[29] = warpCount;
            }

    execution.run();
    results.resize(blockCount);
    for (std::size_t block = 0; block < blockCount; ++block)
        results[block] = memory.load(
            output.base + static_cast<GlobalAddress>(block * 4), 4);
    return execution.terminated();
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
    if (!oneWarpFullReduction()) return 1;
    if (!partialAndNonPowerOfTwoReduction()) return 2;
    if (!multiWarpBlockReductions()) return 3;
    if (!multipleBlocks()) return 4;
    if (!seventeenWarpReduction()) return 5;
    if (!thirtyTwoWarpBoundaryReduction()) return 6;
    return 0;
}
