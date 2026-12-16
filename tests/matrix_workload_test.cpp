#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>
#include <simtlab/memory/global_memory.hpp>
#include <simtlab/performance_stats.hpp>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace
{

using namespace simtlab;

constexpr std::uint32_t TILE_SIZE = 8;
constexpr std::size_t SHARED_MEMORY_BYTES = 2 * TILE_SIZE * TILE_SIZE * sizeof(std::uint32_t);

bool check(bool condition, const char* message)
{
    if (!condition) std::cerr << message << '\n';
    return condition;
}

std::string matrixProgram(std::size_t inner)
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

    const auto tileCount = (inner + TILE_SIZE - 1) / TILE_SIZE;
    for (std::size_t tile = 0; tile < tileCount; ++tile)
    {
        for (std::size_t offset = 0; offset < TILE_SIZE; ++offset)
        {
            const auto k = tile * TILE_SIZE + offset;
            program += "ADD r12, r7, r7\n"
                       "ADD r13, r7, r7\n";
            if (k < inner)
            {
                program += "MUL r14, r5, r24\n"
                           "ADD r14, r14, " + std::to_string(k) + "\n"
                           "MUL r14, r14, r18\n"
                           "ADD r14, r19, r14\n"
                           "@p0 LDG r12, [r14], 4\n"
                           "ADD r15, r7, " + std::to_string(k) + "\n"
                           "MUL r15, r15, r23\n"
                           "ADD r15, r15, r4\n"
                           "MUL r15, r15, r18\n"
                           "ADD r15, r20, r15\n"
                           "@p1 LDG r13, [r15], 4\n";
            }
            program += "STS [r16+" + std::to_string(offset * 4) + "], r12, 4\n"
                       "STS [r17+" + std::to_string(offset * 32) + "], r13, 4\n";
        }

        program += "BAR.SYNC 0\n";
        for (std::size_t offset = 0; offset < TILE_SIZE; ++offset)
        {
            program += "LDS r12, [r16+" + std::to_string(offset * 4) + "], 4\n"
                       "LDS r13, [r17+" + std::to_string(offset * 32) + "], 4\n"
                       "MUL r14, r12, r13\n"
                       "ADD r6, r6, r14\n";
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

std::uint32_t inputA(std::size_t row, std::size_t column)
{
    return static_cast<std::uint32_t>((row * 3 + column * 5 + 1) % 11);
}

std::uint32_t inputB(std::size_t row, std::size_t column)
{
    return static_cast<std::uint32_t>((row * 7 + column * 2 + 3) % 13);
}

bool runMatrix(std::size_t rows, std::size_t columns, std::size_t inner)
{
    GlobalMemory memory;
    PerformanceStats stats;
    const auto a = memory.allocate(rows * inner * sizeof(std::uint32_t));
    const auto b = memory.allocate(inner * columns * sizeof(std::uint32_t));
    const auto c = memory.allocate(rows * columns * sizeof(std::uint32_t));

    for (std::size_t row = 0; row < rows; ++row)
        for (std::size_t column = 0; column < inner; ++column)
            memory.store(a.base + static_cast<GlobalAddress>((row * inner + column) * 4),
                         inputA(row, column), 4);
    for (std::size_t row = 0; row < inner; ++row)
        for (std::size_t column = 0; column < columns; ++column)
            memory.store(b.base + static_cast<GlobalAddress>((row * columns + column) * 4),
                         inputB(row, column), 4);

    const LaunchGeometry geometry(
        {static_cast<std::uint32_t>((columns + TILE_SIZE - 1) / TILE_SIZE),
         static_cast<std::uint32_t>((rows + TILE_SIZE - 1) / TILE_SIZE), 1},
        {TILE_SIZE, TILE_SIZE, 1});
    GridExecutionState execution(
        parse(matrixProgram(inner)), geometry,
        SHARED_MEMORY_BYTES, &memory, &stats);

    for (std::size_t block = 0; block < execution.blockCount(); ++block)
        for (std::size_t warp = 0; warp < execution.blockState(block).warpCount(); ++warp)
            for (auto& lane : execution.blockState(block).warpState(warp).lanes())
            {
                auto& registers = lane.general_purpose_registers;
                registers[7] = 0;
                registers[8] = 1;
                registers[9] = 2;
                registers[18] = 4;
                registers[19] = a.base;
                registers[20] = b.base;
                registers[21] = c.base;
                registers[22] = static_cast<std::uint32_t>(rows);
                registers[23] = static_cast<std::uint32_t>(columns);
                registers[24] = static_cast<std::uint32_t>(inner);
                registers[25] = TILE_SIZE;
                registers[26] = 256;
            }

    execution.run();
    if (!execution.terminated()) return false;

    for (std::size_t row = 0; row < rows; ++row)
        for (std::size_t column = 0; column < columns; ++column)
        {
            std::uint32_t expected = 0;
            for (std::size_t k = 0; k < inner; ++k)
                expected += inputA(row, k) * inputB(k, column);
            const auto actual = memory.load(
                c.base + static_cast<GlobalAddress>((row * columns + column) * 4), 4);
            if (actual != expected) return false;
        }

    return stats.instructionsExecuted > 0
        && stats.simulatedCycles > 0
        && stats.globalLoadInstructions > 0
        && stats.globalStoreInstructions > 0
        && stats.sharedLoadInstructions > 0
        && stats.sharedStoreInstructions > 0
        && stats.globalMemoryCoalescingEfficiencyPercent() > 0.0;
}

bool exactTile()
{
    return check(runMatrix(8, 8, 8), "8x8x8 matrix multiplication failed");
}

bool irregularDimensions()
{
    return check(runMatrix(10, 13, 11), "10x13x11 matrix multiplication failed");
}

bool kTail()
{
    return check(runMatrix(9, 7, 13), "9x7x13 matrix multiplication failed");
}

bool multipleBlocks()
{
    return check(runMatrix(17, 19, 10), "17x19x10 matrix multiplication failed");
}

} // namespace

int main()
{
    if (!exactTile()) return 1;
    if (!irregularDimensions()) return 2;
    if (!kTail()) return 3;
    if (!multipleBlocks()) return 4;
    return 0;
}
