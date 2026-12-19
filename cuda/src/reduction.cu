#include <cstdint>

// SimtLab's reduction contract allows up to 1024 threads per block.
__global__ void reduction_kernel(const std::uint32_t* input,
                                std::uint32_t* block_sums,
                                std::uint32_t length)
{
    __shared__ std::uint32_t partials[1024];

    const std::uint32_t thread = threadIdx.x;
    const std::uint64_t index = static_cast<std::uint64_t>(blockIdx.x) * blockDim.x
                              + thread;
    partials[thread] = index < length ? input[index] : 0;
    __syncthreads();

    std::uint32_t active = blockDim.x;
    while (active > 1) {
        const std::uint32_t half = (active + 1) / 2;
        if (thread < half && thread + half < active) {
            partials[thread] += partials[thread + half];
        }
        __syncthreads();
        active = half;
    }

    if (thread == 0) {
        block_sums[blockIdx.x] = partials[0];
    }
}
