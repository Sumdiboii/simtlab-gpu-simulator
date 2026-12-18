# SimtLab CUDA references

This standalone project will hold CUDA reference workloads used to validate
SimtLab. It is separate from the CPU-executed simulator and does not change its
build or runtime requirements. It contains vector-add and per-block reduction
kernels with a standalone host driver. Reduction writes one sum per block for
that block's contiguous input range, including a partial final range. Remote
CUDA validation results are recorded below.

Remote CUDA development requires CMake 3.20 or newer, a CUDA Toolkit with a
compatible CUDA compiler, and NVIDIA GPU hardware with a working driver for
execution. The main SimtLab project does not require a local CUDA installation
or NVIDIA hardware.

On a development machine without CUDA, configure and build the C++ stub with
CUDA disabled (the default):

```sh
cmake -S cuda -B cuda/build -DSIMTLAB_ENABLE_CUDA=OFF
cmake --build cuda/build
./cuda/build/cuda_reference_stub
```

On a remote NVIDIA machine, enable CUDA language support:

```sh
cmake -S cuda -B cuda/build -DSIMTLAB_ENABLE_CUDA=ON
cmake --build cuda/build
./cuda/build/cuda_reference_benchmark
```

To emit the GPU results as JSON Lines while retaining the human-readable output
as the default, pass `--json`:

```sh
./cuda/build/cuda_reference_benchmark --json
```

It writes four JSON objects, one per line, with `workload`, `input_length`, and
`block_size`. Vector records contain the copied GPU output in `values`; reduction
records contain the copied per-block sums in `block_sums` and their wrapping
`uint32_t` sum in `aggregate`. Inputs use `a[i] = 17*i + 1`, `b[i] = 31*i + 3`,
and `values[i] = 19*i + 5` at lengths 37 and 1,003. The arrays are emitted only
after the existing CPU-reference correctness checks pass.

The enabled configuration checks for a CUDA compiler and fails with guidance
if none is available. It builds the CUDA stub, kernels, and standalone
benchmark driver. The driver reports device and runtime/driver versions, input
sizes and types, launch grids and blocks, CUDA-event kernel time in
milliseconds, and CPU-reference correctness. Its deterministic inputs and
single-launch measurements are reference validation measurements, not
predictions of SimtLab simulator performance. Timings vary by hardware and run.

## Remote CUDA validation: Google Colab Tesla T4

The CUDA-enabled project was configured, built, and run in Google Colab on an
NVIDIA Tesla T4. The local CUDA-disabled workflow above remains separate and
does not require CUDA or NVIDIA hardware.

| Property | Reported value |
| --- | --- |
| GPU | NVIDIA Tesla T4 |
| Compute capability | 7.5 |
| Multiprocessors | 40 |
| Maximum threads per block | 1,024 |
| Global memory | 15,637,086,208 bytes |
| CUDA compiler | NVIDIA 13.0.88 |
| CUDA runtime | 13.0 |
| CUDA driver | 13.0 |
| Host compiler | GNU 13.3.0 |
| CMake | 3.31.10 |
| Environment | Google Colab |

The benchmark used `uint32_t` inputs. Vector addition was checked against its
CPU reference; reduction was checked against its CPU reference and returns one
output per block. CUDA-event timings cover kernel execution only; device
allocation and host/device copies are excluded.

| Kernel | Input length | Grid | Block | Kernel time (ms) | Correctness |
| --- | ---: | ---: | ---: | ---: | --- |
| Vector add | 37 | 1 | 256 | 0.192512 | Passed |
| Reduction | 37 | 1 | 128 | 0.092448 | Passed |
| Vector add | 1,003 | 4 | 256 | 0.012288 | Passed |
| Reduction | 1,003 | 8 | 128 | 0.014080 | Passed |

CUDA-enabled CMake configuration completed, and `cuda_reference_benchmark`
compiled and linked. Both kernels executed on the Tesla T4, and all four
benchmark correctness checks passed. Both CPU-reference CTest executables also
built successfully; CTest reported **2/2 passed, 0 failed**.

These are single-run measurements for small inputs, intended to demonstrate
functional CUDA execution and correctness rather than statistically rigorous
performance benchmarking. First-use and runtime overhead can affect small
workloads. Results are hardware-specific and do not predict SimtLab simulator
timing.
