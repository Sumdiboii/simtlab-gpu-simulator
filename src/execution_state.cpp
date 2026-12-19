#include <simtlab/isa/execution_state.hpp>
#include <simtlab/isa/effective_address.hpp>

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

static_assert(sizeof(float) == sizeof(std::uint32_t),
              "SimtLab requires 32-bit float for IEEE-754 binary32 execution");
static_assert(std::numeric_limits<float>::is_iec559,
              "SimtLab requires IEC 559 / IEEE-754 floating-point semantics");

namespace simtlab
{
namespace
{
std::string executionDiagnostic(const Instruction* instruction, const char* message)
{
    std::string result(message);
    if (instruction != nullptr && instruction->source_location)
    {
        const std::string suffix = " at " + std::to_string(instruction->source_location->line) + ":"
            + std::to_string(instruction->source_location->column);
        if (!result.ends_with(suffix)) result += suffix;
    }
    else
    {
        constexpr char fallback[] = " (source location unavailable for this execution state or programmatically constructed instruction)";
        if (!result.ends_with(fallback)) result += fallback;
    }
    return result;
}

std::size_t registerIndex(const Operand& operand)
{
    const auto* index = std::get_if<GprIndex>(&operand);
    if (index == nullptr || static_cast<unsigned int>(*index) >= GPR_COUNT)
        throw std::runtime_error("expected valid GPR operand");
    return static_cast<std::size_t>(*index);
}

std::size_t predicateIndex(const Operand& operand)
{
    const auto* index = std::get_if<PredicateIndex>(&operand);
    if (index == nullptr || static_cast<unsigned int>(*index) >= PREDICATE_COUNT)
        throw std::runtime_error("expected valid predicate operand");
    return static_cast<std::size_t>(*index);
}
}

const Instruction& ExecutionState::currentInstruction() const
{
    const auto currentPc = pc();
    const Instruction* current = currentPc < program_.instructions.size()
        ? &program_.instructions[currentPc] : nullptr;
    if (terminated())
        throw std::out_of_range(executionDiagnostic(current, "program counter is past the end of the program"));
    if (current == nullptr)
        throw std::runtime_error(executionDiagnostic(nullptr, "program ended while lanes remain active").c_str());
    return *current;
}

void ExecutionState::advanceProgramCounterUnchecked()
{
    if (pc_ >= program_.instructions.size())
        throw std::out_of_range("program counter is past the end of the program");
    if (pc_ + 1 == program_.instructions.size() && warp_.active_mask_ != 0)
        throw std::runtime_error("program ends while lanes remain active");
    ++pc_;
}

void ExecutionState::advanceProgramCounter()
{
    const auto currentPc = pc();
    const Instruction* current = currentPc < program_.instructions.size()
        ? &program_.instructions[currentPc] : nullptr;
    try
    {
        if (terminated()) throw std::out_of_range("cannot advance a terminated execution state");
        if (current != nullptr && current->opcode == Opcode::BAR_SYNC)
            throw std::runtime_error("cannot advance past BAR.SYNC without executing it");
        const bool releasePending = block_synchronization_ != nullptr
            && block_synchronization_->releasePending(block_warp_id_);
        if (divergent_region_
            && (currentPc >= divergent_region_->reconvergence_pc
                || (!releasePending && currentPc < divergent_region_->reconvergence_pc
                    && divergent_region_->reconvergence_pc - currentPc <= 1)))
            throw std::runtime_error(
                "BRA reconvergence is unsupported during active-lane tracking");
        if (releasePending
            && block_synchronization_->consumeRelease(block_warp_id_))
        {
            ++pc_;
            return;
        }
        advanceProgramCounterUnchecked();
    }
    catch (const std::out_of_range& error)
    {
        throw std::out_of_range(executionDiagnostic(current, error.what()));
    }
    catch (const std::exception& error)
    {
        throw std::runtime_error(executionDiagnostic(current, error.what()));
    }
}

void ExecutionState::step()
{
    const Instruction* instruction = nullptr;
    try
    {
        if (block_synchronization_ != nullptr
            && block_synchronization_->consumeRelease(block_warp_id_))
            ++pc_;
        instruction = &currentInstruction();
        executeInstruction(*instruction);
    }
    catch (const std::out_of_range& error)
    {
        throw std::out_of_range(executionDiagnostic(instruction, error.what()));
    }
    catch (const std::exception& error)
    {
        throw std::runtime_error(executionDiagnostic(instruction, error.what()));
    }
}

void ExecutionState::executeInstruction(const Instruction& instruction)
{
    if (divergent_region_
        && pc_ == divergent_region_->reconvergence_pc)
    {
        if (divergent_region_->current_path == DivergentPath::Taken)
        {
            divergent_region_->completed_taken_mask = warp_.active_mask_;
            warp_.active_mask_ = divergent_region_->deferred_mask;
            divergent_region_->deferred_mask = 0;
            divergent_region_->current_path = DivergentPath::Deferred;
            pc_ = divergent_region_->deferred_pc;
        }
        else
        {
            warp_.active_mask_ |= divergent_region_->completed_taken_mask;
            divergent_region_.reset();
        }
        return;
    }

    const Opcode opcode = instruction.opcode;
    std::size_t operandCount = 3;
    bool immediateAllowed = false;
    bool hasDestinationPredicate = false;
    bool isFloatComparison = false;
    bool isFma = false;
    bool isExit = false;
    bool isLdg = false;
    bool isStg = false;
    bool isBarrier = false;
    bool isBra = false;
    bool isJmp = false;
    bool isSreg = false;
    bool isLds = false;
    bool isSts = false;
    bool isMma = false;
    std::uint32_t barrierId = 0;
    std::size_t branchTarget = 0;
    std::optional<std::size_t> branchReconvergenceTarget;
    switch (opcode)
    {
    case Opcode::ADD:
    case Opcode::SUB:
    case Opcode::AND:
    case Opcode::OR:
    case Opcode::SHL:
    case Opcode::SHR: immediateAllowed = true; break;
    case Opcode::MUL:
    case Opcode::FADD:
    case Opcode::FMUL: break;
    case Opcode::FMA: isFma = true; operandCount = 4; break;
    case Opcode::SETP_EQ:
    case Opcode::SETP_NE:
    case Opcode::SETP_LT:
    case Opcode::SETP_LE:
    case Opcode::SETP_GT:
    case Opcode::SETP_GE:
        hasDestinationPredicate = true;
        break;
    case Opcode::SETP_FEQ:
    case Opcode::SETP_FNE:
    case Opcode::SETP_FLT:
    case Opcode::SETP_FLE:
    case Opcode::SETP_FGT:
    case Opcode::SETP_FGE:
        hasDestinationPredicate = true;
        isFloatComparison = true;
        break;
    case Opcode::LDG: isLdg = true; break;
    case Opcode::STG: isStg = true; break;
    case Opcode::BAR_SYNC: isBarrier = true; operandCount = 1; break;
    case Opcode::BRA: isBra = true; operandCount = 2; break;
    case Opcode::JMP: isJmp = true; operandCount = 1; break;
    case Opcode::SREG:
        if (!launch_) throw std::runtime_error("unsupported instruction in execution state");
        isSreg = true;
        operandCount = 2;
        break;
    case Opcode::LDS: isLds = true; break;
    case Opcode::STS: isSts = true; break;
    case Opcode::EXIT: isExit = true; operandCount = 0; break;
    case Opcode::MMA_M16N16K16: isMma = true; break;
    default: throw std::runtime_error("unsupported instruction in execution state");
    }
    if (instruction.operands.size() != operandCount)
        throw std::runtime_error("invalid operand count for instruction");

    if (isBarrier)
    {
        const auto* id = std::get_if<std::uint32_t>(&instruction.operands[0]);
        if (id == nullptr || *id > 15)
            throw std::runtime_error("invalid barrier ID; expected 0 through 15");
        barrierId = *id;
    }
    if (isBra || isJmp)
    {
        const char* mnemonic = isBra ? "BRA" : "JMP";
        if (isBra && divergent_region_)
            throw std::runtime_error(
                "nested BRA is unsupported during active-lane tracking");
        const auto resolveTarget = [&](std::size_t operandIndex, const char* role)
        {
            const auto* label = std::get_if<LabelOperand>(&instruction.operands[operandIndex]);
            if (label == nullptr)
                throw std::runtime_error(std::string("invalid operands for ") + mnemonic);
            const auto target = program_.labels.find(label->name);
            if (target == program_.labels.end())
                throw std::runtime_error(std::string("undefined ") + mnemonic + " "
                    + role + " label '" + label->name + "'");
            if (target->second >= program_.instructions.size())
                throw std::runtime_error(std::string("invalid ") + mnemonic + " "
                    + role + " label '" + label->name + "'; target does not identify an instruction");
            return target->second;
        };

        branchTarget = resolveTarget(0, "target");
        if (isBra)
        {
            branchReconvergenceTarget = resolveTarget(1, "reconvergence target");
            if (!(pc_ < branchTarget && branchTarget < *branchReconvergenceTarget
                  && pc_ + 1 < *branchReconvergenceTarget))
                throw std::runtime_error(
                    "invalid BRA target or reconvergence ordering");
        }
    }

    std::size_t predicateDestination = 0;
    std::size_t destination = 0;
    std::size_t source1 = 0;
    std::size_t source2 = 0;
    std::size_t source3 = 0;
    std::size_t storeSource = 0;
    std::size_t sregDestination = 0;
    const SpecialRegister* specialRegister = nullptr;
    bool source2IsRegister = true;
    const MemoryOperand* memoryOperand = nullptr;
    std::uint8_t memoryWidth = 0;
    if (isLdg)
    {
        destination = registerIndex(instruction.operands[0]);
        memoryOperand = std::get_if<MemoryOperand>(&instruction.operands[1]);
        const auto* width = std::get_if<MemoryWidth>(&instruction.operands[2]);
        if (memoryOperand == nullptr || width == nullptr)
            throw std::runtime_error("invalid operands for LDG");
        if (static_cast<unsigned int>(memoryOperand->base) >= GPR_COUNT)
            throw std::runtime_error("invalid base GPR index for LDG");
        if (const auto* offset = std::get_if<GprIndex>(&memoryOperand->offset);
            offset != nullptr && static_cast<unsigned int>(*offset) >= GPR_COUNT)
            throw std::runtime_error("invalid offset GPR index for LDG");
        memoryWidth = static_cast<std::uint8_t>(*width);
        if (memoryWidth != 1 && memoryWidth != 2 && memoryWidth != 4)
            throw std::runtime_error("invalid memory width for LDG");
    }
    else if (isStg)
    {
        memoryOperand = std::get_if<MemoryOperand>(&instruction.operands[0]);
        storeSource = registerIndex(instruction.operands[1]);
        const auto* width = std::get_if<MemoryWidth>(&instruction.operands[2]);
        if (memoryOperand == nullptr || width == nullptr)
            throw std::runtime_error("invalid operands for STG");
        if (static_cast<unsigned int>(memoryOperand->base) >= GPR_COUNT)
            throw std::runtime_error("invalid base GPR index for STG");
        if (const auto* offset = std::get_if<GprIndex>(&memoryOperand->offset);
            offset != nullptr && static_cast<unsigned int>(*offset) >= GPR_COUNT)
            throw std::runtime_error("invalid offset GPR index for STG");
        memoryWidth = static_cast<std::uint8_t>(*width);
        if (memoryWidth != 1 && memoryWidth != 2 && memoryWidth != 4)
            throw std::runtime_error("invalid memory width for STG");
    }
    else if (isLds)
    {
        destination = registerIndex(instruction.operands[0]);
        memoryOperand = std::get_if<MemoryOperand>(&instruction.operands[1]);
        const auto* width = std::get_if<MemoryWidth>(&instruction.operands[2]);
        if (memoryOperand == nullptr || width == nullptr)
            throw std::runtime_error("invalid operands for LDS");
        if (static_cast<unsigned int>(memoryOperand->base) >= GPR_COUNT)
            throw std::runtime_error("invalid base GPR index for LDS");
        if (const auto* offset = std::get_if<GprIndex>(&memoryOperand->offset);
            offset != nullptr && static_cast<unsigned int>(*offset) >= GPR_COUNT)
            throw std::runtime_error("invalid offset GPR index for LDS");
        memoryWidth = static_cast<std::uint8_t>(*width);
        if (memoryWidth != 1 && memoryWidth != 2 && memoryWidth != 4)
            throw std::runtime_error("invalid memory width for LDS");
    }
    else if (isSts)
    {
        memoryOperand = std::get_if<MemoryOperand>(&instruction.operands[0]);
        storeSource = registerIndex(instruction.operands[1]);
        const auto* width = std::get_if<MemoryWidth>(&instruction.operands[2]);
        if (memoryOperand == nullptr || width == nullptr)
            throw std::runtime_error("invalid operands for STS");
        if (static_cast<unsigned int>(memoryOperand->base) >= GPR_COUNT)
            throw std::runtime_error("invalid base GPR index for STS");
        if (const auto* offset = std::get_if<GprIndex>(&memoryOperand->offset);
            offset != nullptr && static_cast<unsigned int>(*offset) >= GPR_COUNT)
            throw std::runtime_error("invalid offset GPR index for STS");
        memoryWidth = static_cast<std::uint8_t>(*width);
        if (memoryWidth != 1 && memoryWidth != 2 && memoryWidth != 4)
            throw std::runtime_error("invalid memory width for STS");
    }
    else if (isSreg)
    {
        sregDestination = registerIndex(instruction.operands[0]);
        specialRegister = std::get_if<SpecialRegister>(&instruction.operands[1]);
        if (specialRegister == nullptr)
            throw std::runtime_error("invalid special-register operand for SREG");
    }
    else if (isMma)
    {
        if (instruction.predicate)
            throw std::runtime_error("MMA.M16N16K16 cannot be predicated");
        if (warp_.active_mask_ != std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error(
                "MMA.M16N16K16 requires all warp lanes to be active");
        destination = registerIndex(instruction.operands[0]);
        source1 = registerIndex(instruction.operands[1]);
        source2 = registerIndex(instruction.operands[2]);
        const auto validSpan = [](std::size_t base)
        {
            return base + 8 <= GPR_COUNT;
        };
        if (!validSpan(destination) || !validSpan(source1) || !validSpan(source2))
            throw std::runtime_error(
                "MMA register span must fit within r0-r31");
        const auto spansOverlap = [](std::size_t left, std::size_t right)
        {
            return left <= right + 7 && right <= left + 7;
        };
        if (spansOverlap(destination, source1)
            || spansOverlap(destination, source2)
            || spansOverlap(source1, source2))
            throw std::runtime_error(
                "MMA register spans must be pairwise disjoint");
    }
    else if (hasDestinationPredicate)
    {
        predicateDestination = predicateIndex(instruction.operands[0]);
        source1 = registerIndex(instruction.operands[1]);
        source2 = registerIndex(instruction.operands[2]);
    }
    else if (!isExit && !isBarrier && !isBra && !isJmp)
    {
        destination = registerIndex(instruction.operands[0]);
        source1 = registerIndex(instruction.operands[1]);
        if (const auto* index = std::get_if<GprIndex>(&instruction.operands[2]))
        {
            source2 = static_cast<std::size_t>(*index);
            if (source2 >= GPR_COUNT) throw std::runtime_error("invalid source GPR index");
        }
        else if (immediateAllowed && std::holds_alternative<std::uint32_t>(instruction.operands[2]))
        {
            source2IsRegister = false;
        }
        else
        {
            throw std::runtime_error("invalid source operand for instruction");
        }
        if (isFma) source3 = registerIndex(instruction.operands[3]);
    }

    std::size_t instructionPredicate = 0;
    if (instruction.predicate)
    {
        if (static_cast<unsigned int>(instruction.predicate->index) >= PREDICATE_COUNT)
            throw std::runtime_error("invalid instruction predicate index");
        instructionPredicate = static_cast<std::size_t>(instruction.predicate->index);
    }

    std::array<std::uint32_t, WARP_SIZE> integerResults{};
    std::array<bool, WARP_SIZE> predicateResults{};
    std::uint32_t participatingMask = warp_.active_mask_;
    if (instruction.predicate)
    {
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            const bool value = warp_.lanes[laneIndex].predicate_registers[instructionPredicate];
            if (value == instruction.predicate->negated) participatingMask &= ~laneBit;
        }
    }

    if (isBarrier && block_synchronization_ != nullptr
        && block_synchronization_->isWaiting(block_warp_id_))
        return;

    if (performance_stats_ != nullptr)
    {
        performance_stats_->recordInstruction(
            classifyPerformanceInstruction(opcode),
            static_cast<std::uint32_t>(std::popcount(participatingMask)));
        performance_stats_->simulatedCycles += instructionLatency(opcode);
    }

    if (isMma)
    {
        constexpr std::size_t fragmentSize = WARP_SIZE * 8;
        std::array<std::uint32_t, fragmentSize> accumulator{};
        std::array<std::uint32_t, fragmentSize> matrixA{};
        std::array<std::uint32_t, fragmentSize> matrixB{};
        std::array<std::uint32_t, fragmentSize> results{};

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            for (std::size_t registerOffset = 0; registerOffset < 8; ++registerOffset)
            {
                const auto element = laneIndex * 8 + registerOffset;
                accumulator[element] = warp_.lanes[laneIndex]
                    .general_purpose_registers[destination + registerOffset];
                matrixA[element] = warp_.lanes[laneIndex]
                    .general_purpose_registers[source1 + registerOffset];
                matrixB[element] = warp_.lanes[laneIndex]
                    .general_purpose_registers[source2 + registerOffset];
            }

        for (std::size_t row = 0; row < 16; ++row)
            for (std::size_t column = 0; column < 16; ++column)
            {
                std::uint32_t result = accumulator[row * 16 + column];
                for (std::size_t k = 0; k < 16; ++k)
                {
                    const auto product = static_cast<std::uint64_t>(
                        matrixA[row * 16 + k]) * matrixB[k * 16 + column];
                    result = static_cast<std::uint32_t>(
                        static_cast<std::uint64_t>(result) + product);
                }
                results[row * 16 + column] = result;
            }

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            for (std::size_t registerOffset = 0; registerOffset < 8; ++registerOffset)
                warp_.lanes[laneIndex].general_purpose_registers
                    [destination + registerOffset] = results[laneIndex * 8 + registerOffset];
        advanceProgramCounterUnchecked();
        return;
    }

    std::array<GlobalAddress, WARP_SIZE> globalAddresses{};
    std::array<std::exception_ptr, WARP_SIZE> globalAddressErrors{};
    const auto collectGlobalMemoryAddresses = [&]
    {
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            try
            {
                globalAddresses[laneIndex] =
                    checkedEffectiveAddress(*memoryOperand, warp_.lanes[laneIndex]);
            }
            catch (...)
            {
                globalAddressErrors[laneIndex] = std::current_exception();
            }
        }
    };

    const auto hasGlobalAddressFailure = [&]
    {
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            if (globalAddressErrors[laneIndex] != nullptr) return true;
        return false;
    };

    const auto commitGlobalMemoryStatistics = [&](bool isLoad)
    {
        std::array<std::uint64_t, WARP_SIZE * 4> distinctBytes{};
        std::array<std::uint64_t, WARP_SIZE * 2> segments{};
        std::size_t distinctByteCount = 0;
        std::size_t segmentCount = 0;
        std::size_t participatingLaneCount = 0;

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            ++participatingLaneCount;

            const auto address = static_cast<std::uint64_t>(globalAddresses[laneIndex]);
            const auto width = static_cast<std::uint64_t>(memoryWidth);
            const auto lastByte = address + width - 1;
            const auto firstSegment = address / 128;
            const auto lastSegment = lastByte / 128;
            for (auto segment = firstSegment; segment <= lastSegment; ++segment)
            {
                bool alreadyPresent = false;
                for (std::size_t index = 0; index < segmentCount; ++index)
                    if (segments[index] == segment) alreadyPresent = true;
                if (!alreadyPresent) segments[segmentCount++] = segment;
            }

            for (std::uint64_t byte = address; byte <= lastByte; ++byte)
            {
                bool alreadyPresent = false;
                for (std::size_t index = 0; index < distinctByteCount; ++index)
                    if (distinctBytes[index] == byte) alreadyPresent = true;
                if (!alreadyPresent) distinctBytes[distinctByteCount++] = byte;
            }
        }

        if (performance_stats_ != nullptr)
        {
            if (isLoad) ++performance_stats_->globalLoadInstructions;
            else ++performance_stats_->globalStoreInstructions;
            performance_stats_->globalMemoryBytesRequested +=
                static_cast<PerformanceStats::Counter>(participatingLaneCount)
                * memoryWidth;
            performance_stats_->globalMemorySegmentTransactions += segmentCount;
            performance_stats_->globalMemoryDistinctRequestedBytes += distinctByteCount;
            performance_stats_->globalMemoryIdealSegmentTransactions +=
                (distinctByteCount + 127) / 128;
        }
    };

    const auto commitSharedMemoryStatistics = [&](bool isLoad,
                                                   const std::array<SharedAddress, WARP_SIZE>& addresses)
    {
        std::array<std::array<std::uint64_t, WARP_SIZE>, 32> bankWords{};
        std::array<std::size_t, 32> bankWordCounts{};
        std::size_t bankAccesses = 0;
        std::size_t bankRequests = 0;
        std::size_t bankConflicts = 0;
        std::size_t conflictRequests = 0;

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;

            const auto bankWord = addresses[laneIndex] / 4;
            const auto bank = static_cast<std::size_t>(bankWord % 32);
            bool alreadyPresent = false;
            for (std::size_t index = 0; index < bankWordCounts[bank]; ++index)
                if (bankWords[bank][index] == bankWord) alreadyPresent = true;
            if (!alreadyPresent)
            {
                if (bankWordCounts[bank] == 0) ++bankAccesses;
                bankWords[bank][bankWordCounts[bank]++] = bankWord;
                ++bankRequests;
            }
        }

        for (const auto count : bankWordCounts)
        {
            if (count > 1)
            {
                ++bankConflicts;
                conflictRequests += count - 1;
            }
        }

        if (performance_stats_ != nullptr)
        {
            if (isLoad) ++performance_stats_->sharedLoadInstructions;
            else ++performance_stats_->sharedStoreInstructions;
            performance_stats_->sharedMemoryBankAccesses += bankAccesses;
            performance_stats_->sharedMemoryBankRequests += bankRequests;
            performance_stats_->sharedMemoryBankConflicts += bankConflicts;
            performance_stats_->sharedMemoryBankConflictRequests += conflictRequests;
        }
    };

    if (isSreg)
    {
        if (pc_ + 1 == program_.instructions.size() && warp_.active_mask_ != 0)
            throw std::runtime_error("program ends while lanes remain active");
        const auto& context = *launch_;
        const auto valueFor = [&](std::size_t laneIndex) -> std::uint32_t
        {
            const std::uint64_t threadId = context.warpId() * WARP_SIZE + laneIndex;
            const auto thread = Coordinate3{
                static_cast<std::uint32_t>(threadId % context.blockDim().x),
                static_cast<std::uint32_t>((threadId / context.blockDim().x)
                    % context.blockDim().y),
                static_cast<std::uint32_t>(threadId
                    / (static_cast<std::uint64_t>(context.blockDim().x)
                        * context.blockDim().y))};
            switch (*specialRegister)
            {
            case SpecialRegister::LANEID: return static_cast<std::uint32_t>(laneIndex);
            case SpecialRegister::WARPID:
                if (context.warpId() > UINT32_MAX)
                    throw std::overflow_error("warp ID cannot be represented by SREG");
                return static_cast<std::uint32_t>(context.warpId());
            case SpecialRegister::TID_X: return thread.x;
            case SpecialRegister::TID_Y: return thread.y;
            case SpecialRegister::TID_Z: return thread.z;
            case SpecialRegister::CTAID_X: return context.blockCoordinates().x;
            case SpecialRegister::CTAID_Y: return context.blockCoordinates().y;
            case SpecialRegister::CTAID_Z: return context.blockCoordinates().z;
            case SpecialRegister::NTID_X: return context.blockDim().x;
            case SpecialRegister::NTID_Y: return context.blockDim().y;
            case SpecialRegister::NTID_Z: return context.blockDim().z;
            case SpecialRegister::GRIDID_X: return context.gridDim().x;
            case SpecialRegister::GRIDID_Y: return context.gridDim().y;
            case SpecialRegister::GRIDID_Z: return context.gridDim().z;
            }
            throw std::runtime_error("unsupported special-register operand for SREG");
        };
        std::array<std::uint32_t, WARP_SIZE> results{};
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            if ((participatingMask & (std::uint32_t{1} << laneIndex)) != 0)
                results[laneIndex] = valueFor(laneIndex);
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            if ((participatingMask & (std::uint32_t{1} << laneIndex)) != 0)
                warp_.lanes[laneIndex].general_purpose_registers[sregDestination] = results[laneIndex];
        advanceProgramCounterUnchecked();
        return;
    }

    if (isBra || isJmp)
    {
        const bool explicitlyPredicated = instruction.predicate.has_value();
        const auto recordBranchOutcome = [&](bool divergent, bool taken)
        {
            if (!explicitlyPredicated || performance_stats_ == nullptr) return;
            ++performance_stats_->conditionalBranchInstructions;
            if (divergent) ++performance_stats_->divergentBranches;
            else if (taken) ++performance_stats_->uniformTakenBranches;
            else ++performance_stats_->uniformNotTakenBranches;
        };

        if (participatingMask != 0 && participatingMask != warp_.active_mask_)
        {
            if (isBra)
            {
                divergent_region_.emplace(DivergentRegion{
                    pc_ + 1,
                    *branchReconvergenceTarget,
                    warp_.active_mask_ & ~participatingMask});
                warp_.active_mask_ = participatingMask;
                pc_ = branchTarget;
                recordBranchOutcome(true, false);
                return;
            }
            throw std::runtime_error(
                "predicated JMP requires a uniform predicate across active lanes");
        }

        if (participatingMask == warp_.active_mask_)
        {
            if (isJmp && divergent_region_
                && branchTarget != divergent_region_->reconvergence_pc)
                throw std::runtime_error(
                    "JMP within a divergent region must target reconvergence");
            pc_ = branchTarget;
            recordBranchOutcome(false, true);
            return;
        }
        if (pc_ + 1 >= program_.instructions.size())
            throw std::runtime_error("program ends while lanes remain active");
        ++pc_;
        recordBranchOutcome(false, false);
        return;
    }

    if (isExit && divergent_region_)
    {
        const std::uint32_t remainingMask = warp_.active_mask_ & ~participatingMask;
        if (remainingMask != 0 && pc_ + 1 == program_.instructions.size())
            throw std::runtime_error("program ends while lanes remain active");

        if (remainingMask != 0)
        {
            if (participatingMask != 0) warp_.has_retired_lanes_ = true;
            warp_.active_mask_ = remainingMask;
            advanceProgramCounterUnchecked();
            return;
        }

        if (divergent_region_->current_path == DivergentPath::Taken)
        {
            if (participatingMask != 0) warp_.has_retired_lanes_ = true;
            warp_.active_mask_ = divergent_region_->deferred_mask;
            divergent_region_->deferred_mask = 0;
            divergent_region_->current_path = DivergentPath::Deferred;
            pc_ = divergent_region_->deferred_pc;
            return;
        }

        const std::uint32_t survivingTakenMask =
            divergent_region_->completed_taken_mask;
        if (survivingTakenMask == 0 && block_synchronization_ != nullptr)
            block_synchronization_->retire(block_warp_id_);
        if (participatingMask != 0) warp_.has_retired_lanes_ = true;
        const auto reconvergencePc = divergent_region_->reconvergence_pc;
        divergent_region_.reset();
        warp_.active_mask_ = survivingTakenMask;
        pc_ = reconvergencePc;
        return;
    }

    if (pc_ + 1 == program_.instructions.size())
    {
        const std::uint32_t remainingMask = isExit
            ? warp_.active_mask_ & ~participatingMask : warp_.active_mask_;
        if (remainingMask != 0)
            throw std::runtime_error("program ends while lanes remain active");
    }

    if (isExit)
    {
        const std::uint32_t remainingMask = warp_.active_mask_ & ~participatingMask;
        if (remainingMask == 0 && block_synchronization_ != nullptr)
            block_synchronization_->retire(block_warp_id_);
        if (participatingMask != 0) warp_.has_retired_lanes_ = true;
        warp_.active_mask_ = remainingMask;
        advanceProgramCounterUnchecked();
        return;
    }

    if (isBarrier)
    {
        if (divergent_region_)
            throw std::runtime_error(
                "BAR.SYNC with deferred lanes is unsupported during active-lane tracking");
        if (block_synchronization_ == nullptr)
            throw std::runtime_error("BAR.SYNC requires a bound block synchronization instance");
        if (block_synchronization_->isWaiting(block_warp_id_)) return;
        if (warp_.has_retired_lanes_)
            block_synchronization_->rejectPartialParticipation(block_warp_id_, barrierId);
        if (participatingMask != warp_.active_mask_)
            block_synchronization_->rejectPartialParticipation(block_warp_id_, barrierId);
        const bool released = block_synchronization_->arrive(block_warp_id_, barrierId);
        if (released)
        {
            if (!block_synchronization_->consumeRelease(block_warp_id_))
                throw std::logic_error("released barrier did not mark its final arrival");
            advanceProgramCounterUnchecked();
        }
        return;
    }

    if (isLdg)
    {
        if (participatingMask != 0 && global_memory_ == nullptr)
            throw std::runtime_error("LDG requires a bound global memory instance");

        if (participatingMask != 0)
        {
            collectGlobalMemoryAddresses();
            if (!hasGlobalAddressFailure()) commitGlobalMemoryStatistics(true);
        }

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            if (globalAddressErrors[laneIndex] != nullptr)
                std::rethrow_exception(globalAddressErrors[laneIndex]);
            integerResults[laneIndex] =
                global_memory_->load(globalAddresses[laneIndex], memoryWidth);
        }

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            if ((participatingMask & (std::uint32_t{1} << laneIndex)) != 0)
                warp_.lanes[laneIndex].general_purpose_registers[destination] =
                    integerResults[laneIndex];
        advanceProgramCounterUnchecked();
        return;
    }

    if (isStg)
    {
        if (participatingMask != 0 && global_memory_ == nullptr)
            throw std::runtime_error("STG requires a bound global memory instance");

        if (participatingMask != 0) collectGlobalMemoryAddresses();
        if (participatingMask != 0 && hasGlobalAddressFailure())
        {
            for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
                if (globalAddressErrors[laneIndex] != nullptr)
                    std::rethrow_exception(globalAddressErrors[laneIndex]);
        }
        if (participatingMask != 0) commitGlobalMemoryStatistics(false);

        std::vector<GlobalStore> stores;
        stores.reserve(WARP_SIZE);
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            const auto& lane = warp_.lanes[laneIndex];
            stores.push_back({
                globalAddresses[laneIndex],
                lane.general_purpose_registers[storeSource],
                memoryWidth});
        }

        if (!stores.empty()) global_memory_->storeBatch(stores);
        advanceProgramCounterUnchecked();
        return;
    }

    if (isLds)
    {
        if (participatingMask != 0 && shared_memory_ == nullptr)
            throw std::runtime_error("LDS requires a bound shared memory instance");

        std::array<SharedAddress, WARP_SIZE> addresses{};
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            addresses[laneIndex] =
                checkedEffectiveAddress(*memoryOperand, warp_.lanes[laneIndex]);
            shared_memory_->validateRange(addresses[laneIndex], memoryWidth);
        }

        if (participatingMask != 0) commitSharedMemoryStatistics(true, addresses);

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            integerResults[laneIndex] = shared_memory_->load(addresses[laneIndex], memoryWidth);
        }

        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            if ((participatingMask & (std::uint32_t{1} << laneIndex)) != 0)
                warp_.lanes[laneIndex].general_purpose_registers[destination] =
                    integerResults[laneIndex];
        advanceProgramCounterUnchecked();
        return;
    }

    if (isSts)
    {
        if (participatingMask != 0 && shared_memory_ == nullptr)
            throw std::runtime_error("STS requires a bound shared memory instance");
        if (participatingMask == 0)
        {
            advanceProgramCounterUnchecked();
            return;
        }

        std::vector<SharedStore> stores;
        stores.reserve(WARP_SIZE);
        std::array<SharedAddress, WARP_SIZE> addresses{};
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
        {
            const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
            if ((participatingMask & laneBit) == 0) continue;
            const auto& lane = warp_.lanes[laneIndex];
            addresses[laneIndex] = checkedEffectiveAddress(*memoryOperand, lane);
            stores.push_back({
                addresses[laneIndex],
                lane.general_purpose_registers[storeSource],
                memoryWidth});
        }

        if (participatingMask != 0) commitSharedMemoryStatistics(false, addresses);

        if (!stores.empty()) shared_memory_->storeBatch(stores);
        advanceProgramCounterUnchecked();
        return;
    }

    for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
    {
        const std::uint32_t laneBit = std::uint32_t{1} << laneIndex;
        if ((participatingMask & laneBit) == 0) continue;
        const LaneState& lane = warp_.lanes[laneIndex];
        if (hasDestinationPredicate)
        {
            const std::uint32_t leftBits = lane.general_purpose_registers[source1];
            const std::uint32_t rightBits = lane.general_purpose_registers[source2];
            if (isFloatComparison)
            {
                const float left = std::bit_cast<float>(leftBits);
                const float right = std::bit_cast<float>(rightBits);
                switch (opcode)
                {
                case Opcode::SETP_FEQ: predicateResults[laneIndex] = left == right; break;
                case Opcode::SETP_FNE: predicateResults[laneIndex] = left != right; break;
                case Opcode::SETP_FLT: predicateResults[laneIndex] = left < right; break;
                case Opcode::SETP_FLE: predicateResults[laneIndex] = left <= right; break;
                case Opcode::SETP_FGT: predicateResults[laneIndex] = left > right; break;
                case Opcode::SETP_FGE: predicateResults[laneIndex] = left >= right; break;
                default: throw std::runtime_error("unsupported floating comparison");
                }
            }
            else
            {
                const std::int32_t leftSigned = std::bit_cast<std::int32_t>(leftBits);
                const std::int32_t rightSigned = std::bit_cast<std::int32_t>(rightBits);
                switch (opcode)
                {
                case Opcode::SETP_EQ: predicateResults[laneIndex] = leftBits == rightBits; break;
                case Opcode::SETP_NE: predicateResults[laneIndex] = leftBits != rightBits; break;
                case Opcode::SETP_LT: predicateResults[laneIndex] = leftSigned < rightSigned; break;
                case Opcode::SETP_LE: predicateResults[laneIndex] = leftSigned <= rightSigned; break;
                case Opcode::SETP_GT: predicateResults[laneIndex] = leftSigned > rightSigned; break;
                case Opcode::SETP_GE: predicateResults[laneIndex] = leftSigned >= rightSigned; break;
                default: throw std::runtime_error("unsupported integer comparison");
                }
            }
            continue;
        }

        const std::uint32_t left = lane.general_purpose_registers[source1];
        const std::uint32_t right = source2IsRegister
            ? lane.general_purpose_registers[source2]
            : std::get<std::uint32_t>(instruction.operands[2]);
        switch (opcode)
        {
        case Opcode::ADD: integerResults[laneIndex] = left + right; break;
        case Opcode::SUB: integerResults[laneIndex] = left - right; break;
        case Opcode::MUL:
            integerResults[laneIndex] = static_cast<std::uint32_t>(static_cast<std::uint64_t>(left) * right);
            break;
        case Opcode::AND: integerResults[laneIndex] = left & right; break;
        case Opcode::OR: integerResults[laneIndex] = left | right; break;
        case Opcode::SHL: integerResults[laneIndex] = left << (right & 31u); break;
        case Opcode::SHR: integerResults[laneIndex] = left >> (right & 31u); break;
        case Opcode::FADD:
        {
            const float a = std::bit_cast<float>(left);
            const float b = std::bit_cast<float>(right);
            integerResults[laneIndex] = std::bit_cast<std::uint32_t>(static_cast<float>(a + b));
            break;
        }
        case Opcode::FMUL:
        {
            const float a = std::bit_cast<float>(left);
            const float b = std::bit_cast<float>(right);
            integerResults[laneIndex] = std::bit_cast<std::uint32_t>(static_cast<float>(a * b));
            break;
        }
        case Opcode::FMA:
        {
            const float a = std::bit_cast<float>(left);
            const float b = std::bit_cast<float>(right);
            const float c = std::bit_cast<float>(lane.general_purpose_registers[source3]);
            integerResults[laneIndex] = std::bit_cast<std::uint32_t>(std::fma(a, b, c));
            break;
        }
        default: throw std::runtime_error("unsupported instruction in execution state");
        }
    }

    if (hasDestinationPredicate)
    {
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            if ((participatingMask & (std::uint32_t{1} << laneIndex)) != 0)
                warp_.lanes[laneIndex].predicate_registers[predicateDestination] = predicateResults[laneIndex];
    }
    else
    {
        for (std::size_t laneIndex = 0; laneIndex < WARP_SIZE; ++laneIndex)
            if ((participatingMask & (std::uint32_t{1} << laneIndex)) != 0)
                warp_.lanes[laneIndex].general_purpose_registers[destination] = integerResults[laneIndex];
    }
    advanceProgramCounterUnchecked();
}

} // namespace simtlab
