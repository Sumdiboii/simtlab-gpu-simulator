#include <simtlab/isa/execution_state.hpp>
#include <simtlab/isa/block_execution.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
using namespace simtlab;

static_assert(std::is_constructible_v<BlockSynchronization, std::uint32_t, std::size_t>);
static_assert(!std::is_copy_constructible_v<BlockSynchronization>);
static_assert(!std::is_copy_assignable_v<BlockSynchronization>);
static_assert(!std::is_move_constructible_v<BlockSynchronization>);
static_assert(!std::is_move_assignable_v<BlockSynchronization>);

bool failsWith(ExecutionState& state, const char* messageFragment)
{
    try
    {
        state.step();
    }
    catch (const std::exception& error)
    {
        return std::string(error.what()).find(messageFragment) != std::string::npos;
    }
    return false;
}

bool failsWithFragments(ExecutionState& state,
                        std::initializer_list<const char*> fragments)
{
    try
    {
        state.step();
    }
    catch (const std::exception& error)
    {
        const std::string message(error.what());
        for (const char* fragment : fragments)
            if (message.find(fragment) == std::string::npos) return false;
        return true;
    }
    return false;
}

bool waitsAndReleasesWithSharedVisibility()
{
    BlockSynchronization synchronization(7, 2);
    SharedMemory shared(4);
    const auto program = parse(
        "STS [r0], r1, 4\n"
        "BAR.SYNC 0\n"
        "LDS r2, [r0], 4\n"
        "ADD r3, r2, 1\n"
        "EXIT");
    ExecutionState first(program, shared, synchronization, 0);
    ExecutionState second(program, shared, synchronization, 1);
    for (auto& lane : first.lanes())
    {
        lane.general_purpose_registers[0] = 0;
        lane.general_purpose_registers[1] = 0x11111111u;
    }
    for (auto& lane : second.lanes())
    {
        lane.general_purpose_registers[0] = 0;
        lane.general_purpose_registers[1] = 0x22222222u;
    }

    first.step();
    first.step();
    if (first.pc() != 1 || !first.barrierBlocked()) return false;
    first.step();
    if (first.pc() != 1 || !first.barrierBlocked()) return false;
    try
    {
        first.advanceProgramCounter();
        return false;
    }
    catch (const std::runtime_error&)
    {
    }
    if (first.pc() != 1 || !first.barrierBlocked()) return false;

    second.step();
    second.step();
    if (second.pc() != 2 || second.barrierBlocked()
        || first.pc() != 2 || first.barrierBlocked())
        return false;

    first.step();
    second.step();
    if (first.pc() != 3 || second.pc() != 3) return false;
    for (const auto& lane : first.lanes())
        if (lane.general_purpose_registers[2] != 0x22222222u) return false;
    for (const auto& lane : second.lanes())
        if (lane.general_purpose_registers[2] != 0x22222222u) return false;

    first.step();
    second.step();
    first.step();
    second.step();
    return first.terminated() && second.terminated();
}

bool explicitAdvanceAfterBarrierReleaseDoesNotSkipInstruction()
{
    BlockSynchronization synchronization(8, 2);
    const auto program = parse("BAR.SYNC 0\nADD r2, r0, 1\nEXIT");
    ExecutionState advanced(program, synchronization, 0);
    ExecutionState stepped(program, synchronization, 1);
    for (auto& lane : advanced.lanes())
        lane.general_purpose_registers[0] = 40;
    for (auto& lane : stepped.lanes())
        lane.general_purpose_registers[0] = 80;

    advanced.step();
    if (!advanced.barrierBlocked() || advanced.pc() != 0) return false;
    stepped.step();
    if (advanced.barrierBlocked() || stepped.barrierBlocked()
        || advanced.pc() != 1 || stepped.pc() != 1)
        return false;

    advanced.advanceProgramCounter();
    if (advanced.pc() != 1 || advanced.barrierBlocked()) return false;
    for (const auto& lane : advanced.lanes())
        if (lane.general_purpose_registers[2] != 0) return false;

    stepped.step();
    if (stepped.pc() != 2) return false;
    for (const auto& lane : stepped.lanes())
        if (lane.general_purpose_registers[2] != 81) return false;

    advanced.step();
    if (advanced.pc() != 2) return false;
    for (const auto& lane : advanced.lanes())
        if (lane.general_purpose_registers[2] != 41) return false;

    advanced.step();
    stepped.step();
    return advanced.terminated() && stepped.terminated();
}

bool singleWarpAndRetiredWarpParticipation()
{
    BlockSynchronization singleSynchronization(0, 1);
    ExecutionState single(parse("BAR.SYNC 3\nEXIT"), singleSynchronization, 0);
    single.step();
    if (single.pc() != 1 || single.barrierBlocked()) return false;
    single.step();
    if (!single.terminated()) return false;

    BlockSynchronization synchronization(1, 2);
    ExecutionState retired(parse("EXIT\nEXIT"), synchronization, 0);
    ExecutionState live(parse("BAR.SYNC 4\nEXIT"), synchronization, 1);
    retired.step();
    if (!retired.terminated()) return false;
    live.step();
    if (live.pc() != 1 || live.barrierBlocked()) return false;

    BlockSynchronization emptyProgramSynchronization(3, 2);
    ExecutionState empty(parse(""), emptyProgramSynchronization, 0);
    ExecutionState afterEmpty(parse("BAR.SYNC 6\nEXIT"),
                              emptyProgramSynchronization, 1);
    if (!empty.terminated()) return false;
    afterEmpty.step();
    return afterEmpty.pc() == 1 && !afterEmpty.barrierBlocked();
}

bool partialExitInBlockCannotReachBarrier()
{
    BlockExecutionState block(
        parse("@p0 EXIT\nBAR.SYNC 0\nEXIT"),
        LaunchGeometry({1, 1, 1}, {64, 1, 1}), 0, 0);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        block.warpState(0).lanes()[lane].predicate_registers[0] = lane < 16;

    if (!block.stepRound()) return false;
    auto& partiallyRetired = block.warpState(0);
    if (partiallyRetired.pc() != 1 || partiallyRetired.activeMask() != 0xffff0000u)
        return false;

    try
    {
        block.stepRound();
    }
    catch (const std::runtime_error& error)
    {
        const std::string message(error.what());
        return message.find("partially retired lanes") != std::string::npos
            && partiallyRetired.pc() == 1
            && partiallyRetired.activeMask() == 0xffff0000u
            && !partiallyRetired.barrierBlocked();
    }
    return false;
}

bool repeatedBarrierIdUsesNewEncounter()
{
    BlockSynchronization synchronization(2, 2);
    const auto program = parse("BAR.SYNC 0\nBAR.SYNC 0\nEXIT");
    ExecutionState first(program, synchronization, 0);
    ExecutionState second(program, synchronization, 1);

    first.step();
    if (!first.barrierBlocked() || first.pc() != 0) return false;
    second.step();
    if (second.pc() != 1) return false;
    first.step();
    if (first.pc() != 1) return false;

    first.step();
    if (!first.barrierBlocked() || first.pc() != 1) return false;
    second.step();
    if (second.pc() != 2 || first.barrierBlocked()) return false;
    first.step();
    if (first.pc() != 3 || !first.terminated()) return false;
    second.step();
    return first.terminated() && second.terminated();
}

bool blockInstancesRemainIsolated()
{
    BlockSynchronization firstBlock(10, 2);
    BlockSynchronization secondBlock(11, 2);
    const auto program = parse("BAR.SYNC 0\nEXIT");
    ExecutionState first0(program, firstBlock, 0);
    ExecutionState first1(program, firstBlock, 1);
    ExecutionState second0(program, secondBlock, 0);
    ExecutionState second1(program, secondBlock, 1);

    first0.step();
    second0.step();
    if (!first0.barrierBlocked() || !second0.barrierBlocked()) return false;
    first1.step();
    if (first0.barrierBlocked() || first1.pc() != 1
        || first0.pc() != 1 || !second0.barrierBlocked() || second1.pc() != 0)
        return false;
    second1.step();
    if (second0.barrierBlocked() || second1.pc() != 1 || second0.pc() != 1) return false;
    first0.step();
    second0.step();
    first1.step();
    second1.step();
    return first0.terminated() && first1.terminated()
        && second0.terminated() && second1.terminated();
}

bool detectsImpossibleParticipationWithoutPartialRelease()
{
    BlockSynchronization mismatchSynchronization(21, 2);
    ExecutionState waiting(parse("BAR.SYNC 2\nEXIT"), mismatchSynchronization, 0);
    ExecutionState conflicting(parse("BAR.SYNC 3\nEXIT"), mismatchSynchronization, 1);
    waiting.step();
    if (!waiting.barrierBlocked()) return false;
    if (!failsWithFragments(conflicting, {
            "inconsistent barrier participation", "block 21", "barrier 3",
            "encounter 0", "expected barrier 2", "waiting warps: 0",
            "missing/conflicting warps: 1"})
        || conflicting.pc() != 0 || conflicting.activeMask() != 0xffffffffu
        || waiting.pc() != 0 || !waiting.barrierBlocked())
        return false;

    BlockSynchronization exitSynchronization(22, 2);
    ExecutionState waitingAtExit(parse("BAR.SYNC 5\nEXIT"), exitSynchronization, 0);
    ExecutionState exiting(parse("EXIT\nEXIT"), exitSynchronization, 1);
    waitingAtExit.step();
    if (!waitingAtExit.barrierBlocked()) return false;
    if (!failsWithFragments(exiting, {
            "barrier deadlock", "block 22", "barrier 5", "encounter 0",
            "waiting warps: 0", "missing/conflicting warps: 1"})
        || exiting.pc() != 0 || exiting.terminated()
        || exiting.activeMask() != 0xffffffffu
        || waitingAtExit.pc() != 0 || !waitingAtExit.barrierBlocked())
        return false;

    return true;
}

bool requiredWarpRetirementFailsImmediatelyAndAtomically()
{
    BlockSynchronization synchronization(24, 3);
    ExecutionState waiting(parse("BAR.SYNC 6\nEXIT"), synchronization, 0);
    ExecutionState terminating(parse("EXIT\nEXIT"), synchronization, 1);
    ExecutionState runnable(parse("ADD r2, r0, 1\nEXIT"), synchronization, 2);

    waiting.step();
    if (!waiting.barrierBlocked() || waiting.pc() != 0) return false;
    const auto initialMask = terminating.activeMask();
    if (!failsWith(terminating, "barrier deadlock")
        || terminating.pc() != 0 || terminating.terminated()
        || terminating.activeMask() != initialMask
        || waiting.pc() != 0 || !waiting.barrierBlocked()
        || runnable.pc() != 0 || runnable.terminated())
        return false;

    return failsWith(terminating, "barrier deadlock")
        && terminating.pc() == 0 && !terminating.terminated()
        && terminating.activeMask() == initialMask
        && waiting.pc() == 0 && waiting.barrierBlocked();
}

bool conflictingArrivalFailsBeforeChangingParticipantState()
{
    BlockSynchronization synchronization(25, 3);
    ExecutionState waiting(parse("BAR.SYNC 2\nEXIT"), synchronization, 0);
    ExecutionState conflicting(parse("BAR.SYNC 3\nEXIT"), synchronization, 1);
    ExecutionState runnable(parse("ADD r2, r0, 1\nEXIT"), synchronization, 2);

    waiting.step();
    if (!waiting.barrierBlocked() || waiting.pc() != 0) return false;
    if (!failsWithFragments(conflicting, {
            "inconsistent barrier participation", "block 25", "barrier 3",
            "encounter 0", "expected barrier 2", "waiting warps: 0"})
        || conflicting.pc() != 0 || conflicting.barrierBlocked()
        || conflicting.terminated() || conflicting.activeMask() != 0xffffffffu
        || waiting.pc() != 0 || !waiting.barrierBlocked()
        || runnable.pc() != 0 || runnable.terminated())
        return false;

    runnable.step();
    if (runnable.pc() != 1 || runnable.barrierBlocked()
        || waiting.pc() != 0 || !waiting.barrierBlocked()
        || conflicting.pc() != 0 || conflicting.barrierBlocked())
        return false;

    return true;
}

bool rejectsInvalidParticipationAndOperands()
{
    BlockSynchronization synchronization(30, 2);
    ExecutionState partial(parse("@p0 BAR.SYNC 0\nEXIT"), synchronization, 0);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        partial.lanes()[lane].predicate_registers[0] = lane != 0;
    if (!failsWith(partial, "invalid barrier participation")
        || partial.pc() != 0 || partial.barrierBlocked())
        return false;

    for (const auto& operands : std::vector<std::vector<Operand>>{
             {}, {std::uint32_t{16}}, {GprIndex::R0}})
    {
        BlockSynchronization operandSynchronization(31, 1);
        Program malformed;
        malformed.instructions.push_back({Opcode::BAR_SYNC, operands, {}, {}});
        malformed.instructions.push_back({Opcode::EXIT, {}, {}, {}});
        ExecutionState state(std::move(malformed), operandSynchronization, 0);
        const char* expected = operands.empty() ? "operand count" : "barrier";
        if (!failsWith(state, expected) || state.pc() != 0
            || state.activeMask() != 0xffffffffu)
            return false;
    }

    ExecutionState unbound(parse("BAR.SYNC 0\nEXIT"));
    return failsWith(unbound, "requires a bound block synchronization")
        && unbound.pc() == 0;
}

bool rejectsInvalidBlockMembership()
{
    try
    {
        BlockSynchronization invalid(0, 0);
        return false;
    }
    catch (const std::invalid_argument&)
    {
    }

    BlockSynchronization incomplete(40, 2);
    ExecutionState onlyWarp(parse("BAR.SYNC 0\nEXIT"), incomplete, 0);
    if (!failsWith(onlyWarp, "incomplete block warp registration")
        || onlyWarp.pc() != 0 || onlyWarp.barrierBlocked())
        return false;

    BlockSynchronization synchronization(0, 1);
    try
    {
        ExecutionState invalid(parse("EXIT"), synchronization, 1);
        return false;
    }
    catch (const std::out_of_range&)
    {
    }

    ExecutionState registered(parse("EXIT"), synchronization, 0);
    (void)registered;
    try
    {
        ExecutionState duplicate(parse("EXIT"), synchronization, 0);
        (void)duplicate;
        return false;
    }
    catch (const std::invalid_argument&)
    {
    }
    return true;
}

bool boundStateMoveAndCopyRemainSafe()
{
    BlockSynchronization synchronization(50, 2);
    const auto program = parse("BAR.SYNC 0\nEXIT");
    ExecutionState original(program, synchronization, 0);
    ExecutionState snapshot(original);
    if (!failsWith(snapshot, "requires a bound block synchronization")
        || snapshot.pc() != 0)
        return false;

    ExecutionState moved(std::move(original));
    ExecutionState peer(program, synchronization, 1);
    moved.step();
    if (!moved.barrierBlocked() || !original.terminated()) return false;
    peer.step();
    if (moved.pc() != 1 || moved.barrierBlocked() || peer.pc() != 1) return false;
    moved.step();
    peer.step();
    return moved.terminated() && peer.terminated();
}
} // namespace

int main()
{
    if (!waitsAndReleasesWithSharedVisibility()) return 1;
    if (!explicitAdvanceAfterBarrierReleaseDoesNotSkipInstruction()) return 1;
    if (!singleWarpAndRetiredWarpParticipation()) return 1;
    if (!partialExitInBlockCannotReachBarrier()) return 1;
    if (!repeatedBarrierIdUsesNewEncounter()) return 1;
    if (!blockInstancesRemainIsolated()) return 1;
    if (!detectsImpossibleParticipationWithoutPartialRelease()) return 1;
    if (!requiredWarpRetirementFailsImmediatelyAndAtomically()) return 1;
    if (!conflictingArrivalFailsBeforeChangingParticipantState()) return 1;
    if (!rejectsInvalidParticipationAndOperands()) return 1;
    if (!rejectsInvalidBlockMembership()) return 1;
    if (!boundStateMoveAndCopyRemainSafe()) return 1;
    return 0;
}
