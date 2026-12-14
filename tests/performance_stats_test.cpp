#include <simtlab/performance_stats.hpp>
#include <simtlab/isa/grid_execution.hpp>
#include <simtlab/isa/parser.hpp>

#include <cmath>
#include <cstdint>
#include <array>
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
        && stats.warpActiveLaneUtilizationPercent() == 0.0;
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

int main()
{
    if (!defaultInitialization()) return 1;
    if (!counterUpdatesAndUtilization()) return 2;
    if (!opcodeLatencyMapping()) return 3;
    if (!everyOpcodeHasItsDeclaredCategory()) return 4;
    if (!validationFailureDoesNotIssue()) return 5;
    if (!postIssueRuntimeFailureIsCounted()) return 6;
    if (!executionStateCountsPredicationAndCategories()) return 7;
    if (!partialWarpUsesFixedLatency()) return 8;
    if (!barrierWaitingDoesNotAddCycles()) return 9;
    if (!zeroInstructionGridHasZeroCycles()) return 10;
    if (!gridAggregatesIntoCallerOwnedStats()) return 11;
    return 0;
}
