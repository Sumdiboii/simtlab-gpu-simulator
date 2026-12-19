#include <simtlab/workloads/vector_workloads.hpp>

#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>
#include <simtlab/memory/global_memory.hpp>

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace simtlab
{

namespace
{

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

VectorWorkloadResult executeVector(const std::vector<std::uint32_t>& a,
                                   const std::vector<std::uint32_t>& b,
                                   Dim3 grid, Dim3 block, bool multiply)
{
    if (a.empty() || a.size() != b.size())
        throw std::invalid_argument("vector inputs must be non-empty and have equal lengths");
    if (a.size() > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("vector length exceeds the 32-bit index model");
    if (block.x == 0)
        throw std::invalid_argument("invalid vector launch geometry: block.x must be positive");
    if (grid.y != 1 || grid.z != 1 || block.y != 1 || block.z != 1)
        throw std::invalid_argument("invalid vector launch geometry: launch must be one-dimensional");
    const auto length = static_cast<std::uint64_t>(a.size());
    const auto expectedGridX = length / block.x + (length % block.x != 0 ? 1 : 0);
    if (grid.x != expectedGridX)
        throw std::invalid_argument("invalid vector launch geometry: grid.x must equal ceil(length / block.x)");

    GlobalMemory memory;
    const auto bytes = static_cast<GlobalMemorySize>(a.size()) * sizeof(std::uint32_t);
    const auto left = memory.allocate(bytes);
    const auto right = memory.allocate(bytes);
    const auto output = memory.allocate(bytes);
    for (std::size_t index = 0; index < a.size(); ++index)
    {
        const auto offset = static_cast<GlobalAddress>(index * sizeof(std::uint32_t));
        memory.store(left.base + offset, a[index], 4);
        memory.store(right.base + offset, b[index], 4);
    }

    PerformanceStats statistics;
    LaunchGeometry geometry(grid, block);
    GridExecutionState execution(
        parse(vectorProgram(multiply)), geometry, 0, &memory, &statistics);
    for (std::size_t blockId = 0; blockId < execution.blockCount(); ++blockId)
        for (std::size_t warpId = 0;
             warpId < execution.blockState(blockId).warpCount(); ++warpId)
            for (auto& lane : execution.blockState(blockId).warpState(warpId).lanes())
            {
                auto& registers = lane.general_purpose_registers;
                registers[10] = left.base;
                registers[11] = right.base;
                registers[12] = output.base;
                registers[13] = static_cast<std::uint32_t>(a.size());
                registers[14] = 4;
            }
    execution.run();
    if (!execution.terminated()) throw std::runtime_error("vector execution did not terminate");

    VectorWorkloadResult result;
    result.values.resize(a.size());
    result.statistics = statistics;
    for (std::size_t index = 0; index < result.values.size(); ++index)
    {
        const auto offset = static_cast<GlobalAddress>(index * sizeof(std::uint32_t));
        result.values[index] = memory.load(output.base + offset, 4);
    }
    return result;
}

} // namespace

VectorWorkloadResult runVectorAdd(const std::vector<std::uint32_t>& a,
                                  const std::vector<std::uint32_t>& b,
                                  Dim3 grid, Dim3 block)
{
    return executeVector(a, b, grid, block, false);
}

VectorWorkloadResult runVectorMul(const std::vector<std::uint32_t>& a,
                                  const std::vector<std::uint32_t>& b,
                                  Dim3 grid, Dim3 block)
{
    return executeVector(a, b, grid, block, true);
}

} // namespace simtlab
