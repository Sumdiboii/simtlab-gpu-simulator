# SimtLab Technical Specification

**Status:** Phase 1 complete; Phases 2–8 planned.

This document defines the agreed reduced scope, architecture, functional semantics, and phase acceptance criteria for SimtLab. Planned functionality is not represented as implemented functionality. A phase is complete only when its required behavior and acceptance evidence have been demonstrated.

## 1. Purpose and limitations

SimtLab is an educational CPU-based SIMT GPU simulator written in C++20. It demonstrates how a 32-lane warp executes a small assembly mini-ISA, how lanes diverge and reconverge, how blocks share memory and synchronize, and how simplified timing, scheduling, and resource constraints affect modeled results.

Later phases add representative AI workloads, a conceptual matrix tile operation, selected CUDA reference implementations, and calibration and held-out validation against an NVIDIA T4.

The host implementation is single-threaded. GPU parallelism is represented through deterministic simulated execution and ordering rules; host-side parallel execution is not required.

The simulator is designed for understandable experiments, reproducible outcomes, and testable semantics. It does not reproduce NVIDIA hardware accurately, emulate PTX or SASS, model cycle-accurate execution, or promise general GPU performance prediction. Simulated costs are model units unless a later calibration explicitly connects a parameter to a documented measurement procedure.

The executable remains `simtlab`, and the C++ namespace remains `simtlab`.

## 2. Scope and non-goals

The project includes:

- 32-lane SIMT execution.
- An assembly lexer, parser, structural validator, and interpreter.
- Bounded global memory and per-block shared memory.
- Scalar memory instructions and deterministic memory effects.
- Block-wide barriers.
- A bounded control-flow divergence and reconvergence model.
- Grid and block launches with special-register mapping.
- Deterministic warp scheduling.
- Configurable timing and performance counters.
- Simplified SM scheduling and resource-based occupancy.
- Vector addition, vector reduction, and tiled matrix multiplication.
- One conceptual MMA operation.
- Selected CUDA reference implementations.
- Calibration and held-out validation against an NVIDIA T4.
- Documentation, plots, and reproducible experiments.

The project explicitly excludes:

- Actual host-side parallel simulation.
- A detailed cache hierarchy.
- DRAM controllers and pipelines.
- Detailed interconnect modeling.
- Multiple hardware issue pipelines.
- Register spilling.
- Tensor Core emulation or Tensor Core accuracy claims.
- Arbitrary-depth divergence.
- Multiple MMA variants.
- Mandatory transformer workloads.
- Multi-GPU execution.
- PTX or SASS compatibility.
- A GUI.
- A general-purpose CUDA library.

These exclusions remain in force unless a later explicit specification revision changes the project scope.

## 3. ISA and assembly conventions

Assembly has one instruction per line. Mnemonics and register names are case-insensitive. Commas separate operands. Labels are identifiers followed by `:`. `#` begins a comment. Blank lines are ignored.

General-purpose registers are `r0`–`r31`. Each contains an untagged 32-bit bit pattern. Predicate registers are `p0`–`p3`.

Integer literals are decimal or `0x` hexadecimal, with an optional sign. Floating-point literals are decimal and represented as IEEE-754 binary32.

Integer addition and subtraction wrap modulo \(2^{32}\). The opcode determines whether a GPR bit pattern is interpreted as an integer or as binary32.

The parser and structural validator retain the Phase 1 grammar and representation, including formats for memory, branch/jump, barrier, special-register, and MMA instructions. Parsing and structural validation do not imply execution support.

At the Phase 1 milestone, only the arithmetic, logical, comparison, predication, and EXIT operations listed below execute. Execution of memory, BRA, JMP, BAR.SYNC, SREG, and MMA is deferred to the phases specified here and in §15. Parser support for deferred instructions must not be removed merely because their execution is deferred.

| Mnemonic                     | Parsed operand format   | Defined operation                                     | Execution milestone |
| ---------------------------- | ----------------------- | ----------------------------------------------------- | ------------------- |
| ADD, SUB                     | `d,a,b` or `d,a,imm`    | u32 wrapping arithmetic                               | Phase 1             |
| MUL                          | `d,a,b`                 | Low 32 bits of u32 product                            | Phase 1             |
| FADD, FMUL                   | `d,a,b`                 | Binary32 operation                                    | Phase 1             |
| FMA                          | `d,a,b,c`               | Fused binary32 `a*b+c`, one rounding                  | Phase 1             |
| AND, OR                      | `d,a,b` or `d,a,imm`    | u32 bitwise operation                                 | Phase 1             |
| SHL, SHR                     | `d,a,b` or `d,a,imm`    | Left or logical-right shift; count uses low five bits | Phase 1             |
| SETP.EQ/NE/LT/LE/GT/GE       | `p,a,b`                 | Integer comparisons; LT/LE/GT/GE use signed i32       | Phase 1             |
| SETP.FEQ/FNE/FLT/FLE/FGT/FGE | `p,a,b`                 | IEEE binary32 comparisons; FNE is true for unordered  | Phase 1             |
| LDG, LDS                     | `d,[base+offset],width` | Zero-extending byte/halfword/word load                | Phase 2             |
| STG, STS                     | `[base+offset],a,width` | Store low byte/halfword/word                          | Phase 2             |
| BRA                          | `target,reconv`         | Bounded divergent conditional branch                  | Phase 2             |
| JMP                          | `target`                | Non-divergent control transfer                        | Phase 2             |
| BAR.SYNC                     | `imm`                   | Block synchronization; ID 0–15                        | Phase 2             |
| EXIT                         | No operands             | Retire participating active lanes                     | Phase 1             |
| SREG                         | `d,special`             | Read a special register as u32                        | Phase 2             |
| MMA.M16N16K16                | `d,a,b`                 | One conceptual 16×16×16 tile multiply-accumulate      | Phase 5             |

An optional `@pN` or `@!pN` prefix predicates ordinary instructions lane by lane.

At instruction issue:

- **Active lanes** are the live lanes in the warp's current active mask at the current PC.
- **Participating lanes** are active lanes whose instruction predicate evaluates to true.
- A false predicate has no architectural effect.
- A false-predicated lane performs no memory access and does not update instruction destinations.
- Retired lanes never reactivate.

A predicated instruction still issues as a warp instruction in the timing phases, even if no lanes participate.

`EXIT` retires participating active lanes.

Phase 1 initializes GPRs to zero and predicates to false. Launch bindings are introduced later.

Invalid operands, registers, labels, or references are errors. They must not be clamped, silently ignored, or replaced with default values.

### Memory operand conventions

Memory operands use one of:

- `[base]`
- `[base+imm]`
- `[base-imm]`
- `[base+rN]`

Bases and register offsets are u32 values. Immediate displacements are signed i32 values.

Effective addresses are computed in a wider mathematical integer domain. The resulting address must fit in the u32 address space and the complete accessed range must belong to the relevant allocation.

Access width is exactly 1, 2, or 4 bytes. Values are little-endian. Loads zero-extend. There are no vector memory instructions.

## 4. Registers and execution model

Each lane owns 32 GPRs and four predicate registers.

A warp contains exactly 32 lanes, one common PC, lane register state, an active mask, and, from Phase 2, bounded divergence state.

A lane's GPR is an untagged u32. Floating-point operations bit-cast to and from IEEE-754 binary32. Non-finite values follow IEEE behavior.

### Phase 1 execution state

Phase 1 `ExecutionState` represents one warp.

It begins at PC 0 with all lanes active, except that an empty program starts terminated.

It provides:

- The parsed program.
- The current PC.
- Lane register state.
- The active mask.
- The current instruction.
- PC advancement.
- Single-step execution.

Advancing beyond the program while live lanes remain is an error.

Execution errors retain the instruction source line and column where available. Programmatically constructed instructions without a source location report that the location is unavailable.

Existing copy/move semantics and error/state invariants remain part of Phase 1 behavior.

### Later execution composition

Later phases compose warp states into blocks and grids without changing the lane register model or Phase 1 instruction semantics.

A block contains a positive number of threads divisible by 32. Partial warps are disallowed.

## 5. Functional memory model

Phase 2 provides bounded, byte-addressable global memory and a zero-initialized byte array for each block's shared memory.

Global allocations have stable, non-overlapping bases in a 32-bit address space of at most 4 GiB. The exclusive end of an allocation may equal \(2^{32}\).

Host input/output copies operate on explicit allocation ranges.

All blocks access the same global allocations. Only warps in their owning block access that block's shared memory.

### Address validation

Every participating lane's effective address and complete byte range must be validated before the instruction is allowed to produce any architectural effect.

Validation includes:

- Effective-address computation without u32 wraparound.
- Valid access width.
- Complete range containment in the relevant allocation.
- Shared-memory bounds where applicable.
- Any required allocation or address-space checks.

Overflow, access outside an allocation, and shared-memory bounds violations are deterministic runtime errors.

Inactive and predicated-off lanes issue no memory operation and are not required to provide valid memory addresses.

### Warp-instruction failure atomicity

A warp memory instruction has all-or-nothing failure semantics in the simulator.

For every participating lane, the simulator must first validate the complete memory access. It must finish validation for all participating lanes before applying any memory effect.

If any participating lane has an invalid effective address or access range:

- The entire warp instruction fails deterministically.
- No participating lane's memory effect is applied.
- A failed load does not partially update destination registers.
- A failed store does not partially modify memory.
- Earlier lane IDs must not retain successful effects when a later lane fails validation.

This rule applies to global and shared-memory load/store instructions.

This is simulator-level instruction failure atomicity. It is not a claim about hardware atomic instructions, GPU concurrency, or general memory consistency.

Once all accesses have been validated, the instruction's effects are applied according to the deterministic ordering rules below. No further bounds or address failures may occur during that application step.

### Deterministic memory ordering

For one warp memory instruction, participating lane memory effects are applied in increasing lane ID.

For stores that overlap bytes, the highest lane ID supplies the final value of each overlapping byte.

In the Phase 2 serial block policy:

- Blocks execute in increasing flattened block ID.
- Warps within a block execute in increasing warp ID, subject to barrier yielding and the progress policy in §§7–8.

This makes global stores across blocks deterministic too.

This ordering defines simulator behavior. It is not a claim about race behavior or memory ordering on hardware.

Functional memory correctness is independent of timing counters. Loads and stores must produce identical bytes whether timing is disabled or enabled.

No cache, DRAM, or memory pipeline is modeled.

## 6. Supported control flow and divergence

Phase 2 supports at most one outstanding divergent region per warp.

This bounded model is intended for simple forward if/else diamonds used by representative branch workloads. It does not implement arbitrary control flow or a general reconvergence stack.

Nested divergent `BRA` is rejected deterministically before changing the active mask, saved divergence state, or PC.

### Supported divergent region shape

A supported divergent region has:

- A `BRA` instruction at PC `b`.
- A taken target PC `t`.
- A reconvergence PC `r`.
- A fall-through path beginning at `b + 1`.

The required ordering is:

\[
b < t < r
\]

and:

\[
b + 1 < r
\]

Both `t` and `r` must identify valid instruction PCs.

The fall-through path is the deferred path. The target path is executed first.

The target and reconvergence operands must not refer to the same instruction. A region must contain a nonempty taken path and a nonempty fall-through path in its instruction layout.

The reconvergence PC identifies the first instruction that executes after both paths have completed. The reconvergence instruction itself executes once, with the reunited live lanes.

### Creating a divergent region

At `BRA target,reconv`:

1. Evaluate the branch predicate for the current active lanes. An absent predicate selects all active lanes.
2. Construct the taken mask from active lanes satisfying the predicate.
3. Construct the deferred mask from the remaining active lanes.
4. If both masks are nonempty, save the region state and execute the taken mask first at `target`.
5. Save the deferred path's starting PC as `bra_pc + 1`.
6. If only one mask is nonempty, continue that mask directly without creating a divergent region.
7. If both masks are empty, advance to the next PC without creating a region.

A saved region contains enough information to restore the deferred path and reunite the original masks while excluding lanes retired by EXIT.

### Path and reconvergence rules

Both paths must be capable of reaching the specified reconvergence PC under the supported control-flow rules.

Within an outstanding region:

- Ordinary instructions advance sequentially.
- The taken and deferred paths may not branch around the reconvergence point.
- A path may not transfer to an instruction outside its region before reconvergence.
- A path may not create another divergent region.
- A control transfer that makes the reconvergence point unreachable or ambiguous is invalid.
- A path may not fall through beyond the reconvergence point without reaching it.

When the currently executing path reaches `reconv`, the simulator switches to the deferred path at `deferred_pc`, provided that deferred lanes remain live.

When the deferred path reaches `reconv`, the simulator clears the saved region and restores the union of the saved masks, excluding lanes retired by EXIT.

The reconvergence instruction is then executed once by the reunited live lanes.

The simulator must never guess a reconvergence point, infer a missing path, or invent an active mask to continue execution.

Invalid targets, invalid reconvergence PCs, unsupported crossings, unreachable reconvergence, and nested divergent regions are deterministic execution errors.

### JMP semantics

`JMP target` is a non-divergent control transfer.

Outside a divergent region:

- An unpredicated jump transfers all current active lanes.
- A predicated jump transfers all active lanes if all satisfy its predicate.
- A predicated jump transfers no lanes if none satisfy its predicate.
- A predicated jump whose predicate is mixed across active lanes raises a runtime error.

A jump may not cross an outstanding region's reconvergence point.

A direct jump to the reconvergence PC is permitted and counts as reaching it.

Within an outstanding divergent region, jumps are permitted only when they preserve the region's defined path and reconvergence constraints. A jump that escapes the path, bypasses reconvergence, or makes the path's completion ambiguous is rejected.

### EXIT semantics during divergence

`EXIT` retires the selected active lanes immediately and removes them from the current and saved masks.

If lanes remain in the current path, they continue after EXIT.

If no lanes remain in the current path but deferred lanes remain, execution switches to the deferred path.

If no lanes remain in either path, the region is cleared and the warp completes.

Retired lanes are never restored at reconvergence.

Reaching the end of the program with live lanes is an error.

## 7. Synchronization semantics

`BAR.SYNC id` is a block-wide barrier at a dynamic encounter. Barrier IDs are 0–15.

A warp can arrive only when all of its live lanes participate in the barrier instruction.

Predicating a barrier so that only some active lanes participate is an error.

A warp with some lanes retired cannot reach a barrier; reaching one in that state is an error. A fully retired warp no longer participates in future barriers.

### Barrier arrival and release

The Phase 2 model executes each block's warps deterministically, allowing a waiting warp to yield so other warps can reach the barrier.

A barrier releases when every still-live warp in the block arrives at the same barrier ID and the same dynamic encounter.

All arrivals resume after the barrier.

A block with no live warps completes.

Barrier IDs may be reused after release. Each reuse is a new dynamic encounter.

A live warp that exits, reaches a different ID or encounter, or cannot reach the expected barrier while peers wait causes an inconsistent-participation or barrier-deadlock error when the simulator establishes that no further progress is possible.

The diagnostic identifies the block, barrier ID and encounter, waiting warps, and missing or conflicting warps where applicable.

### Progress and deadlock distinction

A warp waiting at a barrier does not by itself establish a deadlock.

If another live warp is runnable, that warp must be allowed to progress. It may reach the barrier, terminate, or encounter an execution limit.

The simulator must distinguish:

- A barrier with waiting warps and other runnable warps.
- A barrier at which all required live warps have arrived and can be released.
- A barrier that cannot be completed because live warps have inconsistent or impossible participation.
- Execution-limit exhaustion that prevents further progress.

A barrier-deadlock error is permitted only when the simulator has established that the block cannot make progress because of inconsistent or impossible barrier participation under the specified rules.

An execution-limit failure must never be reclassified as a barrier deadlock merely because some warps are waiting.

Timing phases may assign a release cycle, but may not alter these functional synchronization rules.

## 8. Grid, block, warp, special-register mapping, and execution limits

Grid and block dimensions are positive integer triples `(X,Y,Z)`, with omitted trailing dimensions equal to one.

Block thread count must be a positive multiple of 32.

Coordinates flatten X fastest:

\[
threadIndex=x+y\cdot blockDimX+z\cdot blockDimX\cdot blockDimY
\]

\[
WARPID=\lfloor threadIndex/32\rfloor
\]

\[
LANEID=threadIndex\bmod 32
\]

`TID.X/Y/Z` are the original thread coordinates.

`CTAID.X/Y/Z` are block coordinates.

`NTID.X/Y/Z` and `GRIDID.X/Y/Z` are block and grid dimensions respectively.

Block IDs also flatten X fastest, then Y, then Z.

### Special registers

Phase 2 adds the listed special-register reads.

Phase 1 parses these names but does not execute SREG.

Register launch bindings, if introduced with launch configuration, bind an explicitly referenced GPR to an allocation's 32-bit base in each lane. Invalid, duplicate, and unreferenced bindings are errors.

Register/resource accounting introduced later must not silently alter this mapping.

### Phase 2 deterministic execution policy

Phase 2 uses a simple deterministic execution policy:

- Process blocks in flattened block-ID order.
- Within a block, consider runnable warps in ascending warp-ID order.
- A barrier-waiting warp yields.
- A runnable warp executes until it waits, terminates, or reaches an execution safety limit.
- After a warp yields or terminates, select the next runnable warp.
- Return to lower warp IDs as needed when they become runnable again.

This is a functional ordering rule, not a timing model.

It serializes blocks and provides reproducible same-address effects. Phase 4 may replace the selection policy with modeled SM scheduling while retaining deterministic ordering.

### Deterministic execution limits

Phase 2 execution must be bounded by deterministic safety limits.

The implementation must provide an applicable instruction-execution budget for a warp and a block-level execution budget or equivalent mechanism that prevents an entire block from executing indefinitely.

The exact numerical defaults and configuration interface are implementation decisions for Phase 2. They must be documented and testable.

Execution accounting must be deterministic for fixed program inputs and configuration.

If a warp or block exceeds its applicable budget before completing:

- Execution fails with a deterministic execution-limit error.
- The error identifies the relevant block and warp when available.
- The error must not be reported as successful completion.
- Partial functional results must not be presented as a successful launch.
- The failure must not automatically be classified as barrier deadlock.

A warp that executes indefinitely without terminating or reaching a wait must not prevent the simulator from detecting its execution limit or from enforcing the applicable block budget.

The scheduler must distinguish runnable warps, barrier-waiting warps, terminated warps, and warps that have exceeded their execution budget.

If a warp is runnable, other warps waiting at a barrier do not justify declaring deadlock. The runnable warp must be allowed to progress subject to the applicable execution budgets.

Only when no runnable warp remains and the simulator has established impossible barrier participation may it report barrier deadlock.

Execution-limit exhaustion and barrier deadlock are distinct error categories with distinct diagnostics.

## 9. Timing and performance model

Phase 3 adds optional simulated timing and counters without changing functional outcomes.

Costs are configurable model parameters, not measured hardware timings by default.

Issue accounting counts one warp instruction each time a warp executes an instruction, including instructions with no participating lanes.

Functional memory effects follow §5 regardless of whether counters are enabled.

The model defines:

- An instruction-cost lookup.
- Per-opcode issue counts.
- Simulated cycle count.
- Global memory lane requests.
- Distinct 128-byte global segments per warp memory instruction.
- Global coalescing efficiency.
- Shared-memory conflicts using 32 banks.
- Active-thread utilization.
- Essential instruction latency and memory-wait statistics.
- Basic idle and stall accounting.

A global access crossing a 128-byte boundary touches both segments.

Coalescing efficiency is:

\[
\frac{\text{useful bytes}}{128\times\text{counted segments}}
\]

Zero requests are reported separately. Efficiency is defined as 1 when there are no segments.

Shared bank mapping is:

\[
bank=\lfloor byteAddress/4\rfloor\bmod 32
\]

Requests to the same word by multiple readers broadcast. Distinct words in a bank conflict.

Stores are accounted by distinct `(lane, word)` requests.

Per-instruction conflict degree is the maximum bank request count. The conflict counter adds:

\[
\max(0,degree-1)
\]

Counters have explicit units and formulas in implementation output documentation and tests.

At minimum, report:

- Total simulated cycles.
- Warp instructions issued.
- Issue counts by opcode.
- Active thread-lane issues.
- Global lane requests, bytes, and segments.
- Useful-byte coalescing efficiency.
- Shared bytes and bank conflicts.
- Active-thread utilization.
- Instruction latency.
- Memory waits.
- Barrier waits.
- Idle modeled issue slots.
- Stall totals.

Stall categories are limited to:

- Instruction latency.
- Global memory wait.
- Shared memory wait.
- Barrier wait.
- Idle issue opportunities.

Stall categories must have documented, non-overlapping definitions.

No cache-hit, DRAM-latency, pipeline, or detailed interconnect model is added.

### Phase 3 timing policy

The initial Phase 3 timing policy is deterministic and single-issue for the modeled machine:

- Issue at most one eligible warp instruction per modeled issue slot.
- Advance cycles by configured costs and events.
- Keep timing state separate from functional state.

Phase 4 replaces this with the explicit multi-SM policy in §10. Its total-cycle and occupancy formulas must state the modeled SM count and issue capacity.

Cost values are not normative NVIDIA measurements and may be changed by configuration.

## 10. Simplified SM scheduling and occupancy

Phase 4 adds a configurable small number of simulated SMs and deterministic warp scheduling.

Each SM has configurable:

- Maximum resident warp count.
- Maximum resident block count.
- Register capacity.
- Shared-memory capacity.

The per-block register estimate is derived from the largest GPR index referenced in the program plus one, or zero if none are referenced. MMA spans count all referenced registers.

The estimate is multiplied by block thread count and rounded up to a documented allocation granularity.

Shared-memory allocation is launch bytes rounded up to a documented granularity.

A block exceeding a per-SM resource ceiling cannot launch. Blocks are not partially resident.

### Block admission and warp scheduling

Each SM admits blocks in flattened block-ID order when resident block, warp, register, and shared-memory limits permit.

A completed block releases its resources before more blocks are assigned.

Within each SM, use deterministic round-robin scheduling among ready resident warps, with a documented tie-break by block and warp ID.

Each SM has one modeled issue slot per cycle. SMs are processed in ascending SM ID on a shared global cycle timeline.

This is a simplified educational scheduler, not NVIDIA's complete scheduler.

### Occupancy

For each resource, resident block capacity is the largest whole-block count satisfying its configured limit.

Maximum resident blocks is the minimum across nonzero resource uses and configured block/warp ceilings.

Maximum resident warps per SM is the resulting resident warp limit for this kernel and configuration.

Peak occupancy is the maximum resident live warps divided by the sum of per-SM maximum resident warps.

Achieved occupancy is the time average of that same ratio over elapsed modeled cycles, with zero for zero-duration runs.

Report formulas and inputs alongside results so configurations can be reproduced.

The implementation may expose both per-SM and aggregate values, but must not mix them in a single ratio.

## 11. Workloads and conceptual MMA semantics

Phase 5 provides:

- Vector addition.
- Vector reduction.
- Tiled matrix multiplication.

These workloads use ordinary SIMT instructions and Phase 2 memory/control features.

Each workload documents:

- Input layout.
- Dimensions.
- Output definition.
- Launch assumptions.
- Edge behavior.

Tests compare exact integer results or use a stated floating-point tolerance where operation order makes bitwise equality inappropriate.

### Conceptual MMA instruction

The single conceptual instruction `MMA.M16N16K16 d,a,b` performs:

\[
D=D+A\times B
\]

on three row-major 16×16 binary32 tiles.

Each operand base identifies eight consecutive GPRs.

For tile linear index \(i\) in `[0,255]`, lane `i mod 32` holds slot `floor(i/32)` in that tile's register span.

D, A, and B spans are each within `r0`–`r31` and pairwise disjoint.

The instruction requires:

- An unpredicated instruction.
- A full active warp.
- A uniform PC across the warp.

Each output accumulates in increasing K order using one fused multiply-add per term.

The operation count is 8192 floating-point operations per warp instruction.

This is a conceptual educational tile operation. It is not a Tensor Core emulator and makes no Tensor Core numerical accuracy claim.

Only this one MMA shape and behavior are in scope.

The tiled matrix-multiplication workload must be implementable both with ordinary SIMT instructions and with the conceptual MMA operation, so correctness and modeled performance can be compared under the same output definition.

No attention, layer normalization, or full transformer workload is required.

## 12. Statistics and output requirements

Statistics are per launch and deterministic for fixed inputs and configuration.

Text and JSON formats, when provided, expose the same named values and units.

At minimum, report the Phase 3 counters in §9 and Phase 4 occupancy quantities in §10.

Workload outputs are separate from statistics.

A failed launch or execution reports an error and must not be presented as a successful partial result.

Phase 8 documents every statistic's:

- Formula.
- Unit.
- Counting basis: lanes, warp instructions, bytes, issue slots, cycles, or another explicitly stated quantity.
- Zero-denominator behavior.
- Classification as functional or modeled.

Performance accounting must not affect memory values, lane masks, or workload outputs.

## 13. Error handling and diagnostics

The following are errors:

- Unknown instructions.
- Malformed operands.
- Invalid registers or labels.
- Unsupported runtime operations at the current milestone.
- Invalid control flow.
- Invalid or ambiguous reconvergence.
- Unsupported nested divergence.
- Address overflow.
- Out-of-bounds global or shared-memory access.
- Invalid barrier participation.
- Genuine barrier deadlock or inconsistent participation.
- Resource exhaustion.
- Execution safety-limit exhaustion.

Diagnostics include source location when available and block, warp, and lane context when applicable.

No invalid active-lane operation may be silently skipped, clamped, or replaced with a default value.

### Error distinctions

Execution-limit exhaustion and barrier deadlock are separate error categories.

An execution-limit error means that a deterministic execution budget was exhausted before the relevant warp or block completed.

A barrier-deadlock error means the simulator established that no runnable warp can make progress and that live barrier participation is inconsistent or impossible under the specified synchronization rules.

A warp waiting at a barrier while another warp remains runnable is not sufficient evidence of deadlock.

Reaching an execution limit must never be reported as barrier deadlock solely because other warps are waiting.

Execution-limit failures and other failed launches do not return successful partial statistics or successful partial workload results.

Execution limits are deterministic and their configured values must be reported or reproducible from the launch configuration.

## 14. Architecture invariants

1. Warp width is exactly 32; block thread count is divisible by 32.
2. Lane registers and Phase 1 arithmetic, comparison, predication, and EXIT semantics remain unchanged.
3. Parsing and structural validation of deferred instructions are retained independently of execution milestone.
4. Retired lanes never reactivate; predication only selects from the active mask.
5. Global memory is bounded and shared across blocks; shared memory is bounded and private to one block.
6. Checked effective-address computation cannot wrap; complete access ranges are validated.
7. A warp memory instruction validates all participating lanes before applying any memory effect; a failed instruction has no partial effects.
8. Functional memory effects have a deterministic lane, warp, and block order.
9. Barrier waits do not prevent other runnable warps from progressing; inconsistent live participation is diagnosed only when no further progress is possible.
10. Execution-limit exhaustion is deterministic and distinct from barrier deadlock.
11. Phase 2 divergence has at most one outstanding region per warp; nested regions and ambiguous reconvergence fail explicitly.
12. Functional results do not depend on whether performance counters are enabled.
13. Timing parameters are configurable approximations, not hardware guarantees.
14. Scheduling, counter aggregation, and output are deterministic for fixed configuration and inputs.
15. Occupancy respects every enabled block, warp, register, and shared-memory limit.
16. MMA is one conceptual operation with explicit tile layout and no Tensor Core claim.

## 15. Roadmap and phase acceptance criteria

Each phase requires the listed functionality and observable tests. A phase may not claim later-phase execution merely because the parser accepts its syntax.

### Phase 1 — ISA, assembler, and single-warp interpreter — COMPLETE

Preserve the existing instruction/register model; lexer and parser; program representation, label resolution and structural validation; parsed memory/control/barrier/SREG/MMA forms; one-warp execution state; integer and binary32 arithmetic/logical operations; integer and float comparisons; lane predication; EXIT and lane retirement; source-location diagnostics; existing error and copy/move invariants; and end-to-end assembly-to-execution workflow.

Memory, control-flow branching, barriers, SREG, grid/block execution, timing, scheduling, and MMA execution are not Phase 1 behavior.

**Acceptance evidence:**

- Existing opcode, register, operand, instruction, token, lexer, parser, state, arithmetic, predicate, and end-to-end tests continue to pass.
- Parsed deferred opcodes retain their formats.
- End-to-end tests demonstrate parse-to-execution of Phase 1 instructions.
- Malformed inputs and runtime errors identify source positions when available.

### Phase 2 — Functional memory and block execution

**Depends on:** Phase 1.

**Completion functionality:**

- Bounded global allocations.
- Per-block shared byte arrays.
- Scalar LDG/STG/LDS/STS.
- Checked effective addresses and complete-range bounds.
- Warp-instruction-wide failure atomicity for memory operations.
- Deterministic memory effects.
- Block-wide BAR.SYNC.
- Bounded single-outstanding-region divergence with the exact rules in §6.
- Grid/block launch.
- Multiple warps per block.
- Phase 2 special-register reads.
- Deterministic serial block/warp policy in §8.
- Deterministic warp and block execution safety limits.
- Distinct execution-limit and barrier-deadlock diagnostics.
- End-to-end combinations of these features.

No advanced scheduling or occupancy constraints are required.

**Tests and observable evidence:**

Memory tests:

- Read and write each supported width in both memory spaces.
- Verify little-endian and zero-extension behavior.
- Verify address overflow and allocation/shared-memory bounds errors with context.
- Verify predicated-off lanes do not access memory.
- Verify that every participating lane is validated before a memory instruction applies effects.
- Verify that a store with one invalid participating lane leaves all memory unchanged.
- Verify that a load with one invalid participating lane updates no destination register.
- Verify deterministic overlapping-store behavior, including highest-lane-wins semantics.
- Verify functional results are identical with timing/accounting disabled and enabled when those phases are available.

Barrier tests:

- Prove shared-memory visibility and barrier release across multiple warps.
- Verify barriers release when all live warps reach the same dynamic encounter.
- Verify barrier ID reuse after release.
- Assert invalid partial participation and inconsistent barrier encounters produce errors.
- Verify that a waiting warp yields to other runnable warps.
- Verify a valid barrier releases when the remaining runnable warps arrive.
- Verify genuine impossible participation is diagnosed as barrier deadlock.
- Verify execution-limit exhaustion is never misreported as barrier deadlock.

Divergence tests:

- Cover one-sided and two-sided predicated BRA.
- Cover both path execution orders and reconvergence.
- Verify the reconvergence instruction executes once with the reunited live lanes.
- Verify JMP all/none/mixed behavior.
- Cover EXIT on one path and verify retired lanes never reactivate.
- Verify valid forward diamond target and reconvergence ordering.
- Verify invalid targets, invalid reconvergence PCs, crossings, bypasses, and unreachable reconvergence fail deterministically.
- Verify nested BRA rejection occurs without corrupting PC or active masks.
- Verify no lane is restored incorrectly at reconvergence.

Execution-limit tests:

- Exercise a non-terminating warp and verify deterministic execution-limit failure.
- Exercise a block in which one warp reaches a limit while other warps are waiting.
- Verify that the error is an execution-limit error, not a barrier-deadlock error.
- Verify repeated runs with the same configuration fail at the same deterministic execution boundary.

Launch tests:

- Check X-fastest TID, WARPID, LANEID, CTAID, and dimension mapping across at least two warps and two blocks.
- Verify deterministic block and warp execution order.

Integration tests:

- At least one end-to-end test combines grid/block identity, memory, divergence, and a barrier.
- Assert expected outputs and deterministic repeated-run equality.

**Outside scope:**

Cache/DRAM model, memory pipelines, advanced scheduling/occupancy, nested divergence, partial warps, and host parallel execution.

### Phase 3 — Timing and performance counters

**Depends on:** Phases 1 and 2.

**Completion functionality:**

- Configurable instruction costs.
- Issue counts.
- Deterministic simulated cycles.
- Global lane-request and 128-byte segment accounting.
- Coalescing efficiency.
- Simplified 32-bank shared conflict counts.
- Active-thread utilization.
- Essential instruction latency and memory waits.
- Basic idle/stall accounting, as defined in §9.

Functional memory results remain independent of accounting.

**Tests and observable evidence:**

- Unit tests assert exact issue counts and cycle totals for short programs under explicit costs.
- Address-pattern tests assert exact global requests, segments, useful bytes, and coalescing values, including a segment crossing.
- Shared-memory tests assert exact broadcast and conflict cases.
- Utilization and stall tests assert numerator, denominator, and zero-denominator behavior.
- Run identical workload inputs with accounting enabled and disabled and assert identical functional outputs.
- Output values have stable names, units, and JSON/text agreement if both formats are implemented.

**Outside scope:**

Cache hits, DRAM timing, memory pipelines, detailed interconnects, and elaborate stall taxonomies.

### Phase 4 — Simplified SM, warp scheduling, and occupancy

**Depends on:** Phases 1–3.

**Completion functionality:**

- Configurable small SM count.
- Deterministic ready-warp round-robin issue.
- Configurable resident warp, block, register, and shared-memory limits.
- Block admission and completion.
- Resource-based occupancy.
- Documented peak and achieved occupancy formulas in §10.

The scheduler extends the timing state from Phase 3 without changing functional instruction semantics.

**Tests and observable evidence:**

- Scheduler traces or counters establish deterministic selection and tie-breaking.
- Tests exercise readiness/latency, more blocks than resident capacity, and block resource release.
- Occupancy tests calculate expected residency separately under warp, block, register, and shared-memory constraints, plus combined limits and zero use.
- Repeated runs produce identical traces, counters, and outputs.
- A configuration exceeding a per-block ceiling fails before execution with the limiting resource identified.

**Outside scope:**

Exact NVIDIA scheduling, multiple issue pipelines, detailed register allocation, and register spilling.

### Phase 5 — Representative workloads and simplified MMA

**Depends on:** Phases 1–4.

**Completion functionality:**

- Runnable vector addition.
- Runnable vector reduction.
- Runnable tiled matrix multiplication.
- One conceptual MMA instruction with exact tile mapping and arithmetic in §11.
- SIMT and MMA-backed matrix multiplication paths with the same documented output definition.

**Tests and observable evidence:**

- Known small vectors, reduction cases including the documented empty/size behavior, and matrix cases including dimensions and tile boundaries are compared to independent expected outputs.
- MMA tests validate lane/register layout, disjoint and in-range spans, uniform full-warp restrictions, FMA order, and results against a scalar reference using a stated tolerance.
- Workload output is stable across repeated runs.
- Statistics demonstrate modeled instruction/work counts for SIMT and MMA variants.

Before acceptance tests are written, Phase 5 must document reduction empty-input behavior, matrix tile boundary behavior, and floating-point comparison tolerance.

**Outside scope:**

Tensor Core emulation/accuracy, additional MMA variants, attention, layer normalization, and mandatory transformer workloads.

### Phase 6 — CUDA reference implementations

**Depends on:** Phase 5 workload definitions. The simulator remains buildable and runnable without CUDA.

**Completion functionality:**

- CUDA reference implementations for selected representative workloads.
- Identical input layouts and output definitions.
- Documented build/run commands.
- Input generation and environment capture.

CUDA support is optional for simulator development and execution.

**Tests and observable evidence:**

- Documented reproducible commands run selected CUDA programs in a CUDA-capable environment.
- Fixed inputs are compared against the same independent expected result and simulator result where appropriate.
- Environment records GPU, driver, toolkit/compiler, and relevant build settings.
- If CUDA is unavailable, CPU simulator build/run remains successful and CUDA checks are clearly marked unavailable rather than passed.

**Outside scope:**

General CUDA library, mandatory CUDA hardware for simulator use, and requiring CUDA in ordinary project tests.

### Phase 7 — T4 calibration and held-out validation

**Depends on:** Phases 3–6 and runnable CUDA references. Requires access to an NVIDIA T4 for the measurement campaign.

**Completion functionality:**

- Select calibration workloads and disjoint held-out workloads.
- Document repeated measurement procedure, input sizes, launch settings, warmup/repetition policy, environment, and limitations.
- Fit only specified model parameters using calibration data.
- Report predictions, measurements, and quantified error on both sets.
- State which model behaviors remain approximations.

**Tests and observable evidence:**

- The recorded dataset identifies each workload's calibration or validation role and contains raw or reproducibly summarized measurements.
- Re-running analysis from saved data and configuration reproduces reported model parameters, predictions, and error metrics within documented numerical precision.
- Held-out results are reported regardless of whether they meet a target.
- Any numerical acceptance threshold must be chosen and justified before evaluating held-out results.
- If no defensible threshold is established, report errors without claiming pass/fail accuracy.
- No universal performance-prediction claim is made.

**Outside scope:**

Universal GPU prediction, validation on every NVIDIA architecture, and presenting calibration workloads as independent validation.

### Phase 8 — Documentation and reproducibility

**Depends on:** Phases 1–7.

**Completion functionality:**

- Architecture and ISA/execution documentation.
- Build and usage instructions.
- Workload descriptions.
- Benchmark methodology.
- Calibration/validation results.
- Useful plots.
- Reproducible commands and experiment configurations.
- Limitations and future work.

**Tests and observable evidence:**

- A clean documented build and CPU simulator workflow are reproducible from the stated commands.
- Documented examples produce the shown functional outputs and statistics.
- Plots are generated from included or referenced data and configurations.
- Documentation lists environment requirements and separates measured results from modeled values.
- A reader can reproduce the CPU-hosted simulator without CUDA.

**Outside scope:**

GUI, unnecessary infrastructure, and undocumented features presented as required capabilities.

## 16. Deferred features and design boundary

Execution of parsed LDG/STG/LDS/STS, BRA/JMP, BAR.SYNC, SREG, grid/block launch, and MMA is deferred as assigned in §3 and §15.

Timing/counters, SM scheduling/occupancy, representative workloads, CUDA references, T4 validation, and final documentation are likewise phase-gated.

Parser retention is required throughout.

The roadmap does not establish:

- Concrete CLI option spellings.
- Exact default timing costs.
- Allocation placement policy.
- Register/shared-memory allocation granularities.
- Reduction edge-case API.
- Matrix tile boundary/padding policy.
- Floating-point comparison tolerance.
- Calibration error target.
- Exact numerical execution safety-limit defaults.

These are implementation choices to document and test within the stated semantics before the corresponding phase is reviewed.

In particular, matrix workload boundary behavior and reduction empty-input behavior must be fixed in Phase 5 workload documentation before their acceptance tests are written.

Execution safety limits must be configurable or otherwise reproducible, deterministic, and reported as specified in §§8 and 13. Their exact numerical defaults are implementation decisions, not permission to omit the limits or their error semantics.

This specification defines the project's intended educational model. It does not authorize silent scope expansion, silent removal of requirements, or claims of hardware fidelity beyond the explicitly documented calibration results.
