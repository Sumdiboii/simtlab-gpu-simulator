#include <simtlab/isa/execution_state.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

namespace
{
using namespace simtlab;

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

bool failsWithAdvance(ExecutionState& state, const char* messageFragment)
{
    try
    {
        state.advanceProgramCounter();
    }
    catch (const std::exception& error)
    {
        return std::string(error.what()).find(messageFragment) != std::string::npos;
    }
    return false;
}

bool lanesMatch(const ExecutionState& state,
                const std::array<LaneState, WARP_SIZE>& expected)
{
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers
                != expected[laneIndex].general_purpose_registers
            || state.lanes()[laneIndex].predicate_registers
                != expected[laneIndex].predicate_registers)
            return false;
    return true;
}

bool jumpForwardAndPredicatedBackward()
{
    ExecutionState forward(parse(
        "JMP target\n"
        "ADD r0, r0, 1\n"
        "target:\n"
        "ADD r1, r1, 1\n"
        "EXIT"));
    forward.step();
    if (forward.pc() != 2) return false;
    forward.step();
    if (forward.pc() != 3) return false;
    for (const auto& lane : forward.lanes())
        if (lane.general_purpose_registers[0] != 0
            || lane.general_purpose_registers[1] != 1)
            return false;
    forward.step();
    if (!forward.terminated()) return false;

    ExecutionState backward(parse(
        "start:\n"
        "ADD r0, r0, 1\n"
        "SETP.EQ p0, r0, r1\n"
        "@p0 JMP start\n"
        "EXIT"));
    for (auto& lane : backward.lanes())
        lane.general_purpose_registers[1] = 1;
    backward.step();
    backward.step();
    if (!backward.lanes()[0].predicate_registers[0]) return false;
    backward.step();
    if (backward.pc() != 0) return false;
    backward.step();
    backward.step();
    if (backward.lanes()[0].predicate_registers[0]) return false;
    backward.step();
    if (backward.pc() != 3) return false;
    backward.step();
    if (!backward.terminated()) return false;
    for (const auto& lane : backward.lanes())
        if (lane.general_purpose_registers[0] != 2) return false;
    return true;
}

bool uniformBraTakesOrFallsThrough()
{
    auto program = parse(
        "BRA taken, reconv\n"
        "ADD r3, r3, 1\n"
        "JMP reconv\n"
        "taken:\n"
        "ADD r4, r4, 1\n"
        "reconv:\n"
        "ADD r5, r5, 1\n"
        "EXIT");

    ExecutionState taken(program);
    taken.step();
    if (taken.pc() != 3) return false;
    taken.step();
    taken.step();
    if (taken.pc() != 5) return false;
    taken.step();
    if (!taken.terminated()) return false;
    for (const auto& lane : taken.lanes())
        if (lane.general_purpose_registers[3] != 0
            || lane.general_purpose_registers[4] != 1
            || lane.general_purpose_registers[5] != 1)
            return false;

    program.instructions[0].predicate = Predicate{PredicateIndex::P0, false};
    ExecutionState fallthrough(std::move(program));
    for (auto& lane : fallthrough.lanes())
        lane.predicate_registers[0] = false;
    fallthrough.step();
    if (fallthrough.pc() != 1) return false;
    fallthrough.step();
    fallthrough.step();
    if (fallthrough.pc() != 4) return false;
    fallthrough.step();
    if (fallthrough.pc() != 5) return false;
    fallthrough.step();
    if (!fallthrough.terminated()) return false;
    for (const auto& lane : fallthrough.lanes())
        if (lane.general_purpose_registers[3] != 1
            || lane.general_purpose_registers[4] != 0
            || lane.general_purpose_registers[5] != 1)
            return false;
    return true;
}

bool mixedBranchPredicatesFailWithoutChangingState()
{
    ExecutionState jump(parse("@p0 JMP target\ntarget:\nEXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        jump.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    if (!failsWith(jump, "predicated JMP requires a uniform predicate")
        || jump.pc() != 0 || jump.activeMask() != 0xffffffffu)
        return false;
    return true;
}

bool mixedBraTracksTakenAndDeferredLanes()
{
    ExecutionState branch(parse("@p0 BRA taken, reconv\nADD r0, r0, 1\n"
                                "JMP reconv\ntaken:\nADD r1, r1, 1\n"
                                "reconv:\nADD r2, r2, 1\nEXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        branch.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    branch.step();
    constexpr std::uint32_t takenMask = 0x55555555u;
    if (branch.pc() != 3 || branch.activeMask() != takenMask
        || branch.terminated())
        return false;

    auto lanesBeforeRejectedAdvance = branch.lanes();
    if (!failsWithAdvance(branch, "BRA reconvergence is unsupported")
        || branch.pc() != 3 || branch.activeMask() != takenMask
        || branch.terminated() || !lanesMatch(branch, lanesBeforeRejectedAdvance))
        return false;

    ExecutionState snapshot(branch);
    if (snapshot.pc() != 3 || snapshot.activeMask() != takenMask
        || snapshot.terminated())
        return false;

    branch.step();
    if (branch.pc() != 4) return false;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (branch.lanes()[lane].general_purpose_registers[1]
            != (lane % 2 == 0 ? 1u : 0u))
            return false;
    lanesBeforeRejectedAdvance = branch.lanes();
    if (!failsWithAdvance(branch, "BRA reconvergence is unsupported")
        || branch.pc() != 4 || branch.activeMask() != takenMask
        || branch.terminated() || !lanesMatch(branch, lanesBeforeRejectedAdvance))
        return false;
    branch.step();
    snapshot.step();
    if (snapshot.pc() != 4) return false;
    snapshot.step();
    constexpr std::uint32_t deferredMask = 0xaaaaaaaau;
    if (branch.pc() != 1 || branch.activeMask() != deferredMask
        || snapshot.pc() != 1 || snapshot.activeMask() != deferredMask
        || branch.terminated() || snapshot.terminated())
        return false;

    branch.step();
    if (branch.pc() != 2 || snapshot.lanes()[1].general_purpose_registers[0] != 0)
        return false;
    snapshot.step();
    if (snapshot.pc() != 2) return false;
    branch.step();
    snapshot.step();
    if (branch.pc() != 4 || snapshot.pc() != 4) return false;
    branch.step();
    snapshot.step();
    if (branch.pc() != 4 || snapshot.pc() != 4
        || branch.activeMask() != 0xffffffffu
        || snapshot.activeMask() != 0xffffffffu)
        return false;

    branch.step();
    snapshot.step();
    if (branch.pc() != 5 || snapshot.pc() != 5) return false;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (branch.lanes()[lane].general_purpose_registers[2] != 1
            || snapshot.lanes()[lane].general_purpose_registers[2] != 1)
            return false;
    branch.step();
    snapshot.step();
    return branch.terminated() && snapshot.terminated()
        && branch.activeMask() == 0 && snapshot.activeMask() == 0;
}

bool directJumpsReachReconvergenceFromBothPaths()
{
    ExecutionState state(parse(
        "@p0 BRA taken, reconv\n"
        "ADD r0, r0, 1\n"
        "JMP reconv\n"
        "taken:\n"
        "JMP reconv\n"
        "reconv:\n"
        "ADD r1, r1, 1\n"
        "EXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    state.step();
    constexpr std::uint32_t takenMask = 0x55555555u;
    constexpr std::uint32_t deferredMask = 0xaaaaaaaau;
    if (state.pc() != 3 || state.activeMask() != takenMask) return false;
    state.step();
    if (state.pc() != 4) return false;
    state.step();
    if (state.pc() != 1 || state.activeMask() != deferredMask) return false;
    state.step();
    state.step();
    if (state.pc() != 4 || state.activeMask() != deferredMask) return false;
    state.step();
    if (state.pc() != 4 || state.activeMask() != 0xffffffffu) return false;
    state.step();
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers[0]
                != (laneIndex % 2 == 0 ? 0u : 1u)
            || state.lanes()[laneIndex].general_purpose_registers[1] != 1)
            return false;
    state.step();
    return state.terminated();
}

bool exitsOnBothPathsPreserveOnlyLiveLanes()
{
    const auto program = parse(
        "@p0 BRA taken, reconv\n"
        "@p1 EXIT\n"
        "JMP reconv\n"
        "taken:\n"
        "@p1 EXIT\n"
        "ADD r2, r2, 1\n"
        "reconv:\n"
        "ADD r3, r3, 1\n"
        "EXIT");

    ExecutionState partial(program);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        partial.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
        partial.lanes()[lane].predicate_registers[1] = lane % 4 == 0 || lane % 4 == 1;
    }
    partial.step();
    partial.step();
    constexpr std::uint32_t takenSurvivors = 0x44444444u;
    if (partial.pc() != 4 || partial.activeMask() != takenSurvivors) return false;
    partial.step();
    partial.step();
    constexpr std::uint32_t deferredMask = 0xaaaaaaaau;
    if (partial.pc() != 1 || partial.activeMask() != deferredMask) return false;
    partial.step();
    constexpr std::uint32_t deferredSurvivors = 0x88888888u;
    if (partial.pc() != 2 || partial.activeMask() != deferredSurvivors) return false;
    partial.step();
    partial.step();
    constexpr std::uint32_t reunitedSurvivors = 0xccccccccu;
    if (partial.pc() != 5 || partial.activeMask() != reunitedSurvivors) return false;
    partial.step();
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (partial.lanes()[lane].general_purpose_registers[3]
            != ((lane % 4 == 2 || lane % 4 == 3) ? 1u : 0u))
            return false;
    partial.step();
    if (!partial.terminated()) return false;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if ((partial.activeMask() & (std::uint32_t{1} << lane)) != 0)
            return false;

    ExecutionState takenFullyExits(program);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        takenFullyExits.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
        takenFullyExits.lanes()[lane].predicate_registers[1] = lane % 2 == 0;
    }
    takenFullyExits.step();
    takenFullyExits.step();
    if (takenFullyExits.pc() != 1 || takenFullyExits.activeMask() != deferredMask
        || takenFullyExits.terminated())
        return false;
    takenFullyExits.step();
    takenFullyExits.step();
    takenFullyExits.step();
    if (takenFullyExits.pc() != 5
        || takenFullyExits.activeMask() != deferredMask)
        return false;
    takenFullyExits.step();
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (takenFullyExits.lanes()[lane].general_purpose_registers[3]
            != (lane % 2 == 0 ? 0u : 1u))
            return false;
    if (takenFullyExits.activeMask() != deferredMask) return false;
    takenFullyExits.step();
    if (!takenFullyExits.terminated() || takenFullyExits.activeMask() != 0)
        return false;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (takenFullyExits.lanes()[lane].general_purpose_registers[3]
            != (lane % 2 == 0 ? 0u : 1u))
            return false;

    ExecutionState deferredFullyExits(program);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        deferredFullyExits.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
        deferredFullyExits.lanes()[lane].predicate_registers[1] =
            lane % 4 == 0 || lane % 2 == 1;
    }
    deferredFullyExits.step();
    deferredFullyExits.step();
    if (deferredFullyExits.pc() != 4
        || deferredFullyExits.activeMask() != takenSurvivors)
        return false;
    deferredFullyExits.step();
    deferredFullyExits.step();
    deferredFullyExits.step();
    if (deferredFullyExits.pc() != 5
        || deferredFullyExits.activeMask() != takenSurvivors)
        return false;
    deferredFullyExits.step();
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (deferredFullyExits.lanes()[lane].general_purpose_registers[3]
            != (lane % 4 == 2 ? 1u : 0u))
            return false;

    ExecutionState allRetire(program);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        allRetire.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
        allRetire.lanes()[lane].predicate_registers[1] = true;
    }
    allRetire.step();
    allRetire.step();
    if (allRetire.pc() != 1 || allRetire.activeMask() != deferredMask) return false;
    allRetire.step();
    return allRetire.terminated() && allRetire.activeMask() == 0;
}

bool rejectsUnsupportedOperationsAtomicallyInsideRegion()
{
    ExecutionState jump(parse(
        "@p0 BRA taken, reconv\n"
        "ADD r0, r0, 1\n"
        "JMP reconv\n"
        "taken:\n"
        "JMP escape\n"
        "ADD r1, r1, 1\n"
        "reconv:\n"
        "EXIT\n"
        "escape:\n"
        "EXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        jump.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    jump.step();
    const auto jumpLanes = jump.lanes();
    if (!failsWith(jump, "must target reconvergence")
        || jump.pc() != 3 || jump.activeMask() != 0x55555555u
        || !lanesMatch(jump, jumpLanes) || jump.terminated())
        return false;

    ExecutionState nested(parse(
        "@p0 BRA taken, outerReconv\n"
        "ADD r0, r0, 1\n"
        "JMP outerReconv\n"
        "taken:\n"
        "BRA innerTaken, innerReconv\n"
        "ADD r1, r1, 1\n"
        "innerTaken:\n"
        "ADD r2, r2, 1\n"
        "innerReconv:\n"
        "ADD r3, r3, 1\n"
        "outerReconv:\n"
        "EXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        nested.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    nested.step();
    const auto nestedLanes = nested.lanes();
    if (!failsWith(nested, "nested BRA")
        || nested.pc() != 3 || nested.activeMask() != 0x55555555u
        || !lanesMatch(nested, nestedLanes))
        return false;

    BlockSynchronization synchronization(44, 2);
    ExecutionState barrier(parse(
        "@p0 BRA taken, reconv\n"
        "ADD r0, r0, 1\n"
        "JMP reconv\n"
        "taken:\n"
        "BAR.SYNC 0\n"
        "reconv:\n"
        "EXIT"), synchronization, 0);
    ExecutionState peer(parse("BAR.SYNC 0\nEXIT"), synchronization, 1);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        barrier.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    barrier.step();
    const auto barrierLanes = barrier.lanes();
    if (!failsWith(barrier, "BAR.SYNC with deferred lanes")
        || barrier.pc() != 3 || barrier.activeMask() != 0x55555555u
        || barrier.barrierBlocked() || !lanesMatch(barrier, barrierLanes))
        return false;
    peer.step();
    return peer.barrierBlocked() && peer.pc() == 0;
}

bool movesDivergentRegionState()
{
    ExecutionState source(parse(
        "@p0 BRA taken, reconv\n"
        "ADD r0, r0, 1\n"
        "JMP reconv\n"
        "taken:\n"
        "ADD r1, r1, 1\n"
        "reconv:\n"
        "ADD r2, r2, 1\n"
        "EXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        source.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    source.step();
    ExecutionState moved(std::move(source));
    if (!source.terminated() || source.activeMask() != 0
        || moved.pc() != 3 || moved.activeMask() != 0x55555555u
        || moved.terminated())
        return false;
    moved.step();
    moved.step();
    if (moved.pc() != 1 || moved.activeMask() != 0xaaaaaaaau) return false;
    moved.step();
    moved.step();
    moved.step();
    if (moved.pc() != 4 || moved.activeMask() != 0xffffffffu) return false;
    moved.step();
    moved.step();
    return moved.terminated();
}

bool copyAfterPathSwitchPreservesIndependentSnapshots()
{
    ExecutionState original(parse(
        "@p0 BRA taken, reconv\n"
        "ADD r0, r0, 1\n"
        "JMP reconv\n"
        "taken:\n"
        "ADD r1, r1, 1\n"
        "reconv:\n"
        "ADD r2, r2, 1\n"
        "EXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        original.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    original.step();
    original.step();
    original.step();
    constexpr std::uint32_t deferredMask = 0xaaaaaaaau;
    if (original.pc() != 1 || original.activeMask() != deferredMask) return false;

    ExecutionState snapshot(original);
    if (snapshot.pc() != 1 || snapshot.activeMask() != deferredMask
        || !lanesMatch(snapshot, original.lanes()))
        return false;

    original.step();
    if (original.pc() != 2 || snapshot.pc() != 1
        || original.lanes()[1].general_purpose_registers[0] != 1
        || snapshot.lanes()[1].general_purpose_registers[0] != 0
        || original.activeMask() != deferredMask
        || snapshot.activeMask() != deferredMask)
        return false;
    snapshot.step();
    if (snapshot.pc() != 2
        || snapshot.lanes()[1].general_purpose_registers[0] != 1)
        return false;

    original.step();
    if (original.pc() != 4 || snapshot.pc() != 2) return false;
    original.step();
    if (original.pc() != 4 || original.activeMask() != 0xffffffffu
        || snapshot.pc() != 2 || snapshot.activeMask() != deferredMask)
        return false;
    snapshot.step();
    snapshot.step();
    if (snapshot.pc() != 4 || snapshot.activeMask() != 0xffffffffu
        || original.lanes()[0].general_purpose_registers[2] != 0
        || snapshot.lanes()[0].general_purpose_registers[2] != 0)
        return false;

    original.step();
    if (original.pc() != 5 || snapshot.pc() != 4
        || original.lanes()[0].general_purpose_registers[2] != 1
        || snapshot.lanes()[0].general_purpose_registers[2] != 0)
        return false;
    snapshot.step();
    if (snapshot.pc() != 5) return false;
    original.step();
    snapshot.step();
    if (!original.terminated() || !snapshot.terminated()
        || original.activeMask() != 0 || snapshot.activeMask() != 0)
        return false;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (original.lanes()[lane].general_purpose_registers[0]
                != (lane % 2 == 1 ? 1u : 0u)
            || snapshot.lanes()[lane].general_purpose_registers[0]
                != (lane % 2 == 1 ? 1u : 0u)
            || original.lanes()[lane].general_purpose_registers[1]
                != (lane % 2 == 0 ? 1u : 0u)
            || snapshot.lanes()[lane].general_purpose_registers[1]
                != (lane % 2 == 0 ? 1u : 0u)
            || original.lanes()[lane].general_purpose_registers[2] != 1
            || snapshot.lanes()[lane].general_purpose_registers[2] != 1)
            return false;
    return true;
}

bool moveAfterPathSwitchDoesNotRestoreRetiredLanes()
{
    ExecutionState source(parse(
        "@p0 BRA taken, reconv\n"
        "JMP reconv\n"
        "taken:\n"
        "@p1 EXIT\n"
        "ADD r0, r0, 1\n"
        "reconv:\n"
        "ADD r1, r1, 1\n"
        "EXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        source.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
        source.lanes()[lane].predicate_registers[1] = lane % 4 == 0;
    }
    source.step();
    source.step();
    if (source.pc() != 3 || source.activeMask() != 0x44444444u) return false;
    source.step();
    if (source.pc() != 4 || source.activeMask() != 0x44444444u) return false;
    source.step();
    constexpr std::uint32_t deferredMask = 0xaaaaaaaau;
    if (source.pc() != 1 || source.activeMask() != deferredMask) return false;

    ExecutionState moved(std::move(source));
    if (!source.terminated() || source.activeMask() != 0
        || moved.pc() != 1 || moved.activeMask() != deferredMask
        || moved.terminated())
        return false;
    moved.step();
    moved.step();
    constexpr std::uint32_t survivingMask = 0xeeeeeeeeu;
    if (moved.pc() != 4 || moved.activeMask() != survivingMask) return false;
    moved.step();
    if (moved.pc() != 5 || moved.activeMask() != survivingMask) return false;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const bool survives = lane % 4 != 0;
        if (moved.lanes()[lane].general_purpose_registers[0]
                != (lane % 4 == 2 ? 1u : 0u)
            || moved.lanes()[lane].general_purpose_registers[1]
                != (survives ? 1u : 0u))
            return false;
    }
    moved.step();
    return moved.terminated() && moved.activeMask() == 0;
}

bool rejectedInRegionJumpsCanContinueToReunion()
{
    const auto run = [](bool mixedPredicate, const char* expectedError)
    {
        ExecutionState state(parse(
            "@p0 BRA taken, reconv\n"
            "ADD r0, r0, 1\n"
            "JMP reconv\n"
            "taken:\n"
            "@p1 JMP escape\n"
            "JMP reconv\n"
            "escape:\n"
            "ADD r9, r9, 1\n"
            "reconv:\n"
            "ADD r2, r2, 1\n"
            "EXIT"));
        for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        {
            state.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
            state.lanes()[lane].predicate_registers[1] =
                !mixedPredicate || lane % 4 == 0;
        }
        state.step();
        const auto lanesBeforeError = state.lanes();
        if (!failsWith(state, expectedError)
            || state.pc() != 3 || state.activeMask() != 0x55555555u
            || !lanesMatch(state, lanesBeforeError) || state.terminated())
            return false;

        for (auto& lane : state.lanes()) lane.predicate_registers[1] = false;
        state.step();
        if (state.pc() != 4) return false;
        state.step();
        if (state.pc() != 6) return false;
        state.step();
        constexpr std::uint32_t deferredMask = 0xaaaaaaaau;
        if (state.pc() != 1 || state.activeMask() != deferredMask) return false;
        state.step();
        state.step();
        if (state.pc() != 6 || state.activeMask() != deferredMask) return false;
        state.step();
        if (state.pc() != 6 || state.activeMask() != 0xffffffffu) return false;
        state.step();
        for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
            if (state.lanes()[lane].general_purpose_registers[0]
                    != (lane % 2 == 1 ? 1u : 0u)
                || state.lanes()[lane].general_purpose_registers[2] != 1
                || state.lanes()[lane].general_purpose_registers[9] != 0)
                return false;
        state.step();
        return state.terminated() && state.activeMask() == 0;
    };

    return run(true, "predicated JMP requires a uniform predicate")
        && run(false, "JMP within a divergent region must target reconvergence");
}

bool uniformBraIsRejectedInsideDivergentRegion()
{
    ExecutionState state(parse(
        "@p0 BRA taken, outerReconv\n"
        "ADD r0, r0, 1\n"
        "JMP outerReconv\n"
        "taken:\n"
        "BRA innerTaken, outerReconv\n"
        "ADD r1, r1, 1\n"
        "innerTaken:\n"
        "ADD r2, r2, 1\n"
        "outerReconv:\n"
        "ADD r3, r3, 1\n"
        "EXIT"));
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        state.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
    state.step();
    const std::uint32_t takenMask = 0x55555555u;
    if (state.pc() != 3 || state.activeMask() != takenMask) return false;
    const auto lanesBeforeError = state.lanes();
    return failsWith(state, "nested BRA")
        && state.pc() == 3 && state.activeMask() == takenMask
        && !state.terminated() && lanesMatch(state, lanesBeforeError);
}

bool ordinaryExplicitAdvancePreservesBehavior()
{
    ExecutionState state(parse("ADD r0, r0, 1\nEXIT"));
    const auto lanesBeforeAdvance = state.lanes();
    state.advanceProgramCounter();
    if (state.pc() != 1 || state.activeMask() != 0xffffffffu
        || state.terminated() || !lanesMatch(state, lanesBeforeAdvance))
        return false;
    state.step();
    return state.terminated() && state.activeMask() == 0;
}

bool malformedBranchOperandsAndTargetsFail()
{
    Program malformedBra;
    malformedBra.instructions.push_back({Opcode::BRA, {GprIndex::R0}, {}, {}});
    ExecutionState badBra(std::move(malformedBra));
    if (!failsWith(badBra, "invalid operand count")
        || badBra.pc() != 0 || badBra.activeMask() != 0xffffffffu)
        return false;

    Program wrongJumpOperand;
    wrongJumpOperand.instructions.push_back({Opcode::JMP, {GprIndex::R0}, {}, {}});
    ExecutionState badJumpOperand(std::move(wrongJumpOperand));
    if (!failsWith(badJumpOperand, "invalid operands for JMP")
        || badJumpOperand.pc() != 0)
        return false;

    Program missingTarget = parse("JMP target\nEXIT\ntarget:\nEXIT");
    missingTarget.labels.erase("target");
    ExecutionState missing(std::move(missingTarget));
    if (!failsWith(missing, "undefined JMP target label")
        || missing.pc() != 0)
        return false;

    Program endTarget = parse("JMP target\nEXIT\ntarget:");
    ExecutionState pastEnd(std::move(endTarget));
    if (!failsWith(pastEnd, "target does not identify an instruction")
        || pastEnd.pc() != 0)
        return false;

    ExecutionState fallsOff(parse("target:\nEXIT\n@p0 JMP target"));
    for (auto& lane : fallsOff.lanes())
        lane.predicate_registers[0] = false;
    fallsOff.advanceProgramCounter();
    if (!failsWith(fallsOff, "program ends while lanes remain active")
        || fallsOff.pc() != 1 || fallsOff.terminated())
        return false;

    Program malformedReconv = parse(
        "BRA target, reconv\nEXIT\ntarget:\nEXIT\nreconv:\nEXIT");
    malformedReconv.labels["reconv"] = malformedReconv.instructions.size();
    ExecutionState badReconv(std::move(malformedReconv));
    if (!failsWith(badReconv, "reconvergence target")
        || badReconv.pc() != 0)
        return false;

    Program invalidOrdering = parse(
        "BRA target, reconv\nEXIT\ntarget:\nEXIT\nreconv:\nEXIT");
    invalidOrdering.labels["target"] = 0;
    ExecutionState badOrdering(std::move(invalidOrdering));
    return failsWith(badOrdering, "invalid BRA target or reconvergence ordering")
        && badOrdering.pc() == 0;
}
} // namespace

int main()
{
    if (!jumpForwardAndPredicatedBackward()) return 1;
    if (!uniformBraTakesOrFallsThrough()) return 1;
    if (!mixedBranchPredicatesFailWithoutChangingState()) return 1;
    if (!mixedBraTracksTakenAndDeferredLanes()) return 1;
    if (!directJumpsReachReconvergenceFromBothPaths()) return 1;
    if (!exitsOnBothPathsPreserveOnlyLiveLanes()) return 10;
    if (!rejectsUnsupportedOperationsAtomicallyInsideRegion()) return 1;
    if (!movesDivergentRegionState()) return 1;
    if (!copyAfterPathSwitchPreservesIndependentSnapshots()) return 1;
    if (!moveAfterPathSwitchDoesNotRestoreRetiredLanes()) return 1;
    if (!rejectedInRegionJumpsCanContinueToReunion()) return 1;
    if (!uniformBraIsRejectedInsideDivergentRegion()) return 1;
    if (!ordinaryExplicitAdvancePreservesBehavior()) return 1;
    if (!malformedBranchOperandsAndTargetsFail()) return 1;
    return 0;
}
