#include "reduction_reference.hpp"

#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

bool expect(const std::vector<std::uint32_t>& actual,
            const std::vector<std::uint32_t>& expected,
            const char* name)
{
    if (actual == expected) return true;
    std::cerr << name << ": unexpected block sums\n";
    return false;
}

bool rejects(const std::vector<std::uint32_t>& input, std::uint32_t block_size)
{
    try {
        (void)simtlab::cuda_reference::reduction_reference(input, block_size);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

}  // namespace

int main()
{
    using simtlab::cuda_reference::reduction_reference;
    bool ok = rejects({}, 1);
    ok &= expect(reduction_reference({42}, 1), {42}, "one element");
    ok &= expect(reduction_reference({1, 2, 3, 4}, 4), {10}, "exact block");
    ok &= expect(reduction_reference({1, 2, 3, 4, 5, 6}, 3), {6, 15}, "multiple blocks");
    ok &= expect(reduction_reference({1, 2, 3, 4, 5, 6, 7, 8}, 3),
                 {6, 15, 15}, "partial block");
    ok &= expect(reduction_reference({1, 2, 3}, 1), {1, 2, 3}, "block size one");

    const std::vector<std::uint32_t> non_power_two(75, 1);
    ok &= expect(reduction_reference(non_power_two, 37), {37, 37, 1}, "block size 37");
    const std::vector<std::uint32_t> maximum_block(1025, 1);
    ok &= expect(reduction_reference(maximum_block, 1024), {1024, 1}, "block size 1024");
    const auto max = std::numeric_limits<std::uint32_t>::max();
    ok &= expect(reduction_reference({max, 1, max, 2}, 2),
                 {0, 1}, "wrapping");
    ok &= rejects({1}, 0);
    ok &= rejects({1}, 1025);

    if (!ok) return 1;
    std::cout << "All reduction CPU reference tests passed\n";
    return 0;
}
