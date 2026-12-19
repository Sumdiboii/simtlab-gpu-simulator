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

The Phase 6.3.7 run recorded these single-run observations:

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

## Phase 6.4.2.2: shared-input numerical outputs

The shared-input run was built and executed in Google Colab on an NVIDIA Tesla
T4 (compute capability 7.5, 40 multiprocessors), with CUDA compiler 13.0.88,
CUDA runtime and driver 13.0, and GNU 13.3.0 as the host compiler. Reproduce the
build and the human-readable timing report with:

```sh
cmake -S cuda -B cuda/build -DSIMTLAB_ENABLE_CUDA=ON
cmake --build cuda/build --target cuda_reference_benchmark
./cuda/build/cuda_reference_benchmark
```

Both vector-add cases used `a[i] = 17*i + 1` and `b[i] = 31*i + 3` as
`uint32_t`; equivalently, the result is `48*i + 4` using unsigned 32-bit
arithmetic. At lengths 37 and 1,003 with block size 256, both GPU outputs
passed exact element-by-element CPU-reference validation. The complete GPU
arrays can be emitted as JSON Lines by running:

```sh
./cuda/build/cuda_reference_benchmark --json
```

Reduction used `values[i] = 19*i + 5` as `uint32_t`, block size 128, and
produced one GPU sum per block. Both outputs passed CPU-reference correctness
checks. The exact per-block sums and wrapping `uint32_t` aggregates were:

| Input length | GPU block sums | Wrapping aggregate |
| ---: | --- | ---: |
| 37 | `[12839]` | 12839 |
| 1,003 | `[155072, 466368, 777664, 1088960, 1400256, 1711552, 2022848, 1929852]` | 9552572 |

The same run observed these CUDA-event kernel times:

| Workload | Input length | Block size | Observed kernel time (ms) |
| --- | ---: | ---: | ---: |
| Vector add | 37 | 256 | 0.092160 |
| Reduction | 37 | 128 | 0.151552 |
| Vector add | 1,003 | 256 | 0.013696 |
| Reduction | 1,003 | 128 | 0.014368 |

These are individual observations, not statistically stable benchmarks. CUDA
event timing covers kernel execution only and excludes allocation and
host/device memory copies.

## Phase 6.4.2.3: vector-add numerical comparison

On the Google Colab Tesla T4 described above (CUDA compiler 13.0.88, runtime
and driver 13.0, GNU 13.3.0, CMake 3.31.10), the complete CUDA vector-add output
arrays for lengths 37 and 1,003, using block size 256, matched both the
independent CPU reference and production SimtLab results exactly at every
element. The shared `uint32_t` inputs are `a[i] = 17*i + 1` and
`b[i] = 31*i + 3`; the resulting values follow `48*i + 4` with unsigned
32-bit arithmetic. The full output arrays are preserved in the JSONL output,
not duplicated here.

The same remote run used reduction lengths 37 and 1,003 with block size 128.
Reduction produces one sum per block; the recorded results were:

| Input length | GPU block sums | Wrapping aggregate |
| ---: | --- | ---: |
| 37 | `[12839]` | 12839 |
| 1,003 | `[155072, 466368, 777664, 1088960, 1400256, 1711552, 2022848, 1929852]` | 9552572 |

The human-readable run reported these individual CUDA-event observations:

| Workload | Input length | Observed kernel time (ms) |
| --- | ---: | ---: |
| `vector_add` | 37 | 0.092160 |
| `reduction` | 37 | 0.151552 |
| `vector_add` | 1,003 | 0.013696 |
| `reduction` | 1,003 | 0.014368 |

These are individual observations, not stable benchmark conclusions. CUDA-event
timing measures kernel execution only and excludes allocation and host/device
memory copies.

Reproduce the remote build and capture both workloads' actual GPU arrays as
JSON Lines on the CUDA machine:

```sh
cmake -S cuda -B cuda/build -DSIMTLAB_ENABLE_CUDA=ON
cmake --build cuda/build --target cuda_reference_benchmark
./cuda/build/cuda_reference_benchmark
./cuda/build/cuda_reference_benchmark --json > cuda-results.jsonl
```

After transferring `cuda-results.jsonl` to the repository root, compare its
vector records locally against the CPU reference and production SimtLab CLI:

```sh
cd rust
cargo run -- --compare-cuda-vector-jsonl ../cuda-results.jsonl
```

The comparison checks both complete vector arrays, their shared input lengths
and block size, and runs the same deterministic inputs through SimtLab. The
reduction records in the file were used for the Phase 6.4.2.4 comparison below.

## Phase 6.4.2.4: reduction numerical comparison

The Phase 6.4.2.4 CUDA run was performed in Google Colab on an NVIDIA Tesla T4.
The recorded environment was:

| Property | Value |
| --- | --- |
| GPU | NVIDIA Tesla T4 |
| GPU memory | 15,360 MiB |
| NVIDIA-SMI | 580.82.07 |
| Driver | 580.82.07 |
| CUDA version reported by NVIDIA-SMI | 13.0 |
| NVCC | CUDA compilation tools 13.0, V13.0.88 |
| CMake | 3.31.10 |
| GNU C++ | 13.3.0 |
| CMake option | `SIMTLAB_ENABLE_CUDA=ON` |
| Build configuration | Release |

The workload used vector-add lengths 37 and 1,003 with block size 256, and
reduction lengths 37 and 1,003 with block size 128. Reduction inputs were
`values[i] = 19 * i + 5`; all reduction arithmetic uses wrapping `uint32_t`.

The fresh `cuda-results-phase-6.4.2.4-colab.jsonl` was generated by running
`cuda_reference_benchmark --json` in Colab and contains four records. Both
vector-add arrays passed exact formula validation. Both reduction block-sum
arrays and their aggregates passed exact validation:

| Input length | GPU block sums | Wrapping aggregate |
| ---: | --- | ---: |
| 37 | [12839] | 12839 |
| 1,003 | [155072, 466368, 777664, 1088960, 1400256, 1711552, 2022848, 1929852] | 9552572 |

The JSONL was downloaded to the repository root and compared locally against
the independent Rust CPU reference and production SimtLab CLI:

```sh
cd rust
cargo run -- --compare-cuda-reduction-jsonl ../cuda-results-phase-6.4.2.4-colab.jsonl
```

It reported:

```text
validated 2 CUDA reduction cases against CPU and SimtLab
```

Reproduce the CUDA build and JSONL generation on the remote NVIDIA machine with:

```sh
cmake -S cuda -B cuda/build -DSIMTLAB_ENABLE_CUDA=ON -DCMAKE_BUILD_TYPE=Release
cmake --build cuda/build --target cuda_reference_benchmark
./cuda/build/cuda_reference_benchmark --json > cuda-results-phase-6.4.2.4-colab.jsonl
```

The local Rust test suite reported 30 passed and 0 failed. The targeted
signal-termination test also passed when rerun. A non-fatal `dead_code` warning
remains for `SimulatorOutput::exited_normally` and
`SimulatorOutput::is_success`. These results record correctness verification
only; no new performance measurements were made in this phase.

## Phase 6.4.2.5: numerical comparison findings

The shared cases use lengths 37 and 1,003. Vector addition uses block size 256,
with `a[i] = 17*i + 1` and `b[i] = 31*i + 3`; the expected output is
`48*i + 4`, using unsigned 32-bit wrapping arithmetic. The complete output
arrays matched exactly, element by element, across the independent Rust CPU
reference, production SimtLab, and the CUDA kernel for both lengths.

Reduction uses block size 128 and `values[i] = 19*i + 5`, with per-block sums
and their aggregate calculated using wrapping `uint32_t` addition. The CPU
reference, SimtLab, and CUDA results matched exactly:

| Input length | Per-block sums | Wrapping aggregate |
| ---: | --- | ---: |
| 37 | `[12839]` | 12839 |
| 1,003 | `[155072, 466368, 777664, 1088960, 1400256, 1711552, 2022848, 1929852]` | 9552572 |

Vector validation compares the full result arrays at each index. Reduction
validation compares each implementation's per-block array, including the
partial final block, and then compares the wrapping aggregate. This establishes
numerical agreement only for these tested inputs and configurations; it does
not establish universal equivalence.

Matching numerical outputs do not imply matching execution behavior or
performance. SimtLab's simulator statistics and estimated cycles, host-side CPU
reference time, and CUDA hardware behavior describe different systems.
Correctness conclusions here make no claims about instruction counts, memory
transactions, scheduling, execution time, or other hardware behavior. The
Phase 6.4.1 methodology and the T4 build, JSONL, Rust test, and local comparison
commands and results above provide the reproducibility record for these cases.
