#include "reduction_reference.hpp"
#include "vector_add_reference.hpp"

#include <cuda_runtime.h>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

__global__ void vector_add_kernel(const std::uint32_t*, const std::uint32_t*,
                                  std::uint32_t*, std::uint32_t);
__global__ void reduction_kernel(const std::uint32_t*, std::uint32_t*, std::uint32_t);

namespace {
void check(cudaError_t status, const char* action)
{
    if (status != cudaSuccess)
        throw std::runtime_error(std::string(action) + ": " + cudaGetErrorString(status));
}

template<class T> class DeviceBuffer {
public:
    explicit DeviceBuffer(std::size_t count)
    {
        check(cudaMalloc(reinterpret_cast<void**>(&data), count * sizeof(T)), "cudaMalloc");
    }
    ~DeviceBuffer() noexcept { if (data) (void)cudaFree(data); }
    T* get() const { return data; }
    void release()
    {
        if (data) { T* ptr = data; data = nullptr; check(cudaFree(ptr), "cudaFree"); }
    }
private:
    T* data = nullptr;
};

struct Events {
    Events()
    {
        check(cudaEventCreate(&begin), "create start event");
        const cudaError_t status = cudaEventCreate(&end);
        if (status != cudaSuccess) {
            (void)cudaEventDestroy(begin);
            begin = nullptr;
            check(status, "create stop event");
        }
    }
    ~Events() noexcept
    {
        if (begin) (void)cudaEventDestroy(begin);
        if (end) (void)cudaEventDestroy(end);
    }
    cudaEvent_t begin{}, end{};
};

template<class Launch> float time_kernel(Launch launch)
{
    Events events;
    check(cudaEventRecord(events.begin), "record start event");
    launch();
    check(cudaGetLastError(), "launch kernel");
    check(cudaEventRecord(events.end), "record stop event");
    check(cudaEventSynchronize(events.end), "synchronize kernel");
    float milliseconds = 0;
    check(cudaEventElapsedTime(&milliseconds, events.begin, events.end), "read kernel time");
    return milliseconds;
}

void print_values(const std::vector<std::uint32_t>& values)
{
    std::cout << '[';
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0) std::cout << ',';
        std::cout << values[i];
    }
    std::cout << ']';
}

void run_vector(std::uint32_t n, bool json_output)
{
    constexpr std::uint32_t block = 256;
    std::vector<std::uint32_t> a(n), b(n), result(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        a[i] = i * 17u + 1u;
        b[i] = i * 31u + 3u;
    }
    const auto expected = simtlab::cuda_reference::vector_add_reference(a, b);
    DeviceBuffer<std::uint32_t> da(n), db(n), dc(n);
    check(cudaMemcpy(da.get(), a.data(), n * sizeof(a[0]), cudaMemcpyHostToDevice),
          "copy vector a");
    check(cudaMemcpy(db.get(), b.data(), n * sizeof(b[0]), cudaMemcpyHostToDevice),
          "copy vector b");
    const std::uint32_t grid = (n + block - 1) / block;
    const float ms = time_kernel([&] {
        vector_add_kernel<<<grid, block>>>(da.get(), db.get(), dc.get(), n);
    });
    check(cudaMemcpy(result.data(), dc.get(), n * sizeof(result[0]), cudaMemcpyDeviceToHost),
          "copy vector result");
    if (result != expected) throw std::runtime_error("vector_add CPU-reference check failed");
    da.release(); db.release(); dc.release();
    if (json_output) {
        std::cout << "{\"workload\":\"vector_add\",\"input_length\":" << n
                  << ",\"block_size\":" << block << ",\"values\":";
        print_values(result);
        std::cout << "}\n";
    } else {
        std::cout << "vector_add: type=uint32_t input=" << n << " grid=" << grid << " block=" << block
                  << " kernel_time=" << ms << " ms correctness=passed\n";
    }
}

void run_reduction(std::uint32_t n, bool json_output)
{
    constexpr std::uint32_t block = 128;
    std::vector<std::uint32_t> input(n);
    for (std::uint32_t i = 0; i < n; ++i) input[i] = i * 19u + 5u;
    const auto expected = simtlab::cuda_reference::reduction_reference(input, block);
    std::vector<std::uint32_t> result(expected.size());
    DeviceBuffer<std::uint32_t> di(n), dout(result.size());
    check(cudaMemcpy(di.get(), input.data(), n * sizeof(input[0]), cudaMemcpyHostToDevice),
          "copy reduction input");
    const std::uint32_t grid = static_cast<std::uint32_t>(expected.size());
    const float ms = time_kernel([&] {
        reduction_kernel<<<grid, block>>>(di.get(), dout.get(), n);
    });
    check(cudaMemcpy(result.data(), dout.get(), result.size() * sizeof(result[0]), cudaMemcpyDeviceToHost),
          "copy block sums");
    if (result != expected) throw std::runtime_error("reduction CPU-reference check failed");
    di.release(); dout.release();
    if (json_output) {
        std::uint32_t aggregate = 0;
        for (const auto sum : result) aggregate += sum;
        std::cout << "{\"workload\":\"reduction\",\"input_length\":" << n
                  << ",\"block_size\":" << block << ",\"block_sums\":";
        print_values(result);
        std::cout << ",\"aggregate\":" << aggregate << "}\n";
    } else {
        std::cout << "reduction: type=uint32_t input=" << n << " outputs=per-block grid=" << grid
                  << " block=" << block << " kernel_time=" << ms << " ms correctness=passed\n";
    }
}
}  // namespace

int main(int argc, char** argv)
{
    const bool json_output = argc == 2 && std::string(argv[1]) == "--json";
    if (argc > 2 || (argc == 2 && !json_output)) {
        std::cerr << "usage: cuda_reference_benchmark [--json]\n";
        return 2;
    }
    try {
        int device = 0, runtime = 0, driver = 0;
        cudaDeviceProp properties{};
        check(cudaGetDevice(&device), "get device");
        check(cudaGetDeviceProperties(&properties, device), "get device properties");
        check(cudaRuntimeGetVersion(&runtime), "get runtime version");
        check(cudaDriverGetVersion(&driver), "get driver version");
        if (!json_output)
            std::cout << "device=" << properties.name << " compute=" << properties.major << '.' << properties.minor
                      << " multiprocessors=" << properties.multiProcessorCount
                      << " max_threads_per_block=" << properties.maxThreadsPerBlock
                      << " global_memory_bytes=" << properties.totalGlobalMem
                      << " runtime_version=" << runtime / 1000 << '.' << runtime % 1000 / 10
                      << " driver_version=" << driver / 1000 << '.' << driver % 1000 / 10 << '\n'
                      << "timing=CUDA-event kernel execution only; excludes allocation and copies\n";
        for (const std::uint32_t n : {37u, 1003u}) {
            run_vector(n, json_output);
            run_reduction(n, json_output);
        }
    } catch (const std::exception& error) {
        std::cerr << "CUDA benchmark failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
