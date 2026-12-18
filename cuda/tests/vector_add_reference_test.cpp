#include "vector_add_reference.hpp"

#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

bool expect_equal(const std::vector<std::uint32_t>& actual,
                  const std::vector<std::uint32_t>& expected,
                  const std::string& name)
{
    if (actual == expected) {
        return true;
    }
    std::cerr << name << ": result did not match expected values\n";
    return false;
}

bool test_empty()
{
    return expect_equal(simtlab::cuda_reference::vector_add_reference({}, {}), {}, "empty");
}

bool test_single_and_ordinary()
{
    const auto single = simtlab::cuda_reference::vector_add_reference({7}, {8});
    const auto ordinary = simtlab::cuda_reference::vector_add_reference({1, 2, 3}, {4, 5, 6});
    return expect_equal(single, {15}, "single") &&
           expect_equal(ordinary, {5, 7, 9}, "ordinary");
}

bool test_partial_block_length()
{
    std::vector<std::uint32_t> a(37);
    std::vector<std::uint32_t> b(37);
    for (std::uint32_t i = 0; i < 37; ++i) {
        a[i] = i;
        b[i] = 100 - i;
    }
    return expect_equal(simtlab::cuda_reference::vector_add_reference(a, b),
                        std::vector<std::uint32_t>(37, 100), "length 37");
}

bool test_wrapping()
{
    const auto max = std::numeric_limits<std::uint32_t>::max();
    return expect_equal(simtlab::cuda_reference::vector_add_reference(
                            {max, max - 1, max}, {1, 3, max}),
                        {0, 1, max - 1}, "wrapping");
}

bool test_mismatched_lengths()
{
    try {
        (void)simtlab::cuda_reference::vector_add_reference({1, 2}, {3});
    } catch (const std::invalid_argument& error) {
        if (std::string(error.what()) == "vector addition inputs must have equal lengths") {
            return true;
        }
        std::cerr << "mismatched lengths: unclear exception message\n";
        return false;
    }
    std::cerr << "mismatched lengths: expected std::invalid_argument\n";
    return false;
}

}  // namespace

int main()
{
    if (!test_empty() || !test_single_and_ordinary() || !test_partial_block_length() ||
        !test_wrapping() || !test_mismatched_lengths()) {
        return 1;
    }
    std::cout << "All vector-add CPU reference tests passed\n";
    return 0;
}
