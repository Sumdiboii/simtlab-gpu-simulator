#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace simtlab
{

using SharedAddress = std::uint64_t;

struct SharedStore
{
    SharedAddress address;
    std::uint32_t value;
    std::uint8_t width;
};

class SharedMemory
{
public:
    explicit SharedMemory(std::size_t capacity);

    SharedMemory(const SharedMemory&) = delete;
    SharedMemory& operator=(const SharedMemory&) = delete;
    SharedMemory(SharedMemory&&) = delete;
    SharedMemory& operator=(SharedMemory&&) = delete;

    std::size_t capacity() const noexcept { return bytes_.size(); }

    void validateRange(SharedAddress address, std::uint8_t width) const;
    std::uint32_t load(SharedAddress address, std::uint8_t width) const;
    void store(SharedAddress address, std::uint32_t value, std::uint8_t width);
    void storeBatch(std::span<const SharedStore> stores);

private:
    std::vector<std::byte> bytes_;

    static std::uint8_t validateWidth(std::uint8_t width);
};

} // namespace simtlab
