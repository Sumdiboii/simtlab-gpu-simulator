# SimtLab — Revised Specification

**Project:** GPU Architecture Simulator

**Core implementation:** C++20

**Platform/tooling target:** Linux, CMake, and GoogleTest. Current tests are standalone C++ executables registered with CTest; GoogleTest is not yet a dependency.

**Planned validation:** a small Rust harness and CUDA reference kernels run on remote NVIDIA hardware

This document is the source of truth for project scope, established execution behavior, implementation status, and remaining work. A phase is complete only when its required behavior is implemented and supported by observable tests.

## 1. Project overview and objectives

SimtLab is a compact educational GPU architecture simulator. Its CPU-executed interpreter models a small SIMT instruction set, 32-lane warps, memory, synchronization, and selected aspects of scheduling and performance.

The project aims to demonstrate:

1. SIMT instruction execution and warp behavior.
2. Global and shared memory with block synchronization.
3. Simplified scheduling and occupancy.
4. A small set of representative AI workloads and matrix operations.
5. Independent validation using Rust and selected CUDA reference kernels.

SimtLab is not cycle-accurate NVIDIA hardware emulation. Timing, scheduling, occupancy, and performance statistics are simplified simulator estimates.

## 2. Architecture and established semantics

### 2.1 ISA and single-warp execution

The implementation is C++20. The assembler accepts one instruction per line, case-insensitive mnemonics and register names, comma-separated operands, labels ending in `:`, `#` comments, and blank lines. It retains parsed instruction, operand, opcode, source-location, label-resolution, and structural-validation information.

Each warp has 32 lanes, one common program counter, per-lane state, and an active mask. A lane has 32 untagged 32-bit general-purpose registers (`r0`–`r31`) and four predicate registers (`p0`–`p3`). An empty program starts terminated; otherwise all lanes start active. The host executes deterministically and single-threadedly.

Supported Phase 1 execution includes:

- Wrapping 32-bit integer add/subtract; low 32 bits of integer multiplication.
- Binary32 floating-point add, multiply, and fused multiply-add.
- Bitwise AND/OR and shifts whose count uses the low five bits.
- Integer and binary32 predicate comparisons.
- Lane predication and `EXIT`.

Integer comparison ordering uses signed 32-bit interpretation. Floating-point comparisons use IEEE-754 binary32 behavior, including unordered `FNE`. Errors include source location when available; missing source locations for programmatically constructed instructions are reported explicitly.

At instruction issue, **active lanes** are live lanes in the current active mask. **Participating lanes** are active lanes whose instruction predicate is true. False-predicated lanes have no instruction effect, and retired lanes never reactivate.

Parsing a deferred instruction does not imply runtime support for it. Current runtime support and milestones are listed in §3.

### 2.2 Memory

Memory operands are `[base]`, `[base+imm]`, `[base-imm]`, and `[base+rN]`. Bases and register offsets are unsigned 32-bit values; immediate displacements are signed 32-bit values. Each lane computes its address from its own register state. Address arithmetic is checked without 32-bit wraparound, and the complete access range must be valid.

Global memory is byte-addressable, zero-initialized, and allocation-bounded in a 32-bit address space. Allocations have stable, non-overlapping, 16-byte-aligned bases; zero-sized allocations are rejected, and an exclusive end may be \(2^{32}\). Shared memory is a zero-initialized byte array owned by one block. Scalar access widths are 1, 2, or 4 bytes; values are little-endian, loads zero-extend, and stores write the low requested bytes.

For LDG, STG, LDS, and STS, inactive and predicated-off lanes do not access memory and need not have valid addresses. A warp memory instruction validates every participating lane's effective address and complete range before applying effects. A failing instruction has no partial memory effects; failed loads do not partially update destination registers. Lane effects are applied in increasing lane ID. For overlapping stores, the highest participating lane ID supplies the final value of each overlapping byte.

### 2.3 Block synchronization

`BAR.SYNC id` uses barrier IDs 0–15 and synchronizes the required live warps of one block at a dynamic encounter. All lanes in a participating warp must participate; a warp with any retired lanes cannot reach a barrier. A waiting warp remains blocked until all required warps reach the same barrier ID and encounter; then the required warps are released. Barrier state is block-local, and IDs may be reused at later encounters.

Impossible or inconsistent participation is reported as an unreleasable-barrier/deadlock error. Retiring a required warp during an active encounter fails without retiring it. A rejected arrival does not newly mark the participant as waiting. Host-side coordination is deterministic and single-threaded; barriers do not imply host threads or parallel execution.

Execution state retains lane-retirement history. If any lane in a warp has retired through `EXIT`, a later `BAR.SYNC` from that warp is rejected, even when every remaining active lane participates.

### 2.4 Control flow status and boundary

Uniform `BRA` and `JMP` execute with their resolved labels and update the common PC. Outside a divergent region, `JMP` transfers all active lanes when all satisfy its predicate, falls through when none do, and rejects mixed predicate results.

For a mixed-predicate `BRA`, the current implementation records the taken and deferred lane masks, executes the taken mask at the target first, and retains deferred-lane state. The masks are disjoint and together contain the lanes that were active at the branch. Deferred lanes keep the execution state non-terminated.

The interpreter switches to the deferred path when the taken path exits and reunites the surviving lanes at the declared reconvergence point. This is simplified warp divergence and reconvergence: nested divergence and control-flow, barrier, or exit operations that cannot be handled safely with deferred lanes are rejected. It is not a full hardware reconvergence model.

### 2.5 Determinism and limitations

Current execution is CPU-hosted and single-threaded. Launch geometry defines thread-to-warp mapping. Performance counters and fixed-latency simulated-cycle estimates are implemented, but they do not represent elapsed GPU time. Occupancy estimation is a standalone simplified model and is not integrated with execution or scheduling. Grid execution creates independent block states and runs blocks to completion in ascending linearized block-ID order; there is no inter-block synchronization or execution-integrated general scheduler. Deterministic behavior and error handling are tested through the public execution interfaces.

## 3. Implementation status

### Completed and approved

- **Phase 1 — ISA, assembler, and single-warp interpreter:** instruction/register model, 32-lane warp, lexer/parser/program validation, arithmetic, logic, comparisons, predication, termination, and end-to-end execution tests.
- **Phase 2.1 — Global Memory:** byte-addressable allocations, address conventions, bounded loads/stores, and memory tests.
- **Phase 2.2 — Memory-Aware Execution:** all five subphases are complete:
  - **2.2.1:** lane-specific effective addresses.
  - **2.2.2:** loads across active lanes.
  - **2.2.3:** stores across active lanes.
  - **2.2.4:** inactive and predicated-off lane handling.
  - **2.2.5:** warp-level memory tests and failure atomicity.
- **Phase 2.3 — Shared Memory:** block-local `SharedMemory` instances, LDS/STS, and basic cross-warp communication are implemented. Tests verify that independent instances are isolated.
- **Phase 2.4 — Synchronization:** block-level barriers, `BAR.SYNC`, release, and deadlock/error handling.
- **Phase 2.6 — Grid and Block Execution:** launch geometry and indexing, deterministic multi-warp block execution, and deterministic multi-block grid execution are implemented. Blocks own independent shared-memory and synchronization state while borrowing one caller-owned global-memory object.

The Rust validation harness and standalone CUDA reference project are present.
Phase 6.4.2.3 completed the shared-input vector-add comparison: complete CUDA
output arrays at lengths 37 and 1,003 matched the independent CPU reference and
production SimtLab results exactly on a Google Colab NVIDIA Tesla T4.
Phase 6.4.2.4 completed the shared-input reduction comparison: CUDA block sums
and wrapping aggregates at lengths 37 and 1,003 matched the independent Rust
reference and production SimtLab output using block size 128.
Phase 6.4.2.5 consolidated the vector-add and reduction findings, documenting
exact numerical agreement for the tested shared inputs and the limits of
those conclusions.

### Partially complete

- **Phase 2.5 — Control Flow:** basic branches, divergent path switching, and simplified reconvergence are complete and approved. Nested or otherwise unsupported divergent control flow remains outside the model.

The simplified divergence behavior and its unsupported nested-control-flow boundary are described in §2.4.

### Remaining roadmap

#### Phase 2 — Memory and Control Flow

**2.5 Control Flow — current boundary**

- Preserve the established `BRA`/`JMP` behavior and retired-lane invariants.
- Nested divergence and unsupported barrier/control-flow combinations remain rejected.

**2.6 Grid and Block Execution — current boundary**

- Grid blocks execute serially in ascending x-fastest linearized block-ID order.
- There is no inter-block barrier, host multithreading, scheduler, timing, or occupancy model.

#### Phase 3 — Performance Counters and Timing — in progress

- **Phase 3.1 — Performance Statistics Foundation:** a standalone `PerformanceStats` value type is implemented. It remains caller-owned and separate from architectural execution state.

- **Phase 3.2 — Instruction and Lane Execution Counters:** counters measure issued dynamic warp instructions, lane executions, available-lane opportunities, and warp active-lane utilization. An instruction is counted after operand and predicate validation reaches the execution/issue point; a runtime exception after that point does not roll back the count. Predicated-off lanes contribute no lane executions. Each issued warp instruction contributes 32 physical lane opportunities, including unpopulated slots in partial warps. Control-flow, synchronization, special-register, arithmetic, comparison, and memory instruction categories are counted by the existing ISA classification.

**Phase 3.3 — Simplified Instruction Latency and Cycle Accounting:** implemented as fixed illustrative simulator estimates. `ADD`, `FADD`, `SUB`, `AND`, `OR`, `SHL`, `SHR`, all comparisons, memory instructions, control-flow instructions, synchronization, and special-register instructions cost 1 cycle; `MUL`, `FMUL`, and `FMA` cost 2 cycles; `MMA.M16N16K16` maps to 4 cycles. MMA remains unsupported by execution and is not enabled by this phase.

Cycle accounting occurs at the Phase 3.2 issue point after operand and predicate validation. Each issued dynamic warp instruction adds its fixed latency once, including predicated-off instructions and partial warps. Validation failures before issue add no cycles; runtime exceptions after issue do not roll back cycles. Predicated-off lanes contribute no lane executions, and each instruction retains the 32-lane physical opportunity convention. A blocked warp adds no cycles while waiting at a barrier; an issued `BAR.SYNC` contributes once. Internal reconvergence transitions add no cycles. `simulatedCycles` is an aggregate estimated warp-instruction-cycle count across serially executed warps and blocks, not elapsed GPU grid time. These constants are illustrative simulator estimates, not hardware-derived measurements.

**Phase 3.4 — Global Memory Transaction and Coalescing Statistics:** implemented for issued `LDG` and `STG` warp instructions. `globalLoadInstructions` and `globalStoreInstructions` count each issued warp-level global load or store once. `globalMemoryBytesRequested` sums each participating lane's validated access width, so duplicate and overlapping requests contribute separately. `globalMemoryDistinctRequestedBytes` counts the union of requested byte addresses, so duplicate and overlapping bytes count once.

Global memory uses a fixed 128-byte segment model. Each participating lane contributes the half-open interval `[address, address + width)` after `checkedEffectiveAddress()` succeeds. `globalMemorySegmentTransactions` adds the number of distinct 128-byte segment IDs touched by that instruction, including every segment crossed by an unaligned access. `globalMemoryIdealSegmentTransactions` adds `ceil(distinct_requested_bytes / 128)` for each instruction, with zero for no participating lanes. The coalescing-efficiency percentage is `ideal_segment_transactions / actual_segment_transactions * 100`; when actual transactions are zero, it is `0.0%`.

These are simulator-derived statistics, not claims about hardware transactions. Statistics are committed once per issued warp memory instruction after all participating-lane address calculations succeed. Pre-issue validation failures produce no generic or global-memory statistics. An address-calculation failure after issue preserves generic instruction, lane, and cycle statistics but does not partially update global-memory-specific counters. A later global-memory load or batch-store failure retains the already-committed global-memory statistics and preserves the existing memory-operation semantics. Predicated-off and inactive partial-warp lanes contribute no memory requests.

**Phase 3.5 — Shared-Memory Bank-Conflict Statistics:** implemented as simplified simulator accounting for issued `LDS` and `STS` warp instructions. Shared memory is modeled as 32 logical banks with 4-byte bank words; the bank index is `(address / 4) % 32` and the bank-word identity is `address / 4`. These constants are simulator conventions, not hardware specifications or timing guarantees.

Each scalar lane request is classified using only its starting byte address. An unaligned access is not split across bank words for statistics, even when its execution width crosses a 4-byte boundary. Requests are grouped by bank, and identical bank-word identities within a bank are deduplicated as one request. Same-bank-word broadcasts are not conflicts. A bank conflicts only when it receives multiple distinct bank-word identities.

The counters are caller-owned and aggregate across issued instructions, warps, blocks, and grids. `sharedLoadInstructions` and `sharedStoreInstructions` count participating warp-level `LDS` and `STS` instructions. `sharedMemoryBankAccesses` counts distinct bank IDs per instruction. `sharedMemoryBankRequests` counts distinct bank-word requests per instruction. `sharedMemoryBankConflicts` counts banks with multiple distinct bank-word requests. `sharedMemoryBankConflictRequests` sums the extra requests beyond the first in each conflicting bank. The conflict rate is `sharedMemoryBankConflictRequests / sharedMemoryBankRequests * 100`. When bank requests are zero, it is `0.0%`.

Only participating lanes contribute. Predicated-off lanes and inactive lanes in partial warps are excluded. Generic instruction, lane, available-lane, and cycle counters are recorded at the established issue point. Zero-participation shared-memory instructions update only those generic counters and do not require shared-memory binding. LDS statistics are committed only after all effective addresses and shared-memory ranges validate; STS statistics are committed after all effective addresses validate and before the existing atomic `storeBatch()` operation. Address or range failures do not partially update Phase 3.5 counters, while later load or batch-store failures retain already-committed statistics. Shared-memory execution semantics are otherwise unchanged.

This is simplified simulator-derived bank accounting, not real GPU timing or a hardware transaction guarantee.

**Phase 3.6 — Divergence Statistics and Derived Execution-Statistics Reporting:** implemented through four caller-owned `PerformanceStats` counters. `conditionalBranchInstructions` counts successfully executed explicitly predicated `BRA` and `JMP` warp instructions. `uniformTakenBranches` counts cases where all active lanes participate, `uniformNotTakenBranches` counts cases where no active lanes participate, and `divergentBranches` counts supported predicated `BRA` cases where some but not all active lanes participate. The invariant is `conditionalBranchInstructions = uniformTakenBranches + uniformNotTakenBranches + divergentBranches`.

The derived divergence rate is `divergentBranches / conditionalBranchInstructions * 100`; it is `0.0%` when no conditional branch instructions were counted. Only explicit instruction predication is included; unpredicated branches remain represented by generic control-flow statistics. Inactive partial-warp lanes and predicated-off lanes are excluded from outcome classification. Zero-participation conditional branches count as uniformly not-taken. Mixed predicated `JMP` remains unsupported and rejected without updating Phase 3.6 counters. Internal reconvergence and path-switching transitions do not count as new branch instructions.

The derived metrics are exposed through `PerformanceStats` accessors. No separate text, JSON, CLI, or reporting subsystem is introduced.

#### Phase 4 — Simplified SM and Occupancy — complete

**Phase 4.1 — Simplified SM Resource Model:** implemented as a standalone `SmResourceLimits` value type for one simplified SM. It represents maximum resident blocks, maximum resident warps, maximum resident threads, total register capacity as a count of 32-bit register words, and total shared-memory capacity in bytes. All limits must be positive. The default values are `8` blocks, `16` warps, `512` threads, `32768` 32-bit register words, and `16384` bytes of shared memory; these are illustrative simulator configuration values, not hardware specifications.

Phase 4.1 only defines and validates caller-provided resource limits. It does not allocate resources, calculate occupancy, track residency, schedule warps, or integrate with block/grid execution.

**Phase 4.2 — Register and Shared-Memory Resource Accounting:** implemented as a standalone `SmBlockResourceUsage` value type. For a block with `threadsPerBlock` threads, `warpsRequired` is `ceil(threadsPerBlock / 32)`, using the existing 32-lane warp width. `registersPerThread` is a caller-provided count of 32-bit register words, and `registerDemand` is `registersPerThread * threadsPerBlock` 32-bit register words. `sharedMemoryBytes` is the caller-provided shared-memory demand in bytes. Thread count must be positive; zero registers per thread and zero shared-memory demand are valid. Register-demand multiplication is checked for 64-bit overflow.

Phase 4.2 only describes per-block demand. It does not allocate, reserve, release, or track resources; calculate occupancy; apply allocation granularity; or change block/grid execution.

**Phase 4.3 — Simplified SM Occupancy Estimation:** implemented as a standalone `SmOccupancy` calculation over one `SmResourceLimits` value and one `SmBlockResourceUsage` value. It assumes all blocks have identical resource requirements and admits only complete blocks. Resident blocks are the minimum of `maxResidentBlocks`, `floor(maxResidentWarps / warpsRequired)`, `floor(maxResidentThreads / threadsPerBlock)`, `floor(registerCapacity / registerDemand)`, and `floor(sharedMemoryCapacity / sharedMemoryBytes)`. Zero register demand and zero shared-memory demand do not constrain residency. A block that exceeds any applicable capacity cannot reside.

The estimate derives `activeBlocks = residentBlocks`, `activeWarps = residentBlocks * warpsRequired`, and `occupancyPercent = activeWarps / maxResidentWarps * 100`; zero resident blocks reports zero occupancy. The denominator is the configured maximum resident warp count. No register-allocation granularity or shared-memory allocation rounding is modeled, and the type does not reserve, release, or dynamically track resources. This is a simplified simulator estimate, not an exact hardware occupancy prediction.

**Phase 4.4 — Basic Deterministic Warp Scheduler:** implemented as a standalone `BasicWarpScheduler`. It uses round-robin selection over a positive configured resident-warp range. Each selection receives exactly one caller-owned readiness value per resident warp, selects only a ready warp, searches from the position immediately after the previous successful selection, and wraps at the end of the range. The first search starts at warp `0`.

The scheduler owns only its resident-warp count and round-robin cursor; it does not own or update readiness state. If no warp is ready, it returns no selection and leaves the cursor unchanged. Successful selection advances the cursor to the position after the selected warp. The scheduler is standalone and does not integrate with instruction execution, blocks, grids, resource allocation, or latency accounting.

**Phase 4.5 — Ready/Stalled Warp Tracking:** implemented as a standalone `WarpReadinessTracker` with exactly two states, `Ready` and `Stalled`. All resident warps initially start in the `Ready` state. State changes are explicitly caller-driven through `markReady` and `markStalled`; the tracker does not detect stalls automatically or integrate with execution.

The tracker reports ready and stalled warp counts, maintaining `readyWarpCount + stalledWarpCount = residentWarpCount`. It does not model stall reasons, durations, wake-up times, latency hiding, scheduling policies, or execution-driven transitions.

**Phase 4.6 — Simplified Latency Hiding:** implemented through the `BasicWarpScheduler` overload that accepts caller-maintained `WarpReadinessTracker` state. Stalled warps are skipped while ready resident warps remain selectable. If all resident warps are stalled, selection returns no warp and the round-robin cursor is unchanged. Readiness changes made by the caller are reflected by subsequent selections.

This is a simplified demonstration of latency hiding, not a model of actual hardware latency. It does not model stall durations, wake-up times, automatic stall detection, memory or dependency stall reasons, cycle-accurate behavior, or hardware-specific scheduling.

Phase 4 is complete through the six approved subphases, 4.1 through 4.6.

This is an educational scheduling model, not detailed hardware scheduling.

#### Phase 5 — Representative AI Workloads — in progress

**Phase 5.1 — Vector Workloads:** implemented as focused programs executed through the existing grid, block, warp, global-memory, and performance-statistics interfaces. Vector addition computes `C[i] = A[i] + B[i]`, and element-wise multiplication computes `C[i] = A[i] * B[i]` using 32-bit unsigned integer values stored in 4-byte little-endian global-memory elements.

The workloads use `TID.X`, `CTAID.X`, and `NTID.X` to derive a grid-wide element index and predicate all memory operations against the input length. They therefore support multiple blocks, multiple warps, and a partial final warp without out-of-bounds accesses. Inputs and outputs are caller-allocated global-memory buffers, and workload statistics use the existing `PerformanceStats` counters and accessors. These are representative functional workloads, not benchmarks or hardware-performance models.

**Phase 5.2 — Warp and Block Reduction:** implemented as focused 32-bit unsigned-integer sum reductions using existing global memory, shared memory, predication, and unpredicated `BAR.SYNC` instructions. Warp reduction uses an unrolled five-stage tree for one warp. Block reduction first produces one partial sum per warp in private shared-memory regions, then reduces those partial sums through warp 0 while all warps continue to reach every barrier in the same encounter order.

Partial final warps and input positions beyond the requested length contribute zero without issuing out-of-bounds global loads. The workload supports multiple warps and blocks, including non-power-of-two input lengths and a non-power-of-two block size, with one output sum per block. The implementation is a representative functional workload, not a general reduction framework; block reductions are limited to the tested single-level scheme of at most 32 warps per block and use no warp shuffle, atomics, or additional hierarchy.

**Phase 5.3 — Tiled Matrix Multiplication:** implemented as a focused 8×8 tiled workload using 32-bit unsigned integer elements, two 8×8 shared-memory tiles, and existing global-memory, shared-memory, and barrier instructions. Each 8×8 block contains two warps; boundary loads contribute zero and boundary output stores are suppressed while all warps follow the same barrier sequence.

This is functional shared-memory tiling, not hardware-accurate GPU performance modeling or Tensor Core emulation. Arithmetic uses 32-bit unsigned simulator semantics and the workload is fixed rather than a general matrix or kernel framework.

**Phase 5.4 — Simplified MMA Execution:** implemented as a functional `MMA.M16N16K16` operation over 32-bit unsigned register fragments. Each operand uses eight consecutive registers per lane; across 32 lanes, the span represents a row-major 16×16 matrix with `linearElement = laneId * 8 + registerOffset`. The operation computes `D = D + A × B` with arithmetic wrapping modulo 2^32.

MMA execution is unpredicated and requires all 32 warp lanes to be active. Invalid, overlapping, or partial register fragments are rejected before issue. The operation is a simplified functional contract and is not hardware Tensor Core emulation or a hardware-accurate NVIDIA MMA model.

**Phase 5.5 — Workload Correctness and Performance Comparison:** implemented through the existing standalone workload and execution tests. Vector addition and multiplication, warp and block reductions, tiled shared-memory matrix multiplication, and simplified MMA each compare simulator results with independently computed CPU reference results over deterministic inputs, including their relevant partial-warp, multi-warp, multi-block, boundary, accumulator, or invalid-form cases.

The tests use the existing `PerformanceStats` object and accessors to validate applicable instruction counts, arithmetic and memory activity, active-lane utilization, simulated cycles, global-memory transactions and coalescing, shared-memory traffic and bank conflicts, and MMA issue statistics. Metrics are interpreted according to the simulator's serial warp/block execution semantics; they are reported as simulator-derived estimates, not host timing measurements or predictions of real GPU performance. No benchmark framework, reporting subsystem, new counters, or workload family is introduced.

Phase 5 is complete through the five implemented subphases, 5.1 through 5.5.

Workload metrics must identify their input/output basis. Throughput derived from simulated cycles is a simulator estimate.

#### Phase 6 — Rust Validation and CUDA References — in progress

**6.1 Rust validation harness**

- Build a small Rust workload/validation tool.
- Invoke SimtLab through its CLI and JSON output.
- Compare results with independent calculations and automate a small reproducible test set.

The proposed 6.1 contract is intentionally limited to the existing representative workloads. The executable reads one UTF-8 JSON request from standard input and writes exactly one JSON response to standard output. Standard error is reserved for human-readable diagnostics. No arbitrary assembly, internal C++ types, or general-purpose kernel interface is exposed.

The request has this shape:

```json
{
  "workload": "vector_add | vector_mul | reduction | matrix_mul",
  "launch": {
    "grid": {"x": 1, "y": 1, "z": 1},
    "block": {"x": 32, "y": 1, "z": 1}
  },
  "dimensions": {"length": 1, "rows": 1, "columns": 1, "inner": 1},
  "inputs": {"a": [1], "b": [2], "values": [3]}
}
```

Only the fields relevant to the selected workload are required. Every input array element is an unsigned 32-bit value represented by a JSON integer in the inclusive range 0–4294967295. Vector operations and matrix accumulation use the existing 32-bit unsigned arithmetic, wrapping modulo 2^32. Vector inputs `a` and `b` must have equal `length`; `vector_add` and `vector_mul` return their output in `result.values`. A reduction accepts `values` and returns its per-block partial sums in `result.blockSums`, matching the existing reduction workload rather than adding a second grid-wide reduction. A matrix multiplication uses row-major flattened `a` with `rows * inner` elements and `b` with `inner * columns` elements, and returns row-major output in `result.values` with `rows * columns` elements. Matrix launches use exactly `block = {x: 8, y: 8, z: 1}` and `grid = {x: ceil(columns / 8), y: ceil(rows / 8), z: 1}`. Vector and reduction launches are one-dimensional (`y = z = 1`) with `grid.x = ceil(length / block.x)` so the launch exactly covers the requested input length; `reduction` launches are further limited to at most 32 warps per block (`block.x <= 1024`).

The success response has this shape:

```json
{
  "ok": true,
  "workload": "vector_add",
  "result": {"values": [3]},
  "statistics": {
    "instructionsExecuted": 0,
    "laneExecutions": 0,
    "availableLaneOpportunities": 0,
    "simulatedCycles": 0,
    "arithmeticInstructions": 0,
    "comparisonInstructions": 0,
    "memoryInstructions": 0,
    "controlFlowInstructions": 0,
    "synchronizationInstructions": 0,
    "specialRegisterInstructions": 0,
    "globalLoadInstructions": 0,
    "globalStoreInstructions": 0,
    "globalMemoryBytesRequested": 0,
    "globalMemorySegmentTransactions": 0,
    "globalMemoryDistinctRequestedBytes": 0,
    "globalMemoryIdealSegmentTransactions": 0,
    "sharedLoadInstructions": 0,
    "sharedStoreInstructions": 0,
    "sharedMemoryBankAccesses": 0,
    "sharedMemoryBankRequests": 0,
    "sharedMemoryBankConflicts": 0,
    "sharedMemoryBankConflictRequests": 0,
    "conditionalBranchInstructions": 0,
    "uniformTakenBranches": 0,
    "uniformNotTakenBranches": 0,
    "divergentBranches": 0,
    "warpActiveLaneUtilizationPercent": 0.0,
    "globalMemoryCoalescingEfficiencyPercent": 0.0,
    "sharedMemoryBankConflictRatePercent": 0.0,
    "branchDivergenceRatePercent": 0.0
  }
}
```

The statistics names mirror the existing `PerformanceStats` fields and accessors. Counter values are non-negative JSON integers; derived percentages are JSON numbers. No new metric is implied. Dimensions, launch components, array lengths, and products must be positive where required, fit the existing checked launch/address model, and agree with the selected workload. Zero-length allocations remain invalid under the existing memory API.

Invalid JSON, an unknown workload, missing or mismatched fields, invalid dimensions, or an invalid launch produces a nonzero exit status and an error response such as:

```json
{
  "ok": false,
  "error": {"code": "invalid_request", "message": "...", "field": "dimensions.length"}
}
```

An execution or memory failure uses `"code": "execution_error"` and retains the exception text in `message`. The response is the machine-readable result; diagnostics may additionally be written to standard error. Exit status `0` denotes successful execution, `2` an invalid request, and `3` an execution failure. A Rust caller using `std::process::Command` can check the status before parsing stdout and then compare returned values with independent calculations. Vector addition, multiplication, reduction, and matrix multiplication execute through production workload functions. Vector and matrix results use `result.values`; reduction returns per-block partial sums in `result.blockSums`; all four return serialized statistics. The executable reads the complete standard input request and emits one newline-terminated JSON response without a startup banner.

**6.2 CUDA reference kernels**

- Implement CUDA vector addition and one additional reference workload, preferably reduction.
- Run and benchmark the references on remote NVIDIA hardware.
- Record hardware, software, and benchmark configuration.

**6.3 Comparison**

- Compare numerical correctness, broad performance trends, and memory-access behavior.
- Explain differences between the simplified simulator and real GPU execution.

CUDA references are independent programs, not a local CUDA runtime requirement or a CUDA-compatible simulator interface. Rust is a small validation harness, not a replacement for the C++ simulator.

**6.4.1 Common inputs and comparison methodology — vector addition and reduction:** use lengths **37** and **1,003** for the first shared comparisons. Length 37 is a small non-power-of-two case; length 1,003 is larger and spans multiple CUDA blocks. They are the lengths already used by the CUDA benchmark. With its vector block size 256, vector addition launches grids of 1 and 4 blocks; with reduction block size 128, reduction launches grids of 1 and 8 blocks. Both sizes leave a partial final block for each operation. The production CLI, simulator workloads, and CPU references accept these lengths; the selected reduction block size 128 is within the simulator and reference limits. The existing Rust regression suites remain unchanged: vector validation currently covers lengths 1, 7, 32, 37, and 65, while reduction validation covers (length, block size) pairs (7, 32), (32, 32), (65, 32), and (129, 64). Thus, the common comparison cases add coverage beyond the fixed Rust suite; they do not imply that the existing suite already runs all of them.

Use `uint32_t`/`u32` throughout. For each vector length `n`, construct `a[i] = 17*i + 1` and `b[i] = 31*i + 3`; for reduction construct `values[i] = 19*i + 5`, for `0 <= i < n`. These are the deterministic generators already used by the CUDA benchmark. At the selected maximum length 1,003, the respective ranges are 1–17,035, 3–31,065, and 5–19,043. Compute in unsigned 32-bit arithmetic (modulo 2^32), and create each logical input array once for reuse by every implementation. The current Rust validation generators use different deterministic boundary-value patterns for their independent regression cases; do not compare those module-local inputs against the CUDA benchmark inputs as if they were identical.

For vector addition, compare output length and every `uint32_t` result exactly against the independent CPU reference. For reduction, retain the established per-block contract: SimtLab returns `result.blockSums`, the CUDA kernel writes one sum per CUDA block, and the CPU reference returns one sum per input chunk. With block size 128 in all three implementations, compare these arrays element by element, including the final partial block. Also compare their scalar aggregate, computed by folding the block sums with wrapping 32-bit addition. If a later run uses different reduction block sizes, the per-block arrays have different partitions and must not be compared element by element; compare their wrapping aggregates instead. No implementation's established result shape is changed into a grid-wide sum.

Use identical logical arrays, lengths, element types, and modulo-2^32 arithmetic when comparing implementations. Keep correctness checks separate from timing. CPU reference elapsed time is host-side execution time. SimtLab statistics and `simulatedCycles` describe its simplified serial warp/block execution model and estimated cycles. CUDA-event timing measures GPU kernel execution; the existing CUDA benchmark excludes allocation and host/device copies. These timing values describe different systems and are not directly interchangeable. This phase makes no performance or calibration claims.

**6.4.3.1 — SimtLab execution-statistics audit:** the production CLI emits caller-owned `PerformanceStats` totals. `instructionsExecuted` counts issued dynamic warp instructions once each; the arithmetic, comparison, memory, control-flow, synchronization, and special-register counters partition those issues by opcode category. `laneExecutions` sums participating lanes at issue (active lanes whose instruction predicate is true). `availableLaneOpportunities` adds 32 for every issue, including partial final warps and predicated-off lanes; `warpActiveLaneUtilizationPercent` is `laneExecutions / availableLaneOpportunities * 100`, or zero with no issues. These are aggregate counts over serially executed warps and blocks, not per-lane traces. Counter updates occur after operand and predicate validation at the issue point; a later execution exception does not roll them back. A warp blocked waiting at a barrier does not issue instructions while blocked.

`simulatedCycles` adds the fixed opcode latency once per issued warp instruction. The configured latencies are illustrative constants, so this is an instruction-cycle estimate for the simulator's serial execution order, not elapsed time, a GPU cycle count, or a prediction of grid runtime. The conditional-branch counters cover explicitly predicated `BRA` and `JMP` outcomes under the supported execution rules; unpredicated branches appear only in the generic control-flow count. `branchDivergenceRatePercent` is the supported divergent-`BRA` outcome count divided by those conditional branches, with zero for an empty denominator. Suitable exercised workloads include vector operations for predicate-driven active-lane utilization, reduction and tiled matrix multiplication for synchronization and shared execution, and focused execution tests for branch outcomes and per-category counts.

The JSON `statistics` object serializes all 26 integer counters and four derived percentages. The Rust response parser preserves these values, requires nonnegative 64-bit integer counters, validates percentages as finite numbers in `[0, 100]`, and rejects missing or unknown fields. It does not check cross-counter algebraic invariants or compare statistics against CPU/CUDA implementations; the workload validators currently check numerical result arrays and do not otherwise consume the parsed statistics. Standalone `SmBlockResourceUsage`, `SmOccupancy`, and warp-scheduler/readiness types are not integrated into execution and do not produce CLI occupancy, active-warp, or scheduler statistics. In particular, the standalone occupancy estimate describes a hypothetical single SM with caller-supplied limits, not occupancy observed for a workload.

**6.4.3.2 — SimtLab memory-statistics audit:** global-memory counters are accumulated per issued warp `LDG`/`STG` with at least one participating lane. `globalLoadInstructions` and `globalStoreInstructions` count warp instructions; `globalMemoryBytesRequested` sums lane access widths, counting duplicate/overlapping requests repeatedly; and `globalMemoryDistinctRequestedBytes` counts the union of byte addresses within each instruction, then adds those per-instruction counts. `globalMemorySegmentTransactions` counts distinct fixed 128-byte segment IDs touched by the participating access intervals for each instruction, including segments crossed by an unaligned access. The model includes no cache, sector, DRAM, or hardware transaction behavior.

`globalMemoryIdealSegmentTransactions` is computed separately per instruction as `ceil(distinct requested bytes / 128)`. Accordingly, `globalMemoryCoalescingEfficiencyPercent` is this byte-volume lower-bound count divided by the modeled segment count and multiplied by 100 (zero if there are no modeled transactions). This is an optimistic volume-based proxy, not necessarily an attainable minimum for the actual addresses: for example, 32 distinct one-byte requests in 32 separate segments yield an ideal count of 1 and an actual count of 32, although those exact addresses cannot be combined into one segment transaction. Treat the percentage as an estimate under this simplified accounting, not a hardware coalescing measurement.

Shared-memory statistics model each participating scalar lane by its starting address, using 32 logical banks and 4-byte bank words. An unaligned access is not split for accounting. Within an instruction, equal bank-word requests are deduplicated (broadcast), while distinct words in the same bank count as conflicting requests. `sharedLoadInstructions`/`sharedStoreInstructions` count participating warp-level `LDS`/`STS`; `sharedMemoryBankAccesses` adds the number of distinct banks touched per instruction; `sharedMemoryBankRequests` adds distinct bank-word requests; `sharedMemoryBankConflicts` adds banks with more than one distinct request; and `sharedMemoryBankConflictRequests` adds requests beyond the first in each such bank. The conflict rate is the last count divided by bank requests, or zero when there are none. This counts modeled conflict multiplicity, not serialization cycles or physical GPU bank behavior.

All memory counters aggregate across instructions, warps, blocks, and grids through the shared caller-owned statistics object. Predicated-off and inactive lanes contribute no memory requests. Global statistics commit after participating addresses are computed; subsequent memory-operation failures retain those counters. Shared-load statistics commit after address and range validation, while shared-store statistics commit after address calculation and before the atomic batch store. The vector workloads exercise global-memory counts and segment accounting; reduction and tiled matrix multiplication exercise both global and shared-memory statistics. The same fields are preserved and type/range-validated by Rust, but are not treated as comparable CPU-reference or CUDA measurements. These counters describe SimtLab's documented fixed-segment and logical-bank models only.

**6.4.3.3 — CUDA execution and memory observations:** the following evidence labels distinguish saved measurements from source inspection and model-based interpretation. They describe only the existing vector-add and reduction reference kernels; the CUDA project contains no matrix-multiplication kernel.

- **Directly recorded:** the Google Colab Tesla T4 validation is recorded in [`cuda/README.md`](../cuda/README.md). The saved [`cuda-results.jsonl`](../cuda-results.jsonl) and [`cuda-results-phase-6.4.2.4-colab.jsonl`](../cuda-results-phase-6.4.2.4-colab.jsonl) each contain four JSONL records for vector addition and reduction at lengths 37 and 1,003. The benchmark copied the GPU output arrays back, checked them against its CPU references, and then emitted the arrays. The recorded Rust comparisons checked those outputs against independent CPU references and production SimtLab. This is evidence of the numerical outputs for those runs, not a profile of their execution. JSON mode records workload, input length, block size, and result arrays; it does not include CUDA counters, device properties, or timing.
- **Derived from CUDA source — vector addition:** [`cuda/src/benchmark.cu`](../cuda/src/benchmark.cu) launches `vector_add_kernel` with block size 256 and `grid.x = ceil(length / 256)`: grid 1 for length 37 and grid 4 for length 1,003. [`cuda/src/vector_add.cu`](../cuda/src/vector_add.cu) computes a 64-bit global index from block and thread indices, then reads one `uint32_t` from each input and writes one result when the index is below the length. Therefore 219 threads in the first launch and 21 in the final block of the second launch take the bounds-check path without memory accesses. Valid neighboring indices address neighboring 4-byte elements in each array; that is a source-level access pattern, not a measurement of physical transactions. This kernel uses no shared memory or explicit synchronization.
- **Derived from CUDA source — reduction:** the benchmark launches `reduction_kernel` with block size 128 and grid 1 for length 37 or grid 8 for length 1,003. Each thread computes `blockIdx.x * blockDim.x + threadIdx.x`, reads at most one input, and contributes zero when out of range. Thus 91 threads in the first block and 21 threads in the last block of the second launch contribute zero. The kernel stores thread values in block-local shared array `partials`, synchronizes the block, and performs a ceil-halving tree reduction with a block synchronization after every stage; with 128 threads this is seven tree stages. Thread zero writes one sum at `block_sums[blockIdx.x]`. Blocks do not synchronize with one another; each writes its own slot in the global block-sums array. The JSON aggregate is computed by the host after copying these GPU-produced block sums back; it is not a GPU-produced global reduction.

**6.4.3.4 — SimtLab and CUDA model comparison:**

- **Derived from source / model definition — execution groups and tails:** SimtLab uses a fixed 32-lane warp and software predicates to suppress vector accesses past the input length. For the shared vector cases it receives the same 256-thread blocks (eight simulator warps per block); for reduction it receives 128-thread blocks (four simulator warps per block). Its lane, instruction, and fixed-cycle counters follow the definitions in §6.4.3.1. CUDA launch dimensions and guards are established by the kernel source above; the saved JSONL does not record CUDA active-lane masks or per-warp issue counts. The matching element mapping and tail-safe results support a functional comparison, not equivalence of lane scheduling or issued instructions.
- **Inferred from source — memory access:** SimtLab's vector workload issues lane-specific global loads and stores for adjacent vector indices, while its reported segment totals use the fixed 128-byte model in §6.4.3.2. The CUDA vector source also assigns consecutive indices to consecutive thread indices. These source-level patterns agree conceptually on contiguous element access. They do not establish equal transaction counts: CUDA JSONL contains no global transaction or coalescing counters, and SimtLab's segments are estimates rather than measured NVIDIA transactions.
- **Derived from source / model definition — reduction and synchronization:** both reductions produce one partial result per input block and suppress out-of-range input reads. SimtLab uses per-warp shared partials and its `BAR.SYNC` block coordinator; the CUDA kernel uses a shared array, `__syncthreads()`, and one tree spanning the block. These are different algorithms with a similar block-level synchronization purpose and result shape. SimtLab runs warps and then blocks serially in deterministic order on the host. CUDA block execution and scheduling are performed by the GPU, but the saved results contain no block-order or synchronization trace; no scheduling equivalence is claimed. The matching per-block sums and aggregates are the recorded correctness evidence described in §6.4.2.4–§6.4.2.5.
- **Derived from SimtLab source; CUDA comparison unavailable — matrix multiplication:** SimtLab's matrix workload uses 8×8 blocks, 8×8 shared-memory tiles, and two warps per block. Each inner tile has shared stores, a `BAR.SYNC`, shared loads and multiply-accumulates, then another `BAR.SYNC`; out-of-range input elements contribute zero and output stores are guarded. There is no CUDA matrix workload in this project, so no CUDA launch, memory pattern, synchronization, or numerical comparison exists for matrix multiplication in this audit.
- **Unavailable from existing CUDA evidence:** the CUDA source and JSONL do not report measured global-memory transactions, cache behavior, shared-memory bank conflicts, active warps, occupancy, instruction counts, scheduler decisions, or synchronization internals. Such hardware observations would require profiling or counters not collected here. The CUDA launch source and recorded correctness results cannot establish those measurements, and SimtLab model counters must not be presented as substitutes for them. This section makes no timing or performance comparison; that interpretation is reserved for Phase 6.4.4.

**6.4.4.1 — Existing timing evidence:** the comparison workloads are vector addition and reduction at lengths 37 and 1,003. The repository has two sets of human-readable CUDA timing observations from remote Google Colab Tesla T4 runs, recorded in [`cuda/README.md`](../cuda/README.md). Each benchmark invocation launches each kernel once per case and reports one CUDA-event measurement in milliseconds; no warm-up, repetition, or aggregation is recorded. CUDA events bracket the kernel launch and completion. Input generation, CPU-reference calculation, device allocation, host/device copies, result checking, and JSON/text output occur outside that interval. The README records CUDA 13.0/runtime/driver details and compiler/build environment for those runs.

| Recorded run | Workload | Input length | CUDA block | CUDA kernel time (ms) |
| --- | --- | ---: | ---: | ---: |
| Phase 6.3.7 observation | `vector_add` | 37 | 256 | 0.192512 |
| Phase 6.3.7 observation | `reduction` | 37 | 128 | 0.092448 |
| Phase 6.3.7 observation | `vector_add` | 1,003 | 256 | 0.012288 |
| Phase 6.3.7 observation | `reduction` | 1,003 | 128 | 0.014080 |
| Phase 6.4.2.2 observation | `vector_add` | 37 | 256 | 0.092160 |
| Phase 6.4.2.2 observation | `reduction` | 37 | 128 | 0.151552 |
| Phase 6.4.2.2 observation | `vector_add` | 1,003 | 256 | 0.013696 |
| Phase 6.4.2.2 observation | `reduction` | 1,003 | 128 | 0.014368 |

These are individual small-workload observations, not stable estimates or an aggregation across repeated trials. The saved [`cuda-results.jsonl`](../cuda-results.jsonl), [`cuda-results-phase-6.4.2.4-colab.jsonl`](../cuda-results-phase-6.4.2.4-colab.jsonl), and [`simtlab-colab-results.jsonl`](../simtlab-colab-results.jsonl) preserve numerical outputs and launch metadata, not timings or device metadata. No timing record is available for either independent CPU reference implementation. The CUDA benchmark computes CPU reference outputs for correctness but does not time those functions.

**6.4.4.2 — Timing comparison and limits:** no measured CPU-reference elapsed times or SimtLab host execution times are recorded for these cases, so a three-way numeric timing comparison and speedup calculation are not supported. The Rust harness invokes the production CLI and compares numerical results but does not measure its elapsed time; the CLI emits `simulatedCycles`, which is a fixed-latency model counter, not elapsed host time. The CUDA values above measure kernel execution only. They exclude allocation, initialization, transfers, and checking, so they cannot be compared as end-to-end application times with an independently timed CPU function or simulator process. No matching-boundary CPU or SimtLab measurements are present. Accordingly, these records establish only the reported CUDA kernel observations; they do not establish that CUDA, the CPU reference, or SimtLab is faster overall. Numerical correctness evidence remains separate from performance measurement, and no execution or memory behavior is inferred from these timing values.

**6.4.4.3 — Simulated cycles versus elapsed time:** `simulatedCycles` is a model counter accumulated once per issued dynamic warp instruction, across the simulator's serial warp and block execution. `instructionLatency` assigns 2 units to integer/float multiply and FMA, 4 to the simplified MMA opcode, and 1 to the other supported arithmetic, comparison, load/store, branch, jump, barrier, exit, and special-register opcodes. These are fixed illustrative weights: the model does not derive cycles from a device clock, CUDA hardware, measured CPU time, or memory-system latency. In particular, memory instructions receive the same fixed opcode weight regardless of addresses, modeled 128-byte segment totals, or shared-bank conflict counters; barrier waiting does not add cycles while the warp is blocked. Thus the count describes work under SimtLab's simplified execution model. It is neither GPU clock cycles nor CPU wall time nor CUDA-event kernel time, and a change in this count does not establish a proportional or equivalent change in real-GPU performance.

**6.4.4.4 — Supported workload and memory observations:** the evidence below separates recorded measurements from counters and source-level reasoning; it does not identify hardware bottlenecks.

- **SimtLab-model counters:** issued warp-instruction totals and the fixed cycle estimate accumulate as warps and blocks are executed. More launched work can cause more instruction issues, but input length alone does not determine elapsed time, and these totals are not wall-clock measurements. Active-lane utilization is the participating lane count divided by 32 lane opportunities per issued warp instruction; partial final warps and predicate-masked instructions therefore lower this model ratio. Global segment counts and coalescing efficiency use SimtLab's fixed 128-byte segment and byte-volume estimate. Shared bank counters use its logical 32-bank, 4-byte-word model, where same-word accesses are broadcasts and distinct words mapping to one bank contribute modeled conflicts. Definitions and aggregation are in §§6.4.3.1–6.4.3.2; none of these values is an NVIDIA hardware counter.
- **Derived from workload source:** vector addition has adjacent per-lane global loads and stores, with predicates guarding elements beyond the vector length. Reduction reads one input per thread when in range, stages partials in shared memory, and synchronizes during its per-block tree reduction; the final block may have out-of-range threads. Tiled matrix multiplication stages tiles in shared memory, uses barriers around tile consumption, and guards partial output tiles. These workloads therefore exercise different instruction, lane, global-access, and shared-memory patterns in SimtLab's accounting. The CUDA references contain only vector addition and reduction; there is no CUDA matrix counterpart in the existing project evidence.
- **Recorded CUDA observations:** the remote Tesla T4 runs document only single CUDA-event kernel-time samples for vector addition and reduction at lengths 37 and 1,003; the timing boundary and values are already recorded in §6.4.4.1 and [`cuda/README.md`](../cuda/README.md). The CUDA source establishes launch mappings and guarded accesses, while saved JSONL records preserve launch metadata and numerical outputs. They do not record CUDA instruction counts, active lanes, memory transactions, coalescing, shared-bank conflicts, occupancy, or scheduler behavior. There is no CUDA matrix timing.
- **Unavailable conclusions:** existing evidence does not measure CPU-reference or SimtLab host elapsed time, and does not profile GPU memory behavior or scheduling. Source patterns and SimtLab counters cannot establish actual GPU bottlenecks, hardware transaction counts, or performance rankings. No comparison of simulator-estimated cycles with CUDA timings or claims about hardware behavior follows from these observations.

**6.4.4.5 — Interpretation limits:** numerical agreement is established only for the documented vector-add and reduction inputs, lengths, and launch configurations; it is not a proof for every input or configuration. The CUDA timings are recorded single-run kernel-only observations, while simulator counters and `simulatedCycles` are outputs of SimtLab's simplified model. Source inspection supports statements about indexing, guards, and algorithm structure, but not claims about measured GPU activity. No CPU-reference or SimtLab host elapsed times, CUDA hardware counters, actual GPU occupancy, or CUDA matrix results are available. Consequently, this evidence supports correctness for the tested cases and describes model/source behavior; it supports no cross-implementation speedup, hardware bottleneck, or performance-equivalence claim. The 4-unit MMA latency mapping is only a counter-table entry; MMA execution remains unsupported as stated in §3.3.

**6.4.5 — Final validation and cleanup status:**

- **6.4.5.1 — Rust validation:** externally blocked in this environment: `cargo`, `rustc`, and `rustfmt` are unavailable, and `~/.cargo/env` is absent. Therefore formatting, compilation, tests, and a fresh Rust-driven JSONL comparison were not rerun. Earlier Rust test and comparison results remain recorded evidence, not fresh results from this audit.
- **6.4.5.2 — CUDA references and evidence:** source, build configuration, instructions, and the existing T4 result records were reviewed. The documented hardware results remain historical evidence; no fresh Colab or local CUDA run was claimed.
- **6.4.5.3 — Cross-implementation comparison:** the Rust references, comparison paths, CLI response handling, and saved result records were reviewed. Existing exact vector and reduction comparison results remain documented; a fresh Rust comparison is blocked by the missing toolchain. Matrix multiplication still has no CUDA counterpart in this scope.
- **6.4.5.4 — Reproducibility:** documented source paths, result artifacts, build/test commands, and CLI options were checked against the repository. The JSONL artifacts contain launch configuration and numerical outputs, not timing or device metadata; the separately documented T4 environment and timing records remain the available evidence.
- **6.4.5.5 — Cleanup and consistency:** no temporary project artifacts requiring removal were found. Tracked result files were preserved, build directories remain ignored, and no implementation changes were needed. The C++ build and full CTest suite passed in this environment.

The Rust toolchain absence is the unresolved external blocker to claiming complete fresh Phase 6.4.5 validation here. C++ and repository checks passed, and prior remote CUDA evidence was reviewed without a new hardware run.

#### Phase 7 — Documentation and Release — planned

- Document architecture, execution semantics, memory, scheduling, occupancy, and model assumptions/limitations.
- Document Rust/CUDA validation methodology.
- Include representative workloads, statistics, and benchmark results, clearly distinguishing modeled estimates from remote hardware measurements.
- Verify a clean build and full test suite and prepare the final release.

## 4. Scope and non-goals

SimtLab remains a CPU-executed educational simulator with simplified functional and performance models. It is not cycle-accurate NVIDIA emulation and does not provide CUDA runtime compatibility or general PTX/SASS support. CUDA kernels are independent reference implementations for remote NVIDIA hardware; Rust provides independent validation.

The revised project does not include:

- Detailed cache, DRAM, or interconnect simulation.
- Multi-GPU support or advanced scheduling policies.
- Extensive performance visualization.
- Roofline analysis or extensive NVIDIA T4 calibration/held-out prediction experiments.
- Multiple GPU architecture models or detailed hardware-cycle reproduction.
- A large CUDA kernel collection, general-purpose CUDA compatibility, attention, or layer normalization.

The project focuses on a few representative workloads. Timing, scheduling, occupancy, and performance results are simplified estimates and must not be presented as real GPU measurements.
