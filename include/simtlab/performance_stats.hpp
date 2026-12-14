#pragma once

#include <simtlab/isa/opcode.hpp>
#include <simtlab/isa/warp.hpp>

#include <cstdint>
#include <exception>
#include <stdexcept>

namespace simtlab
{

enum class PerformanceInstructionCategory
{
    Arithmetic,
    Comparison,
    Memory,
    ControlFlow,
    Synchronization,
    SpecialRegister,
};

inline PerformanceInstructionCategory classifyPerformanceInstruction(Opcode opcode)
{
    switch (opcode)
    {
    case Opcode::ADD:
    case Opcode::SUB:
    case Opcode::MUL:
    case Opcode::FADD:
    case Opcode::FMUL:
    case Opcode::FMA:
    case Opcode::AND:
    case Opcode::OR:
    case Opcode::SHL:
    case Opcode::SHR:
    case Opcode::MMA_M16N16K16: return PerformanceInstructionCategory::Arithmetic;
    case Opcode::SETP_EQ:
    case Opcode::SETP_NE:
    case Opcode::SETP_LT:
    case Opcode::SETP_LE:
    case Opcode::SETP_GT:
    case Opcode::SETP_GE:
    case Opcode::SETP_FEQ:
    case Opcode::SETP_FNE:
    case Opcode::SETP_FLT:
    case Opcode::SETP_FLE:
    case Opcode::SETP_FGT:
    case Opcode::SETP_FGE: return PerformanceInstructionCategory::Comparison;
    case Opcode::LDG:
    case Opcode::STG:
    case Opcode::LDS:
    case Opcode::STS: return PerformanceInstructionCategory::Memory;
    case Opcode::BRA:
    case Opcode::JMP:
    case Opcode::EXIT: return PerformanceInstructionCategory::ControlFlow;
    case Opcode::BAR_SYNC: return PerformanceInstructionCategory::Synchronization;
    case Opcode::SREG: return PerformanceInstructionCategory::SpecialRegister;
    }
    throw std::logic_error("unclassified performance instruction opcode");
}

inline std::uint64_t instructionLatency(Opcode opcode) noexcept
{
    switch (opcode)
    {
    case Opcode::MUL:
    case Opcode::FMUL:
    case Opcode::FMA: return 2;
    case Opcode::MMA_M16N16K16: return 4;
    case Opcode::ADD:
    case Opcode::SUB:
    case Opcode::FADD:
    case Opcode::AND:
    case Opcode::OR:
    case Opcode::SHL:
    case Opcode::SHR:
    case Opcode::SETP_EQ:
    case Opcode::SETP_NE:
    case Opcode::SETP_LT:
    case Opcode::SETP_LE:
    case Opcode::SETP_GT:
    case Opcode::SETP_GE:
    case Opcode::SETP_FEQ:
    case Opcode::SETP_FNE:
    case Opcode::SETP_FLT:
    case Opcode::SETP_FLE:
    case Opcode::SETP_FGT:
    case Opcode::SETP_FGE:
    case Opcode::LDG:
    case Opcode::STG:
    case Opcode::LDS:
    case Opcode::STS:
    case Opcode::BRA:
    case Opcode::JMP:
    case Opcode::BAR_SYNC:
    case Opcode::EXIT:
    case Opcode::SREG: return 1;
    }
    std::terminate();
}

// Caller-owned performance totals. Counters measure issued dynamic warp
// instructions: an instruction is counted after operand and predicate
// validation, when it reaches the execution/issue point. A later runtime
// exception does not roll back that issue count. Predicated-off lanes do not
// contribute lane executions, while every issued warp instruction contributes
// 32 physical lane opportunities, including unpopulated partial-warp slots.
// No architectural state is owned here.
struct PerformanceStats
{
    using Counter = std::uint64_t;

    Counter instructionsExecuted = 0;
    Counter laneExecutions = 0;
    Counter availableLaneOpportunities = 0;
    Counter simulatedCycles = 0;

    Counter arithmeticInstructions = 0;
    Counter comparisonInstructions = 0;
    Counter memoryInstructions = 0;
    Counter controlFlowInstructions = 0;
    Counter synchronizationInstructions = 0;
    Counter specialRegisterInstructions = 0;

    Counter globalLoadInstructions = 0;
    Counter globalStoreInstructions = 0;
    Counter globalMemoryBytesRequested = 0;
    Counter globalMemorySegmentTransactions = 0;
    Counter globalMemoryDistinctRequestedBytes = 0;
    Counter globalMemoryIdealSegmentTransactions = 0;

    Counter sharedLoadInstructions = 0;
    Counter sharedStoreInstructions = 0;
    Counter sharedMemoryBankAccesses = 0;
    Counter sharedMemoryBankRequests = 0;
    Counter sharedMemoryBankConflicts = 0;
    Counter sharedMemoryBankConflictRequests = 0;

    Counter conditionalBranchInstructions = 0;
    Counter uniformTakenBranches = 0;
    Counter uniformNotTakenBranches = 0;
    Counter divergentBranches = 0;

    void recordInstruction(PerformanceInstructionCategory category,
                           std::uint32_t participatingLanes) noexcept
    {
        ++instructionsExecuted;
        laneExecutions += participatingLanes;
        availableLaneOpportunities += WARP_SIZE;

        switch (category)
        {
        case PerformanceInstructionCategory::Arithmetic: ++arithmeticInstructions; break;
        case PerformanceInstructionCategory::Comparison: ++comparisonInstructions; break;
        case PerformanceInstructionCategory::Memory: ++memoryInstructions; break;
        case PerformanceInstructionCategory::ControlFlow: ++controlFlowInstructions; break;
        case PerformanceInstructionCategory::Synchronization: ++synchronizationInstructions; break;
        case PerformanceInstructionCategory::SpecialRegister: ++specialRegisterInstructions; break;
        }
    }

    double warpActiveLaneUtilizationPercent() const noexcept
    {
        if (availableLaneOpportunities == 0) return 0.0;
        return static_cast<double>(laneExecutions) * 100.0
            / static_cast<double>(availableLaneOpportunities);
    }

    double globalMemoryCoalescingEfficiencyPercent() const noexcept
    {
        if (globalMemorySegmentTransactions == 0) return 0.0;
        return static_cast<double>(globalMemoryIdealSegmentTransactions) * 100.0
            / static_cast<double>(globalMemorySegmentTransactions);
    }

    double sharedMemoryBankConflictRatePercent() const noexcept
    {
        if (sharedMemoryBankRequests == 0) return 0.0;
        return static_cast<double>(sharedMemoryBankConflictRequests) * 100.0
            / static_cast<double>(sharedMemoryBankRequests);
    }

    double branchDivergenceRatePercent() const noexcept
    {
        if (conditionalBranchInstructions == 0) return 0.0;
        return static_cast<double>(divergentBranches) * 100.0
            / static_cast<double>(conditionalBranchInstructions);
    }
};

} // namespace simtlab
