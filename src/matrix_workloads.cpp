#include <simtlab/workloads/matrix_workloads.hpp>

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

constexpr std::uint64_t TILE_SIZE = 8;
constexpr std::uint64_t SHARED_MEMORY_BYTES = 2 * TILE_SIZE * TILE_SIZE * sizeof(std::uint32_t);

std::string matrixProgram(std::uint64_t inner)
{
    std::string program =
        "SREG r0, TID.X\n"
        "SREG r1, TID.Y\n"
        "SREG r2, CTAID.X\n"
        "SREG r3, CTAID.Y\n"
        "MUL r4, r2, r25\n"
        "ADD r4, r4, r0\n"
        "MUL r5, r3, r25\n"
        "ADD r5, r5, r1\n"
        "MUL r16, r1, r25\n"
        "MUL r16, r16, r18\n"
        "MUL r17, r0, r18\n"
        "ADD r17, r17, r26\n"
        "ADD r6, r7, r7\n"
        "SETP.LT p0, r5, r22\n"
        "SETP.LT p1, r4, r23\n";

    const auto tileCount = inner / TILE_SIZE + (inner % TILE_SIZE != 0 ? 1 : 0);
    for (std::uint64_t tile = 0; tile < tileCount; ++tile)
    {
        for (std::uint64_t offset = 0; offset < TILE_SIZE; ++offset)
        {
            const auto k = tile * TILE_SIZE + offset;
            program += "ADD r12, r7, r7\nADD r13, r7, r7\n";
            if (k < inner)
            {
                program += "MUL r14, r5, r24\nADD r14, r14, "
                    + std::to_string(k) + "\nMUL r14, r14, r18\n"
                    "ADD r14, r19, r14\n@p0 LDG r12, [r14], 4\n"
                    "ADD r15, r7, " + std::to_string(k) + "\n"
                    "MUL r15, r15, r23\nADD r15, r15, r4\n"
                    "MUL r15, r15, r18\nADD r15, r20, r15\n"
                    "@p1 LDG r13, [r15], 4\n";
            }
            program += "STS [r16+" + std::to_string(offset * 4)
                + "], r12, 4\nSTS [r17+" + std::to_string(offset * 32)
                + "], r13, 4\n";
        }
        program += "BAR.SYNC 0\n";
        for (std::uint64_t offset = 0; offset < TILE_SIZE; ++offset)
        {
            program += "LDS r12, [r16+" + std::to_string(offset * 4)
                + "], 4\nLDS r13, [r17+" + std::to_string(offset * 32)
                + "], 4\nMUL r14, r12, r13\nADD r6, r6, r14\n";
        }
        program += "BAR.SYNC 0\n";
    }
    program +=
        "ADD r27, r7, r7\n"
        "@p0 ADD r27, r27, r8\n"
        "@p1 ADD r27, r27, r8\n"
        "SETP.EQ p2, r27, r9\n"
        "MUL r28, r5, r23\n"
        "ADD r28, r28, r4\n"
        "MUL r28, r28, r18\n"
        "ADD r28, r21, r28\n"
        "@p2 STG [r28], r6, 4\n"
        "EXIT\n";
    return program;
}

std::uint64_t checkedElements(std::uint64_t left, std::uint64_t right,
                              const char* name)
{
    if (left > std::numeric_limits<std::uint64_t>::max() / right)
        throw std::invalid_argument(std::string(name) + " dimensions overflow");
    const auto elements = left * right;
    if (elements > std::numeric_limits<std::size_t>::max()
        || elements > GLOBAL_ADDRESS_SPACE_SIZE / sizeof(std::uint32_t))
        throw std::invalid_argument(std::string(name) + " exceeds the global address space");
    return elements;
}

} // namespace

MatrixWorkloadResult runMatrixMul(const std::vector<std::uint32_t>& a,
                                  const std::vector<std::uint32_t>& b,
                                  std::uint64_t rows, std::uint64_t columns,
                                  std::uint64_t inner, Dim3 grid, Dim3 block)
{
    if (rows == 0 || columns == 0 || inner == 0)
        throw std::invalid_argument("matrix dimensions must be positive");
    if (rows > std::numeric_limits<std::uint32_t>::max()
        || columns > std::numeric_limits<std::uint32_t>::max()
        || inner > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("matrix dimensions exceed the 32-bit index model");
    const auto aElements = checkedElements(rows, inner, "matrix A");
    const auto bElements = checkedElements(inner, columns, "matrix B");
    const auto cElements = checkedElements(rows, columns, "matrix output");
    const auto aBytes = aElements * sizeof(std::uint32_t);
    const auto bBytes = bElements * sizeof(std::uint32_t);
    const auto cBytes = cElements * sizeof(std::uint32_t);
    if (aBytes > GLOBAL_ADDRESS_SPACE_SIZE - bBytes)
        throw std::invalid_argument("combined matrix allocations exceed the global address space");
    const auto abBytes = aBytes + bBytes;
    if (abBytes > GLOBAL_ADDRESS_SPACE_SIZE - cBytes
        || abBytes + cBytes > std::numeric_limits<std::size_t>::max())
        throw std::invalid_argument("combined matrix allocations exceed the global address space");
    if (a.size() != aElements || b.size() != bElements)
        throw std::invalid_argument("matrix input sizes do not match dimensions");
    if (block.x != TILE_SIZE || block.y != TILE_SIZE || block.z != 1)
        throw std::invalid_argument("invalid matrix launch geometry: block must be 8x8x1");
    if (grid.z != 1)
        throw std::invalid_argument("invalid matrix launch geometry: grid.z must be 1");
    const auto expectedGridX = columns / TILE_SIZE + (columns % TILE_SIZE != 0 ? 1 : 0);
    const auto expectedGridY = rows / TILE_SIZE + (rows % TILE_SIZE != 0 ? 1 : 0);
    if (grid.x != expectedGridX || grid.y != expectedGridY)
        throw std::invalid_argument("invalid matrix launch geometry: grid must cover the output exactly");

    GlobalMemory memory;
    const auto aAllocation = memory.allocate(aBytes);
    const auto bAllocation = memory.allocate(bBytes);
    const auto cAllocation = memory.allocate(cBytes);
    for (std::size_t index = 0; index < a.size(); ++index)
        memory.store(aAllocation.base + static_cast<GlobalAddress>(index * 4), a[index], 4);
    for (std::size_t index = 0; index < b.size(); ++index)
        memory.store(bAllocation.base + static_cast<GlobalAddress>(index * 4), b[index], 4);

    PerformanceStats statistics;
    GridExecutionState execution(parse(matrixProgram(inner)), LaunchGeometry(grid, block),
                                 SHARED_MEMORY_BYTES, &memory, &statistics);
    for (std::size_t blockId = 0; blockId < execution.blockCount(); ++blockId)
        for (std::size_t warpId = 0;
             warpId < execution.blockState(blockId).warpCount(); ++warpId)
            for (auto& lane : execution.blockState(blockId).warpState(warpId).lanes())
            {
                auto& registers = lane.general_purpose_registers;
                registers[7] = 0;
                registers[8] = 1;
                registers[9] = 2;
                registers[18] = 4;
                registers[19] = aAllocation.base;
                registers[20] = bAllocation.base;
                registers[21] = cAllocation.base;
                registers[22] = static_cast<std::uint32_t>(rows);
                registers[23] = static_cast<std::uint32_t>(columns);
                registers[24] = static_cast<std::uint32_t>(inner);
                registers[25] = TILE_SIZE;
                registers[26] = 256;
            }
    execution.run();
    if (!execution.terminated())
        throw std::runtime_error("matrix execution did not terminate");

    MatrixWorkloadResult result;
    result.values.resize(cElements);
    for (std::size_t index = 0; index < result.values.size(); ++index)
        result.values[index] = memory.load(
            cAllocation.base + static_cast<GlobalAddress>(index * 4), 4);
    result.statistics = statistics;
    return result;
}

} // namespace simtlab
