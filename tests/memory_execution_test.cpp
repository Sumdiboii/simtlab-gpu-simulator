#include <simtlab/isa/execution_state.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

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

bool effectiveAddressOverflowDoesNotPartiallyUpdateLoadDestinations()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(4);
    memory.store(allocation.base, 0x12345678u, 4);
    ExecutionState state(parse("LDG r4, [r1+r2], 4\nEXIT"), memory);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = allocation.base;
        lane.general_purpose_registers[2] = 0;
        lane.general_purpose_registers[4] = 0xabcdef01u;
    }
    state.lanes()[1].general_purpose_registers[1] =
        std::numeric_limits<GlobalAddress>::max();
    state.lanes()[1].general_purpose_registers[2] = 1;
    const auto activeMask = state.activeMask();

    try
    {
        state.step();
        return false;
    }
    catch (const std::out_of_range& error)
    {
        if (std::string(error.what()).find("effective address overflow") == std::string::npos)
            return false;
    }

    if (state.pc() != 0 || state.terminated() || state.activeMask() != activeMask)
        return false;
    for (const auto& lane : state.lanes())
        if (lane.general_purpose_registers[4] != 0xabcdef01u) return false;
    return memory.load(allocation.base, 4) == 0x12345678u;
}

bool loadRequiresMemoryBinding()
{
    ExecutionState state(parse("LDG r0, [r1], 4\nEXIT"));
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& lane = state.lanes()[laneIndex];
        lane.general_purpose_registers[0] = 0x12340000u + static_cast<std::uint32_t>(laneIndex);
        lane.general_purpose_registers[1] = 0x80000000u + static_cast<std::uint32_t>(laneIndex);
        lane.predicate_registers[0] = laneIndex % 2 == 0;
    }
    const auto originalLanes = state.lanes();
    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        if (std::string(error.what()).find("requires a bound global memory") == std::string::npos
            || state.pc() != 0 || state.activeMask() != 0xffffffffu)
            return false;
    }
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers
                != originalLanes[laneIndex].general_purpose_registers
            || state.lanes()[laneIndex].predicate_registers
                != originalLanes[laneIndex].predicate_registers)
            return false;
    return true;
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

bool storesWidthsUsingLaneAddresses()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE * 12);
    ExecutionState state(parse(
        "STG [r1], r2, 1\n"
        "STG [r1+4], r3, 2\n"
        "STG [r1+8], r4, 4\n"
        "EXIT"), memory);

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        registers[1] = allocation.base + static_cast<GlobalAddress>(laneIndex * 12);
        registers[2] = 0xa1b2c300u + static_cast<std::uint32_t>(laneIndex);
        registers[3] = 0xd4e50000u + static_cast<std::uint32_t>(laneIndex);
        registers[4] = 0x12340000u + static_cast<std::uint32_t>(laneIndex);
    }

    for (std::size_t instructionIndex = 0; instructionIndex < 3; ++instructionIndex)
    {
        state.step();
        if (state.pc() != instructionIndex + 1) return false;
    }

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const auto address = allocation.base + static_cast<GlobalAddress>(laneIndex * 12);
        const auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        if (memory.load(address, 1) != (registers[2] & 0xffu)
            || memory.load(address + 4, 2) != (registers[3] & 0xffffu)
            || memory.load(address + 8, 4) != registers[4])
            return false;
    }
    return true;
}

bool storesUsingLaneSpecificRegisterOffsets()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE * 12);
    ExecutionState state(parse("STG [r1+r2], r3, 4\nEXIT"), memory);

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        registers[1] = allocation.base + static_cast<GlobalAddress>(laneIndex * 8);
        registers[2] = static_cast<std::uint32_t>(laneIndex * 4);
        registers[3] = 0x5a000000u + static_cast<std::uint32_t>(laneIndex);
    }

    state.step();
    if (state.pc() != 1) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const auto address = allocation.base + static_cast<GlobalAddress>(laneIndex * 12);
        if (memory.load(address, 4) != 0x5a000000u + static_cast<std::uint32_t>(laneIndex))
            return false;
    }
    return true;
}

bool memoryInstructionSuccessAdvancesToNextInstruction()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE * 8);
    ExecutionState state(parse(
        "LDG r3, [r1], 4\n"
        "ADD r4, r3, 1\n"
        "STG [r2], r4, 4\n"
        "EXIT"), memory);

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        registers[1] = allocation.base + static_cast<GlobalAddress>(laneIndex * 4);
        registers[2] = allocation.base + static_cast<GlobalAddress>((WARP_SIZE + laneIndex) * 4);
        registers[3] = 0xdeadbeefu;
        registers[4] = 0xcafebabeu;
        memory.store(registers[1], 0x1000u + static_cast<std::uint32_t>(laneIndex), 4);
    }

    state.step();
    if (state.pc() != 1) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers[3]
            != 0x1000u + static_cast<std::uint32_t>(laneIndex))
            return false;

    state.step();
    if (state.pc() != 2) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers[4]
            != 0x1001u + static_cast<std::uint32_t>(laneIndex))
            return false;

    state.step();
    if (state.pc() != 3) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const auto address =
            allocation.base + static_cast<GlobalAddress>((WARP_SIZE + laneIndex) * 4);
        if (memory.load(address, 4) != 0x1001u + static_cast<std::uint32_t>(laneIndex))
            return false;
    }

    state.step();
    return state.terminated() && state.pc() == 4;
}

bool predicatedAndInactiveStoreLanesDoNotAccessMemory()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE * 4);
    ExecutionState state(parse(
        "@p0 EXIT\n"
        "@p1 STG [r1], r2, 4\n"
        "EXIT"), memory);

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const bool exitsBeforeStore = laneIndex % 4 == 0;
        const bool participatesInStore = laneIndex % 2 == 0;
        auto& lane = state.lanes()[laneIndex];
        lane.predicate_registers[0] = exitsBeforeStore;
        lane.predicate_registers[1] = participatesInStore;
        lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();
        lane.general_purpose_registers[2] = 0x80000000u + static_cast<std::uint32_t>(laneIndex);
        if (!exitsBeforeStore && participatesInStore)
            lane.general_purpose_registers[1] =
                allocation.base + static_cast<GlobalAddress>(laneIndex * 4);
    }

    state.step();
    const auto activeMask = state.activeMask();
    if (activeMask == 0xffffffffu || state.pc() != 1) return false;
    state.step();
    if (state.pc() != 2 || state.activeMask() != activeMask) return false;

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const bool shouldStore = laneIndex % 4 != 0 && laneIndex % 2 == 0;
        const auto address = allocation.base + static_cast<GlobalAddress>(laneIndex * 4);
        const auto expected = shouldStore
            ? 0x80000000u + static_cast<std::uint32_t>(laneIndex) : 0u;
        if (memory.load(address, 4) != expected) return false;
    }
    state.step();
    return state.terminated();
}

bool zeroParticipatingStoresNeedNoMemoryBinding()
{
    ExecutionState state(parse("@p0 STG [r1], r2, 4\nEXIT"));
    for (auto& lane : state.lanes())
    {
        lane.predicate_registers[0] = false;
        lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();
        lane.general_purpose_registers[2] = 0xffffffffu;
    }

    state.step();
    if (state.pc() != 1 || state.activeMask() != 0xffffffffu) return false;
    state.step();
    return state.terminated();
}

bool participatingStoreRequiresMemoryBinding()
{
    ExecutionState state(parse("STG [r1], r2, 4\nEXIT"));
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& lane = state.lanes()[laneIndex];
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[2] = 0x12345678u + static_cast<std::uint32_t>(laneIndex);
        lane.predicate_registers[0] = laneIndex % 2 == 0;
    }
    const auto originalLanes = state.lanes();

    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error& error)
    {
        if (std::string(error.what()).find("STG requires a bound global memory")
                == std::string::npos
            || state.pc() != 0 || state.terminated() || state.activeMask() != 0xffffffffu)
            return false;
    }
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers
                != originalLanes[laneIndex].general_purpose_registers
            || state.lanes()[laneIndex].predicate_registers
                != originalLanes[laneIndex].predicate_registers)
            return false;
    return true;
}

bool invalidStoreRangeDoesNotPartiallyModifyMemory()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(16);
    for (std::uint32_t offset = 0; offset < allocation.size; ++offset)
        memory.store(allocation.base + offset, 0x5au, 1);
    ExecutionState state(parse("STG [r1], r2, 4\nEXIT"), memory);
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        state.lanes()[laneIndex].general_purpose_registers[1] = allocation.base;
        state.lanes()[laneIndex].general_purpose_registers[2] =
            0xa0000000u + static_cast<std::uint32_t>(laneIndex);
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

    if (state.pc() != 0 || state.terminated()) return false;
    for (std::uint32_t offset = 0; offset < allocation.size; ++offset)
        if (memory.load(allocation.base + offset, 1) != 0x5au) return false;
    return true;
}

bool effectiveAddressOverflowDoesNotPartiallyModifyMemory()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(16);
    for (std::uint32_t offset = 0; offset < allocation.size; ++offset)
        memory.store(allocation.base + offset, 0x7cu, 1);
    ExecutionState state(parse("STG [r1+r3], r2, 4\nEXIT"), memory);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = allocation.base;
        lane.general_purpose_registers[2] = 0xa5a5a5a5u;
        lane.general_purpose_registers[3] = 0;
    }
    state.lanes()[1].general_purpose_registers[1] =
        std::numeric_limits<GlobalAddress>::max();
    state.lanes()[1].general_purpose_registers[3] = 1;

    try
    {
        state.step();
        return false;
    }
    catch (const std::out_of_range& error)
    {
        if (std::string(error.what()).find("effective address overflow") == std::string::npos)
            return false;
    }

    if (state.pc() != 0 || state.terminated()) return false;
    for (std::uint32_t offset = 0; offset < allocation.size; ++offset)
        if (memory.load(allocation.base + offset, 1) != 0x7cu) return false;
    return true;
}

bool malformedStgOperandsAreRejected(const std::vector<Operand>& operands)
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(16);
    for (std::uint32_t offset = 0; offset < allocation.size; ++offset)
        memory.store(allocation.base + offset, 0x6bu, 1);

    Program program;
    program.instructions.push_back({Opcode::STG, operands, {}, {}});
    program.instructions.push_back({Opcode::EXIT, {}, {}, {}});
    ExecutionState state(std::move(program), memory);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = allocation.base;
        lane.general_purpose_registers[2] = 0xdeadbeefu;
    }

    try
    {
        state.step();
        return false;
    }
    catch (const std::runtime_error&)
    {
        if (state.pc() != 0 || state.terminated()) return false;
    }

    for (std::uint32_t offset = 0; offset < allocation.size; ++offset)
        if (memory.load(allocation.base + offset, 1) != 0x6bu) return false;
    return true;
}

bool malformedStgInstructionsAreRejected()
{
    const auto validMemory = MemoryOperand{GprIndex::R1, std::monostate{}};
    if (!malformedStgOperandsAreRejected({validMemory, GprIndex::R2})
        || !malformedStgOperandsAreRejected(
            {validMemory, GprIndex::R2, MemoryWidth::WORD, std::uint32_t{0}})
        || !malformedStgOperandsAreRejected(
            {validMemory, static_cast<GprIndex>(GPR_COUNT), MemoryWidth::WORD})
        || !malformedStgOperandsAreRejected(
            {MemoryOperand{static_cast<GprIndex>(GPR_COUNT), std::monostate{}},
             GprIndex::R2, MemoryWidth::WORD})
        || !malformedStgOperandsAreRejected(
            {MemoryOperand{GprIndex::R1, static_cast<GprIndex>(GPR_COUNT)},
             GprIndex::R2, MemoryWidth::WORD})
        || !malformedStgOperandsAreRejected(
            {GprIndex::R1, GprIndex::R2, MemoryWidth::WORD})
        || !malformedStgOperandsAreRejected(
            {validMemory, MemoryOperand{GprIndex::R2, std::monostate{}}, MemoryWidth::WORD})
        || !malformedStgOperandsAreRejected(
            {validMemory, GprIndex::R2, std::uint32_t{4}})
        || !malformedStgOperandsAreRejected(
            {validMemory, GprIndex::R2, static_cast<MemoryWidth>(3)}))
        return false;
    return true;
}

bool overlappingStoresUseHighestLaneId()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(WARP_SIZE + 3);
    ExecutionState state(parse("STG [r1], r2, 4\nEXIT"), memory);
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        state.lanes()[laneIndex].general_purpose_registers[1] =
            allocation.base + static_cast<GlobalAddress>(laneIndex);
        state.lanes()[laneIndex].general_purpose_registers[2] =
            0x01010101u * static_cast<std::uint32_t>(laneIndex);
    }

    state.step();
    if (state.pc() != 1) return false;
    for (std::uint32_t byteIndex = 0; byteIndex < allocation.size; ++byteIndex)
    {
        const auto lastWriter = std::min<std::uint32_t>(byteIndex, WARP_SIZE - 1);
        if (memory.load(allocation.base + byteIndex, 1) != lastWriter) return false;
    }
    return true;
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
    if (!effectiveAddressOverflowDoesNotPartiallyUpdateLoadDestinations()) return 1;
    if (!loadRequiresMemoryBinding()) return 1;
    if (!fullyPredicatedOffLoadNeedsNoMemory()) return 1;
    if (!invalidLdgOperandsAreRejected()) return 1;
    if (!rejectsShortLdgOperandList()) return 1;
    if (!rejectsLongLdgOperandList()) return 1;
    if (!rejectsInvalidLdgDestinationIndex()) return 1;
    if (!rejectsInvalidLdgRegisterOffsetIndex()) return 1;
    if (!storesWidthsUsingLaneAddresses()) return 1;
    if (!storesUsingLaneSpecificRegisterOffsets()) return 1;
    if (!memoryInstructionSuccessAdvancesToNextInstruction()) return 1;
    if (!predicatedAndInactiveStoreLanesDoNotAccessMemory()) return 1;
    if (!zeroParticipatingStoresNeedNoMemoryBinding()) return 1;
    if (!participatingStoreRequiresMemoryBinding()) return 1;
    if (!invalidStoreRangeDoesNotPartiallyModifyMemory()) return 1;
    if (!effectiveAddressOverflowDoesNotPartiallyModifyMemory()) return 1;
    if (!malformedStgInstructionsAreRejected()) return 1;
    if (!overlappingStoresUseHighestLaneId()) return 1;
    if (!movingExecutionStateTransfersGlobalMemoryBinding()) return 1;
    return 0;
}
