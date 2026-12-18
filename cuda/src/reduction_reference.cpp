#include "reduction_reference.hpp"

#include <stdexcept>

namespace simtlab {
namespace cuda_reference {

std::vector<std::uint32_t> reduction_reference(
    const std::vector<std::uint32_t>& input,
    std::uint32_t block_size)
{
    if (block_size == 0 || block_size > 1024) {
        throw std::invalid_argument("reduction block size must be between 1 and 1024");
    }
    if (input.empty()) {
        throw std::invalid_argument("reduction input must be non-empty");
    }

    const std::size_t blocks = input.size() / block_size
                             + (input.size() % block_size != 0);
    std::vector<std::uint32_t> sums(blocks, 0);
    for (std::size_t block = 0; block < blocks; ++block) {
        const std::size_t begin = block * block_size;
        const std::size_t count = input.size() - begin < block_size
                                ? input.size() - begin : block_size;
        for (std::size_t offset = 0; offset < count; ++offset) {
            sums[block] += input[begin + offset];
        }
    }
    return sums;
}

}  // namespace cuda_reference
}  // namespace simtlab
