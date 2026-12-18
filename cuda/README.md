# SimtLab CUDA references

This standalone project will hold CUDA reference workloads used to validate
SimtLab. It is separate from the CPU-executed simulator and does not change its
build or runtime requirements. A vector-add kernel has been added, but it still
needs a host-side driver and remote CUDA validation. No reduction kernel is
included yet.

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
```

The enabled configuration checks for a CUDA compiler and fails with guidance
if none is available. It also compiles a tiny CUDA translation unit to verify
the toolchain; that file contains no workload kernel. The C++14 and CUDA C++14
standards provide a conservative baseline for the upcoming references. The
project will add vector addition first, followed by reduction, along with
their CPU references and correctness tests in the corresponding roadmap phases.
