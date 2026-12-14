#include <simtlab/memory/shared_memory.hpp>

#include <stdexcept>
#include <string>

namespace simtlab
{

SharedMemory::SharedMemory(std::size_t capacity) : bytes_(capacity)
{
}

std::uint8_t SharedMemory::validateWidth(std::uint8_t width)
{
    if (width != 1 && width != 2 && width != 4)
        throw std::invalid_argument("shared scalar access width must be 1, 2, or 4 bytes; got "
                                    + std::to_string(width));
    return width;
}

void SharedMemory::validateRange(SharedAddress address, std::uint8_t width) const
{
    validateWidth(width);
    if (address > bytes_.size()
        || width > bytes_.size() - static_cast<std::size_t>(address))
        throw std::out_of_range("shared access at offset " + std::to_string(address)
                                + " with size " + std::to_string(width)
                                + " exceeds shared memory capacity "
                                + std::to_string(bytes_.size()));
}

std::uint32_t SharedMemory::load(SharedAddress address, std::uint8_t width) const
{
    validateRange(address, width);
    const auto offset = static_cast<std::size_t>(address);
    std::uint32_t value = 0;
    for (std::uint8_t byteIndex = 0; byteIndex < width; ++byteIndex)
        value |= static_cast<std::uint32_t>(
                     std::to_integer<std::uint8_t>(bytes_[offset + byteIndex]))
            << (8 * byteIndex);
    return value;
}

void SharedMemory::store(SharedAddress address, std::uint32_t value, std::uint8_t width)
{
    const SharedStore request{address, value, width};
    storeBatch(std::span<const SharedStore>(&request, 1));
}

void SharedMemory::storeBatch(std::span<const SharedStore> stores)
{
    for (const auto& store : stores) validateRange(store.address, store.width);

    for (const auto& store : stores)
    {
        const auto offset = static_cast<std::size_t>(store.address);
        for (std::uint8_t byteIndex = 0; byteIndex < store.width; ++byteIndex)
            bytes_[offset + byteIndex] =
                static_cast<std::byte>((store.value >> (8 * byteIndex)) & 0xffu);
    }
}

} // namespace simtlab
