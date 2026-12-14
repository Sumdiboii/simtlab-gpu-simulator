#pragma once

#include <simtlab/isa/lane_state.hpp>
#include <simtlab/isa/operand.hpp>
#include <simtlab/memory/global_memory.hpp>

#include <cstdint>
#include <stdexcept>
#include <variant>

namespace simtlab
{

inline GlobalAddress checkedEffectiveAddress(const MemoryOperand& operand,
                                             const LaneState& lane)
{
    const auto registerValue = [&lane](GprIndex index, const char* description) {
        const auto registerIndex = static_cast<unsigned int>(index);
        if (registerIndex >= GPR_COUNT)
            throw std::invalid_argument(description);
        return lane.general_purpose_registers[registerIndex];
    };

    const auto base = registerValue(operand.base, "invalid GPR index for memory base");
    std::int64_t offset = 0;
    if (const auto* immediate = std::get_if<std::int32_t>(&operand.offset))
    {
        offset = *immediate;
    }
    else if (const auto* index = std::get_if<GprIndex>(&operand.offset))
    {
        offset = registerValue(*index, "invalid GPR index for memory offset");
    }
    else if (!std::holds_alternative<std::monostate>(operand.offset))
    {
        throw std::invalid_argument("invalid memory operand offset");
    }

    return checkedGlobalAddress(base, offset);
}

} // namespace simtlab
