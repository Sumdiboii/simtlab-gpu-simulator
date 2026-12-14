#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

using namespace simtlab;

namespace
{
bool singleBlockMatchesBlockExecution()
{
    const LaunchGeometry geometry({1, 1, 1}, {64, 1, 1});
    const auto program = parse("ADD r0, r0, 1\nEXIT");
    BlockExecutionState block(program, geometry, 0, 0);
    GridExecutionState grid(program, geometry, 0);
    block.run();
    grid.run();
    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
            if (grid.blockState(0).warpState(warp).lanes()[lane].general_purpose_registers[0]
                != block.warpState(warp).lanes()[lane].general_purpose_registers[0])
                return false;
    return grid.blockCount() == 1 && grid.terminated();
}

bool globalMemoryIsVisibleInBlockOrder()
{
    const LaunchGeometry geometry({3, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    const auto allocation = memory.allocate(sizeof(std::uint32_t));
    GridExecutionState grid(parse(
                                "LDG r0, [r1], 4\nSREG r2, CTAID.X\nADD r2, r2, 1\n"
                                "MUL r0, r0, r3\nADD r0, r0, r2\nSTG [r1], r0, 4\nEXIT"),
                            geometry, 0, &memory);
    for (std::size_t block = 0; block < grid.blockCount(); ++block)
        for (auto& lane : grid.blockState(block).warpState(0).lanes())
        {
            lane.general_purpose_registers[1] = allocation.base;
            lane.general_purpose_registers[3] = 10;
        }
    grid.run();
    return memory.load(allocation.base, 4) == 123;
}

bool blockLocalStateIsIndependent()
{
    const LaunchGeometry geometry({2, 1, 1}, {64, 1, 1});
    GridExecutionState grid(parse("SREG r0, CTAID.X\nSTS [r1], r0, 4\nBAR.SYNC 0\n"
                                  "LDS r2, [r1], 4\nEXIT"),
                            geometry, 4);
    for (std::size_t block = 0; block < grid.blockCount(); ++block)
        for (std::size_t warp = 0; warp < grid.blockState(block).warpCount(); ++warp)
            for (auto& lane : grid.blockState(block).warpState(warp).lanes())
                lane.general_purpose_registers[1] = 0;
    grid.run();
    for (std::size_t block = 0; block < grid.blockCount(); ++block)
    {
        if (grid.blockState(block).sharedMemory().load(0, 4) != block) return false;
        for (std::size_t warp = 0; warp < grid.blockState(block).warpCount(); ++warp)
            for (const auto& lane : grid.blockState(block).warpState(warp).lanes())
                if (lane.general_purpose_registers[2] != block) return false;
    }
    return true;
}

// Each block completes its own repeated barrier sequence, verifying sequential
// block execution and barrier completion. This does not establish behavior
// under concurrent inter-block barrier participation or independently prove
// barrier-object isolation.
bool blocksCompleteIndependentBarrierSequences()
{
    const LaunchGeometry geometry({2, 1, 1}, {64, 1, 1});
    GridExecutionState grid(parse("BAR.SYNC 0\nSREG r0, CTAID.X\nBAR.SYNC 0\n"
                                  "SREG r1, CTAID.X\nEXIT"),
                            geometry, 0);

    grid.blockState(0).run();
    for (const auto& warp : grid.blockState(1).warpState(0).lanes())
        if (warp.general_purpose_registers[0] != 0
            || warp.general_purpose_registers[1] != 0)
            return false;
    for (std::size_t warp = 0; warp < grid.blockState(0).warpCount(); ++warp)
        for (const auto& lane : grid.blockState(0).warpState(warp).lanes())
            if (lane.general_purpose_registers[0] != 0
                || lane.general_purpose_registers[1] != 0)
                return false;

    grid.blockState(1).run();
    for (std::size_t block = 0; block < grid.blockCount(); ++block)
        for (std::size_t warp = 0; warp < grid.blockState(block).warpCount(); ++warp)
            for (const auto& lane : grid.blockState(block).warpState(warp).lanes())
                if (lane.general_purpose_registers[0] != block
                    || lane.general_purpose_registers[1] != block)
                    return false;
    return true;
}

bool multidimensionalIdsAndPartialWarpsAreCorrect()
{
    const LaunchGeometry geometry({2, 2, 2}, {65, 1, 1});
    GridExecutionState grid(parse("SREG r0, CTAID.X\nSREG r1, CTAID.Y\nSREG r2, CTAID.Z\n"
                                  "SREG r3, WARPID\nSREG r4, LANEID\nSREG r5, TID.X\nEXIT"),
                            geometry, 0);
    for (std::size_t id = 0; id < grid.blockCount(); ++id)
        if (grid.blockState(id).warpCount() != 3
            || grid.blockState(id).warpState(2).activeMask() != 1)
            return false;
    grid.run();
    if (grid.blockCount() != 8) return false;
    for (std::size_t id = 0; id < grid.blockCount(); ++id)
    {
        const auto coordinate = geometry.blockCoordinates(id);
        const auto& block = grid.blockState(id);
        if (geometry.blockId(coordinate) != id || block.warpCount() != 3)
            return false;
        const auto& lane = block.warpState(2).lanes()[0].general_purpose_registers;
        if (lane[0] != coordinate.x || lane[1] != coordinate.y || lane[2] != coordinate.z
            || lane[3] != 2 || lane[4] != 0 || lane[5] != 64)
            return false;
    }
    return true;
}

bool rejectsInvalidBlockIdAndGeometry()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    try
    {
        GridExecutionState grid(parse("EXIT"), geometry, 0);
        (void)grid.blockState(1);
        return false;
    }
    catch (const std::out_of_range&) {}
    try
    {
        (void)LaunchGeometry({0, 1, 1}, {1, 1, 1});
        return false;
    }
    catch (const std::invalid_argument&) {}

    const LaunchGeometry oversized(
        {std::numeric_limits<std::uint32_t>::max(), 2, 1}, {1, 1, 1});
    try
    {
        GridExecutionState grid(parse("EXIT"), oversized, 0);
        (void)grid;
        return false;
    }
    catch (const std::out_of_range& error)
    {
        if (std::string(error.what()).find("grid block count") == std::string::npos)
            return false;
    }
    return true;
}
}

int main()
{
    if (!singleBlockMatchesBlockExecution()) return 1;
    if (!globalMemoryIsVisibleInBlockOrder()) return 2;
    if (!blockLocalStateIsIndependent()) return 3;
    if (!blocksCompleteIndependentBarrierSequences()) return 4;
    if (!multidimensionalIdsAndPartialWarpsAreCorrect()) return 5;
    if (!rejectsInvalidBlockIdAndGeometry()) return 6;
    return 0;
}
