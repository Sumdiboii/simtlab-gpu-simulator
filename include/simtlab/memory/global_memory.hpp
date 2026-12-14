#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>

namespace simtlab
{

using GlobalAddress = std::uint32_t;
using GlobalMemorySize = std::uint64_t;

inline constexpr GlobalMemorySize GLOBAL_ADDRESS_SPACE_SIZE = GlobalMemorySize{1} << 32;
// Sparse backing granularity, exposed so boundary tests use the implementation value.
inline constexpr std::size_t GLOBAL_MEMORY_PAGE_SIZE = 4096;

struct AllocationId
{
    std::uint64_t value = 0;

    friend bool operator==(AllocationId, AllocationId) = default;
};

struct GlobalAllocationInfo
{
    AllocationId id;
    GlobalAddress base;
    GlobalMemorySize size;
    GlobalMemorySize end; // Exclusive; may equal GLOBAL_ADDRESS_SPACE_SIZE.
};

struct GlobalStore
{
    GlobalAddress address;
    std::uint32_t value;
    std::uint8_t width;
};

// Computes base + signedOffset without wrapping in the 32-bit address space.
GlobalAddress checkedGlobalAddress(GlobalAddress base, std::int64_t signedOffset);

// Deterministic, byte-addressable global storage. Allocations live until this
// object is destroyed, receive 16-byte-aligned monotonically increasing bases,
// and are zero-initialized. Zero-sized allocations are rejected. Backing bytes
// are materialized lazily, so reserving the full 4 GiB address space is valid
// without allocating 4 GiB of host memory.
class GlobalMemory
{
public:
    GlobalMemory() = default;
    GlobalMemory(const GlobalMemory&) = delete;
    GlobalMemory& operator=(const GlobalMemory&) = delete;
    GlobalMemory(GlobalMemory&&) = default;
    GlobalMemory& operator=(GlobalMemory&&) = default;

    GlobalAllocationInfo allocate(GlobalMemorySize size);
    GlobalAllocationInfo allocationInfo(AllocationId id) const;

    // Host copies use allocation-relative offsets. The complete range must fit
    // in the named allocation. Empty ranges are allowed at offsets [0, size].
    void copyFromHost(AllocationId id, GlobalMemorySize offset,
                      std::span<const std::byte> source);
    void copyToHost(AllocationId id, GlobalMemorySize offset,
                    std::span<std::byte> destination) const;

    // Absolute byte operations require the complete range to belong to one
    // allocation. Empty ranges are no-ops when their address is within or at
    // the exclusive end of an allocation; gaps are still rejected.
    void readBytes(GlobalAddress address, std::span<std::byte> destination) const;
    void writeBytes(GlobalAddress address, std::span<const std::byte> source);

    // Scalar widths are exactly 1, 2, or 4 bytes. Loads zero-extend and stores
    // use the low requested bytes. All scalar values are little-endian.
    std::uint32_t load(GlobalAddress address, std::uint8_t width) const;
    void store(GlobalAddress address, std::uint32_t value, std::uint8_t width);
    // Validate all ranges and prepare all backing pages before changing bytes.
    // Stores are applied in input order.
    void storeBatch(std::span<const GlobalStore> stores);

private:
    using Page = std::array<std::byte, GLOBAL_MEMORY_PAGE_SIZE>;

    struct Allocation
    {
        GlobalAllocationInfo info;
        std::map<GlobalMemorySize, Page> pages;
    };

    struct LocatedRange
    {
        Allocation* allocation;
        GlobalMemorySize offset;
    };

    struct ConstLocatedRange
    {
        const Allocation* allocation;
        GlobalMemorySize offset;
    };

    std::map<GlobalAddress, Allocation> allocations_by_base_;
    GlobalMemorySize next_base_ = 0;
    std::uint64_t next_id_ = 1;

    Allocation& findAllocation(AllocationId id);
    const Allocation& findAllocation(AllocationId id) const;
    LocatedRange locateRange(GlobalAddress address, GlobalMemorySize size);
    ConstLocatedRange locateRange(GlobalAddress address, GlobalMemorySize size) const;
    static std::uint8_t validateWidth(std::uint8_t width);
};

} // namespace simtlab
