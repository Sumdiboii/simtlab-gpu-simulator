#include <simtlab/workloads/reduction_workloads.hpp>

#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>
#include <simtlab/memory/global_memory.hpp>

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>

namespace simtlab
{

namespace
{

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

    const struct Stage { int predicate; int addressOffset; } stages[] = {
        {16, 64}, {8, 32}, {4, 16}, {2, 8}, {1, 4}};
    for (const auto& stage : stages)
    {
        const auto suffix = stage.predicate == 16 ? 0 : stage.predicate == 8 ? 1
            : stage.predicate == 4 ? 2 : stage.predicate == 2 ? 3 : 4;
        program += "SETP.LT p0, r3, r" + std::to_string(18 + suffix) + "\n";
        program += "@p0 LDS r7, [r4+" + std::to_string(stage.addressOffset)
            + "], 4\n@p0 ADD r6, r6, r7\n@p0 STS [r4], r6, 4\nBAR.SYNC 0\n";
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
        const auto suffix = stage.predicate == 16 ? 0 : stage.predicate == 8 ? 1
            : stage.predicate == 4 ? 2 : stage.predicate == 2 ? 3 : 4;
        program += "SETP.LT p0, r2, r" + std::to_string(18 + suffix) + "\n";
        program += "@p0 LDS r7, [r4+" + std::to_string(stage.addressOffset)
            + "], 4\n@p0 ADD r6, r6, r7\n@p0 STS [r4], r6, 4\nBAR.SYNC 0\n";
    }
    program += "SETP.EQ p0, r2, r28\n@p0 STG [r11], r6, 4\nEXIT\n";
    return program;
}

GlobalMemorySize checkedBytes(std::size_t count, const char* name)
{
    if (count > GLOBAL_ADDRESS_SPACE_SIZE / sizeof(std::uint32_t)
        || count > std::numeric_limits<std::size_t>::max() / sizeof(std::uint32_t))
        throw std::invalid_argument(std::string(name) + " exceeds the global address space");
    return static_cast<GlobalMemorySize>(count) * sizeof(std::uint32_t);
}

} // namespace

ReductionWorkloadResult runReduction(const std::vector<std::uint32_t>& values,
                                     Dim3 grid, Dim3 block)
{
    if (values.empty())
        throw std::invalid_argument("reduction input must be non-empty");
    if (values.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("reduction length exceeds the 32-bit index model");
    if (block.x == 0)
        throw std::invalid_argument("invalid reduction launch geometry: block.x must be positive");
    if (grid.y != 1 || grid.z != 1 || block.y != 1 || block.z != 1)
        throw std::invalid_argument("invalid reduction launch geometry: launch must be one-dimensional");
    const auto length = static_cast<std::uint64_t>(values.size());
    const auto expectedGridX = length / block.x + (length % block.x != 0 ? 1 : 0);
    if (grid.x != expectedGridX)
        throw std::invalid_argument("invalid reduction launch geometry: grid.x must equal ceil(length / block.x)");
    const auto warpCount = (static_cast<std::uint64_t>(block.x) + WARP_SIZE - 1) / WARP_SIZE;
    if (warpCount > 32)
        throw std::invalid_argument("reduction block requires more than 32 warps");
    const auto inputBytes = checkedBytes(values.size(), "reduction input");
    const auto outputBytes = checkedBytes(grid.x, "reduction output");
    const auto sharedWords = warpCount * WARP_SIZE + warpCount + WARP_SIZE;
    const auto sharedCapacity = sharedWords * sizeof(std::uint32_t);

    GlobalMemory memory;
    const auto input = memory.allocate(inputBytes);
    const auto output = memory.allocate(outputBytes);
    for (std::size_t index = 0; index < values.size(); ++index)
        memory.store(input.base + static_cast<GlobalAddress>(index * 4), values[index], 4);

    PerformanceStats statistics;
    GridExecutionState execution(parse(reductionProgram()), LaunchGeometry(grid, block),
                                 sharedCapacity, &memory, &statistics);
    for (std::size_t blockId = 0; blockId < execution.blockCount(); ++blockId)
        for (std::size_t warpId = 0;
             warpId < execution.blockState(blockId).warpCount(); ++warpId)
            for (auto& lane : execution.blockState(blockId).warpState(warpId).lanes())
            {
                auto& registers = lane.general_purpose_registers;
                registers[10] = input.base;
                registers[11] = output.base;
                registers[12] = static_cast<std::uint32_t>(length);
                registers[13] = 4;
                registers[14] = 128;
                registers[15] = static_cast<std::uint32_t>(warpCount * 32u * 4u);
                registers[16] = registers[15] + static_cast<std::uint32_t>(warpCount * 4u);
                registers[17] = WARP_SIZE;
                registers[18] = 16;
                registers[19] = 8;
                registers[20] = 4;
                registers[21] = 2;
                registers[22] = 1;
                registers[28] = 0;
                registers[29] = static_cast<std::uint32_t>(warpCount);
            }
    execution.run();
    if (!execution.terminated())
        throw std::runtime_error("reduction execution did not terminate");

    ReductionWorkloadResult result;
    result.blockSums.resize(grid.x);
    for (std::size_t blockId = 0; blockId < result.blockSums.size(); ++blockId)
        result.blockSums[blockId] = memory.load(
            output.base + static_cast<GlobalAddress>(blockId * 4), 4);
    result.statistics = statistics;
    return result;
}

} // namespace simtlab
