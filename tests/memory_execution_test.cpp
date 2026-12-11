#include <simtlab/isa/execution_state.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace
{
using namespace simtlab;

static_assert(std::is_constructible_v<ExecutionState, Program, GlobalMemory&>);
static_assert(!std::is_constructible_v<ExecutionState, Program, GlobalMemory&&>);

bool loadsWidthsFromLaneAddresses()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE * 8);
    ExecutionState state(parse(
        "LDG r4, [r1], 1\n"
        "LDG r5, [r1+1], 2\n"
        "LDG r6, [r1], 4\n"
        "EXIT"), memory);

    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto address = allocation.base + static_cast<GlobalAddress>(lane * 8);
        const auto value = 0xa5000000u | static_cast<std::uint32_t>(lane * 0x010101u);
        state.lanes()[lane].general_purpose_registers[1] = address;
        state.lanes()[lane].general_purpose_registers[4] = 0xeeeeeeeeu;
        state.lanes()[lane].general_purpose_registers[5] = 0xeeeeeeeeu;
        state.lanes()[lane].general_purpose_registers[6] = 0xeeeeeeeeu;
        memory.store(address, value, 4);
    }

    for (std::size_t instruction = 0; instruction < 3; ++instruction)
    {
        state.step();
        if (state.pc() != instruction + 1) return false;
    }

    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto value = 0xa5000000u | static_cast<std::uint32_t>(lane * 0x010101u);
        const auto& registers = state.lanes()[lane].general_purpose_registers;
        if (registers[4] != (value & 0xffu)
            || registers[5] != ((value >> 8u) & 0xffffu)
            || registers[6] != value)
            return false;
    }
    return true;
}

bool loadsUsingLaneSpecificRegisterOffsets()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE * 12);
    ExecutionState state(parse("LDG r8, [r1+r2], 4\nEXIT"), memory);

    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto baseOffset = static_cast<GlobalAddress>(lane * 8);
        const auto indexOffset = static_cast<GlobalAddress>(lane);
        const auto address = allocation.base + baseOffset + indexOffset;
        const auto value = 0x12340000u + static_cast<std::uint32_t>(lane * 257u);
        state.lanes()[lane].general_purpose_registers[1] = allocation.base + baseOffset;
        state.lanes()[lane].general_purpose_registers[2] = indexOffset;
        state.lanes()[lane].general_purpose_registers[8] = 0xffffffffu;
        memory.store(address, value, 4);
    }

    state.step();
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto expected = 0x12340000u + static_cast<std::uint32_t>(lane * 257u);
        if (state.lanes()[lane].general_purpose_registers[8] != expected) return false;
    }
    return state.pc() == 1;
}

bool predicationSkipsInactiveAndFalsePredicatedLanes()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE * 4);
    ExecutionState state(parse(
        "@p0 EXIT\n"
        "@p1 LDG r4, [r1], 4\n"
        "EXIT"), memory);

    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const bool exitsBeforeLoad = lane % 4 == 0;
        const bool participatesInLoad = lane % 2 == 0;
        auto& laneState = state.lanes()[lane];
        laneState.predicate_registers[0] = exitsBeforeLoad;
        laneState.predicate_registers[1] = participatesInLoad;
        laneState.general_purpose_registers[1] =
            std::numeric_limits<std::uint32_t>::max();
        laneState.general_purpose_registers[4] = 0xfeedfaceu;

        if (!exitsBeforeLoad && participatesInLoad)
        {
            const auto address = allocation.base + static_cast<GlobalAddress>(lane * 4);
            laneState.general_purpose_registers[1] = address;
            memory.store(address, 0x80000000u + static_cast<std::uint32_t>(lane), 4);
        }
    }

    state.step();
    const auto initialMask = state.activeMask();
    if (initialMask == 0xffffffffu || state.pc() != 1) return false;
    state.step();
    if (state.pc() != 2 || state.activeMask() != initialMask) return false;

    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const bool exitsBeforeLoad = lane % 4 == 0;
        const bool participatesInLoad = lane % 2 == 0;
        const auto expected = !exitsBeforeLoad && participatesInLoad
            ? 0x80000000u + static_cast<std::uint32_t>(lane)
            : 0xfeedfaceu;
        if (state.lanes()[lane].general_purpose_registers[4] != expected) return false;
    }

    state.step();
    return state.terminated();
}

bool failedLoadDoesNotPartiallyUpdateDestinations()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(16);
    ExecutionState state(parse("LDG r3, [r1], 4\nEXIT"), memory);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].general_purpose_registers[1] =
            allocation.base + static_cast<GlobalAddress>(lane * 4);
        state.lanes()[lane].general_purpose_registers[3] = 0xabcdef01u;
    }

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

    if (state.pc() != 0 || state.terminated()) return false;
    for (const auto& lane : state.lanes())
        if (lane.general_purpose_registers[3] != 0xabcdef01u) return false;
    return true;
}

bool loadRequiresMemoryBinding()
{
    ExecutionState state(parse("LDG r0, [r1], 4\nEXIT"));
    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        return std::string(error.what()).find("requires a bound global memory") != std::string::npos
            && state.pc() == 0;
    }
}

bool fullyPredicatedOffLoadNeedsNoMemory()
{
    ExecutionState state(parse("@p0 LDG r0, [r1], 4\nEXIT"));
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();
        lane.general_purpose_registers[0] = 0x12345678u;
    }

    state.step();
    if (state.pc() != 1 || state.activeMask() != 0xffffffffu) return false;
    for (const auto& lane : state.lanes())
        if (lane.general_purpose_registers[0] != 0x12345678u) return false;
    state.step();
    return state.terminated();
}

bool invalidLdgOperandsAreRejected()
{
    GlobalMemory memory;
    Program program;
    program.instructions.push_back({
        Opcode::LDG,
        {GprIndex::R0,
         MemoryOperand{static_cast<GprIndex>(GPR_COUNT), std::monostate{}},
         MemoryWidth::WORD},
        {},
        {}});
    program.instructions.push_back({Opcode::EXIT, {}, {}, {}});
    ExecutionState state(std::move(program), memory);
    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        return std::string(error.what()).find("invalid base GPR index for LDG") != std::string::npos
            && state.pc() == 0;
    }
}

bool rejectsShortLdgOperandList()
{
    GlobalMemory memory;
    Program program;
    program.instructions.push_back({
        Opcode::LDG,
        {GprIndex::R0, MemoryOperand{GprIndex::R1, std::monostate{}}},
        {},
        {}});
    program.instructions.push_back({Opcode::EXIT, {}, {}, {}});
    ExecutionState state(std::move(program), memory);

    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        return std::string(error.what()).find("invalid operand count for instruction")
                != std::string::npos
            && state.pc() == 0;
    }
}

bool rejectsLongLdgOperandList()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(4);
    Program program;
    program.instructions.push_back({
        Opcode::LDG,
        {GprIndex::R0, MemoryOperand{GprIndex::R1, std::monostate{}},
         MemoryWidth::WORD, std::uint32_t{0}},
        {},
        {}});
    program.instructions.push_back({Opcode::EXIT, {}, {}, {}});
    ExecutionState state(std::move(program), memory);
    for (auto& lane : state.lanes())
        lane.general_purpose_registers[1] = allocation.base;

    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        return std::string(error.what()).find("invalid operand count for instruction")
                != std::string::npos
            && state.pc() == 0;
    }
}

bool rejectsInvalidLdgDestinationIndex()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(4);
    Program program;
    program.instructions.push_back({
        Opcode::LDG,
        {static_cast<GprIndex>(GPR_COUNT),
         MemoryOperand{GprIndex::R1, std::monostate{}}, MemoryWidth::WORD},
        {},
        {}});
    program.instructions.push_back({Opcode::EXIT, {}, {}, {}});
    ExecutionState state(std::move(program), memory);
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        for (std::size_t registerIndex = 0; registerIndex < GPR_COUNT; ++registerIndex)
            registers[registerIndex] =
                0x12340000u + static_cast<std::uint32_t>(laneIndex * GPR_COUNT + registerIndex);
        registers[1] = allocation.base;
    }

    std::array<std::array<std::uint32_t, GPR_COUNT>, WARP_SIZE> originalRegisters{};
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        originalRegisters[laneIndex] = state.lanes()[laneIndex].general_purpose_registers;

    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        if (std::string(error.what()).find("expected valid GPR operand") == std::string::npos
            || state.pc() != 0)
            return false;
    }

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers != originalRegisters[laneIndex])
            return false;
    return true;
}

bool rejectsInvalidLdgRegisterOffsetIndex()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(4);
    Program program;
    program.instructions.push_back({
        Opcode::LDG,
        {GprIndex::R0,
         MemoryOperand{GprIndex::R1, static_cast<GprIndex>(GPR_COUNT)},
         MemoryWidth::WORD},
        {},
        {}});
    program.instructions.push_back({Opcode::EXIT, {}, {}, {}});
    ExecutionState state(std::move(program), memory);
    for (auto& lane : state.lanes())
        lane.general_purpose_registers[1] = allocation.base;

    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        return std::string(error.what()).find("invalid offset GPR index for LDG")
                != std::string::npos
            && state.pc() == 0;
    }
}

bool movingExecutionStateTransfersGlobalMemoryBinding()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(4);
    memory.store(allocation.base, 0xdecafbad, 4);

    ExecutionState source(parse("LDG r3, [r1], 4\nEXIT"), memory);
    for (auto& lane : source.lanes())
    {
        lane.general_purpose_registers[1] = allocation.base;
        lane.general_purpose_registers[3] = 0;
    }

    ExecutionState moved(std::move(source));
    if (source.pc() != 0 || !source.terminated() || !source.program().instructions.empty()
        || source.activeMask() != 0)
        return false;
    try
    {
        source.currentInstruction();
        return false;
    }
    catch (const std::out_of_range&) {}

    moved.step();
    if (moved.pc() != 1 || moved.terminated()) return false;
    for (const auto& lane : moved.lanes())
        if (lane.general_purpose_registers[3] != 0xdecafbadu) return false;
    return true;
}
} // namespace

int main()
{
    if (!loadsWidthsFromLaneAddresses()) return 1;
    if (!loadsUsingLaneSpecificRegisterOffsets()) return 1;
    if (!predicationSkipsInactiveAndFalsePredicatedLanes()) return 1;
    if (!failedLoadDoesNotPartiallyUpdateDestinations()) return 1;
    if (!loadRequiresMemoryBinding()) return 1;
    if (!fullyPredicatedOffLoadNeedsNoMemory()) return 1;
    if (!invalidLdgOperandsAreRejected()) return 1;
    if (!rejectsShortLdgOperandList()) return 1;
    if (!rejectsLongLdgOperandList()) return 1;
    if (!rejectsInvalidLdgDestinationIndex()) return 1;
    if (!rejectsInvalidLdgRegisterOffsetIndex()) return 1;
    if (!movingExecutionStateTransfersGlobalMemoryBinding()) return 1;
    return 0;
}
