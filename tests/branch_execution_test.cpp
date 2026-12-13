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
    if (!failsWith(branch, "BRA reconvergence is unsupported")
        || branch.pc() != 4 || branch.activeMask() != takenMask
        || branch.terminated())
        return false;

    snapshot.step();
    return snapshot.pc() == 4
        && failsWith(snapshot, "BRA reconvergence is unsupported")
        && snapshot.pc() == 4 && snapshot.activeMask() == takenMask
        && !snapshot.terminated();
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
    if (!ordinaryExplicitAdvancePreservesBehavior()) return 1;
    if (!malformedBranchOperandsAndTargetsFail()) return 1;
    return 0;
}
