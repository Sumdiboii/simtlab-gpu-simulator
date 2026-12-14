#include <simtlab/memory/shared_memory.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace
{
using namespace simtlab;

static_assert(std::is_constructible_v<SharedMemory, std::size_t>);
static_assert(!std::is_copy_constructible_v<SharedMemory>);
static_assert(!std::is_copy_assignable_v<SharedMemory>);
static_assert(!std::is_move_constructible_v<SharedMemory>);
static_assert(!std::is_move_assignable_v<SharedMemory>);

template <typename Exception, typename Function>
bool throws(Function&& function, const char* messageFragment)
{
    try
    {
        function();
    }
    catch (const Exception& error)
    {
        return std::string(error.what()).find(messageFragment) != std::string::npos;
    }
    catch (...)
    {
        return false;
    }
    return false;
}

bool scalarStorageTests()
{
    SharedMemory memory(8);
    if (memory.capacity() != 8) return false;
    for (SharedAddress address = 0; address < memory.capacity(); ++address)
        if (memory.load(address, 1) != 0) return false;

    memory.store(7, 0x123456abu, 1);
    memory.store(5, 0x76543210u, 2);
    memory.store(1, 0xdeadbeefu, 4);
    if (memory.load(7, 1) != 0xabu
        || memory.load(5, 2) != 0x3210u
        || memory.load(1, 4) != 0xdeadbeefu
        || memory.load(1, 1) != 0xefu
        || memory.load(2, 1) != 0xbeu
        || memory.load(3, 1) != 0xadu
        || memory.load(4, 1) != 0xdeu)
        return false;
    return true;
}

bool rangeValidationAndBatchAtomicityTests()
{
    SharedMemory memory(8);
    memory.store(0, 0x5au, 1);

    if (!throws<std::out_of_range>([&] { (void)memory.load(8, 1); }, "capacity 8")
        || !throws<std::out_of_range>([&] { memory.store(7, 0xffffu, 2); }, "capacity 8")
        || !throws<std::out_of_range>(
            [&] { (void)memory.load(std::numeric_limits<SharedAddress>::max(), 4); },
            "capacity 8")
        || !throws<std::invalid_argument>([&] { (void)memory.load(0, 3); }, "width"))
        return false;

    const std::array<SharedStore, 2> invalidBatch{{
        {0, 0xa5a5a5a5u, 4},
        {7, 0x1234u, 2},
    }};
    if (!throws<std::out_of_range>(
            [&] { memory.storeBatch(invalidBatch); }, "capacity 8"))
        return false;

    return memory.load(0, 1) == 0x5au
        && memory.load(1, 1) == 0
        && memory.load(7, 1) == 0;
}

bool zeroCapacityAndInstanceIsolationTests()
{
    SharedMemory empty(0);
    if (empty.capacity() != 0
        || !throws<std::out_of_range>([&] { (void)empty.load(0, 1); }, "capacity 0"))
        return false;

    SharedMemory first(4);
    SharedMemory second(4);
    first.store(0, 0x12345678u, 4);
    return first.load(0, 4) == 0x12345678u && second.load(0, 4) == 0;
}
} // namespace

int main()
{
    if (!scalarStorageTests()) return 1;
    if (!rangeValidationAndBatchAtomicityTests()) return 1;
    if (!zeroCapacityAndInstanceIsolationTests()) return 1;
    return 0;
}
