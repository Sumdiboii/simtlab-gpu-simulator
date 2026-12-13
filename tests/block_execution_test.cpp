#include <simtlab/isa/block_execution.hpp>
#include <simtlab/isa/parser.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>

using namespace simtlab;

namespace
{
bool oneWarpAndGlobalMemory()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory globalMemory;
    const auto allocation = globalMemory.allocate(4);
    BlockExecutionState block(
        parse("STG [r1], r0, 4\nLDG r2, [r1], 4\nEXIT"),
        geometry, 0, 16, &globalMemory);
    if (block.warpCount() != 1 || block.terminated()) return false;

    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        auto& registers = block.warpState(0).lanes()[lane].general_purpose_registers;
        registers[0] = static_cast<std::uint32_t>(lane);
        registers[1] = allocation.base;
    }
    block.run();
    if (!block.terminated()) return false;
    for (const auto& lane : block.warpState(0).lanes())
        if (lane.general_purpose_registers[2] != 31) return false;
    return true;
}

bool roundRobinAndWarpLocalState()
{
    const LaunchGeometry geometry({1, 1, 1}, {64, 1, 1});
    BlockExecutionState ordered(
        parse("SREG r0, WARPID\nSTS [r1], r0, 4\nEXIT"), geometry, 0, 4);
    for (std::size_t warp = 0; warp < ordered.warpCount(); ++warp)
        for (auto& lane : ordered.warpState(warp).lanes())
            lane.general_purpose_registers[1] = 0;

    if (!ordered.stepRound()) return false;
    for (std::size_t warp = 0; warp < ordered.warpCount(); ++warp)
    {
        if (ordered.warpState(warp).pc() != 1) return false;
        for (const auto& lane : ordered.warpState(warp).lanes())
            if (lane.general_purpose_registers[0] != warp) return false;
    }
    if (!ordered.stepRound() || ordered.sharedMemory().load(0, 4) != 1) return false;
    for (std::size_t warp = 0; warp < ordered.warpCount(); ++warp)
        if (ordered.warpState(warp).pc() != 2) return false;
    ordered.run();
    if (!ordered.terminated()) return false;

    BlockExecutionState independent(
        parse("ADD r4, r4, 1\n@p0 ADD r5, r5, 1\nEXIT"),
        geometry, 0, 0);
    for (std::size_t warp = 0; warp < independent.warpCount(); ++warp)
    {
        for (auto& lane : independent.warpState(warp).lanes())
        {
            lane.general_purpose_registers[4] = warp == 0 ? 10 : 20;
            lane.general_purpose_registers[5] = 0;
            lane.predicate_registers[0] = warp == 0;
        }
    }
    independent.run();
    for (const auto& lane : independent.warpState(0).lanes())
        if (lane.general_purpose_registers[4] != 11
            || lane.general_purpose_registers[5] != 1)
            return false;
    for (const auto& lane : independent.warpState(1).lanes())
        if (lane.general_purpose_registers[4] != 21
            || lane.general_purpose_registers[5] != 0)
            return false;
    return true;
}

bool partialFinalWarpIndexing()
{
    const LaunchGeometry geometry({1, 1, 1}, {65, 1, 1});
    BlockExecutionState block(
        parse("SREG r0, WARPID\nSREG r1, LANEID\nSREG r2, TID.X\nEXIT"),
        geometry, 0, 0);
    if (block.warpCount() != 3
        || block.warpState(0).activeMask() != 0xffffffffu
        || block.warpState(1).activeMask() != 0xffffffffu
        || block.warpState(2).activeMask() != 1)
        return false;

    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (auto& lane : block.warpState(warp).lanes())
            lane.general_purpose_registers[0] = 0xdeadbeefu;
    block.run();

    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
    {
        const std::size_t liveLanes = warp < 2 ? WARP_SIZE : 1;
        for (std::size_t lane = 0; lane < liveLanes; ++lane)
        {
            const auto& registers = block.warpState(warp).lanes()[lane].general_purpose_registers;
            if (registers[0] != warp || registers[1] != lane
                || registers[2] != warp * WARP_SIZE + lane)
                return false;
        }
        for (std::size_t lane = liveLanes; lane < WARP_SIZE; ++lane)
            if (block.warpState(warp).lanes()[lane].general_purpose_registers[0]
                != 0xdeadbeefu)
                return false;
    }
    return block.terminated();
}

bool sharedMemoryAndRepeatedBarriers()
{
    const LaunchGeometry geometry({1, 1, 1}, {96, 1, 1});
    BlockExecutionState block(parse(
        "SREG r0, WARPID\nSTS [r1], r0, 4\nBAR.SYNC 0\n"
        "LDS r2, [r1], 4\nBAR.SYNC 0\nEXIT"), geometry, 0, 4);
    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (auto& lane : block.warpState(warp).lanes())
            lane.general_purpose_registers[1] = 0;

    block.run();
    if (!block.terminated() || block.sharedMemory().load(0, 4) != 2) return false;
    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (const auto& lane : block.warpState(warp).lanes())
            if (lane.general_purpose_registers[2] != 2) return false;
    return true;
}

bool staggeredBarrierArrival()
{
    const LaunchGeometry geometry({1, 1, 1}, {64, 1, 1});
    BlockExecutionState block(parse(
        "@p0 JMP barrier\nADD r4, r4, 1\nbarrier:\nBAR.SYNC 0\n"
        "ADD r5, r5, 1\nEXIT"), geometry, 0, 0);
    for (auto& lane : block.warpState(0).lanes())
    {
        lane.predicate_registers[0] = true;
        lane.general_purpose_registers[4] = 0;
        lane.general_purpose_registers[5] = 10;
    }
    for (auto& lane : block.warpState(1).lanes())
    {
        lane.predicate_registers[0] = false;
        lane.general_purpose_registers[4] = 0;
        lane.general_purpose_registers[5] = 10;
    }

    if (!block.stepRound()
        || block.warpState(0).pc() != 2
        || block.warpState(1).pc() != 1)
        return false;

    if (!block.stepRound()
        || !block.warpState(0).barrierBlocked()
        || block.warpState(0).pc() != 2
        || block.warpState(1).barrierBlocked()
        || block.warpState(1).pc() != 2)
        return false;
    for (const auto& lane : block.warpState(0).lanes())
        if (lane.general_purpose_registers[4] != 0
            || lane.general_purpose_registers[5] != 10)
            return false;
    for (const auto& lane : block.warpState(1).lanes())
        if (lane.general_purpose_registers[4] != 1
            || lane.general_purpose_registers[5] != 10)
            return false;

    if (!block.stepRound()
        || block.warpState(0).barrierBlocked()
        || block.warpState(1).barrierBlocked()
        || block.warpState(0).pc() != 3
        || block.warpState(1).pc() != 3)
        return false;
    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (const auto& lane : block.warpState(warp).lanes())
            if (lane.general_purpose_registers[5] != 10) return false;

    if (!block.stepRound()
        || block.warpState(0).pc() != 4
        || block.warpState(1).pc() != 4)
        return false;
    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (const auto& lane : block.warpState(warp).lanes())
            if (lane.general_purpose_registers[5] != 11) return false;

    block.run();
    return block.terminated();
}

bool terminatedWarpIsSkipped()
{
    const LaunchGeometry geometry({1, 1, 1}, {64, 1, 1});
    BlockExecutionState block(
        parse("@p0 EXIT\nADD r4, r4, 1\nEXIT"), geometry, 0, 0);
    for (auto& lane : block.warpState(0).lanes())
    {
        lane.predicate_registers[0] = true;
        lane.general_purpose_registers[4] = 10;
    }
    for (auto& lane : block.warpState(1).lanes())
    {
        lane.predicate_registers[0] = false;
        lane.general_purpose_registers[4] = 20;
    }

    if (!block.stepRound() || !block.warpState(0).terminated()
        || block.warpState(1).terminated() || block.warpState(1).pc() != 1)
        return false;
    if (!block.stepRound() || block.warpState(0).lanes()[0].general_purpose_registers[4] != 10
        || block.warpState(1).lanes()[0].general_purpose_registers[4] != 21)
        return false;
    block.run();
    return block.terminated();
}

bool reportsBarrierDeadlock()
{
    const LaunchGeometry geometry({1, 1, 1}, {64, 1, 1});
    BlockExecutionState block(
        parse("@p0 JMP done\nBAR.SYNC 0\ndone:\nEXIT"), geometry, 0, 0);
    for (auto& lane : block.warpState(0).lanes())
        lane.predicate_registers[0] = false;
    for (auto& lane : block.warpState(1).lanes())
        lane.predicate_registers[0] = true;

    if (!block.stepRound()) return false;
    try
    {
        (void)block.stepRound();
    }
    catch (const std::runtime_error& error)
    {
        return std::string(error.what()).find("barrier deadlock") != std::string::npos;
    }
    return false;
}

bool rejectsInvalidBlockId()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    try
    {
        BlockExecutionState block(parse("EXIT"), geometry, 1, 0);
        return false;
    }
    catch (const std::out_of_range&)
    {
        return true;
    }
}
}

int main()
{
    if (!oneWarpAndGlobalMemory()) return 1;
    if (!roundRobinAndWarpLocalState()) return 2;
    if (!partialFinalWarpIndexing()) return 3;
    if (!sharedMemoryAndRepeatedBarriers()) return 4;
    if (!staggeredBarrierArrival()) return 5;
    if (!terminatedWarpIsSkipped()) return 6;
    if (!reportsBarrierDeadlock()) return 7;
    if (!rejectsInvalidBlockId()) return 8;
    return 0;
}
