<div align="center">

# SimtLab

### A compact GPU architecture and SIMT execution simulator

Explore warp-level execution, memory behavior, synchronization, resource constraints,
and workload statistics in a deterministic C++ simulator.

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![CMake](https://img.shields.io/badge/CMake-3.20%2B-064F8C?logo=cmake&logoColor=white)](https://cmake.org/)
[![Rust](https://img.shields.io/badge/Rust-validation%20harness-000000?logo=rust&logoColor=white)](https://www.rust-lang.org/)
[![CUDA references](https://img.shields.io/badge/CUDA-optional%20references-76B900?logo=nvidia&logoColor=white)](https://developer.nvidia.com/cuda-toolkit)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

</div>

SimtLab is a CPU-executed educational GPU architecture simulator. It runs a small
SIMT instruction set over explicit lanes and warps, with byte-addressed global
memory, block-local shared memory, block barriers, deterministic grid execution,
and simplified execution statistics. Independent Rust references and separate
CUDA kernels validate selected numerical workloads.

SimtLab is not a CUDA runtime, a CUDA C++ compiler, or a cycle-accurate NVIDIA GPU
emulator. Its counters describe a defined simulator model; they are not GPU
hardware counters or elapsed GPU time.

## Contents

1. [Project overview](#1-project-overview)
2. [Key capabilities](#2-key-capabilities)
3. [Architecture and execution path](#3-architecture-and-execution-path)
4. [SIMT programming and execution model](#4-simt-programming-and-execution-model)
5. [Memory architecture and synchronization](#5-memory-architecture-and-synchronization)
6. [SM resources, occupancy, and scheduling](#6-sm-resources-occupancy-and-scheduling)
7. [Workloads and computational kernels](#7-workloads-and-computational-kernels)
8. [Statistics and performance model](#8-statistics-and-performance-model)
9. [Rust and CUDA validation](#9-rust-and-cuda-validation)
10. [Quick start](#10-quick-start)
11. [Project modules](#11-project-modules)
12. [Implementation history](#12-implementation-history)
13. [Correctness and testing](#13-correctness-and-testing)
14. [Experimental results](#14-experimental-results)
15. [Reproducibility](#15-reproducibility)
16. [Technology stack](#16-technology-stack)
17. [Design decisions and trade-offs](#17-design-decisions-and-trade-offs)
18. [Current scope and limitations](#18-current-scope-and-limitations)
19. [Future directions](#19-future-directions)

## 1. Project Overview

GPU performance depends on more than arithmetic throughput. Warp execution,
predication, divergence, memory access patterns, shared-memory communication,
synchronization, and resource limits all affect how a GPU-style program behaves.
These are relevant systems concerns in compute-intensive workloads, including
AI infrastructure, where kernels move and combine large amounts of data.

SimtLab makes a small subset of those concerns inspectable. It interprets a
compact instruction representation on the CPU, with explicit 32-lane warp state
and block/grid structure. Workloads are expressed through that interpreter and
can report model-defined instruction, lane, global-memory, shared-memory,
branch, and cycle counters.

The project has three separate roles:

| Component | Role |
| --- | --- |
| C++ SimtLab | Execute the simulator's supported ISA and representative workloads; emit results and simulator statistics. |
| Rust harness | Independently calculate expected values, invoke the production CLI, parse its JSON response, and compare selected saved CUDA outputs. |
| CUDA reference project | Build independent vector-add and reduction kernels for optional remote NVIDIA execution and numerical validation. |

The CPU-hosted execution is useful for studying explicit lane state,
block-scoped memory and barriers, and how a stated accounting model aggregates
work. It provides deterministic behavior and testable semantics without
requiring an NVIDIA GPU for the main simulator. It does not reproduce the
parallel execution, timing, caches, scheduling, or transaction machinery of a
particular GPU.

### What SimtLab is—and is not

| SimtLab provides | SimtLab does not provide |
| --- | --- |
| A deterministic CPU interpreter for a limited SIMT ISA. | Arbitrary CUDA C++ execution or CUDA runtime compatibility. |
| Explicit 32-lane warp, active-mask, predicate, and lane state. | PTX/SASS compatibility or a complete NVIDIA ISA. |
| Functional global/shared memory, barriers, and representative workloads. | A real parallel GPU execution engine or inter-block synchronization. |
| Simplified statistics, cycle weights, and standalone resource estimates. | Cycle-accurate GPU emulation or measured GPU performance counters. |
| Separate CPU and CUDA numerical references for selected workloads. | A CUDA backend for SimtLab or a CUDA implementation of every workload. |

The authoritative scope and semantic details are in [docs/SPEC.md](docs/SPEC.md).

## 2. Key Capabilities

### SIMT execution

- 32 lanes per warp, each with 32 32-bit general-purpose registers and four
  predicate registers.
- Active masks, per-lane predicates, inactive partial-warp slots, and lane
  retirement through `EXIT`.
- Integer and binary32 floating-point arithmetic, comparisons, bitwise
  operations, shifts, global/shared loads and stores, branches, barriers, and
  special-register reads.
- Uniform branch/jump behavior and a limited, tested divergent `BRA` path with
  reconvergence. Unsupported divergent combinations are rejected.

### Memory and synchronization

- Bounded byte-addressable global allocations and block-owned shared memory.
- Lane-specific effective addresses and validated warp memory operations.
- Block-local `BAR.SYNC` coordination, with explicit rejection of unsupported
  partial-lane retirement at a later barrier.
- Simplified 128-byte global segment and 32-bank shared-memory accounting.

### Execution structure and analytical components

- Three-dimensional launch geometry and deterministic multi-warp and
  multi-block functional execution.
- A standalone single-SM resource-limit model and whole-block occupancy
  calculation.
- A standalone caller-driven round-robin warp scheduler with ready/stalled
  state.
- Caller-owned execution statistics and fixed illustrative opcode latency
  weights.

The occupancy and scheduler components are not connected to grid execution. They
are small analytical/state-machine components with their own tests, not a
hardware-integrated resource scheduler.

### Workloads and validation

- Vector addition and element-wise multiplication.
- Warp/block unsigned reduction and shared-memory tiled matrix multiplication.
- A functional simplified `MMA.M16N16K16` instruction over 32-bit register
  fragments; it is not Tensor Core emulation.
- A Rust harness with independent references and production-CLI validation.
- A standalone optional CUDA project containing vector-add and per-block
  reduction references.

## 3. Architecture and Execution Path

The C++ core separates request handling, ISA parsing, execution state, memory,
synchronization, workloads, and statistics. Workloads build a small supported
program, initialize its register state, then run it through the same grid,
block, warp, and memory interfaces used by the interpreter.

```mermaid
flowchart TD
    JSON[One JSON request on stdin] --> CLI[src/main.cpp and cli_json.cpp]
    CLI --> VALID[Validate workload, dimensions, and launch]
    VALID --> WORKLOAD[Production workload function]
    WORKLOAD --> PARSE[Parse workload instruction program]
    PARSE --> GRID[GridExecutionState]
    GRID --> BLOCK[BlockExecutionState]
    BLOCK --> WARP[ExecutionState and Warp state]
    WARP --> MEM[GlobalMemory and block SharedMemory]
    WARP --> SYNC[BlockSynchronization]
    GRID --> STATS[Caller-owned PerformanceStats]
    MEM --> RESULT[Workload result]
    SYNC --> RESULT
    STATS --> JSONOUT[One JSON response on stdout]
    RESULT --> JSONOUT
```

```mermaid
flowchart TB
    GRID[Grid: 3D launch dimensions]
    GRID --> B0[Block 0]
    GRID --> B1[Block 1]
    B0 --> W0[Warp 0: lanes 0–31]
    B0 --> W1[Warp 1: lanes 32–63]
    W1 --> LANESET[Lane state, predicates, active mask]
    B0 --- SHM[Block-local shared memory]
    B0 --- BAR[Block-local barrier coordinator]
    B0 --> GM[Caller-owned global memory]
    B1 --> GM
```

The grid owns its block states. A block owns its warp states, shared-memory
instance, and synchronization coordinator; all blocks borrow the same
caller-owned global-memory object and statistics accumulator. Blocks run to
completion in ascending linearized block ID, and each block advances runnable
warps deterministically in warp order. This is a deterministic host execution
policy, not a GPU scheduler.

| Stage / component | Responsibility | Implementation |
| --- | --- | --- |
| CLI and JSON contract | Read one request, validate fields and launch geometry, dispatch a workload, serialize one response. | [src/main.cpp](src/main.cpp), [src/cli_json.cpp](src/cli_json.cpp), [include/simtlab/cli_json.hpp](include/simtlab/cli_json.hpp) |
| Lexer, parser, and ISA model | Convert supported assembly-like text into instruction, operand, label, and source-location data. | [src/lexer.cpp](src/lexer.cpp), [src/parser.cpp](src/parser.cpp), [include/simtlab/isa/](include/simtlab/isa/) |
| Warp execution | Hold per-lane registers and predicates, active masks, PC, and control-flow state; execute one warp instruction. | [include/simtlab/isa/warp.hpp](include/simtlab/isa/warp.hpp), [include/simtlab/isa/execution_state.hpp](include/simtlab/isa/execution_state.hpp), [src/execution_state.cpp](src/execution_state.cpp) |
| Launch and grid | Map 3D geometry to blocks, threads, warps, lanes, and special-register values; execute blocks deterministically. | [include/simtlab/isa/launch_geometry.hpp](include/simtlab/isa/launch_geometry.hpp), [src/grid_execution.cpp](src/grid_execution.cpp) |
| Block and synchronization | Own block-local shared memory and barrier state; advance unblocked warps in a deterministic sequence. | [include/simtlab/isa/block_execution.hpp](include/simtlab/isa/block_execution.hpp), [src/block_execution.cpp](src/block_execution.cpp), [src/block_synchronization.cpp](src/block_synchronization.cpp) |
| Global memory | Own bounded allocations and checked byte-level access. | [include/simtlab/memory/global_memory.hpp](include/simtlab/memory/global_memory.hpp), [src/global_memory.cpp](src/global_memory.cpp) |
| Shared memory | Provide zero-initialized byte storage with block lifetime. | [include/simtlab/memory/shared_memory.hpp](include/simtlab/memory/shared_memory.hpp), [src/shared_memory.cpp](src/shared_memory.cpp) |
| Workloads | Construct and execute the representative functional programs. | [src/vector_workloads.cpp](src/vector_workloads.cpp), [src/reduction_workloads.cpp](src/reduction_workloads.cpp), [src/matrix_workloads.cpp](src/matrix_workloads.cpp) |
| Statistics | Accumulate caller-owned issue, lane, memory, branch, and fixed-cycle counters. | [include/simtlab/performance_stats.hpp](include/simtlab/performance_stats.hpp), [src/execution_state.cpp](src/execution_state.cpp) |
| Resource/occupancy and scheduling components | Calculate standalone resource residency estimates and select from caller-supplied readiness. | [include/simtlab/isa/sm_occupancy.hpp](include/simtlab/isa/sm_occupancy.hpp), [include/simtlab/isa/basic_warp_scheduler.hpp](include/simtlab/isa/basic_warp_scheduler.hpp), [include/simtlab/isa/warp_readiness_tracker.hpp](include/simtlab/isa/warp_readiness_tracker.hpp) |

### Functional execution versus analytical models

The interpreter, memory operations, barrier coordinator, workload results, and
JSON protocol implement functional behavior. `PerformanceStats` and the fixed
latency table count model events. `SmOccupancy` calculates a resource-capacity
estimate from supplied limits. The scheduler selects from readiness supplied by
its caller; it does not observe the interpreter. None of these analytical
components is backed by an NVIDIA device query or profiler in the simulator.

## 4. SIMT Programming and Execution Model

### Warp and lane state

`WARP_SIZE` is 32. Each warp has a common program counter and 32 lane slots. Each
lane stores 32 untagged `uint32_t` general-purpose registers (`r0`–`r31`) and
four predicate registers (`p0`–`p3`). The active mask identifies live lanes;
an instruction predicate further selects participating lanes. Predicated-off
lanes have no instruction effect. A partial final warp has inactive slots that
remain part of the simulator's 32-lane opportunity denominator for statistics.

### Supported instruction families

The runtime supports:

- Wrapping 32-bit integer `ADD`, `SUB`, and low-32-bit `MUL`.
- IEEE-754 binary32 `FADD`, `FMUL`, and `FMA`.
- `AND`, `OR`, `SHL`, and `SHR`; shift counts use their low five bits.
- Signed integer-order comparisons and binary32 predicate comparisons,
  including unordered floating-point `FNE` behavior.
- Lane-predicated `LDG`, `STG`, `LDS`, and `STS`.
- `BRA`, `JMP`, `BAR.SYNC`, `EXIT`, and special-register reads through `SREG`.
- Functional `MMA.M16N16K16` on 32-bit register fragments under its full-warp,
  unpredicated register-span contract.

The parser accepts one instruction per line, case-insensitive mnemonics and
register names, comma-separated operands, labels ending with `:`, `#` comments,
and blank lines. Parsing an opcode does not imply that the runtime supports all
possible control-flow forms for it. There is no public CLI for submitting
arbitrary assembly; the CLI accepts the defined workload JSON requests.

Example syntax taken from the production vector workload:

```text
SREG r0, CTAID.X
SREG r1, NTID.X
MUL r0, r0, r1
SREG r2, TID.X
ADD r0, r0, r2
SETP.LT p0, r0, r13
@p0 LDG r5, [r4], 4
@p0 STG [r9], r8, 4
EXIT
```

For vector addition, the workload computes a global element index from block
and thread coordinates, predicates accesses against the input length, and
executes the same instruction program across each launched warp.

### Branches, exits, and reconvergence

Uniform `BRA` and `JMP` update the shared program counter. Outside a divergent
region, mixed-predicate `JMP` is rejected. A mixed-predicate `BRA` records
disjoint taken and deferred lane masks, runs the taken path first, and reunites
surviving lanes at its declared reconvergence point. This is intentionally a
limited reconvergence scheme: nested divergence and unsafe branch/barrier/exit
combinations are rejected.

`EXIT` retires participating lanes. A warp that has retired any lane cannot
later arrive at an unpredicated `BAR.SYNC`. This retirement-history rule avoids
accepting a barrier reached only by the lanes still active in a partially
retired warp.

### Grid and execution order

`LaunchGeometry` validates positive dimensions and checked products, and maps
linear IDs in x-fastest order. Threads are grouped into 32-lane warps; unused
slots in the final warp start inactive. Grid blocks have independent warp,
shared-memory, and barrier state. The current host executes blocks serially in
ascending linearized ID; within a block it advances non-terminated,
non-barrier-blocked warps in ascending warp ID. There is no inter-block barrier
or host multithreading.

```mermaid
sequenceDiagram
    participant CLI
    participant Workload
    participant Grid
    participant Block
    participant Warp
    CLI->>Workload: validated dimensions and launch
    Workload->>Grid: program, geometry, memory, statistics
    loop blocks in ascending ID
        Grid->>Block: run block to completion
        loop runnable warps in warp-ID order
            Block->>Warp: execute next instruction
            Warp->>Warp: update lane state and model counters
            Warp-->>Block: terminate, continue, or wait at barrier
        end
    end
    Grid-->>Workload: execution completed or error
    Workload-->>CLI: values/block sums and statistics
```

## 5. Memory Architecture and Synchronization

### Global memory

`GlobalMemory` is a zero-initialized, byte-addressable allocator constrained to
a 32-bit address space. Allocations have non-overlapping 16-byte-aligned bases;
zero-sized allocations are invalid. Scalar widths are 1, 2, or 4 bytes, values
are little-endian, loads zero-extend, and stores write the low requested bytes.
Effective addresses use each lane's own registers and are checked without
32-bit wraparound. The complete access interval must fit within a live
allocation.

For a warp `LDG` or `STG`, all participating lane addresses and ranges are
validated before memory effects are applied. A failing instruction has no
partial memory effects. Effects are applied in increasing lane ID; for
overlapping stores, the highest participating lane supplies the final value of
each overlapping byte. Inactive and predicated-off lanes do not need valid
addresses and do not access memory.

### Shared memory and barriers

Each `BlockExecutionState` owns a zero-initialized shared-memory byte array and
a block-local barrier coordinator. Shared storage is isolated between blocks.
`BAR.SYNC` synchronizes the required live warps at the same barrier ID and
dynamic encounter. Waiting warps are skipped until all required warps arrive;
impossible participation is reported as an unreleasable barrier/deadlock.
Barrier coordination is a deterministic host-side mechanism, not parallel host
threads. There is no inter-block synchronization.

### Modeled memory statistics

The simulator reports address-derived model counters, not actual NVIDIA memory
transactions:

- Global memory groups participating lane intervals into fixed 128-byte
  segment IDs per issued warp instruction. Requested bytes count lane widths,
  including overlaps; distinct bytes are unioned within each instruction.
- The “ideal” segment count is `ceil(distinct requested bytes / 128)` per
  instruction. The resulting coalescing percentage is a byte-volume proxy; it
  does not preserve address distribution and is not a hardware transaction
  estimate.
- Shared accounting uses 32 logical banks and 4-byte bank words. The bank is
  `(address / 4) % 32`; a repeated same-word request is counted as a broadcast,
  while multiple distinct words mapping to one bank contribute conflicts.
  Statistics classify a scalar request by its starting address; unaligned
  accesses are not split for this accounting.

Cache lines, sectors, cache hits, DRAM traffic, interconnect behavior, and
hardware transaction rules are not modeled.

## 6. SM Resources, Occupancy, and Scheduling

The resource components model one simplified SM using caller-provided limits.
Default capacities are 8 resident blocks, 16 resident warps, 512 resident
threads, 32,768 32-bit register words, and 16,384 shared-memory bytes. These are
illustrative simulator values, not specifications for the Tesla T4 or any other
GPU.

For a block with `T` threads, `R` 32-bit registers per thread, and `S` shared
bytes:

```text
warps_required = ceil(T / 32)
register_demand = R * T
resident_blocks = min(
    max_resident_blocks,
    floor(max_resident_warps / warps_required),
    floor(max_resident_threads / T),
    floor(register_capacity / register_demand),  # if register_demand > 0
    floor(shared_memory_capacity / S)              # if S > 0
)
active_warps = resident_blocks * warps_required
occupancy_percent = active_warps / max_resident_warps * 100
```

The implementation checks register-demand overflow and admits only complete,
identical blocks. It does not model allocation granularity, reserve resources,
track actual residency, or feed occupancy into grid execution. This is an
analytical capacity estimate, not measured or hardware-predicted occupancy.

`BasicWarpScheduler` is a separate deterministic round-robin selector over a
caller-supplied ready array or `WarpReadinessTracker`. Readiness begins as
`Ready` and changes only when the caller marks it. The scheduler does not
automatically discover dependency or memory stalls and is not used by
`GridExecutionState`.

## 7. Workloads and Computational Kernels

All production CLI workloads use `uint32_t` values and checked launch geometry.
Integer results wrap modulo (2^{32}). The C++ workload functions are in
[include/simtlab/workloads/](include/simtlab/workloads/).

| Workload | Result | Execution structure | Constraints and purpose |
| --- | --- | --- | --- |
| `vector_add` | `C[i] = A[i] + B[i]` | 1D grid/block; lane index maps to one element; guarded global loads/store. | Inputs must be non-empty and equal length; grid is exactly `ceil(length / block.x)`. Exercises lane predicates, tails, global access counters. |
| `vector_mul` | `C[i] = A[i] * B[i]` | Same mapping and launch rules as vector addition. | Exercises integer arithmetic and global-memory behavior. |
| `reduction` | One sum per block, in block order. | Each thread loads at most one value; warp partials are staged in shared memory and reduced through block-level barriers. | Non-empty input, 1D geometry, exact grid, and at most 32 warps per block (`block.x <= 1024`). It does not return a grid-wide sum. |
| `matrix_mul` | Row-major `C = A × B`. | Fixed 8×8×1 blocks, shared 8×8 tiles, two warps per block, barriers around tile use, guarded edge loads/stores. | Positive rows/columns/inner dimensions; grid is `ceil(columns/8) × ceil(rows/8) × 1`; wrapping `uint32_t` multiply-accumulate. |
| `MMA.M16N16K16` instruction | `D = D + A × B` fragment operation. | Warp-wide operation over eight consecutive registers per lane. | Full active warp and no predication; functional 32-bit semantics only, not Tensor Core behavior. Not exposed as a separate CLI workload. |

The vector and matrix programs are intentionally focused examples, not a
general-purpose kernel framework. Reduction has a bounded single-level block
contract; there are no atomics, warp-shuffle variants, or general multi-stage
global reduction.

The current execution code implements the simplified MMA instruction described
above. [docs/SPEC.md](docs/SPEC.md) still contains an older Phase 3/6 status
sentence saying MMA execution is unsupported; that sentence conflicts with the
Phase 5.4 contract and the current implementation.

### Example workload request shapes

Vector addition:

```json
{
  "workload": "vector_add",
  "launch": {
    "grid": {"x": 1, "y": 1, "z": 1},
    "block": {"x": 32, "y": 1, "z": 1}
  },
  "dimensions": {"length": 2},
  "inputs": {"a": [1, 2], "b": [3, 4]}
}
```

Reduction changes `dimensions.length` and supplies `inputs.values`; its result
contains `result.blockSums`. Matrix multiplication supplies `rows`, `columns`,
`inner`, and flattened row-major `a` and `b` arrays. The parser rejects missing,
unknown, or mismatched data and invalid launch geometry. The exact request
contract is specified in [docs/SPEC.md](docs/SPEC.md).

## 8. Statistics and Performance Modeling

The CLI serializes all 26 integer counters and four percentages in its
`statistics` object. These are collected by a caller-owned
[`PerformanceStats`](include/simtlab/performance_stats.hpp) instance and
aggregated across the serially executed warps and blocks of that workload.
Counters are simulator events; percentages are derived proxies. They are not
measurements from an NVIDIA GPU.

### Execution counters

An instruction is counted once when a dynamic warp instruction reaches the
execution/issue point after operand and predicate validation. An exception
after that point does not roll the counters back. A predicated instruction may
be issued with fewer than 32 participating lanes, including zero. Every issue
adds 32 lane opportunities, including slots not populated in a partial warp.

| Metric | Meaning and derivation | Interpretation |
| --- | --- | --- |
| `instructionsExecuted` | Dynamic warp instructions reaching issue. | Counted once per warp instruction, not once per lane. |
| `laneExecutions` | Sum of participating lanes at each issue. | Active lanes whose instruction predicate is true. |
| `availableLaneOpportunities` | 32 per issued warp instruction. | Includes predicated-off lanes and inactive slots in a partial warp. |
| `warpActiveLaneUtilizationPercent` | `laneExecutions / availableLaneOpportunities × 100`; zero if denominator is zero. | Simulator-wide aggregate, not hardware utilization. |
| `arithmeticInstructions`, `comparisonInstructions`, `memoryInstructions`, `controlFlowInstructions`, `synchronizationInstructions`, `specialRegisterInstructions` | Partition `instructionsExecuted` by opcode category. | Dynamic warp-instruction counts. |
| `conditionalBranchInstructions` | Explicitly predicated `BRA` and `JMP` instructions. | Unpredicated branches are excluded from this subset. |
| `uniformTakenBranches`, `uniformNotTakenBranches`, `divergentBranches` | Outcomes for supported conditional branches. | For counted branches, taken + not-taken + divergent equals conditional-branch count; mixed `JMP` is rejected. |
| `branchDivergenceRatePercent` | `divergentBranches / conditionalBranchInstructions × 100`; zero if none. | Explicit predicate branch outcome ratio under this model. |

### Global-memory counters

| Metric | Meaning and derivation | Interpretation |
| --- | --- | --- |
| `globalLoadInstructions`, `globalStoreInstructions` | Participating warp-level `LDG` and `STG` instructions. | Counted per issued warp instruction. |
| `globalMemoryBytesRequested` | Sum of lane access widths per instruction. | Overlapping/duplicate lane requests count repeatedly. |
| `globalMemoryDistinctRequestedBytes` | Union of requested byte addresses within each instruction, accumulated over instructions. | Duplicate bytes count once within that instruction. |
| `globalMemorySegmentTransactions` | Distinct fixed 128-byte segment IDs touched per warp instruction, including segments crossed by an access. | A simulator segment estimate, not actual memory transactions. |
| `globalMemoryIdealSegmentTransactions` | Adds `ceil(distinct bytes / 128)` per instruction. | Byte-volume lower-bound proxy that ignores address distribution. |
| `globalMemoryCoalescingEfficiencyPercent` | `ideal segments / modeled segment transactions × 100`; zero if denominator is zero. | Simplified proxy; it does not model sectors, caches, DRAM, or a GPU's transaction rules. |

### Shared-memory counters

The shared model uses 32 logical banks and four-byte bank words. It groups each
scalar lane request by starting address; unaligned requests are not split for
statistics. Same bank-word requests count once as a broadcast. A bank conflicts
when it receives requests for multiple distinct words.

| Metric | Meaning and derivation | Interpretation |
| --- | --- | --- |
| `sharedLoadInstructions`, `sharedStoreInstructions` | Participating `LDS` and `STS` warp instructions. | Instruction counts, not bytes or transactions. |
| `sharedMemoryBankAccesses` | Distinct bank IDs reached per instruction. | Logical-bank count. |
| `sharedMemoryBankRequests` | Distinct bank-word requests per instruction after same-word broadcast deduplication. | Model request count. |
| `sharedMemoryBankConflicts` | Banks receiving multiple distinct bank-word requests. | Count of modeled conflicting banks. |
| `sharedMemoryBankConflictRequests` | Extra distinct-word requests beyond the first request in each conflicting bank. | Modeled excess requests. |
| `sharedMemoryBankConflictRatePercent` | `conflict requests / bank requests × 100`; zero if no requests. | Simulator accounting ratio, not measured shared-memory latency. |

### Simulated cycles, occupancy, and scheduler state

`simulatedCycles` adds one fixed latency weight per issued warp instruction:

| Opcode group | Weight |
| --- | ---: |
| Integer/float multiply and FMA | 2 |
| `MMA.M16N16K16` mapping | 4 |
| Other supported arithmetic, comparisons, memory, control-flow, synchronization, and special-register instructions | 1 |

The MMA weight is a counter-table mapping; it does not mean MMA is hardware
emulated. The cycle total is not GPU clock cycles, CPU wall time, or CUDA kernel
latency. Memory instructions receive no additional cost based on addresses,
segment count, bank conflicts, or measured latency. A blocked warp adds no
cycles while waiting on a barrier.

Resource demand, resident blocks/warps, and occupancy percentage are calculated
by standalone `SmBlockResourceUsage` and `SmOccupancy` types. They are not fields
in CLI JSON. Likewise, the standalone scheduler and readiness tracker do not
produce scheduler statistics or control grid execution. These analytical
values should not be described as workload-observed or hardware-measured
occupancy/activity.

## 9. Rust Validation Harness and CUDA Reference Validation

### Rust: independent references and production CLI checks

The Cargo package is [`rust/Cargo.toml`](rust/Cargo.toml), with focused modules:

| File | Responsibility |
| --- | --- |
| [rust/src/main.rs](rust/src/main.rs) | Default validation run and two saved-CUDA JSONL comparison modes. |
| [rust/src/reference.rs](rust/src/reference.rs) | Independent wrapping vector add/multiply, block reduction, and row-major matrix references. |
| [rust/src/simulator.rs](rust/src/simulator.rs) | Resolves the production executable and runs it as a subprocess with piped JSON input. |
| [rust/src/response.rs](rust/src/response.rs) | Strictly parses response status, workload, result variant, counters, and percentages. |
| [rust/src/vector_validation.rs](rust/src/vector_validation.rs) | Vector add/multiply workload checks and CUDA vector JSONL comparison. |
| [rust/src/reduction_validation.rs](rust/src/reduction_validation.rs) | Reduction workload checks and CUDA per-block JSONL comparison. |
| [rust/src/matrix_validation.rs](rust/src/matrix_validation.rs) | Matrix workload checks against the independent CPU reference. |

The default `cargo run` invokes the built `simtlab` executable and validates 10
vector cases (five sizes for each vector operation), four reduction cases, and
four matrix cases. The comparison modes validate two shared CUDA cases per
workload: `--compare-cuda-vector-jsonl` checks complete vector-add arrays, and
`--compare-cuda-reduction-jsonl` checks per-block sums and a wrapping aggregate.
They also execute the same deterministic shared inputs through production
SimtLab. Failure diagnostics identify workload, dimensions, and mismatch
location. Statistics are parsed and validated structurally, but these numerical
validators do not compare simulator statistics against hardware.

The harness defaults to the manifest-relative `../build/simtlab`; set
`SIMTLAB_EXECUTABLE` to override it. Run from `rust/` after building the C++
executable. Rust provides validation tooling, not a replacement for the C++
simulator.

### CUDA: separate reference program

The standalone [cuda/](cuda/) project contains:

- [`vector_add_kernel`](cuda/src/vector_add.cu), which maps a one-dimensional
  global index to adjacent input/output elements and guards the final partial
  block.
- [`reduction_kernel`](cuda/src/reduction.cu), which loads at most one value
  per thread, contributes zero for out-of-range threads, reduces in
  block-local shared memory with `__syncthreads()`, and writes one sum per block.
- Independent CPU references and CPU-only tests in
  [cuda/src/](cuda/src/) and [cuda/tests/](cuda/tests/).
- [`cuda_reference_benchmark`](cuda/src/benchmark.cu), a small host driver that
  checks GPU outputs against those CPU references and can emit four JSONL
  records.

The CUDA project does not modify the simulator and is not its backend. Existing
remote Google Colab/Tesla T4 records cover vector addition and reduction only.
Their numerical results were compared against independent CPU references and
production SimtLab for the shared inputs. No CUDA implementation or CUDA
numerical comparison exists for matrix multiplication, vector multiplication,
or simplified MMA.

```mermaid
flowchart LR
    INPUT[Deterministic shared inputs]
    INPUT --> RUSTCPU[Rust CPU reference]
    INPUT --> SIM[Production SimtLab CLI]
    INPUT --> CU[CUDA reference kernel on remote GPU]
    CU --> JSONL[Saved CUDA JSONL outputs]
    RUSTCPU --> CROSS[Rust comparison command]
    SIM --> CROSS
    JSONL --> CROSS
    RUSTCPU --> GPUCHECK[CUDA driver's C++ CPU reference check]
    CU --> GPUCHECK
```

The Rust cross-comparison evidence is numerical. The JSONL stores workload,
input length, block size, and output values/block sums; it does not store device
or timing metadata. The separate human-readable benchmark output and
[`cuda/README.md`](cuda/README.md) contain the recorded T4 environment and
kernel-only timing observations.

## 10. Quick Start

Clone the repository:

```sh
git clone https://github.com/Sumdiboii/simtlab-gpu-simulator.git
cd simtlab-gpu-simulator
```

### Requirements

| Requirement | Needed for |
| --- | --- |
| C++20 compiler and CMake 3.20+ | Main simulator and C++ tests. |
| RapidJSON headers | Main simulator JSON request/response parser. |
| Rust toolchain with Cargo | Rust references and validation harness. |
| CUDA Toolkit/compiler and NVIDIA driver/GPU | Optional CUDA-enabled reference build and execution only. |

The main SimtLab build and CUDA-disabled stub do not require a local CUDA
installation or NVIDIA hardware. The root CMake project uses C++20 and fails
configuration if it cannot find `rapidjson/document.h`.

### Build and test the simulator

From the repository root:

```sh
cmake -S . -B build
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

The root build creates `build/simtlab` and registers the standalone C++ test
executables with CTest. To list them:

```sh
ctest --test-dir build -N
```

### Run a workload through the JSON CLI

The simulator reads one UTF-8 JSON request from standard input and emits one
newline-terminated JSON response. It has no workload flags; choose the workload
inside the request.

```sh
printf '%s\n' '{"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":32,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}}' \
  | ./build/simtlab
```

This request returns `[4, 6]`. The observed success response has the following
shape; all 26 counters and four derived percentages are included in the actual
`statistics` object:

```json
{"ok":true,"workload":"vector_add","result":{"values":[4,6]},"statistics":{"instructionsExecuted":15,"laneExecutions":360,"availableLaneOpportunities":480,"simulatedCycles":17,"arithmeticInstructions":7,"comparisonInstructions":1,"memoryInstructions":3,"controlFlowInstructions":1,"synchronizationInstructions":0,"specialRegisterInstructions":3,"globalLoadInstructions":2,"globalStoreInstructions":1,"globalMemoryBytesRequested":24,"globalMemorySegmentTransactions":3,"globalMemoryDistinctRequestedBytes":24,"globalMemoryIdealSegmentTransactions":3,"sharedLoadInstructions":0,"sharedStoreInstructions":0,"sharedMemoryBankAccesses":0,"sharedMemoryBankRequests":0,"sharedMemoryBankConflicts":0,"sharedMemoryBankConflictRequests":0,"conditionalBranchInstructions":0,"uniformTakenBranches":0,"uniformNotTakenBranches":0,"divergentBranches":0,"warpActiveLaneUtilizationPercent":75.0,"globalMemoryCoalescingEfficiencyPercent":100.0,"sharedMemoryBankConflictRatePercent":0.0,"branchDivergenceRatePercent":0.0}}
```

The output illustrates this exact request and simulator model, not a benchmark
or device measurement. Invalid input returns an error JSON object and a
nonzero status (`2` for invalid request); execution failures return
`execution_error` and status `3`.

### Run the Rust harness

Build the C++ executable first. From `rust/`:

```sh
cargo fmt --check
cargo check
cargo build
cargo test
cargo run
```

The no-argument run uses `../build/simtlab` relative to the Cargo manifest and
reports the vector, reduction, matrix, and total validated case counts. An
explicit executable path can be supplied through `SIMTLAB_EXECUTABLE`.

To compare the saved remote CUDA outputs locally:

```sh
cargo run -- --compare-cuda-vector-jsonl ../cuda-results.jsonl
cargo run -- --compare-cuda-reduction-jsonl ../cuda-results-phase-6.4.2.4-colab.jsonl
```

These commands compare numerical records to CPU references and production
SimtLab. They do not profile CUDA performance.

### Build the optional CUDA reference project

Without CUDA, the standalone project defaults to the CPU stub and CPU tests:

```sh
cmake -S cuda -B cuda/build -DSIMTLAB_ENABLE_CUDA=OFF
cmake --build cuda/build
ctest --test-dir cuda/build --output-on-failure
./cuda/build/cuda_reference_stub
```

On a remote NVIDIA machine with a compatible CUDA Toolkit and driver:

```sh
cmake -S cuda -B cuda/build -DSIMTLAB_ENABLE_CUDA=ON -DCMAKE_BUILD_TYPE=Release
cmake --build cuda/build --target cuda_reference_benchmark
./cuda/build/cuda_reference_benchmark
./cuda/build/cuda_reference_benchmark --json > cuda-results-phase-6.4.2.4-colab.jsonl
```

CUDA-enabled configuration requires a CUDA compiler. The project targets CUDA
language standard 14. The `--json` mode emits four JSON objects on stdout; the
human-readable default reports device properties, launch configuration,
CUDA-event kernel time, and CPU-reference correctness.

The remote build and execution procedure and recorded environment are detailed
in [cuda/README.md](cuda/README.md). Do not interpret the kernel-only event
time as an end-to-end application time.

## 11. Project Modules and Internal Design

| Module | Responsibility | Important files |
| --- | --- | --- |
| `include/simtlab/isa/` | Opcode, token, operand, instruction, parser, lane/warp state, launch geometry, execution, synchronization, and standalone scheduling/resource types. | [include/simtlab/isa/](include/simtlab/isa/) |
| `src/` | Interpreter, parser, memory, CLI, grid/block execution, and production workloads. | [src/](src/) |
| `include/simtlab/memory/` | Public global and shared memory interfaces. | [include/simtlab/memory/](include/simtlab/memory/) |
| `include/simtlab/workloads/` | Production workload function declarations. | [include/simtlab/workloads/](include/simtlab/workloads/) |
| `tests/` | Dependency-free C++ test executables registered with CTest. | [tests/CMakeLists.txt](tests/CMakeLists.txt), [tests/](tests/) |
| `rust/src/` | Independent CPU references, subprocess/response APIs, and vector/reduction/matrix validation. | [rust/src/](rust/src/) |
| `cuda/src/` | Optional CUDA kernel references, stub, and host benchmark driver. | [cuda/src/](cuda/src/) |
| `cuda/include/`, `cuda/tests/` | Independent CPU reference APIs and standalone CPU-only tests. | [cuda/include/](cuda/include/), [cuda/tests/](cuda/tests/) |
| `docs/` | Full semantic contract, phase history, comparison methodology, and limitations. | [docs/SPEC.md](docs/SPEC.md) |
| Repository-root JSONL files | Saved CUDA/SimtLab comparison arrays and launch metadata. | [cuda-results.jsonl](cuda-results.jsonl), [cuda-results-phase-6.4.2.4-colab.jsonl](cuda-results-phase-6.4.2.4-colab.jsonl), [simtlab-colab-results.jsonl](simtlab-colab-results.jsonl) |

There are no project-owned benchmark scripts in the current tree; the CUDA
driver is invoked directly. CMake build directories and `rust/target/` are
ignored by [`.gitignore`](.gitignore). The JSONL files are tracked evidence and
should not be treated as disposable build output.

## 12. Development Roadmap and Implementation History

The table summarizes implemented scope from the current source and
[docs/SPEC.md](docs/SPEC.md). “Partial” or “in progress” reflects documented
boundaries and validation that remains unavailable; it is not a claim that
every planned capability exists.

| Phase | Scope | Status |
| --- | --- | --- |
| 1 | Lexer/parser, instruction model, single-warp interpreter, lane predication and core arithmetic. | Implemented and tested. |
| 2.1–2.4 | Global memory, shared memory, synchronization, and memory-aware execution. | Implemented and tested. |
| 2.5 | Uniform control flow and limited mixed-predicate `BRA` reconvergence. | Partial by design; nested and unsafe divergent forms are rejected. |
| 2.6 | Launch geometry, deterministic block/grid execution. | Implemented; grid blocks execute serially, without integrated scheduling or inter-block barriers. |
| 3 | Execution/memory counters, divergence accounting, fixed instruction weights. | Implemented subphases; statistics remain simulator-derived, and SPEC labels the overall phase in progress. |
| 4 | SM resource limits, block demand, occupancy estimate, readiness tracking, round-robin scheduler. | Standalone components implemented; not integrated with grid execution. |
| 5 | Vector, reduction, tiled matrix, simplified MMA, and CPU-reference workload tests. | Subphases 5.1–5.5 implemented. The SPEC heading says in progress while its body says Phase 5 is complete through 5.5. |
| 6 | Rust harness, CUDA vector/reduction references, numerical and performance/memory interpretation documentation. | Implemented in scope; current fresh Rust format/build/test rerun is blocked by unavailable Cargo in this environment. No CUDA matrix counterpart. |
| 7 | Documentation and release preparation. | Planned; not started by this README task. |

The history records the ISA/memory/execution foundations, performance and
resource models, workloads, then Rust/CUDA reference validation and comparison
work. The commit log is the detailed change record; phase-level behavior and
remaining boundaries are maintained in the SPEC.

## 13. Correctness and Testing

### C++ tests

The root [tests/CMakeLists.txt](tests/CMakeLists.txt) registers standalone test
executables with CTest; it does not use GoogleTest. Tests cover lexer/parser
behavior, instruction semantics, predicates, memory bounds/effects, barriers,
divergence, launch geometry, block/grid ordering, statistics, resource models,
and workloads. The current registered suite contains 31 CTest cases.

On 2026-12-19 in this repository environment, `cmake --build build -j2` passed
and `ctest --test-dir build --output-on-failure` passed **31/31**. This is a
local CPU C++ validation result, not a Rust or CUDA test result.

### Rust tests

The current Rust source contains 30 `#[test]` functions, including focused CPU
reference tests, strict JSON response parsing, deterministic case/count checks,
fixture JSONL validation, and subprocess-based tests that use the production
simulator executable. The latest recorded Rust suite result in
[cuda/README.md](cuda/README.md) is **30 passed, 0 failed**. Cargo was not
available in the environment used to prepare this README, so that historical
result was not rerun here.

### CUDA reference validation

The CUDA README records remote Tesla T4 execution: both kernels returned
correct values for the recorded cases, CPU-reference CTest reported 2/2
passed, and later JSONL outputs were compared locally through the Rust
harness. The current machine has no `nvcc` or NVIDIA device utility, so this
README task did not perform a fresh CUDA build or hardware run.

These validation categories are kept separate. A CTest pass does not imply a
Rust pass; CPU fixture tests do not imply GPU execution; and numerical equality
for selected inputs is not universal correctness proof.

## 14. Performance Engineering and Experimental Results

SimtLab is intended to make model behavior inspectable, not to rank CPU, the
simulator, and CUDA by speed. The evidence below uses distinct categories and
timing boundaries.

### Simulator-derived statistics

The fields and formulas are listed in [§8](#8-statistics-and-performance-model).
The example request in [§10](#10-quick-start) produced 15 issued warp
instructions, 17 model cycles, 75% aggregate lane utilization, and three
modeled 128-byte global segments for its two-element vector operation. This is
a simulator observation for that exact launch and program, not a throughput
benchmark or a measurement of physical GPU transactions. Occupancy values are
standalone analytical estimates and are not emitted in this CLI statistics
object.

### Recorded CUDA timing observations

The separate CUDA benchmark was run remotely on a Google Colab Tesla T4. The
two recorded sets are single-launch CUDA-event observations for lengths 37 and
1,003. They measure kernel execution only, excluding allocation, initialization,
host/device copies, correctness checks, and output. No repeated-trial
aggregation is recorded.

| Recorded set | Workload | Length | Block | Kernel time (ms) |
| --- | --- | ---: | ---: | ---: |
| Phase 6.3.7 | Vector add | 37 | 256 | 0.192512 |
| Phase 6.3.7 | Reduction | 37 | 128 | 0.092448 |
| Phase 6.3.7 | Vector add | 1,003 | 256 | 0.012288 |
| Phase 6.3.7 | Reduction | 1,003 | 128 | 0.014080 |
| Phase 6.4.2.2 | Vector add | 37 | 256 | 0.092160 |
| Phase 6.4.2.2 | Reduction | 37 | 128 | 0.151552 |
| Phase 6.4.2.2 | Vector add | 1,003 | 256 | 0.013696 |
| Phase 6.4.2.2 | Reduction | 1,003 | 128 | 0.014368 |

The values vary between these individual runs, especially for these small
inputs. They demonstrate recorded remote kernel runs, not stable performance
trends, speedups, or an end-to-end CPU/GPU comparison. No CPU-reference or
SimtLab host elapsed time is recorded. `simulatedCycles` must not be compared
with milliseconds.

### Correctness results are separate

For vector addition, lengths 37 and 1,003 used `a[i] = 17*i + 1` and
`b[i] = 31*i + 3`, with `uint32_t` wrapping. Complete output arrays matched
across the Rust reference, production SimtLab, and CUDA for those tested cases.
For reduction, `values[i] = 19*i + 5`, block size 128, and per-block wrapping
sums/aggregates matched across the three implementations. Exact reduction
results and comparison details are in [cuda/README.md](cuda/README.md) and
[docs/SPEC.md](docs/SPEC.md). No CUDA matrix workload or matrix timing exists.

## 15. Reproducibility and Experimental Methodology

### Local C++ simulator

Build and test commands are in [§10](#10-quick-start). Workload inputs and
launch geometry are supplied in the JSON request; the simulator serializes one
response, including numerical values and model statistics. The same workload
request is deterministic under the current CPU execution model.

### Rust validation

Build the simulator first, then run Cargo commands from `rust/`. The default
executable location is resolved relative to `CARGO_MANIFEST_DIR`; the
`SIMTLAB_EXECUTABLE` override is available when using another build location.
Shared-input JSONL comparison commands and recorded outputs appear in
[cuda/README.md](cuda/README.md).

### Remote CUDA references

On a CUDA-capable NVIDIA machine, build the standalone project with
`SIMTLAB_ENABLE_CUDA=ON` and run `cuda_reference_benchmark`. It uses deterministic
inputs and fixed block sizes for the two documented lengths. `--json` writes
four JSON Lines records after checking the GPU outputs against the C++ CPU
references. Transfer those records to the repository root before running the
Rust comparison commands.

The checked-in JSONL artifacts contain workload names, input lengths, block
sizes, and output arrays or block sums/aggregate. They do not contain GPU
timings, device identifiers, or full environment metadata. The T4 environment
and human-readable timings are recorded separately in [cuda/README.md](cuda/README.md).
Those historical results are not a guarantee that another run will produce
identical timing values.

## 16. Technology Stack

| Technology | Role | Required for |
| --- | --- | --- |
| C++20 | Simulator, interpreter, memory, workloads, CLI, statistics. | Main project. |
| CMake 3.20+ | Root build and separate optional CUDA reference project. | Main project; CUDA subproject. |
| CTest | Registers and runs standalone C++ test executables. | Main project tests and CUDA CPU-reference tests. |
| RapidJSON | Header-only JSON request/response processing in C++. | Main simulator build. |
| Rust 2021 / Cargo | Independent references, subprocess harness, strict response and JSONL comparison. | Validation tooling. |
| `serde_json` | Rust JSON request/response and JSONL handling. | Rust harness. |
| CUDA C++14 | Optional standalone reference kernels and host benchmark driver. | CUDA-enabled remote build only. |
| NVIDIA CUDA runtime / driver | Execute optional CUDA references and collect CUDA-event kernel observations. | Remote GPU validation only. |
| Linux/POSIX | Documented development and subprocess-validation environment. | Current project workflow. |

The main CMake target uses `-Wall -Wextra -Wpedantic` on non-MSVC compilers.
The CUDA project is configured separately and defaults to CUDA disabled.

## 17. Design Decisions and Trade-offs

| Decision | Benefit | Trade-off |
| --- | --- | --- |
| CPU-hosted deterministic execution | Easy to test, inspect, and reproduce without a GPU. | No true GPU parallelism, timing, or hardware scheduling. |
| Explicit 32-lane warp and per-lane state | Makes masks, predicates, issue participation, and lane-specific addresses observable. | Fixed architectural assumptions and deliberately limited control flow. |
| Functional byte-addressed global and block-local shared memory | Enables bounds, overlap, barriers, and memory-pattern experiments. | No caches, DRAM, interconnect, or hardware transaction model. |
| Fixed instruction latency weights | Makes cycle accounting deterministic and explainable. | Cannot predict actual GPU cycles or elapsed time. |
| Deterministic ascending block/warp order | Stable host-side semantics and regression tests. | Does not model GPU scheduling or concurrent block execution. |
| Standalone occupancy/scheduler components | Keeps their assumptions small and independently testable. | They do not influence workload execution or expose observed residency. |
| Rust references separated from C++ simulator | Independent value calculations and process/JSON contract validation. | Harness tests depend on a built simulator executable. |
| CUDA references kept in a separate project | Allows remote hardware correctness checks without making CUDA a local dependency. | Only vector addition and reduction have CUDA counterparts. |

## 18. Current Scope and Limitations

- The simulator executes on the CPU, single-threaded and deterministically; it
  does not execute workloads on a GPU.
- The ISA is compact and limited. SimtLab does not accept arbitrary CUDA C++,
  PTX, or SASS programs, and its JSON CLI exposes only the four production
  workload names.
- Warp width is fixed at 32. Divergence/reconvergence supports a bounded set of
  forms; nested and unsafe barrier/control-flow combinations are rejected.
- Blocks execute serially; there is no inter-block barrier, host multithreading,
  or execution-integrated general scheduler.
- Global-memory segments, shared-memory banks, and conflict/coalescing ratios
  are simulator-defined estimates. They are not hardware transactions or
  latency measurements.
- Instruction cycles are fixed model weights, not clock cycles or elapsed time.
- Resource occupancy is standalone and assumes identical blocks, whole-block
  allocation, and simplified capacities. It is not measured GPU occupancy.
- The CUDA reference project covers vector addition and reduction only. It
  requires CUDA compiler/runtime and NVIDIA hardware only when enabled and run.
- Existing CUDA event times are remote Tesla T4 kernel-only single observations.
  CPU-reference and SimtLab host elapsed times are not recorded, so no valid
  speedup comparison is available.
- Saved JSONL records do not include timing or device metadata. The documented
  T4 environment is separate evidence.
- Fresh Rust format/check/build/test validation was not available in the
  environment used for this README because Cargo and Rust compiler tools were
  absent. The repository records an earlier 30/30 Rust test result.
- No CUDA matrix-multiplication reference exists in the current project.

These boundaries are intentional parts of the educational scope. They define
what can be inspected and tested without presenting the model as commercial
GPU simulation or hardware characterization.

## 19. Future Directions

The current approved implementation and remaining status are tracked in
[docs/SPEC.md](docs/SPEC.md). The next documented project-level milestone is
release preparation after the outstanding validation environment limitation is
resolved. This README does not add new roadmap items.

---

Built with the help of AI pair-programming to move faster on syntax, with all architecture, problem-solving, and final code decisions handled by me.
