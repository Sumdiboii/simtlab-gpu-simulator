#include <simtlab/memory/global_memory.hpp>

#include <algorithm>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace simtlab
{
namespace
{
constexpr GlobalMemorySize ALLOCATION_ALIGNMENT = 16;

std::string rangeDescription(GlobalAddress address, GlobalMemorySize size)
{
    return "address " + std::to_string(address) + " and size " + std::to_string(size);
}

} // namespace

GlobalAddress checkedGlobalAddress(GlobalAddress base, std::int64_t signedOffset)
{
    if (signedOffset < 0)
    {
        const auto magnitude = static_cast<std::uint64_t>(-(signedOffset + 1)) + 1;
        if (magnitude > base)
            throw std::out_of_range("global effective address underflow: base "
                                    + std::to_string(base) + ", offset "
                                    + std::to_string(signedOffset));
        return static_cast<GlobalAddress>(static_cast<std::uint64_t>(base) - magnitude);
    }

    const auto offset = static_cast<std::uint64_t>(signedOffset);
    if (offset > std::numeric_limits<GlobalAddress>::max() - base)
        throw std::out_of_range("global effective address overflow: base "
                                + std::to_string(base) + ", offset "
                                + std::to_string(signedOffset));
    return static_cast<GlobalAddress>(static_cast<std::uint64_t>(base) + offset);
}

GlobalAllocationInfo GlobalMemory::allocate(GlobalMemorySize size)
{
    if (size == 0)
        throw std::invalid_argument("global allocation size must be greater than zero");
    if (size > GLOBAL_ADDRESS_SPACE_SIZE)
        throw std::invalid_argument("global allocation size exceeds the 4 GiB address space: "
                                    + std::to_string(size));
    if (next_id_ == std::numeric_limits<std::uint64_t>::max())
        throw std::length_error("global allocation identifier space exhausted");

    const GlobalMemorySize alignedBase =
        (next_base_ + ALLOCATION_ALIGNMENT - 1) / ALLOCATION_ALIGNMENT * ALLOCATION_ALIGNMENT;
    if (alignedBase > GLOBAL_ADDRESS_SPACE_SIZE
        || size > GLOBAL_ADDRESS_SPACE_SIZE - alignedBase)
        throw std::length_error("global address space exhausted while allocating size "
                                + std::to_string(size) + " at base "
                                + std::to_string(alignedBase));

    const GlobalMemorySize end = alignedBase + size;
    const GlobalAllocationInfo info{
        AllocationId{next_id_}, static_cast<GlobalAddress>(alignedBase), size, end};
    Allocation allocation{info, {}};
    const auto [it, inserted] = allocations_by_base_.emplace(info.base, std::move(allocation));
    if (!inserted)
        throw std::logic_error("global allocator generated an overlapping allocation base");

    ++next_id_;
    next_base_ = end;
    return it->second.info;
}

GlobalMemory::Allocation& GlobalMemory::findAllocation(AllocationId id)
{
    for (auto& [base, allocation] : allocations_by_base_)
    {
        (void)base;
        if (allocation.info.id == id) return allocation;
    }
    throw std::out_of_range("unknown global allocation identifier " + std::to_string(id.value));
}

const GlobalMemory::Allocation& GlobalMemory::findAllocation(AllocationId id) const
{
    for (const auto& [base, allocation] : allocations_by_base_)
    {
        (void)base;
        if (allocation.info.id == id) return allocation;
    }
    throw std::out_of_range("unknown global allocation identifier " + std::to_string(id.value));
}

GlobalAllocationInfo GlobalMemory::allocationInfo(AllocationId id) const
{
    return findAllocation(id).info;
}

GlobalMemory::LocatedRange GlobalMemory::locateRange(GlobalAddress address, GlobalMemorySize size)
{
    if (size > GLOBAL_ADDRESS_SPACE_SIZE)
        throw std::out_of_range("global access " + rangeDescription(address, size)
                                + " exceeds the 4 GiB address space");

    const auto it = allocations_by_base_.upper_bound(address);
    if (it == allocations_by_base_.begin())
        throw std::out_of_range("global access " + rangeDescription(address, size)
                                + " does not belong to an allocation");

    auto allocationIt = std::prev(it);
    const auto& info = allocationIt->second.info;
    const GlobalMemorySize offset = static_cast<GlobalMemorySize>(address) - info.base;
    const GlobalMemorySize end = static_cast<GlobalMemorySize>(address) + size;
    const bool contained = size == 0
        ? end <= info.end
        : offset < info.size && end <= info.end;
    if (!contained)
    {
        throw std::out_of_range("global access " + rangeDescription(address, size)
                                + " is outside allocation " + std::to_string(info.id.value)
                                + " [" + std::to_string(info.base) + ","
                                + std::to_string(info.end) + ")");
    }

    return {&allocationIt->second, offset};
}

GlobalMemory::ConstLocatedRange GlobalMemory::locateRange(GlobalAddress address,
                                                          GlobalMemorySize size) const
{
    if (size > GLOBAL_ADDRESS_SPACE_SIZE)
        throw std::out_of_range("global access " + rangeDescription(address, size)
                                + " exceeds the 4 GiB address space");

    const auto it = allocations_by_base_.upper_bound(address);
    if (it == allocations_by_base_.begin())
        throw std::out_of_range("global access " + rangeDescription(address, size)
                                + " does not belong to an allocation");

    auto allocationIt = std::prev(it);
    const auto& info = allocationIt->second.info;
    const GlobalMemorySize offset = static_cast<GlobalMemorySize>(address) - info.base;
    const GlobalMemorySize end = static_cast<GlobalMemorySize>(address) + size;
    const bool contained = size == 0
        ? end <= info.end
        : offset < info.size && end <= info.end;
    if (!contained)
    {
        throw std::out_of_range("global access " + rangeDescription(address, size)
                                + " is outside allocation " + std::to_string(info.id.value)
                                + " [" + std::to_string(info.base) + ","
                                + std::to_string(info.end) + ")");
    }

    return {&allocationIt->second, offset};
}

void GlobalMemory::copyFromHost(AllocationId id, GlobalMemorySize offset,
                                std::span<const std::byte> source)
{
    const auto& info = findAllocation(id).info;
    const auto count = static_cast<GlobalMemorySize>(source.size());
    if (offset > info.size || count > info.size - offset)
        throw std::out_of_range("host copy of size " + std::to_string(count)
                                + " at allocation offset " + std::to_string(offset)
                                + " exceeds allocation " + std::to_string(id.value)
                                + " of size " + std::to_string(info.size));
    if (count == 0) return;
    writeBytes(static_cast<GlobalAddress>(static_cast<GlobalMemorySize>(info.base) + offset), source);
}

void GlobalMemory::copyToHost(AllocationId id, GlobalMemorySize offset,
                              std::span<std::byte> destination) const
{
    const auto& info = findAllocation(id).info;
    const auto count = static_cast<GlobalMemorySize>(destination.size());
    if (offset > info.size || count > info.size - offset)
        throw std::out_of_range("host copy of size " + std::to_string(count)
                                + " at allocation offset " + std::to_string(offset)
                                + " exceeds allocation " + std::to_string(info.size));
    if (count == 0) return;
    readBytes(static_cast<GlobalAddress>(static_cast<GlobalMemorySize>(info.base) + offset),
              destination);
}

void GlobalMemory::readBytes(GlobalAddress address, std::span<std::byte> destination) const
{
    const auto count = static_cast<GlobalMemorySize>(destination.size());
    const auto located = locateRange(address, count);
    GlobalMemorySize offset = located.offset;
    std::size_t copied = 0;
    while (copied < destination.size())
    {
        const auto pageIndex = offset / GLOBAL_MEMORY_PAGE_SIZE;
        const auto pageOffset = static_cast<std::size_t>(offset % GLOBAL_MEMORY_PAGE_SIZE);
        const auto chunk = std::min(GLOBAL_MEMORY_PAGE_SIZE - pageOffset,
                                    destination.size() - copied);
        const auto page = located.allocation->pages.find(pageIndex);
        if (page == located.allocation->pages.end())
            std::fill_n(destination.begin() + static_cast<std::ptrdiff_t>(copied), chunk,
                        std::byte{0});
        else
            std::copy_n(page->second.begin() + static_cast<std::ptrdiff_t>(pageOffset), chunk,
                        destination.begin() + static_cast<std::ptrdiff_t>(copied));
        copied += chunk;
        offset += chunk;
    }
}

void GlobalMemory::writeBytes(GlobalAddress address, std::span<const std::byte> source)
{
    const auto count = static_cast<GlobalMemorySize>(source.size());
    const auto located = locateRange(address, count);
    if (source.empty()) return;

    auto& allocation = *located.allocation;
    const GlobalMemorySize firstPage = located.offset / GLOBAL_MEMORY_PAGE_SIZE;
    const GlobalMemorySize lastPage = (located.offset + count - 1) / GLOBAL_MEMORY_PAGE_SIZE;

    // Allocate every missing page before modifying existing pages. A host
    // allocation failure therefore cannot leave a partially written range.
    std::map<GlobalMemorySize, Page> pendingPages;
    for (GlobalMemorySize page = firstPage;; ++page)
    {
        if (!allocation.pages.contains(page)) pendingPages.emplace(page, Page{});
        if (page == lastPage) break;
    }
    allocation.pages.merge(pendingPages);

    GlobalMemorySize offset = located.offset;
    std::size_t copied = 0;
    while (copied < source.size())
    {
        const auto pageIndex = offset / GLOBAL_MEMORY_PAGE_SIZE;
        const auto pageOffset = static_cast<std::size_t>(offset % GLOBAL_MEMORY_PAGE_SIZE);
        const auto chunk = std::min(GLOBAL_MEMORY_PAGE_SIZE - pageOffset,
                                    source.size() - copied);
        auto& page = allocation.pages.at(pageIndex);
        std::copy_n(source.begin() + static_cast<std::ptrdiff_t>(copied), chunk,
                    page.begin() + static_cast<std::ptrdiff_t>(pageOffset));
        copied += chunk;
        offset += chunk;
    }
}

std::uint8_t GlobalMemory::validateWidth(std::uint8_t width)
{
    if (width != 1 && width != 2 && width != 4)
        throw std::invalid_argument("global scalar access width must be 1, 2, or 4 bytes; got "
                                    + std::to_string(width));
    return width;
}

std::uint32_t GlobalMemory::load(GlobalAddress address, std::uint8_t width) const
{
    validateWidth(width);
    std::array<std::byte, 4> bytes{};
    readBytes(address, std::span<std::byte>(bytes.data(), width));

    std::uint32_t value = 0;
    for (std::uint8_t i = 0; i < width; ++i)
        value |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[i])) << (8 * i);
    return value;
}

void GlobalMemory::store(GlobalAddress address, std::uint32_t value, std::uint8_t width)
{
    const GlobalStore request{address, value, width};
    storeBatch(std::span<const GlobalStore>(&request, 1));
}

void GlobalMemory::storeBatch(std::span<const GlobalStore> stores)
{
    struct PreparedAllocation
    {
        Allocation* allocation;
        std::map<GlobalMemorySize, Page> pages;
    };
    struct PendingByte
    {
        std::byte* destination;
        std::byte value;
    };

    std::vector<LocatedRange> ranges;
    ranges.reserve(stores.size());
    for (const auto& store : stores)
    {
        validateWidth(store.width);
        ranges.push_back(locateRange(store.address, store.width));
    }

    std::vector<PreparedAllocation> preparedAllocations;
    for (std::size_t i = 0; i < stores.size(); ++i)
    {
        const auto& store = stores[i];
        const auto& range = ranges[i];
        auto prepared = std::find_if(
            preparedAllocations.begin(), preparedAllocations.end(),
            [&range](const PreparedAllocation& candidate) {
                return candidate.allocation == range.allocation;
            });
        if (prepared == preparedAllocations.end())
        {
            preparedAllocations.push_back({range.allocation, {}});
            prepared = std::prev(preparedAllocations.end());
        }

        const GlobalMemorySize firstPage = range.offset / GLOBAL_MEMORY_PAGE_SIZE;
        const GlobalMemorySize lastPage =
            (range.offset + store.width - 1) / GLOBAL_MEMORY_PAGE_SIZE;
        for (GlobalMemorySize page = firstPage;; ++page)
        {
            if (!range.allocation->pages.contains(page) && !prepared->pages.contains(page))
                prepared->pages.emplace(page, Page{});
            if (page == lastPage) break;
        }
    }

    std::size_t totalBytes = 0;
    for (const auto& store : stores)
    {
        if (store.width > std::numeric_limits<std::size_t>::max() - totalBytes)
            throw std::length_error("global batch store byte count exceeds size_t capacity");
        totalBytes += store.width;
    }

    std::vector<PendingByte> pendingBytes;
    pendingBytes.reserve(totalBytes);

    for (auto& prepared : preparedAllocations)
        prepared.allocation->pages.merge(prepared.pages);

    for (std::size_t i = 0; i < stores.size(); ++i)
    {
        const auto& store = stores[i];
        const auto& range = ranges[i];
        GlobalMemorySize offset = range.offset;
        for (std::uint8_t byteIndex = 0; byteIndex < store.width; ++byteIndex)
        {
            const auto pageIndex = offset / GLOBAL_MEMORY_PAGE_SIZE;
            const auto pageOffset = static_cast<std::size_t>(offset % GLOBAL_MEMORY_PAGE_SIZE);
            const auto page = range.allocation->pages.find(pageIndex);
            if (page == range.allocation->pages.end())
                throw std::logic_error("global store page preparation failed");
            pendingBytes.push_back({
                &page->second[pageOffset],
                static_cast<std::byte>((store.value >> (8 * byteIndex)) & 0xffu)});
            ++offset;
        }
    }

    for (const auto& byte : pendingBytes) *byte.destination = byte.value;
}

} // namespace simtlab
