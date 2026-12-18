# SimtLab CUDA references

This standalone project will hold CUDA reference workloads used to validate
SimtLab. It is separate from the CPU-executed simulator and does not change its
build or runtime requirements. The vector-add and per-block reduction kernels
have been added, but both still need a host-side driver and remote CUDA
validation. Reduction writes one sum per block for that block's contiguous
input range, including a partial final range.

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

The enabled configuration checks for a CUDA compiler and fails with guidance
if none is available. It builds the CUDA stub, kernels, and standalone
benchmark driver. The driver reports device and runtime/driver versions, input
sizes and types, launch grids and blocks, CUDA-event kernel time in
milliseconds, and CPU-reference correctness. Its deterministic inputs and
single-launch measurements are reference validation measurements, not
predictions of SimtLab simulator performance. Timings vary by hardware and run;
remote compilation and execution on NVIDIA hardware are required.
