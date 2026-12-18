#pragma once

#include <cstdint>
#include <vector>

namespace simtlab {
namespace cuda_reference {

std::vector<std::uint32_t> vector_add_reference(
    const std::vector<std::uint32_t>& a,
    const std::vector<std::uint32_t>& b);

}  // namespace cuda_reference
}  // namespace simtlab
