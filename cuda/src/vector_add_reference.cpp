#include "vector_add_reference.hpp"

#include <stdexcept>

namespace simtlab {
namespace cuda_reference {

std::vector<std::uint32_t> vector_add_reference(
    const std::vector<std::uint32_t>& a,
    const std::vector<std::uint32_t>& b)
{
    if (a.size() != b.size()) {
        throw std::invalid_argument("vector addition inputs must have equal lengths");
    }

    std::vector<std::uint32_t> result(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        result[i] = a[i] + b[i];
    }
    return result;
}

}  // namespace cuda_reference
}  // namespace simtlab
