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

**Known implementation discrepancy:** current `ExecutionState` rejects a barrier when predication excludes any currently active lane, but it does not reject a warp solely because earlier `EXIT` instructions retired some lanes. In that case, if every remaining active lane participates, the implementation allows arrival. Existing tests cover predicated partial participation, not `EXIT` followed by `BAR.SYNC`. The contract above retains the previously specified rule; this discrepancy must not be mistaken for behavior already enforced by the implementation.

### 2.4 Control flow status and boundary

Uniform `BRA` and `JMP` execute with their resolved labels and update the common PC. Outside a divergent region, `JMP` transfers all active lanes when all satisfy its predicate, falls through when none do, and rejects mixed predicate results.

For a mixed-predicate `BRA`, the current implementation records the taken and deferred lane masks, executes the taken mask at the target first, and retains deferred-lane state. The masks are disjoint and together contain the lanes that were active at the branch. Deferred lanes keep the execution state non-terminated.

The interpreter switches to the deferred path when the taken path exits and reunites the surviving lanes at the declared reconvergence point. This is simplified warp divergence and reconvergence: nested divergence and control-flow, barrier, or exit operations that cannot be handled safely with deferred lanes are rejected. It is not a full hardware reconvergence model.

### 2.5 Determinism and limitations

Current execution is CPU-hosted and single-threaded. Grid execution creates independent block states and runs blocks to completion in ascending linearized block-ID order; there is no inter-block synchronization or general scheduler. Thread-to-warp mapping, timing counters, and occupancy modeling are not provided. Deterministic behavior and error handling are tested through the public execution interfaces.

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

No Rust validation harness or CUDA reference source is present in the repository.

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

The remaining Phase 3.4–3.6 work is planned:

Collect instruction and lane execution counts, warp active-lane utilization, global-memory instructions/bytes/transactions and coalescing efficiency, shared-memory accesses and bank conflicts/conflict rate, divergence statistics, simplified simulated cycles, and derived execution statistics.

Definitions and counting rules must be explicit:

- Count issued dynamic warp instructions separately from lane participation. Report active lanes and participating lanes distinctly; predication can make them differ. Predicated-off lanes contribute no lane executions. Each issued instruction contributes 32 physical lane opportunities, including unpopulated slots in partial warps. Warp active-lane utilization is the sum of participating lanes at issued warp instructions divided by 32 times the number of issued warp instructions; zero issues produce 0% utilization.
- Define global transactions using a fixed 128-byte segment baseline: count each distinct segment touched by one warp memory instruction, including both segments when an access crosses a boundary. Count accessed bytes as the sum of participating lane request widths. Coalescing efficiency is the number of distinct requested byte addresses divided by 128 times the segment count; with no requests, report zero bytes, zero segments, and N/A efficiency.
- Model shared memory as 32 banks, with bank index `(byteAddress / 4) % 32`. Multiple readers of the same word broadcast and count as one bank request; distinct words mapping to the same bank conflict. Count stores by distinct `(lane, word)` requests. For each warp instruction, conflict degree is the maximum bank request count; conflict count adds `max(0, degree - 1)`. Conflict rate is the aggregate conflict count divided by aggregate bank requests over the same reporting interval; zero requests produce 0% conflict rate.
- Define divergence counters in terms of mixed branch encounters, lane counts on each path, path switches, and reconvergences. Any derived rate must state its numerator, denominator, and zero-denominator behavior.
- Label cycles and any derived throughput as simulator estimates, not measured GPU results.

#### Phase 4 — Simplified SM and Occupancy — planned

- Model SM resources and a basic deterministic warp scheduler.
- Track ready and stalled warps and provide simplified latency hiding.
- Estimate whole resident blocks per SM from configured warp, block, register, and shared-memory limits; do not partially admit blocks. Active warps are resident blocks times warps per block. Estimate occupancy as active warps divided by the configured maximum resident warp slots. Document resource assumptions, allocation rounding, formulas, and denominators with the reported values.
- Report ready/stalled warp statistics where supported by the simplified scheduler.

This is an educational scheduling model, not detailed hardware scheduling.

#### Phase 5 — Representative AI Workloads — planned

- Vector addition and element-wise multiplication.
- Warp/block reduction.
- Tiled matrix multiplication using shared memory.
- Simplified MMA execution.
- Correctness results and workload statistics, including elements processed and execution statistics; report elements per simulated cycle only where meaningful.

Workload metrics must identify their input/output basis. Throughput derived from simulated cycles is a simulator estimate.

#### Phase 6 — Rust Validation and CUDA References — planned

**6.1 Rust validation harness**

- Build a small Rust workload/validation tool.
- Invoke SimtLab through its CLI and JSON output.
- Compare results with independent calculations and automate a small reproducible test set.

**6.2 CUDA reference kernels**

- Implement CUDA vector addition and one additional reference workload, preferably reduction.
- Run and benchmark the references on remote NVIDIA hardware.
- Record hardware, software, and benchmark configuration.

**6.3 Comparison**

- Compare numerical correctness, broad performance trends, and memory-access behavior.
- Explain differences between the simplified simulator and real GPU execution.

CUDA references are independent programs, not a local CUDA runtime requirement or a CUDA-compatible simulator interface. Rust is a small validation harness, not a replacement for the C++ simulator.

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
