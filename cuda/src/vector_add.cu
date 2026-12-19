#include <cstdint>

__global__ void vector_add_kernel(const std::uint32_t* a,
                                  const std::uint32_t* b,
                                  std::uint32_t* c,
                                  std::uint32_t length)
{
    const std::uint64_t index = static_cast<std::uint64_t>(blockIdx.x) * blockDim.x
                              + threadIdx.x;
    if (index < length) c[index] = a[index] + b[index];
}
