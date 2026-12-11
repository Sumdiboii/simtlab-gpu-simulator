#include <simtlab/isa/effective_address.hpp>
#include <simtlab/isa/warp.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace
{
using namespace simtlab;

bool laneSpecificBaseTests()
{
    Warp warp;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        warp.lanes[lane].general_purpose_registers[1] =
            0x100u + static_cast<std::uint32_t>(lane * 8);

    const MemoryOperand operand{GprIndex::R1, std::monostate{}};
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto expected = 0x100u + static_cast<std::uint32_t>(lane * 8);
        if (checkedEffectiveAddress(operand, warp.lanes[lane]) != expected) return false;
    }
    return true;
}

bool immediateOffsetTests()
{
    Warp warp;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        warp.lanes[lane].general_purpose_registers[2] =
            100u + static_cast<std::uint32_t>(lane * 10);

    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto base = 100u + static_cast<std::uint32_t>(lane * 10);
        if (checkedEffectiveAddress(
                MemoryOperand{GprIndex::R2, std::int32_t{23}}, warp.lanes[lane])
            != base + 23u)
            return false;
        if (checkedEffectiveAddress(
                MemoryOperand{GprIndex::R2, std::int32_t{-37}}, warp.lanes[lane])
            != base - 37u)
            return false;
        if (checkedEffectiveAddress(
                MemoryOperand{GprIndex::R2, std::int32_t{0}}, warp.lanes[lane])
            != base)
            return false;
    }
    return true;
}

bool laneSpecificRegisterOffsetTests()
{
    Warp warp;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        auto& registers = warp.lanes[lane].general_purpose_registers;
        registers[3] = 0x200u + static_cast<std::uint32_t>(lane * 4);
        registers[7] = static_cast<std::uint32_t>(lane * 3);
    }

    const MemoryOperand operand{GprIndex::R3, GprIndex::R7};
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto expected = 0x200u + static_cast<std::uint32_t>(lane * 7);
        if (checkedEffectiveAddress(operand, warp.lanes[lane]) != expected) return false;
    }
    return true;
}

bool boundaryAndInvalidRegisterTests()
{
    LaneState lane;
    lane.general_purpose_registers[0] = std::numeric_limits<std::uint32_t>::max();
    lane.general_purpose_registers[1] = std::numeric_limits<std::uint32_t>::max();

    if (checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, std::monostate{}}, lane)
        != std::numeric_limits<GlobalAddress>::max())
        return false;
    if (checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, std::int32_t{-1}}, lane)
        != std::numeric_limits<GlobalAddress>::max() - 1u)
        return false;
    if (checkedEffectiveAddress(
            MemoryOperand{GprIndex::R1, std::monostate{}}, lane)
        != std::numeric_limits<GlobalAddress>::max())
        return false;
    lane.general_purpose_registers[0] = 0;
    if (checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, GprIndex::R1}, lane)
        != std::numeric_limits<GlobalAddress>::max())
        return false;
    lane.general_purpose_registers[0] = std::numeric_limits<std::uint32_t>::max();
    if (checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, std::numeric_limits<std::int32_t>::min()}, lane)
        != static_cast<GlobalAddress>(std::numeric_limits<std::int32_t>::max()))
        return false;

    try
    {
        lane.general_purpose_registers[0] = 0;
        (void)checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, std::int32_t{-1}}, lane);
        return false;
    }
    catch (const std::out_of_range&) {}

    try
    {
        lane.general_purpose_registers[0] = std::numeric_limits<std::uint32_t>::max();
        (void)checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, std::int32_t{1}}, lane);
        return false;
    }
    catch (const std::out_of_range&) {}

    try
    {
        lane.general_purpose_registers[0] = 1;
        (void)checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, GprIndex::R1}, lane);
        return false;
    }
    catch (const std::out_of_range&) {}

    try
    {
        (void)checkedEffectiveAddress(
            MemoryOperand{static_cast<GprIndex>(GPR_COUNT), std::monostate{}}, lane);
        return false;
    }
    catch (const std::invalid_argument&) {}

    try
    {
        (void)checkedEffectiveAddress(
            MemoryOperand{GprIndex::R0, static_cast<GprIndex>(GPR_COUNT)}, lane);
        return false;
    }
    catch (const std::invalid_argument&) {}

    return true;
}
} // namespace

int main()
{
    if (!laneSpecificBaseTests()) return 1;
    if (!immediateOffsetTests()) return 1;
    if (!laneSpecificRegisterOffsetTests()) return 1;
    if (!boundaryAndInvalidRegisterTests()) return 1;
    return 0;
}
