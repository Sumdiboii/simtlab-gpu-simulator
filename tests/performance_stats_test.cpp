#include <simtlab/performance_stats.hpp>
#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>
#include <simtlab/memory/global_memory.hpp>
#include <simtlab/memory/shared_memory.hpp>

#include <cmath>
#include <cstdint>
#include <exception>
#include <array>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>

using namespace simtlab;

static_assert(std::is_default_constructible_v<PerformanceStats>);
static_assert(std::is_copy_constructible_v<PerformanceStats>);
static_assert(std::is_copy_assignable_v<PerformanceStats>);
static_assert(std::is_move_constructible_v<PerformanceStats>);
static_assert(std::is_move_assignable_v<PerformanceStats>);

bool defaultInitialization()
{
    const PerformanceStats stats{};
    return stats.instructionsExecuted == 0 && stats.laneExecutions == 0
        && stats.availableLaneOpportunities == 0 && stats.arithmeticInstructions == 0
        && stats.simulatedCycles == 0
        && stats.comparisonInstructions == 0 && stats.memoryInstructions == 0
        && stats.controlFlowInstructions == 0
        && stats.synchronizationInstructions == 0
        && stats.specialRegisterInstructions == 0
        && stats.globalLoadInstructions == 0
        && stats.globalStoreInstructions == 0
        && stats.globalMemoryBytesRequested == 0
        && stats.globalMemorySegmentTransactions == 0
        && stats.globalMemoryDistinctRequestedBytes == 0
        && stats.globalMemoryIdealSegmentTransactions == 0
        && stats.globalMemoryCoalescingEfficiencyPercent() == 0.0
        && stats.sharedLoadInstructions == 0
        && stats.sharedStoreInstructions == 0
        && stats.sharedMemoryBankAccesses == 0
        && stats.sharedMemoryBankRequests == 0
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0
        && stats.sharedMemoryBankConflictRatePercent() == 0.0
        && stats.warpActiveLaneUtilizationPercent() == 0.0;
}

bool globalMemoryRequestCounters()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    const auto allocation = memory.allocate(512);
    PerformanceStats stats;
    ExecutionState state(parse(
        "LDG r0, [r1], 1\n"
        "LDG r2, [r1], 2\n"
        "LDG r3, [r1], 4\n"
        "EXIT"),
        WarpLaunchContext(geometry, 0, 0), &memory, nullptr, nullptr, &stats);
    for (auto& lane : state.lanes())
        lane.general_purpose_registers[1] = allocation.base;

    state.step();
    state.step();
    state.step();
    return stats.globalLoadInstructions == 3
        && stats.globalStoreInstructions == 0
        && stats.globalMemoryBytesRequested == 32 * (1 + 2 + 4)
        && stats.globalMemorySegmentTransactions == 3
        && stats.globalMemoryDistinctRequestedBytes == 1 + 2 + 4
        && stats.globalMemoryIdealSegmentTransactions == 3;
}

bool globalMemorySegmentUnionsAndEfficiency()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});

    GlobalMemory packedMemory;
    const auto packedAllocation = packedMemory.allocate(256);
    PerformanceStats packedStats;
    ExecutionState packed(parse("LDG r0, [r1], 4\nEXIT"),
                          WarpLaunchContext(geometry, 0, 0), &packedMemory, nullptr, nullptr,
                          &packedStats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        packed.lanes()[lane].general_purpose_registers[1] =
            packedAllocation.base + static_cast<GlobalAddress>(lane * 4);
    packed.step();
    if (packedStats.globalMemoryBytesRequested != 128
        || packedStats.globalMemoryDistinctRequestedBytes != 128
        || packedStats.globalMemorySegmentTransactions != 1
        || packedStats.globalMemoryIdealSegmentTransactions != 1
        || packedStats.globalMemoryCoalescingEfficiencyPercent() != 100.0)
        return false;

    GlobalMemory inefficientMemory;
    const auto inefficientAllocation = inefficientMemory.allocate(32 * 128 + 4);
    PerformanceStats inefficientStats;
    ExecutionState inefficient(parse("LDG r0, [r1], 4\nEXIT"),
                               WarpLaunchContext(geometry, 0, 0), &inefficientMemory,
                               nullptr, nullptr, &inefficientStats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        inefficient.lanes()[lane].general_purpose_registers[1] =
            inefficientAllocation.base + static_cast<GlobalAddress>(lane * 128);
    inefficient.step();
    if (inefficientStats.globalMemorySegmentTransactions != WARP_SIZE
        || inefficientStats.globalMemoryIdealSegmentTransactions != 1
        || !(inefficientStats.globalMemoryCoalescingEfficiencyPercent() < 100.0))
        return false;

    GlobalMemory crossingMemory;
    const auto crossingAllocation = crossingMemory.allocate(256);
    PerformanceStats crossingStats;
    ExecutionState crossing(parse("LDG r0, [r1], 4\nEXIT"),
                            WarpLaunchContext(geometry, 0, 0), &crossingMemory, nullptr,
                            nullptr, &crossingStats);
    for (auto& lane : crossing.lanes())
        lane.general_purpose_registers[1] = crossingAllocation.base + 127;
    crossing.step();
    return crossingStats.globalMemoryBytesRequested == 128
        && crossingStats.globalMemoryDistinctRequestedBytes == 4
        && crossingStats.globalMemorySegmentTransactions == 2
        && crossingStats.globalMemoryIdealSegmentTransactions == 1;
}

bool duplicateOverlappingAndPredicatedRequests()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    const auto allocation = memory.allocate(256);
    PerformanceStats stats;
    ExecutionState state(parse("@p0 LDG r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), &memory, nullptr, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].general_purpose_registers[1] =
            allocation.base + static_cast<GlobalAddress>(lane < 2 ? lane * 2 : 0);
        state.lanes()[lane].predicate_registers[0] = lane < 2;
    }
    state.step();
    return stats.globalMemoryBytesRequested == 8
        && stats.globalMemoryDistinctRequestedBytes == 6
        && stats.globalMemorySegmentTransactions == 1
        && stats.globalMemoryIdealSegmentTransactions == 1
        && stats.globalMemoryCoalescingEfficiencyPercent() == 100.0;
}

bool opcodeLatencyMapping()
{
    return instructionLatency(Opcode::ADD) == 1
        && instructionLatency(Opcode::SUB) == 1
        && instructionLatency(Opcode::FADD) == 1
        && instructionLatency(Opcode::AND) == 1
        && instructionLatency(Opcode::OR) == 1
        && instructionLatency(Opcode::SHL) == 1
        && instructionLatency(Opcode::SHR) == 1
        && instructionLatency(Opcode::MUL) == 2
        && instructionLatency(Opcode::FMUL) == 2
        && instructionLatency(Opcode::FMA) == 2
        && instructionLatency(Opcode::MMA_M16N16K16) == 4
        && instructionLatency(Opcode::SETP_EQ) == 1
        && instructionLatency(Opcode::SETP_FGE) == 1
        && instructionLatency(Opcode::LDG) == 1
        && instructionLatency(Opcode::STG) == 1
        && instructionLatency(Opcode::LDS) == 1
        && instructionLatency(Opcode::STS) == 1
        && instructionLatency(Opcode::BRA) == 1
        && instructionLatency(Opcode::JMP) == 1
        && instructionLatency(Opcode::EXIT) == 1
        && instructionLatency(Opcode::BAR_SYNC) == 1
        && instructionLatency(Opcode::SREG) == 1;
}

bool counterUpdatesAndUtilization()
{
    PerformanceStats stats;
    stats.recordInstruction(PerformanceInstructionCategory::Arithmetic, WARP_SIZE);
    stats.recordInstruction(PerformanceInstructionCategory::ControlFlow, 16);
    stats.recordInstruction(PerformanceInstructionCategory::Memory, 0);
    if (stats.instructionsExecuted != 3 || stats.laneExecutions != 48
        || stats.availableLaneOpportunities != 3 * WARP_SIZE
        || stats.arithmeticInstructions != 1 || stats.controlFlowInstructions != 1
        || stats.memoryInstructions != 1)
        return false;
    return std::abs(stats.warpActiveLaneUtilizationPercent() - 50.0) < 1e-12;
}

bool everyOpcodeHasItsDeclaredCategory()
{
    const std::array arithmetic = {Opcode::ADD, Opcode::SUB, Opcode::MUL, Opcode::FADD,
        Opcode::FMUL, Opcode::FMA, Opcode::AND, Opcode::OR, Opcode::SHL, Opcode::SHR,
        Opcode::MMA_M16N16K16};
    const std::array comparison = {Opcode::SETP_EQ, Opcode::SETP_NE, Opcode::SETP_LT,
        Opcode::SETP_LE, Opcode::SETP_GT, Opcode::SETP_GE, Opcode::SETP_FEQ,
        Opcode::SETP_FNE, Opcode::SETP_FLT, Opcode::SETP_FLE, Opcode::SETP_FGT,
        Opcode::SETP_FGE};
    const std::array memory = {Opcode::LDG, Opcode::STG, Opcode::LDS, Opcode::STS};
    const std::array controlFlow = {Opcode::BRA, Opcode::JMP, Opcode::EXIT};

    for (const auto opcode : arithmetic)
        if (classifyPerformanceInstruction(opcode) != PerformanceInstructionCategory::Arithmetic)
            return false;
    for (const auto opcode : comparison)
        if (classifyPerformanceInstruction(opcode) != PerformanceInstructionCategory::Comparison)
            return false;
    for (const auto opcode : memory)
        if (classifyPerformanceInstruction(opcode) != PerformanceInstructionCategory::Memory)
            return false;
    for (const auto opcode : controlFlow)
        if (classifyPerformanceInstruction(opcode) != PerformanceInstructionCategory::ControlFlow)
            return false;
    return classifyPerformanceInstruction(Opcode::BAR_SYNC)
            == PerformanceInstructionCategory::Synchronization
        && classifyPerformanceInstruction(Opcode::SREG)
            == PerformanceInstructionCategory::SpecialRegister;
}

bool validationFailureDoesNotIssue()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    auto program = parse("ADD r0, r0, 1");
    program.instructions[0].operands[2] = MemoryWidth::WORD;
    PerformanceStats stats;
    ExecutionState state(std::move(program), geometry, 0, 0, &stats);
    try
    {
        state.step();
    }
    catch (const std::runtime_error&)
    {
        return stats.instructionsExecuted == 0 && stats.laneExecutions == 0
            && stats.availableLaneOpportunities == 0 && stats.simulatedCycles == 0;
    }
    return false;
}

bool postIssueRuntimeFailureIsCounted()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    ExecutionState state(parse("SREG r0, LANEID"), geometry, 0, 0, &stats);
    try
    {
        state.step();
    }
    catch (const std::runtime_error&)
    {
        return stats.instructionsExecuted == 1 && stats.laneExecutions == WARP_SIZE
            && stats.availableLaneOpportunities == WARP_SIZE
            && stats.simulatedCycles == 1
            && stats.specialRegisterInstructions == 1;
    }
    return false;
}

bool executionStateCountsPredicationAndCategories()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    ExecutionState state(parse("@p0 ADD r0, r0, 1\nEXIT"), geometry, 0, 0, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].predicate_registers[0] = lane < WARP_SIZE / 2;

    state.step();
    if (stats.instructionsExecuted != 1 || stats.laneExecutions != WARP_SIZE / 2
        || stats.availableLaneOpportunities != WARP_SIZE
        || stats.simulatedCycles != 1
        || stats.arithmeticInstructions != 1
        || stats.controlFlowInstructions != 0)
        return false;
    state.step();
    return stats.instructionsExecuted == 2
        && stats.laneExecutions == WARP_SIZE + WARP_SIZE / 2
        && stats.availableLaneOpportunities == 2 * WARP_SIZE
        && stats.simulatedCycles == 2
        && stats.controlFlowInstructions == 1;
}

bool gridAggregatesIntoCallerOwnedStats()
{
    const LaunchGeometry geometry({2, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    GridExecutionState grid(parse("ADD r0, r0, 1\nEXIT"), geometry, 0, nullptr, &stats);
    grid.run();
    return stats.instructionsExecuted == 4 && stats.laneExecutions == 4 * WARP_SIZE
        && stats.availableLaneOpportunities == 4 * WARP_SIZE
        && stats.simulatedCycles == 4
        && stats.arithmeticInstructions == 2 * 1
        && stats.controlFlowInstructions == 2;
}

bool partialWarpUsesFixedLatency()
{
    const LaunchGeometry geometry({1, 1, 1}, {65, 1, 1});
    PerformanceStats stats;
    BlockExecutionState block(parse("EXIT"), geometry, 0, 0, nullptr, &stats);
    block.run();
    return stats.instructionsExecuted == 3 && stats.laneExecutions == 65
        && stats.availableLaneOpportunities == 3 * WARP_SIZE
        && stats.simulatedCycles == 3;
}

bool barrierWaitingDoesNotAddCycles()
{
    const LaunchGeometry geometry({1, 1, 1}, {64, 1, 1});
    BlockSynchronization synchronization(0, 2);
    PerformanceStats stats;
    const auto program = parse("BAR.SYNC 0\nEXIT");
    ExecutionState first(program, WarpLaunchContext(geometry, 0, 0), nullptr, nullptr,
                         &synchronization, &stats);
    ExecutionState second(program, WarpLaunchContext(geometry, 0, 1), nullptr, nullptr,
                          &synchronization);
    first.step();
    if (stats.simulatedCycles != 1 || !first.barrierBlocked())
        return false;
    first.step();
    return stats.simulatedCycles == 1 && first.barrierBlocked();
}

bool zeroInstructionGridHasZeroCycles()
{
    const LaunchGeometry geometry({2, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    GridExecutionState grid(parse(""), geometry, 0, nullptr, &stats);
    grid.run();
    return stats.instructionsExecuted == 0 && stats.simulatedCycles == 0;
}

bool partialWarpExcludesInactiveMemoryLanes()
{
    const LaunchGeometry geometry({1, 1, 1}, {65, 1, 1});
    GlobalMemory memory;
    const auto allocation = memory.allocate(65 * 4);
    PerformanceStats stats;
    BlockExecutionState block(
        parse("LDG r0, [r1], 4\nEXIT"), geometry, 0, 0, &memory, &stats);
    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
            block.warpState(warp).lanes()[lane].general_purpose_registers[1] =
                allocation.base + static_cast<GlobalAddress>((warp * WARP_SIZE + lane) * 4);
    block.run();
    return stats.globalLoadInstructions == 3
        && stats.globalMemoryBytesRequested == 65 * 4
        && stats.globalMemoryDistinctRequestedBytes == 65 * 4
        && stats.globalMemorySegmentTransactions == 3
        && stats.globalMemoryIdealSegmentTransactions == 3;
}

bool gridAggregatesGlobalLoadAndStoreStatistics()
{
    const LaunchGeometry geometry({2, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    const auto allocation = memory.allocate(256);
    PerformanceStats stats;
    GridExecutionState grid(parse(
        "LDG r0, [r1], 4\n"
        "STG [r1], r0, 4\n"
        "EXIT"),
        geometry, 0, &memory, &stats);
    for (std::size_t blockId = 0; blockId < grid.blockCount(); ++blockId)
        for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
            grid.blockState(blockId).warpState(0).lanes()[lane].general_purpose_registers[1] =
                allocation.base + static_cast<GlobalAddress>(blockId * 128 + lane * 4);
    grid.run();
    return stats.globalLoadInstructions == 2 && stats.globalStoreInstructions == 2
        && stats.globalMemoryBytesRequested == 2 * 2 * 128
        && stats.globalMemoryDistinctRequestedBytes == 2 * 2 * 128
        && stats.globalMemorySegmentTransactions == 4
        && stats.globalMemoryIdealSegmentTransactions == 4
        && stats.globalMemoryCoalescingEfficiencyPercent() == 100.0;
}

bool addressFailureDoesNotPartiallyUpdateGlobalStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    PerformanceStats stats;
    ExecutionState state(parse("LDG r0, [r1-1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), &memory, nullptr, nullptr, &stats);
    for (auto& lane : state.lanes()) lane.general_purpose_registers[1] = 0;
    try
    {
        state.step();
    }
    catch (const std::exception&)
    {
        return stats.instructionsExecuted == 1 && stats.simulatedCycles == 1
            && stats.globalLoadInstructions == 0
            && stats.globalMemoryBytesRequested == 0
            && stats.globalMemorySegmentTransactions == 0;
    }
    return false;
}

bool memoryFailureRetainsGlobalStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    PerformanceStats stats;
    ExecutionState state(parse("LDG r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), &memory, nullptr, nullptr, &stats);
    for (auto& lane : state.lanes()) lane.general_purpose_registers[1] = 0;
    try
    {
        state.step();
    }
    catch (const std::exception&)
    {
        return stats.instructionsExecuted == 1 && stats.simulatedCycles == 1
            && stats.globalLoadInstructions == 1
            && stats.globalMemoryBytesRequested == 32 * 4
            && stats.globalMemoryDistinctRequestedBytes == 4
            && stats.globalMemorySegmentTransactions == 1
            && stats.globalMemoryIdealSegmentTransactions == 1;
    }
    return false;
}

bool singleParticipatingLaneFourByteLoad()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    const auto allocation = memory.allocate(16);
    PerformanceStats stats;
    ExecutionState state(parse("@p0 LDG r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), &memory, nullptr, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].predicate_registers[0] = lane == 0;
        state.lanes()[lane].general_purpose_registers[1] = allocation.base;
    }
    state.step();
    return stats.globalLoadInstructions == 1
        && stats.globalMemoryBytesRequested == 4
        && stats.globalMemoryDistinctRequestedBytes == 4
        && stats.globalMemorySegmentTransactions == 1
        && stats.globalMemoryIdealSegmentTransactions == 1
        && stats.globalMemoryCoalescingEfficiencyPercent() == 100.0;
}

bool storeBatchFailureRetainsGlobalStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    const auto allocation = memory.allocate(16);
    PerformanceStats stats;
    ExecutionState state(parse("STG [r1], r2, 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), &memory, nullptr, nullptr, &stats);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = allocation.base;
        lane.general_purpose_registers[2] = 0x12345678u;
    }
    state.lanes().back().general_purpose_registers[1] = allocation.base + 15;

    try
    {
        state.step();
        return false;
    }
    catch (const std::out_of_range& error)
    {
        if (std::string(error.what()).find("outside allocation") == std::string::npos)
            return false;
    }
    return stats.instructionsExecuted == 1
        && stats.laneExecutions == WARP_SIZE
        && stats.simulatedCycles == 1
        && stats.globalStoreInstructions == 1
        && stats.globalMemoryBytesRequested == WARP_SIZE * 4
        && stats.globalMemoryDistinctRequestedBytes == 8
        && stats.globalMemorySegmentTransactions == 1
        && stats.globalMemoryIdealSegmentTransactions == 1;
}

bool loadFailurePrecedesLaterAddressFailure()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    GlobalMemory memory;
    PerformanceStats stats;
    ExecutionState state(parse("@p0 LDG r0, [r1-1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), &memory, nullptr, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].predicate_registers[0] = lane < 2;
        state.lanes()[lane].general_purpose_registers[1] = lane == 0 ? 1 : 0;
    }

    try
    {
        state.step();
        return false;
    }
    catch (const std::out_of_range& error)
    {
        if (std::string(error.what()).find("does not belong to an allocation")
            == std::string::npos)
            return false;
    }
    return stats.instructionsExecuted == 1 && stats.laneExecutions == 2
        && stats.simulatedCycles == 1 && stats.globalLoadInstructions == 0
        && stats.globalMemoryBytesRequested == 0
        && stats.globalMemoryDistinctRequestedBytes == 0
        && stats.globalMemorySegmentTransactions == 0
        && stats.globalMemoryIdealSegmentTransactions == 0;
}

bool zeroParticipationSkipsGlobalMemoryStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    ExecutionState state(parse(
        "@p0 LDG r0, [r1], 4\n"
        "@p0 STG [r1], r2, 4\n"
        "EXIT"), geometry, 0, 0, &stats);
    for (auto& lane : state.lanes()) lane.predicate_registers[0] = false;

    state.step();
    state.step();
    return stats.instructionsExecuted == 2
        && stats.laneExecutions == 0
        && stats.availableLaneOpportunities == 2 * WARP_SIZE
        && stats.simulatedCycles == 2
        && stats.globalLoadInstructions == 0
        && stats.globalStoreInstructions == 0
        && stats.globalMemoryBytesRequested == 0
        && stats.globalMemoryDistinctRequestedBytes == 0
        && stats.globalMemorySegmentTransactions == 0
        && stats.globalMemoryIdealSegmentTransactions == 0
        && stats.sharedLoadInstructions == 0
        && stats.sharedStoreInstructions == 0
        && stats.sharedMemoryBankAccesses == 0
        && stats.sharedMemoryBankRequests == 0
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0;
}

bool sharedConflictFreeAccesses()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(256);
    PerformanceStats stats;
    ExecutionState state(parse("LDS r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].general_purpose_registers[1] = static_cast<std::uint32_t>(lane * 4);
    state.step();
    return stats.sharedLoadInstructions == 1
        && stats.sharedStoreInstructions == 0
        && stats.sharedMemoryBankAccesses == 32
        && stats.sharedMemoryBankRequests == 32
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0
        && stats.sharedMemoryBankConflictRatePercent() == 0.0;
}

bool sharedDistinctWordsConflictInOneBank()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(32 * 128 + 4);
    PerformanceStats stats;
    ExecutionState state(parse("LDS r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].general_purpose_registers[1] =
            static_cast<std::uint32_t>(lane * 128);
    state.step();
    return stats.sharedMemoryBankAccesses == 1
        && stats.sharedMemoryBankRequests == 32
        && stats.sharedMemoryBankConflicts == 1
        && stats.sharedMemoryBankConflictRequests == 31
        && stats.sharedMemoryBankConflictRatePercent() == 96.875;
}

bool sharedBroadcastIsNotAConflict()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(16);
    PerformanceStats stats;
    ExecutionState state(parse("LDS r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (auto& lane : state.lanes()) lane.general_purpose_registers[1] = 0;
    state.step();
    return stats.sharedMemoryBankAccesses == 1
        && stats.sharedMemoryBankRequests == 1
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0;
}

bool sharedDuplicateAndDistinctWordsAreSeparated()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(256);
    PerformanceStats stats;
    ExecutionState state(parse("@p0 LDS r0, [r1-1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].predicate_registers[0] = lane < 3;
        state.lanes()[lane].general_purpose_registers[1] = lane < 2 ? 1 : 129;
        if (lane >= 3) state.lanes()[lane].general_purpose_registers[1] = 0;
    }
    state.step();
    return stats.sharedLoadInstructions == 1
        && stats.sharedStoreInstructions == 0
        && stats.sharedMemoryBankAccesses == 1
        && stats.sharedMemoryBankRequests == 2
        && stats.sharedMemoryBankConflicts == 1
        && stats.sharedMemoryBankConflictRequests == 1
        && stats.sharedMemoryBankConflictRatePercent() == 50.0;
}

bool sharedStoreConflictAccounting()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(32 * 128 + 4);
    PerformanceStats stats;
    ExecutionState state(parse("STS [r1], r2, 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].general_purpose_registers[1] =
            static_cast<std::uint32_t>(lane * 128);
        state.lanes()[lane].general_purpose_registers[2] = 0x12340000u;
    }
    state.step();
    return stats.sharedLoadInstructions == 0
        && stats.sharedStoreInstructions == 1
        && stats.sharedMemoryBankAccesses == 1
        && stats.sharedMemoryBankRequests == 32
        && stats.sharedMemoryBankConflicts == 1
        && stats.sharedMemoryBankConflictRequests == 31;
}

bool sharedUnalignedAccessUsesStartingBankWord()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(16);
    PerformanceStats stats;
    ExecutionState state(parse("@p0 LDS r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].predicate_registers[0] = lane < 2;
        state.lanes()[lane].general_purpose_registers[1] = lane == 0 ? 3 : 4;
    }
    state.step();
    return stats.sharedMemoryBankAccesses == 2
        && stats.sharedMemoryBankRequests == 2
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0;
}

bool zeroParticipationSkipsSharedMemoryStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    ExecutionState state(parse(
        "@p0 LDS r0, [r1], 4\n"
        "@p0 STS [r1], r2, 4\n"
        "EXIT"), geometry, 0, 0, &stats);
    for (auto& lane : state.lanes())
    {
        lane.predicate_registers[0] = false;
        lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();
    }

    state.step();
    state.step();
    return stats.instructionsExecuted == 2
        && stats.laneExecutions == 0
        && stats.availableLaneOpportunities == 2 * WARP_SIZE
        && stats.simulatedCycles == 2
        && stats.sharedLoadInstructions == 0
        && stats.sharedStoreInstructions == 0
        && stats.sharedMemoryBankAccesses == 0
        && stats.sharedMemoryBankRequests == 0
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0
        && stats.sharedMemoryBankConflictRatePercent() == 0.0;
}

bool sharedPartialWarpExcludesInactiveLanes()
{
    const LaunchGeometry geometry({1, 1, 1}, {65, 1, 1});
    SharedMemory shared(512);
    PerformanceStats stats;
    BlockExecutionState block(parse("LDS r0, [r1], 4\nEXIT"), geometry, 0, 512,
                              nullptr, &stats);
    for (std::size_t warp = 0; warp < block.warpCount(); ++warp)
        for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
            block.warpState(warp).lanes()[lane].general_purpose_registers[1] =
                static_cast<std::uint32_t>((warp * WARP_SIZE + lane) * 4);
    block.run();
    return stats.sharedLoadInstructions == 3
        && stats.sharedMemoryBankAccesses == 65
        && stats.sharedMemoryBankRequests == 65
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0;
}

bool sharedMultiWarpAggregation()
{
    const LaunchGeometry geometry({1, 1, 1}, {64, 1, 1});
    PerformanceStats stats;
    BlockExecutionState block(parse("LDS r0, [r1], 4\nEXIT"), geometry, 0, 4096,
                              nullptr, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        block.warpState(0).lanes()[lane].general_purpose_registers[1] =
            static_cast<std::uint32_t>(lane * 4);
        block.warpState(1).lanes()[lane].general_purpose_registers[1] =
            static_cast<std::uint32_t>(lane * 128);
    }
    block.run();
    return stats.sharedLoadInstructions == 2
        && stats.sharedMemoryBankAccesses == 33
        && stats.sharedMemoryBankRequests == 64
        && stats.sharedMemoryBankConflicts == 1
        && stats.sharedMemoryBankConflictRequests == 31;
}

bool sharedGridAggregation()
{
    const LaunchGeometry geometry({2, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    GridExecutionState grid(parse(
        "LDS r0, [r1], 4\n"
        "STS [r1], r0, 4\n"
        "EXIT"), geometry, 256, nullptr, &stats);
    for (std::size_t blockId = 0; blockId < grid.blockCount(); ++blockId)
        for (auto& lane : grid.blockState(blockId).warpState(0).lanes())
            lane.general_purpose_registers[1] = 0;
    grid.run();
    return stats.sharedLoadInstructions == 2
        && stats.sharedStoreInstructions == 2
        && stats.sharedMemoryBankAccesses == 4
        && stats.sharedMemoryBankRequests == 4
        && stats.sharedMemoryBankConflicts == 0
        && stats.sharedMemoryBankConflictRequests == 0;
}

bool sharedLdsAddressFailureDoesNotCommitStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(16);
    PerformanceStats stats;
    ExecutionState state(parse("LDS r0, [r1-1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[0] = 0xabcdef01u;
    }
    try
    {
        state.step();
        return false;
    }
    catch (const std::exception&)
    {
        return stats.instructionsExecuted == 1 && stats.simulatedCycles == 1
            && stats.sharedLoadInstructions == 0
            && stats.sharedMemoryBankRequests == 0
            && state.lanes()[0].general_purpose_registers[0] == 0xabcdef01u;
    }
}

bool sharedLdsRangeFailureDoesNotCommitStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(16);
    PerformanceStats stats;
    ExecutionState state(parse("LDS r0, [r1], 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[0] = 0xabcdef01u;
    }
    state.lanes()[1].general_purpose_registers[1] = 15;
    try
    {
        state.step();
        return false;
    }
    catch (const std::out_of_range&)
    {
        return stats.sharedLoadInstructions == 0
            && stats.sharedMemoryBankRequests == 0
            && state.lanes()[0].general_purpose_registers[0] == 0xabcdef01u;
    }
}

bool sharedStsAddressFailureDoesNotCommitStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(16);
    PerformanceStats stats;
    ExecutionState state(parse("STS [r1-1], r2, 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[2] = 0x12345678u;
    }
    try
    {
        state.step();
        return false;
    }
    catch (const std::exception&)
    {
        return stats.instructionsExecuted == 1 && stats.simulatedCycles == 1
            && stats.sharedStoreInstructions == 0
            && stats.sharedMemoryBankRequests == 0;
    }
}

bool sharedStsBatchFailureRetainsStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    SharedMemory shared(16);
    for (SharedAddress address = 0; address < shared.capacity(); ++address)
        shared.store(address, 0x5a, 1);
    PerformanceStats stats;
    ExecutionState state(parse("STS [r1], r2, 4\nEXIT"),
                         WarpLaunchContext(geometry, 0, 0), nullptr, &shared, nullptr, &stats);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[2] = 0x12345678u;
    }
    state.lanes().back().general_purpose_registers[1] = 15;
    try
    {
        state.step();
        return false;
    }
    catch (const std::out_of_range&)
    {
        for (SharedAddress address = 0; address < shared.capacity(); ++address)
            if (shared.load(address, 1) != 0x5a) return false;
        return stats.instructionsExecuted == 1 && stats.simulatedCycles == 1
            && stats.sharedStoreInstructions == 1
            && stats.sharedMemoryBankAccesses == 2
            && stats.sharedMemoryBankRequests == 2
            && stats.sharedMemoryBankConflicts == 0
            && stats.sharedMemoryBankConflictRequests == 0;
    }
}

bool conditionalBranchOutcomeStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    const auto branchProgram = parse(
        "@p0 BRA taken, reconv\n"
        "EXIT\n"
        "taken:\n"
        "EXIT\n"
        "reconv:\n"
        "EXIT");

    PerformanceStats takenStats;
    ExecutionState taken(branchProgram, geometry, 0, 0, &takenStats);
    for (auto& lane : taken.lanes()) lane.predicate_registers[0] = true;
    taken.step();
    if (takenStats.conditionalBranchInstructions != 1
        || takenStats.uniformTakenBranches != 1
        || takenStats.uniformNotTakenBranches != 0
        || takenStats.divergentBranches != 0
        || takenStats.branchDivergenceRatePercent() != 0.0)
        return false;

    PerformanceStats notTakenStats;
    ExecutionState notTaken(branchProgram, geometry, 0, 0, &notTakenStats);
    for (auto& lane : notTaken.lanes()) lane.predicate_registers[0] = false;
    notTaken.step();
    if (notTakenStats.conditionalBranchInstructions != 1
        || notTakenStats.uniformTakenBranches != 0
        || notTakenStats.uniformNotTakenBranches != 1
        || notTakenStats.divergentBranches != 0)
        return false;

    PerformanceStats divergentStats;
    ExecutionState divergent(branchProgram, geometry, 0, 0, &divergentStats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        divergent.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    divergent.step();
    return divergentStats.conditionalBranchInstructions == 1
        && divergentStats.uniformTakenBranches == 0
        && divergentStats.uniformNotTakenBranches == 0
        && divergentStats.divergentBranches == 1
        && divergentStats.branchDivergenceRatePercent() == 100.0
        && divergent.activeMask() == 0x55555555u
        && divergentStats.conditionalBranchInstructions
            == divergentStats.uniformTakenBranches
                + divergentStats.uniformNotTakenBranches
                + divergentStats.divergentBranches;
}

bool conditionalJumpOutcomeStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    const auto program = parse("@p0 JMP target\ntarget:\nEXIT");

    PerformanceStats takenStats;
    ExecutionState taken(program, geometry, 0, 0, &takenStats);
    for (auto& lane : taken.lanes()) lane.predicate_registers[0] = true;
    taken.step();

    PerformanceStats notTakenStats;
    ExecutionState notTaken(program, geometry, 0, 0, &notTakenStats);
    for (auto& lane : notTaken.lanes()) lane.predicate_registers[0] = false;
    notTaken.step();

    return takenStats.conditionalBranchInstructions == 1
        && takenStats.uniformTakenBranches == 1
        && takenStats.uniformNotTakenBranches == 0
        && takenStats.divergentBranches == 0
        && notTakenStats.conditionalBranchInstructions == 1
        && notTakenStats.uniformTakenBranches == 0
        && notTakenStats.uniformNotTakenBranches == 1
        && notTakenStats.divergentBranches == 0;
}

bool mixedConditionalJumpDoesNotUpdateStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    ExecutionState state(parse("@p0 JMP target\ntarget:\nEXIT"), geometry, 0, 0, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    try
    {
        state.step();
    }
    catch (const std::runtime_error&)
    {
        return stats.instructionsExecuted == 1
            && stats.controlFlowInstructions == 1
            && stats.conditionalBranchInstructions == 0
            && stats.uniformTakenBranches == 0
            && stats.uniformNotTakenBranches == 0
            && stats.divergentBranches == 0;
    }
    return false;
}

bool unpredicatedBranchesDoNotUpdateConditionalStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    ExecutionState bra(parse("BRA taken, reconv\nEXIT\ntaken:\nEXIT\nreconv:\nEXIT"),
                        geometry, 0, 0, &stats);
    bra.step();
    ExecutionState jmp(parse("JMP target\ntarget:\nEXIT"), geometry, 0, 0, &stats);
    jmp.step();
    return stats.instructionsExecuted == 2
        && stats.controlFlowInstructions == 2
        && stats.conditionalBranchInstructions == 0
        && stats.uniformTakenBranches == 0
        && stats.uniformNotTakenBranches == 0
        && stats.divergentBranches == 0;
}

bool partialWarpAndZeroParticipationBranchStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {65, 1, 1});
    PerformanceStats stats;
    ExecutionState state(parse("@p0 BRA taken, reconv\nEXIT\ntaken:\nEXIT\nreconv:\nEXIT"),
                         WarpLaunchContext(geometry, 0, 2), nullptr, nullptr, nullptr, &stats);
    state.lanes()[0].predicate_registers[0] = false;
    for (std::size_t lane = 1; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].predicate_registers[0] = true;
    state.step();
    if (stats.conditionalBranchInstructions != 1
        || stats.uniformNotTakenBranches != 1
        || stats.divergentBranches != 0
        || stats.laneExecutions != 0)
        return false;

    ExecutionState zero(parse("@p0 BRA taken, reconv\nEXIT\ntaken:\nEXIT\nreconv:\nEXIT"),
                         geometry, 0, 0, &stats);
    for (auto& lane : zero.lanes()) lane.predicate_registers[0] = false;
    zero.step();
    return stats.conditionalBranchInstructions == 2
        && stats.uniformNotTakenBranches == 2
        && stats.divergentBranches == 0
        && stats.conditionalBranchInstructions
            == stats.uniformTakenBranches + stats.uniformNotTakenBranches
                + stats.divergentBranches;
}

bool branchStatisticsAggregateAcrossWarpsAndGrid()
{
    const LaunchGeometry geometry({2, 1, 1}, {64, 1, 1});
    PerformanceStats stats;
    GridExecutionState grid(parse(
        "@p0 BRA taken, reconv\n"
        "JMP reconv\n"
        "taken:\n"
        "JMP reconv\n"
        "reconv:\n"
        "EXIT"), geometry, 0, nullptr, &stats);
    for (std::size_t block = 0; block < grid.blockCount(); ++block)
        for (std::size_t warp = 0; warp < grid.blockState(block).warpCount(); ++warp)
            for (auto& lane : grid.blockState(block).warpState(warp).lanes())
                lane.predicate_registers[0] = true;
    grid.run();
    return stats.conditionalBranchInstructions == 4
        && stats.uniformTakenBranches == 4
        && stats.uniformNotTakenBranches == 0
        && stats.divergentBranches == 0
        && stats.branchDivergenceRatePercent() == 0.0
        && stats.conditionalBranchInstructions
            == stats.uniformTakenBranches + stats.uniformNotTakenBranches
                + stats.divergentBranches;
}

bool reconvergenceDoesNotAddBranchStatistics()
{
    const LaunchGeometry geometry({1, 1, 1}, {32, 1, 1});
    PerformanceStats stats;
    ExecutionState state(parse(
        "@p0 BRA taken, reconv\n"
        "ADD r0, r0, 1\n"
        "JMP reconv\n"
        "taken:\n"
        "ADD r1, r1, 1\n"
        "reconv:\n"
        "EXIT"), geometry, 0, 0, &stats);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    for (std::size_t steps = 0; steps < 16 && !state.terminated(); ++steps)
        state.step();
    return state.terminated()
        && stats.conditionalBranchInstructions == 1
        && stats.divergentBranches == 1
        && stats.uniformTakenBranches == 0
        && stats.uniformNotTakenBranches == 0;
}

int main()
{
    if (!defaultInitialization()) return 1;
    if (!globalMemoryRequestCounters()) return 2;
    if (!globalMemorySegmentUnionsAndEfficiency()) return 3;
    if (!duplicateOverlappingAndPredicatedRequests()) return 4;
    if (!partialWarpExcludesInactiveMemoryLanes()) return 5;
    if (!gridAggregatesGlobalLoadAndStoreStatistics()) return 6;
    if (!addressFailureDoesNotPartiallyUpdateGlobalStatistics()) return 7;
    if (!memoryFailureRetainsGlobalStatistics()) return 8;
    if (!singleParticipatingLaneFourByteLoad()) return 9;
    if (!storeBatchFailureRetainsGlobalStatistics()) return 10;
    if (!loadFailurePrecedesLaterAddressFailure()) return 11;
    if (!zeroParticipationSkipsGlobalMemoryStatistics()) return 12;
    if (!sharedConflictFreeAccesses()) return 13;
    if (!sharedDistinctWordsConflictInOneBank()) return 14;
    if (!sharedBroadcastIsNotAConflict()) return 15;
    if (!sharedDuplicateAndDistinctWordsAreSeparated()) return 16;
    if (!sharedStoreConflictAccounting()) return 17;
    if (!sharedUnalignedAccessUsesStartingBankWord()) return 18;
    if (!zeroParticipationSkipsSharedMemoryStatistics()) return 19;
    if (!sharedPartialWarpExcludesInactiveLanes()) return 20;
    if (!sharedMultiWarpAggregation()) return 21;
    if (!sharedGridAggregation()) return 22;
    if (!sharedLdsAddressFailureDoesNotCommitStatistics()) return 23;
    if (!sharedLdsRangeFailureDoesNotCommitStatistics()) return 24;
    if (!sharedStsAddressFailureDoesNotCommitStatistics()) return 25;
    if (!sharedStsBatchFailureRetainsStatistics()) return 26;
    if (!conditionalBranchOutcomeStatistics()) return 37;
    if (!conditionalJumpOutcomeStatistics()) return 38;
    if (!mixedConditionalJumpDoesNotUpdateStatistics()) return 39;
    if (!unpredicatedBranchesDoNotUpdateConditionalStatistics()) return 40;
    if (!partialWarpAndZeroParticipationBranchStatistics()) return 41;
    if (!branchStatisticsAggregateAcrossWarpsAndGrid()) return 42;
    if (!reconvergenceDoesNotAddBranchStatistics()) return 43;
    if (!counterUpdatesAndUtilization()) return 27;
    if (!opcodeLatencyMapping()) return 28;
    if (!everyOpcodeHasItsDeclaredCategory()) return 29;
    if (!validationFailureDoesNotIssue()) return 30;
    if (!postIssueRuntimeFailureIsCounted()) return 31;
    if (!executionStateCountsPredicationAndCategories()) return 32;
    if (!partialWarpUsesFixedLatency()) return 33;
    if (!barrierWaitingDoesNotAddCycles()) return 34;
    if (!zeroInstructionGridHasZeroCycles()) return 35;
    if (!gridAggregatesIntoCallerOwnedStats()) return 36;
    return 0;
}
