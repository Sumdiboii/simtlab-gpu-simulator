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

static_assert(std::is_constructible_v<ExecutionState, Program, SharedMemory&>);
static_assert(!std::is_constructible_v<ExecutionState, Program, SharedMemory&&>);
static_assert(std::is_constructible_v<ExecutionState, Program, GlobalMemory&, SharedMemory&>);
static_assert(!std::is_constructible_v<ExecutionState, Program, GlobalMemory&, SharedMemory&&>);

bool executeFailsWith(ExecutionState& state, const char* messageFragment)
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

bool ldsWidthsAndAddressForms()
{
    SharedMemory shared(1024);
    ExecutionState state(parse(
        "LDS r4, [r1+1], 1\n"
        "LDS r5, [r2-1], 2\n"
        "LDS r6, [r3+r7], 4\n"
        "ADD r8, r6, 1\n"
        "EXIT"), shared);

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        const auto lane = static_cast<std::uint32_t>(laneIndex);
        registers[1] = static_cast<std::uint32_t>(laneIndex * 4);
        registers[2] = 257u + lane * 4u;
        registers[3] = 512u + lane * 8u;
        registers[7] = lane;
        shared.store(registers[1] + 1, 0xaabbcc00u + lane, 1);
        shared.store(registers[2] - 1, 0xd000u + lane, 2);
        shared.store(registers[3] + registers[7], 0x12340000u + lane, 4);
        registers[4] = registers[5] = registers[6] = 0xeeeeeeeeu;
    }

    for (std::size_t instructionIndex = 0; instructionIndex < 3; ++instructionIndex)
    {
        state.step();
        if (state.pc() != instructionIndex + 1) return false;
    }

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const auto lane = static_cast<std::uint32_t>(laneIndex);
        const auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        if (registers[4] != ((0xaabbcc00u + lane) & 0xffu)
            || registers[5] != 0xd000u + lane
            || registers[6] != 0x12340000u + lane)
            return false;
    }

    state.step();
    if (state.pc() != 4) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers[8]
            != 0x12340001u + static_cast<std::uint32_t>(laneIndex))
            return false;
    return true;
}

bool stsWidthsAndAddressForms()
{
    SharedMemory shared(1024);
    ExecutionState state(parse(
        "STS [r1+1], r4, 1\n"
        "STS [r2-1], r5, 2\n"
        "STS [r3+r7], r6, 4\n"
        "ADD r8, r6, 1\n"
        "EXIT"), shared);

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& registers = state.lanes()[laneIndex].general_purpose_registers;
        const auto lane = static_cast<std::uint32_t>(laneIndex);
        registers[1] = static_cast<std::uint32_t>(laneIndex * 4);
        registers[2] = 257u + lane * 4u;
        registers[3] = 512u + lane * 8u;
        registers[4] = 0xaabbcc00u + lane;
        registers[5] = 0xd000u + lane;
        registers[6] = 0x12340000u + lane;
        registers[7] = lane;
    }

    for (std::size_t instructionIndex = 0; instructionIndex < 3; ++instructionIndex)
    {
        state.step();
        if (state.pc() != instructionIndex + 1) return false;
    }
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const auto lane = static_cast<std::uint32_t>(laneIndex);
        if (shared.load(laneIndex * 4 + 1, 1) != ((0xaabbcc00u + lane) & 0xffu)
            || shared.load(256 + laneIndex * 4, 2) != 0xd000u + lane
            || shared.load(512 + laneIndex * 9, 4) != 0x12340000u + lane)
            return false;
    }

    state.step();
    if (state.pc() != 4) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        if (state.lanes()[laneIndex].general_purpose_registers[8]
            != 0x12340001u + static_cast<std::uint32_t>(laneIndex))
            return false;
    return true;
}

bool ldsSkipsRetiredAndPredicateFalseLanes()
{
    SharedMemory shared(WARP_SIZE * 4);
    ExecutionState state(parse(
        "@p0 EXIT\n"
        "@p1 LDS r4, [r1], 4\n"
        "EXIT"), shared);
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const bool exits = laneIndex % 4 == 0;
        const bool predicate = laneIndex % 2 == 0;
        auto& lane = state.lanes()[laneIndex];
        lane.predicate_registers[0] = exits;
        lane.predicate_registers[1] = predicate;
        lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();
        lane.general_purpose_registers[4] = 0xfeedfaceu;
        if (!exits && predicate)
        {
            lane.general_purpose_registers[1] =
                static_cast<std::uint32_t>(laneIndex * 4);
            shared.store(lane.general_purpose_registers[1],
                         0x80000000u + static_cast<std::uint32_t>(laneIndex), 4);
        }
    }

    state.step();
    const auto activeMask = state.activeMask();
    if (activeMask == 0xffffffffu || state.pc() != 1) return false;
    state.step();
    if (state.pc() != 2 || state.activeMask() != activeMask) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const bool shouldLoad = laneIndex % 4 != 0 && laneIndex % 2 == 0;
        const auto expected = shouldLoad
            ? 0x80000000u + static_cast<std::uint32_t>(laneIndex) : 0xfeedfaceu;
        if (state.lanes()[laneIndex].general_purpose_registers[4] != expected)
            return false;
    }
    state.step();
    return state.terminated();
}

bool stsSkipsRetiredAndPredicateFalseLanes()
{
    SharedMemory shared(WARP_SIZE * 4);
    ExecutionState state(parse(
        "@p0 EXIT\n"
        "@p1 STS [r1], r2, 4\n"
        "EXIT"), shared);
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const bool exits = laneIndex % 4 == 0;
        const bool predicate = laneIndex % 2 == 0;
        auto& lane = state.lanes()[laneIndex];
        lane.predicate_registers[0] = exits;
        lane.predicate_registers[1] = predicate;
        lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();
        lane.general_purpose_registers[2] = 0x80000000u + static_cast<std::uint32_t>(laneIndex);
        if (!exits && predicate)
            lane.general_purpose_registers[1] =
                static_cast<std::uint32_t>(laneIndex * 4);
    }

    state.step();
    const auto activeMask = state.activeMask();
    if (activeMask == 0xffffffffu || state.pc() != 1) return false;
    state.step();
    if (state.pc() != 2 || state.activeMask() != activeMask) return false;
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const bool shouldStore = laneIndex % 4 != 0 && laneIndex % 2 == 0;
        const auto expected = shouldStore
            ? 0x80000000u + static_cast<std::uint32_t>(laneIndex) : 0u;
        if (shared.load(laneIndex * 4, 4) != expected) return false;
    }
    state.step();
    return state.terminated();
}

bool zeroParticipantsAndMissingBindings()
{
    ExecutionState noBinding(parse(
        "@p0 LDS r4, [r1], 4\n"
        "@p0 STS [r1], r2, 4\n"
        "EXIT"));
    for (auto& lane : noBinding.lanes())
    {
        lane.predicate_registers[0] = false;
        lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();
        lane.general_purpose_registers[2] = 0xdeadbeefu;
        lane.general_purpose_registers[4] = 0xcafebabeu;
    }
    noBinding.step();
    if (noBinding.pc() != 1) return false;
    noBinding.step();
    if (noBinding.pc() != 2) return false;
    for (const auto& lane : noBinding.lanes())
        if (lane.general_purpose_registers[4] != 0xcafebabeu) return false;
    noBinding.step();
    if (!noBinding.terminated()) return false;

    SharedMemory shared(8);
    for (const bool isStore : {false, true})
    {
        ExecutionState missingBinding(
            parse(isStore ? "STS [r1], r2, 4\nEXIT" : "LDS r4, [r1], 4\nEXIT"));
        for (auto& lane : missingBinding.lanes())
        {
            lane.general_purpose_registers[1] = 0;
            lane.general_purpose_registers[2] = 0x12345678u;
            lane.general_purpose_registers[4] = 0xabcdef01u;
        }

        const char* expected = isStore
            ? "STS requires a bound shared memory" : "LDS requires a bound shared memory";
        if (!executeFailsWith(missingBinding, expected) || missingBinding.pc() != 0
            || missingBinding.activeMask() != 0xffffffffu)
            return false;
        for (const auto& lane : missingBinding.lanes())
            if (lane.general_purpose_registers[4] != 0xabcdef01u
                || lane.general_purpose_registers[2] != 0x12345678u)
                return false;
    }
    return shared.load(0, 4) == 0;
}

bool ldsFailureIsAtomic(bool overflow)
{
    SharedMemory shared(16);
    shared.store(0, 0x12345678u, 4);
    ExecutionState state(parse("LDS r4, [r1+r2], 4\nEXIT"), shared);
    for (auto& lane : state.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[2] = 0;
        lane.general_purpose_registers[4] = 0xabcdef01u;
    }
    state.lanes()[1].general_purpose_registers[1] = overflow
        ? std::numeric_limits<GlobalAddress>::max() : 15u;
    state.lanes()[1].general_purpose_registers[2] = overflow ? 1u : 0u;
    const auto activeMask = state.activeMask();

    if (!executeFailsWith(state, overflow ? "effective address overflow" : "shared access")
        || state.pc() != 0 || state.activeMask() != activeMask)
        return false;
    for (const auto& lane : state.lanes())
        if (lane.general_purpose_registers[4] != 0xabcdef01u) return false;
    return shared.load(0, 4) == 0x12345678u;
}

bool stsFailureIsAtomic(bool overflow)
{
    SharedMemory shared(16);
    for (SharedAddress offset = 0; offset < shared.capacity(); ++offset)
        shared.store(offset, 0x5au, 1);
    ExecutionState state(parse("STS [r1+r2], r3, 4\nEXIT"), shared);
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        auto& lane = state.lanes()[laneIndex];
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[2] = 0;
        lane.general_purpose_registers[3] = 0xa0000000u + static_cast<std::uint32_t>(laneIndex);
    }
    state.lanes()[1].general_purpose_registers[1] = overflow
        ? std::numeric_limits<GlobalAddress>::max() : 15u;
    state.lanes()[1].general_purpose_registers[2] = overflow ? 1u : 0u;
    const auto activeMask = state.activeMask();

    if (!executeFailsWith(state, overflow ? "effective address overflow" : "shared access")
        || state.pc() != 0 || state.activeMask() != activeMask)
        return false;
    for (SharedAddress offset = 0; offset < shared.capacity(); ++offset)
        if (shared.load(offset, 1) != 0x5au) return false;
    return true;
}

bool overlappingStoresUseHighestParticipatingLane()
{
    SharedMemory shared(WARP_SIZE + 3);
    ExecutionState state(parse("STS [r1], r2, 4\nEXIT"), shared);
    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        state.lanes()[laneIndex].general_purpose_registers[1] =
            static_cast<std::uint32_t>(laneIndex);
        state.lanes()[laneIndex].general_purpose_registers[2] =
            0x01010101u * static_cast<std::uint32_t>(laneIndex);
    }
    state.step();
    if (state.pc() != 1) return false;
    for (std::uint32_t byteIndex = 0; byteIndex < WARP_SIZE + 3; ++byteIndex)
    {
        const auto lastWriter = std::min<std::uint32_t>(byteIndex, WARP_SIZE - 1);
        if (shared.load(byteIndex, 1) != lastWriter) return false;
    }
    return true;
}

// This verifies explicit sequential visibility between independent warp states,
// not barriers or concurrent scheduling.
bool orderedProducerConsumerVisibilityAcrossIndependentWarps()
{
    SharedMemory shared(16);
    ExecutionState producer(parse("STS [r1], r2, 4\nEXIT"), shared);
    ExecutionState consumer(parse("LDS r3, [r1], 4\nEXIT"), shared);
    for (auto& lane : producer.lanes())
    {
        lane.general_purpose_registers[1] = 4;
        lane.general_purpose_registers[2] = 0xdecafbad;
    }
    for (auto& lane : consumer.lanes())
    {
        lane.general_purpose_registers[1] = 4;
        lane.general_purpose_registers[3] = 0;
    }

    producer.step();
    if (producer.pc() != 1) return false;
    consumer.step();
    if (consumer.pc() != 1) return false;
    for (const auto& lane : consumer.lanes())
        if (lane.general_purpose_registers[3] != 0xdecafbadu) return false;

    SharedMemory producerMemory(8);
    SharedMemory consumerMemory(8);
    ExecutionState isolatedProducer(parse("STS [r1], r2, 4\nEXIT"), producerMemory);
    ExecutionState isolatedConsumer(parse("LDS r3, [r1], 4\nEXIT"), consumerMemory);
    for (auto& lane : isolatedProducer.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[2] = 0xaabbccddu;
    }
    for (auto& lane : isolatedConsumer.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[3] = 0xffffffffu;
    }
    isolatedProducer.step();
    isolatedConsumer.step();
    for (const auto& lane : isolatedConsumer.lanes())
        if (lane.general_purpose_registers[3] != 0) return false;
    return producerMemory.load(0, 4) == 0xaabbccddu
        && consumerMemory.load(0, 4) == 0;
}

bool sharedBindingSurvivesCopyAndMove()
{
    SharedMemory shared(4);
    ExecutionState original(parse("STS [r1], r2, 4\nEXIT"), shared);
    for (auto& lane : original.lanes())
    {
        lane.general_purpose_registers[1] = 0;
        lane.general_purpose_registers[2] = 0x12345678u;
    }
    ExecutionState copied(original);
    ExecutionState moved(std::move(copied));
    moved.step();
    return moved.pc() == 1 && copied.terminated()
        && shared.load(0, 4) == 0x12345678u;
}

bool rejectsMalformedInstructions()
{
    const MemoryOperand validMemory{GprIndex::R1, std::monostate{}};
    const std::vector<std::vector<Operand>> malformedLds{
        {GprIndex::R4, validMemory},
        {GprIndex::R4, validMemory, MemoryWidth::WORD, std::uint32_t{0}},
        {static_cast<GprIndex>(GPR_COUNT), validMemory, MemoryWidth::WORD},
        {GprIndex::R4,
         MemoryOperand{static_cast<GprIndex>(GPR_COUNT), std::monostate{}},
         MemoryWidth::WORD},
        {GprIndex::R4,
         MemoryOperand{GprIndex::R1, static_cast<GprIndex>(GPR_COUNT)},
         MemoryWidth::WORD},
        {std::uint32_t{4}, validMemory, MemoryWidth::WORD},
        {GprIndex::R4, GprIndex::R1, MemoryWidth::WORD},
        {GprIndex::R4, validMemory, std::uint32_t{4}},
        {GprIndex::R4, validMemory, static_cast<MemoryWidth>(3)},
    };
    const std::vector<std::vector<Operand>> malformedSts{
        {validMemory, GprIndex::R2},
        {validMemory, GprIndex::R2, MemoryWidth::WORD, std::uint32_t{0}},
        {validMemory, static_cast<GprIndex>(GPR_COUNT), MemoryWidth::WORD},
        {MemoryOperand{static_cast<GprIndex>(GPR_COUNT), std::monostate{}},
         GprIndex::R2, MemoryWidth::WORD},
        {MemoryOperand{GprIndex::R1, static_cast<GprIndex>(GPR_COUNT)},
         GprIndex::R2, MemoryWidth::WORD},
        {GprIndex::R1, GprIndex::R2, MemoryWidth::WORD},
        {validMemory, std::uint32_t{2}, MemoryWidth::WORD},
        {validMemory, GprIndex::R2, std::uint32_t{4}},
        {validMemory, GprIndex::R2, static_cast<MemoryWidth>(3)},
    };

    auto rejected = [](Opcode opcode, const std::vector<Operand>& operands) {
        SharedMemory shared(8);
        shared.store(0, 0x5a5a5a5au, 4);
        Program program;
        program.instructions.push_back({opcode, operands, {}, {}});
        program.instructions.push_back({Opcode::EXIT, {}, {}, {}});
        ExecutionState state(std::move(program), shared);
        for (auto& lane : state.lanes())
        {
            lane.general_purpose_registers[1] = 0;
            lane.general_purpose_registers[2] = 0x12345678u;
            lane.general_purpose_registers[4] = 0xabcdef01u;
        }

        bool failed = false;
        try
        {
            state.step();
        }
        catch (const std::runtime_error&)
        {
            failed = true;
        }
        if (!failed) return false;
        if (state.pc() != 0 || state.activeMask() != 0xffffffffu
            || shared.load(0, 4) != 0x5a5a5a5au)
            return false;
        for (const auto& lane : state.lanes())
            if (lane.general_purpose_registers[4] != 0xabcdef01u)
                return false;
        return true;
    };

    for (const auto& operands : malformedLds)
        if (!rejected(Opcode::LDS, operands)) return false;
    for (const auto& operands : malformedSts)
        if (!rejected(Opcode::STS, operands)) return false;
    return true;
}
} // namespace

int main()
{
    if (!ldsWidthsAndAddressForms()) return 1;
    if (!stsWidthsAndAddressForms()) return 1;
    if (!ldsSkipsRetiredAndPredicateFalseLanes()) return 1;
    if (!stsSkipsRetiredAndPredicateFalseLanes()) return 1;
    if (!zeroParticipantsAndMissingBindings()) return 1;
    if (!ldsFailureIsAtomic(false) || !ldsFailureIsAtomic(true)) return 1;
    if (!stsFailureIsAtomic(false) || !stsFailureIsAtomic(true)) return 1;
    if (!overlappingStoresUseHighestParticipatingLane()) return 1;
    if (!orderedProducerConsumerVisibilityAcrossIndependentWarps()) return 1;
    if (!sharedBindingSurvivesCopyAndMove()) return 1;
    if (!rejectsMalformedInstructions()) return 1;
    return 0;
}
