#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>
#include <simtlab/memory/global_memory.hpp>
#include <simtlab/performance_stats.hpp>
#include <simtlab/workloads/vector_workloads.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using namespace simtlab;

constexpr std::string_view vectorProgram(bool multiply)
{
    return multiply
        ? std::string_view{
              "SREG r0, CTAID.X\n"
              "SREG r1, NTID.X\n"
              "MUL r0, r0, r1\n"
              "SREG r2, TID.X\n"
              "ADD r0, r0, r2\n"
              "MUL r3, r0, r14\n"
              "SETP.LT p0, r0, r13\n"
              "ADD r4, r10, r3\n"
              "@p0 LDG r5, [r4], 4\n"
              "ADD r6, r11, r3\n"
              "@p0 LDG r7, [r6], 4\n"
              "@p0 MUL r8, r5, r7\n"
              "ADD r9, r12, r3\n"
              "@p0 STG [r9], r8, 4\n"
              "EXIT\n"}
        : std::string_view{
              "SREG r0, CTAID.X\n"
              "SREG r1, NTID.X\n"
              "MUL r0, r0, r1\n"
              "SREG r2, TID.X\n"
              "ADD r0, r0, r2\n"
              "MUL r3, r0, r14\n"
              "SETP.LT p0, r0, r13\n"
              "ADD r4, r10, r3\n"
              "@p0 LDG r5, [r4], 4\n"
              "ADD r6, r11, r3\n"
              "@p0 LDG r7, [r6], 4\n"
              "@p0 ADD r8, r5, r7\n"
              "ADD r9, r12, r3\n"
              "@p0 STG [r9], r8, 4\n"
              "EXIT\n"};
}

bool check(bool condition, const char* message)
{
    if (!condition)
        std::cerr << message << '\n';
    return condition;
}

bool runVectorWorkload(bool multiply, std::size_t length,
                       std::size_t threadsPerBlock,
                       GlobalMemory& memory,
                       GlobalAllocationInfo& output,
                       PerformanceStats& stats,
                       std::vector<std::uint32_t>& expected)
{
    const auto left = memory.allocate(length * sizeof(std::uint32_t));
    const auto right = memory.allocate(length * sizeof(std::uint32_t));
    output = memory.allocate(length * sizeof(std::uint32_t));
    expected.resize(length);

    for (std::size_t index = 0; index < length; ++index)
    {
        const auto a = static_cast<std::uint32_t>(index + 3);
        const auto b = static_cast<std::uint32_t>(index * 2 + 5);
        memory.store(left.base + static_cast<GlobalAddress>(index * 4), a, 4);
        memory.store(right.base + static_cast<GlobalAddress>(index * 4), b, 4);
        expected[index] = multiply ? a * b : a + b;
    }

    const Dim3 grid{
        static_cast<std::uint32_t>((length + threadsPerBlock - 1)
                                   / threadsPerBlock),
        1,
        1};
    const LaunchGeometry geometry(grid, {static_cast<std::uint32_t>(threadsPerBlock), 1, 1});
    GridExecutionState execution(
        parse(vectorProgram(multiply)), geometry, 0, &memory, &stats);

    for (std::size_t block = 0; block < execution.blockCount(); ++block)
        for (std::size_t warp = 0; warp < execution.blockState(block).warpCount(); ++warp)
            for (auto& lane : execution.blockState(block).warpState(warp).lanes())
            {
                auto& registers = lane.general_purpose_registers;
                registers[10] = left.base;
                registers[11] = right.base;
                registers[12] = output.base;
                registers[13] = static_cast<std::uint32_t>(length);
                registers[14] = 4;
            }

    execution.run();
    for (std::size_t index = 0; index < length; ++index)
    {
        const auto address = output.base + static_cast<GlobalAddress>(index * 4);
        if (memory.load(address, 4) != expected[index]) return false;
    }
    return execution.terminated();
}

bool basicVectorAddition()
{
    GlobalMemory memory;
    PerformanceStats stats;
    GlobalAllocationInfo output;
    std::vector<std::uint32_t> expected;
    if (!runVectorWorkload(false, 8, 32, memory, output, stats, expected)) return false;

    return check(stats.instructionsExecuted == 15,
                 "basic addition instruction count was incorrect")
        && check(stats.globalLoadInstructions == 2,
                 "basic addition load count was incorrect")
        && check(stats.globalStoreInstructions == 1,
                 "basic addition store count was incorrect")
        && check(stats.globalMemoryBytesRequested == 8 * 4 * 3,
                 "basic addition byte count was incorrect")
        && check(stats.simulatedCycles == 17,
                 "basic addition cycle count was incorrect")
        && check(stats.warpActiveLaneUtilizationPercent() > 0.0,
                 "basic addition utilization was zero")
        && check(stats.globalMemorySegmentTransactions > 0,
                 "basic addition had no global transactions")
        && check(stats.globalMemoryCoalescingEfficiencyPercent() > 0.0,
                 "basic addition coalescing efficiency was zero");
}

bool basicElementwiseMultiplication()
{
    GlobalMemory memory;
    PerformanceStats stats;
    GlobalAllocationInfo output;
    std::vector<std::uint32_t> expected;
    if (!runVectorWorkload(true, 8, 32, memory, output, stats, expected)) return false;

    return check(stats.instructionsExecuted == 15,
                 "basic multiplication instruction count was incorrect")
        && check(stats.arithmeticInstructions == 7,
                 "basic multiplication arithmetic count was incorrect")
        && check(stats.simulatedCycles == 18,
                 "basic multiplication cycle count was incorrect");
}

bool multiBlockPartialWarpAndStatistics()
{
    constexpr std::size_t length = 131;
    constexpr std::size_t threadsPerBlock = 65;
    GlobalMemory memory;
    PerformanceStats stats;
    GlobalAllocationInfo output;
    std::vector<std::uint32_t> expected;
    if (!runVectorWorkload(false, length, threadsPerBlock,
                           memory, output, stats, expected))
        return false;

    const std::size_t blockCount =
        (length + threadsPerBlock - 1) / threadsPerBlock;
    const std::size_t warpsPerBlock =
        (threadsPerBlock + WARP_SIZE - 1) / WARP_SIZE;
    const std::size_t issuedWarps = blockCount * warpsPerBlock;
    const std::size_t instructionsPerWarp = 15;

    return check(stats.instructionsExecuted == issuedWarps * instructionsPerWarp,
                 "multi-block instruction count was incorrect")
        && check(stats.availableLaneOpportunities
                      == issuedWarps * instructionsPerWarp * WARP_SIZE,
                  "physical lane opportunities were incorrect")
        && check(stats.laneExecutions == 2669,
                 "active lane executions were incorrect")
        && check(std::fabs(stats.warpActiveLaneUtilizationPercent()
                           - (2669.0 * 100.0 / 4320.0)) < 1e-12,
                 "partial-warp utilization was incorrect")
        && check(stats.simulatedCycles == 153,
                 "multi-block cycle count was incorrect")
        && check(stats.globalLoadInstructions == 14,
                 "multi-block load count was incorrect")
        && check(stats.globalStoreInstructions == 7,
                 "multi-block store count was incorrect")
        && check(stats.globalMemoryBytesRequested == length * 4 * 3,
                 "multi-block requested bytes were incorrect")
        && check(stats.globalMemoryDistinctRequestedBytes == length * 4 * 3,
                 "multi-block distinct bytes were incorrect")
        && check(stats.globalMemoryIdealSegmentTransactions == 21,
                 "multi-block ideal transactions were incorrect")
        && check(stats.globalMemorySegmentTransactions
                      >= stats.globalMemoryIdealSegmentTransactions,
                  "actual transactions were below the ideal baseline")
        && check(stats.globalMemoryCoalescingEfficiencyPercent() > 0.0
                     && stats.globalMemoryCoalescingEfficiencyPercent() <= 100.0,
                 "multi-block coalescing efficiency was invalid");
}

bool multiBlockElementwiseMultiplication()
{
    GlobalMemory memory;
    PerformanceStats stats;
    GlobalAllocationInfo output;
    std::vector<std::uint32_t> expected;
    if (!runVectorWorkload(true, 131, 65, memory, output, stats, expected))
        return false;

    return check(stats.globalLoadInstructions > 0,
                 "multi-block multiplication issued no loads")
        && check(stats.globalStoreInstructions > 0,
                 "multi-block multiplication issued no stores");
}

bool productionVectorFunctions()
{
    std::vector<std::uint32_t> a(131);
    std::vector<std::uint32_t> b(131);
    std::vector<std::uint32_t> addExpected(131);
    std::vector<std::uint32_t> multiplyExpected(131);
    for (std::size_t index = 0; index < a.size(); ++index)
    {
        a[index] = static_cast<std::uint32_t>(index + 3);
        b[index] = static_cast<std::uint32_t>(index * 2 + 5);
        addExpected[index] = a[index] + b[index];
        multiplyExpected[index] = a[index] * b[index];
    }
    const Dim3 grid{3, 1, 1};
    const Dim3 block{65, 1, 1};
    const auto add = runVectorAdd(a, b, grid, block);
    const auto multiply = runVectorMul(a, b, grid, block);
    return check(add.values == addExpected, "production vector addition was incorrect")
        && check(multiply.values == multiplyExpected,
                 "production vector multiplication was incorrect")
        && check(add.statistics.instructionsExecuted > 0,
                 "production vector addition recorded no instructions")
        && check(multiply.statistics.globalStoreInstructions > 0,
                 "production vector multiplication recorded no stores");
}

bool rejectsInvalidGeometry()
{
    using VectorRun = VectorWorkloadResult (*)(const std::vector<std::uint32_t>&,
                                               const std::vector<std::uint32_t>&,
                                               Dim3, Dim3);
    const std::array<VectorRun, 2> workloads = {runVectorAdd, runVectorMul};
    const std::array<std::pair<Dim3, Dim3>, 5> invalidGeometry = {{
        {{1, 1, 1}, {0, 1, 1}},
        {{1, 1, 1}, {1, 2, 1}},
        {{1, 2, 1}, {1, 1, 1}},
        {{1, 1, 1}, {1, 1, 1}},
        {{3, 1, 1}, {1, 1, 1}},
    }};
    for (const auto workload : workloads)
        for (const auto& [grid, block] : invalidGeometry)
        {
            try
            {
                workload({1, 2}, {3, 4}, grid, block);
            }
            catch (const std::invalid_argument&)
            {
                continue;
            }
            return check(false, "invalid vector geometry was accepted");
        }
    return true;
}

} // namespace

int main()
{
    if (!basicVectorAddition()) return 1;
    if (!basicElementwiseMultiplication()) return 2;
    if (!multiBlockPartialWarpAndStatistics()) return 3;
    if (!multiBlockElementwiseMultiplication()) return 4;
    if (!productionVectorFunctions()) return 5;
    if (!rejectsInvalidGeometry()) return 6;
    return 0;
}
