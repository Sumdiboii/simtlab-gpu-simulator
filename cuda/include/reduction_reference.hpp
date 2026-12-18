#pragma once

#include <cstdint>
#include <vector>

namespace simtlab {
namespace cuda_reference {

std::vector<std::uint32_t> reduction_reference(
    const std::vector<std::uint32_t>& input,
    std::uint32_t block_size);

}  // namespace cuda_reference
}  // namespace simtlab
