#include <simtlab/memory/global_memory.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using namespace simtlab;

template <typename Exception = std::exception, typename Function>
bool throws(Function&& function, const std::string& fragment = {})
{
    try
    {
        function();
    }
    catch (const Exception& error)
    {
        return fragment.empty() || std::string(error.what()).find(fragment) != std::string::npos;
    }
    catch (...)
    {
        return false;
    }
    return false;
}

bool allocationTests()
{
    GlobalMemory memory;
    const auto first = memory.allocate(16);
    const auto second = memory.allocate(16);
    const auto third = memory.allocate(3);
    if (first.base != 0 || first.size != 16 || first.end != 16
        || second.base != 16 || second.end != 32
        || third.base != 32 || third.end != 35
        || first.id == second.id || second.id == third.id) return false;
    if (memory.allocationInfo(second.id).base != second.base
        || memory.allocationInfo(second.id).size != second.size) return false;

    GlobalMemory repeated;
    const auto repeatFirst = repeated.allocate(16);
    const auto repeatSecond = repeated.allocate(16);
    const auto repeatThird = repeated.allocate(3);
    if (repeatFirst.base != first.base || repeatSecond.base != second.base
        || repeatThird.base != third.base || repeatFirst.id != first.id
        || repeatSecond.id != second.id || repeatThird.id != third.id) return false;

    if (!throws<std::invalid_argument>([&] { (void)memory.allocate(0); }, "greater than zero"))
        return false;
    if (!throws<std::invalid_argument>([&] {
            (void)memory.allocate(GLOBAL_ADDRESS_SPACE_SIZE + 1);
        }, "4 GiB")) return false;
    if (!throws<std::out_of_range>([&] { (void)memory.allocationInfo(AllocationId{0}); }, "identifier"))
        return false;
    if (!throws<std::out_of_range>([&] { (void)memory.allocationInfo(AllocationId{999}); }, "identifier"))
        return false;

    // The first failure leaves exactly 16 aligned bytes available. A rejected
    // 17-byte allocation must not consume the remaining space or allocation ID.
    GlobalMemory nearlyFull;
    const auto large = nearlyFull.allocate(GLOBAL_ADDRESS_SPACE_SIZE - 16);
    if (!throws<std::length_error>([&] { (void)nearlyFull.allocate(17); }, "exhausted"))
        return false;
    const auto final = nearlyFull.allocate(16);
    if (large.id != AllocationId{1} || final.id != AllocationId{2}
        || final.base != std::numeric_limits<GlobalAddress>::max() - 15u
        || final.end != GLOBAL_ADDRESS_SPACE_SIZE) return false;

    // Sparse backing permits testing the final byte and exclusive 2^32 end
    // without reserving a 4 GiB host buffer.
    GlobalMemory fullSpace;
    const auto full = fullSpace.allocate(GLOBAL_ADDRESS_SPACE_SIZE);
    if (full.base != 0 || full.end != GLOBAL_ADDRESS_SPACE_SIZE
        || full.size != GLOBAL_ADDRESS_SPACE_SIZE) return false;
    fullSpace.store(std::numeric_limits<GlobalAddress>::max(), 0x123456abu, 1);
    if (fullSpace.load(std::numeric_limits<GlobalAddress>::max(), 1) != 0xabu) return false;
    std::string firstExhaustion;
    try
    {
        (void)fullSpace.allocate(1);
        return false;
    }
    catch (const std::length_error& error)
    {
        firstExhaustion = error.what();
    }
    if (firstExhaustion.find("exhausted") == std::string::npos) return false;
    if (!throws<std::length_error>([&] { (void)fullSpace.allocate(1); }, firstExhaustion))
        return false;
    if (fullSpace.load(std::numeric_limits<GlobalAddress>::max(), 1) != 0xabu) return false;
    return true;
}

bool byteAndScalarTests()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(3 * GLOBAL_MEMORY_PAGE_SIZE + 128);
    for (std::uint8_t i = 0; i < 64; ++i)
        if (memory.load(allocation.base + i, 1) != 0) return false;

    memory.store(allocation.base, 0xdeadbeefu, 4);
    std::array<std::byte, 4> wordBytes{};
    memory.readBytes(allocation.base, wordBytes);
    const std::array<std::byte, 4> expectedWordBytes{
        std::byte{0xef}, std::byte{0xbe}, std::byte{0xad}, std::byte{0xde}};
    if (memory.load(allocation.base, 4) != 0xdeadbeefu
        || memory.load(allocation.base, 2) != 0xbeefu
        || memory.load(allocation.base + 1, 2) != 0xadbeu
        || memory.load(allocation.base + 3, 1) != 0xdeu
        || wordBytes != expectedWordBytes) return false;

    memory.store(allocation.base + 8, 0x12345678u, 1);
    memory.store(allocation.base + 9, 0x12345678u, 2);
    std::array<std::byte, 2> halfBytes{};
    memory.readBytes(allocation.base + 9, halfBytes);
    const std::array<std::byte, 2> expectedHalfBytes{std::byte{0x78}, std::byte{0x56}};
    if (memory.load(allocation.base + 8, 1) != 0x78u
        || memory.load(allocation.base + 9, 2) != 0x5678u
        || memory.load(allocation.base + 11, 1) != 0
        || halfBytes != expectedHalfBytes) return false;
    std::array<std::byte, 1> byteValue{};
    memory.readBytes(allocation.base + 8, byteValue);
    if (byteValue[0] != std::byte{0x78}) return false;

    std::array<std::byte, 7> source{
        std::byte{0x00}, std::byte{0x11}, std::byte{0x7f}, std::byte{0x80},
        std::byte{0xfe}, std::byte{0xff}, std::byte{0x42}};
    memory.copyFromHost(allocation.id, 20, source);
    std::array<std::byte, 7> copied{};
    memory.copyToHost(allocation.id, 20, copied);
    if (copied != source) return false;

    std::array<std::byte, 7> absolute{};
    memory.readBytes(allocation.base + 20, absolute);
    if (absolute != source) return false;

    std::array<std::byte, 4> zeros{};
    memory.readBytes(allocation.base + 40, zeros);
    if (zeros != std::array<std::byte, 4>{}) return false;

    const std::array<std::byte, 4> replacement{
        std::byte{0xaa}, std::byte{0xbb}, std::byte{0xcc}, std::byte{0xdd}};
    memory.writeBytes(allocation.base + 40, replacement);
    std::array<std::byte, 4> readBack{};
    memory.copyToHost(allocation.id, 40, readBack);
    if (readBack != replacement) return false;

    // Exercise sparse page boundaries and a range spanning three pages.
    const auto pageStart = allocation.base + GLOBAL_MEMORY_PAGE_SIZE - 3;
    const std::array<std::byte, 9> acrossBoundary{
        std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}, std::byte{5},
        std::byte{6}, std::byte{7}, std::byte{8}, std::byte{9}};
    memory.writeBytes(pageStart, acrossBoundary);
    std::array<std::byte, 9> boundaryRead{};
    memory.readBytes(pageStart, boundaryRead);
    if (boundaryRead != acrossBoundary) return false;

    const auto multiPageStart = allocation.base + GLOBAL_MEMORY_PAGE_SIZE - 5;
    const auto multiPageSize = GLOBAL_MEMORY_PAGE_SIZE + 14;
    std::vector<std::byte> multiPageSource(multiPageSize);
    for (std::size_t i = 0; i < multiPageSource.size(); ++i)
        multiPageSource[i] = static_cast<std::byte>((i * 37u + 11u) & 0xffu);
    memory.writeBytes(multiPageStart, multiPageSource);
    std::vector<std::byte> multiPageRead(multiPageSize);
    memory.readBytes(multiPageStart, multiPageRead);
    if (multiPageRead != multiPageSource) return false;

    std::array<std::byte, 8> untouchedPageBytes{};
    memory.readBytes(allocation.base + 2 * GLOBAL_MEMORY_PAGE_SIZE + 32,
                     untouchedPageBytes);
    if (untouchedPageBytes != std::array<std::byte, 8>{}) return false;
    return true;
}

bool boundsAndFailureTests()
{
    GlobalMemory memory;
    const auto first = memory.allocate(16);
    const auto adjacent = memory.allocate(16);
    const auto afterGap = memory.allocate(3);
    memory.store(first.base + 14, 0x6655u, 2);
    memory.store(adjacent.base, 0xaabbccddu, 4);

    if (memory.load(first.base, 1) != 0) return false;
    if (memory.load(first.base + 15, 1) != 0x66u) return false;
    if (!throws<std::out_of_range>([&] { (void)memory.load(first.base + 15, 2); }, "size 2"))
        return false;
    if (!throws<std::out_of_range>([&] { memory.store(first.base + 15, 0, 2); }, "size 2"))
        return false;
    if (memory.load(first.base + 14, 2) != 0x6655u
        || memory.load(adjacent.base, 4) != 0xaabbccddu) return false;

    if (!throws<std::out_of_range>([&] {
            (void)memory.load(afterGap.base - 1, 2);
        }, "outside allocation")) return false;

    // The first two allocations are adjacent; a single scalar range may not
    // begin in one allocation and finish in the next.
    if (!throws<std::out_of_range>([&] { (void)memory.load(first.base + 15, 2); })) return false;
    if (memory.load(first.base + 14, 2) != 0x6655u
        || memory.load(adjacent.base, 4) != 0xaabbccddu) return false;

    if (!throws<std::invalid_argument>([&] { (void)memory.load(first.base, 0); }, "width"))
        return false;
    if (!throws<std::invalid_argument>([&] { memory.store(first.base, 0, 3); }, "width"))
        return false;

    std::array<std::byte, 1> byte{std::byte{0x5a}};
    if (!throws<std::out_of_range>([&] {
            memory.writeBytes(afterGap.base + afterGap.size, byte);
        })) return false;
    if (memory.load(adjacent.base, 4) != 0xaabbccddu) return false;

    std::array<std::byte, 2> unchanged{std::byte{0x31}, std::byte{0x32}};
    if (!throws<std::out_of_range>([&] { memory.readBytes(first.base + 15, unchanged); })) return false;
    if (unchanged != std::array<std::byte, 2>{std::byte{0x31}, std::byte{0x32}}) return false;

    std::array<std::byte, 5> hostInput{
        std::byte{0x01}, std::byte{0x02}, std::byte{0x03}, std::byte{0x04}, std::byte{0x05}};
    const auto before = memory.load(adjacent.base + 12, 4);
    if (!throws<std::out_of_range>([&] {
            memory.copyFromHost(adjacent.id, 14, hostInput);
        })) return false;
    if (memory.load(adjacent.base + 12, 4) != before) return false;

    std::array<std::byte, 5> hostOutput{
        std::byte{0x91}, std::byte{0x92}, std::byte{0x93}, std::byte{0x94}, std::byte{0x95}};
    const auto hostOutputBefore = hostOutput;
    if (!throws<std::out_of_range>([&] {
            memory.copyToHost(adjacent.id, 14, hostOutput);
        })) return false;
    if (hostOutput != hostOutputBefore || memory.load(adjacent.base + 12, 4) != before)
        return false;

    if (!throws<std::out_of_range>([&] {
            (void)checkedGlobalAddress(std::numeric_limits<GlobalAddress>::max(), 1);
        }, "overflow")) return false;
    if (!throws<std::out_of_range>([&] { (void)checkedGlobalAddress(0, -1); }, "underflow"))
        return false;
    if (!throws<std::out_of_range>([&] {
            (void)checkedGlobalAddress(0, std::numeric_limits<std::int64_t>::min());
        }, "underflow")) return false;
    if (checkedGlobalAddress(100, -20) != 80 || checkedGlobalAddress(100, 20) != 120)
        return false;

    std::array<std::byte, 0> empty{};
    memory.store(first.base + 4, 0x5au, 1);
    const auto byteBeforeEmptyOps = memory.load(first.base + 4, 1);
    memory.readBytes(first.base, empty);
    memory.writeBytes(first.base + 8, std::span<const std::byte>{});
    memory.writeBytes(first.end, std::span<const std::byte>{});
    memory.copyFromHost(first.id, first.size, std::span<const std::byte>{});
    memory.copyToHost(first.id, first.size, empty);
    if (memory.load(first.base + 4, 1) != byteBeforeEmptyOps) return false;
    if (!throws<std::out_of_range>([&] {
            memory.copyFromHost(first.id, first.size + 1, std::span<const std::byte>{});
        })) return false;
    return true;
}

bool gapTests()
{
    GlobalMemory memory;
    const auto small = memory.allocate(3);
    const auto later = memory.allocate(4);
    if (small.end != 3 || later.base != 16) return false;
    memory.store(small.base + 1, 0xa3, 1);
    memory.store(later.base, 0xb4, 1);
    const auto smallBeforeEndNoOp = memory.load(small.base + 1, 1);
    const auto laterBeforeEndNoOp = memory.load(later.base, 1);
    std::array<std::byte, 0> empty{};
    // Address 3 is the first allocation's exclusive end and lies in the
    // alignment gap, so acceptance cannot be attributed to the next allocation.
    memory.readBytes(small.end, empty);
    memory.writeBytes(small.end, std::span<const std::byte>{});
    if (memory.load(small.base + 1, 1) != smallBeforeEndNoOp
        || memory.load(later.base, 1) != laterBeforeEndNoOp) return false;
    if (!throws<std::out_of_range>([&] { (void)memory.load(8, 1); }))
        return false;
    if (!throws<std::out_of_range>([&] { memory.store(8, 0x55, 1); }))
        return false;
    const std::array<std::byte, 1> marker{std::byte{0x71}};
    std::array<std::byte, 1> destination{std::byte{0x42}};
    if (!throws<std::out_of_range>([&] { memory.writeBytes(8, std::span<const std::byte>{}); }))
        return false;
    if (!throws<std::out_of_range>([&] { memory.readBytes(8, std::span<std::byte>{}); }))
        return false;
    if (!throws<std::out_of_range>([&] { memory.writeBytes(24, std::span<const std::byte>{}); }))
        return false;
    if (!throws<std::out_of_range>([&] { memory.readBytes(24, std::span<std::byte>{}); }))
        return false;
    if (!throws<std::out_of_range>([&] { memory.writeBytes(24, marker); })) return false;
    if (!throws<std::out_of_range>([&] { memory.readBytes(24, destination); })) return false;
    if (destination != std::array<std::byte, 1>{std::byte{0x42}}) return false;
    if (memory.load(small.base, 1) != 0 || memory.load(later.base, 1) != 0xb4) return false;
    return true;
}

bool multiPageFailureTests()
{
    GlobalMemory memory;
    const auto allocation = memory.allocate(GLOBAL_MEMORY_PAGE_SIZE + 16);
    const auto validStart = allocation.base + GLOBAL_MEMORY_PAGE_SIZE - 4;
    std::array<std::byte, 20> original{};
    for (std::size_t i = 0; i < original.size(); ++i)
        original[i] = static_cast<std::byte>((i * 19u + 3u) & 0xffu);
    memory.writeBytes(validStart, original);

    // This invalid write starts before a page boundary, would span both pages,
    // and extends four bytes beyond the allocation end.
    std::array<std::byte, 24> rejected{};
    rejected.fill(std::byte{0xe7});
    if (!throws<std::out_of_range>([&] { memory.writeBytes(validStart, rejected); },
                                   "outside allocation")) return false;

    std::array<std::byte, 20> afterFailure{};
    memory.readBytes(validStart, afterFailure);
    if (afterFailure != original) return false;
    return true;
}
} // namespace

int main()
{
    if (!allocationTests()) return 1;
    if (!byteAndScalarTests()) return 1;
    if (!boundsAndFailureTests()) return 1;
    if (!gapTests()) return 1;
    if (!multiPageFailureTests()) return 1;
    return 0;
}
