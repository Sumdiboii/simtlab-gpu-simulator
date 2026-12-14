#include <simtlab/isa/execution_state.hpp>
#include <simtlab/isa/launch_geometry.hpp>

#include <array>
#include <cstdint>
#include <stdexcept>

using namespace simtlab;

int main()
{
    const auto coordinatesEqual = [](Coordinate3 actual, Coordinate3 expected)
    {
        return actual.x == expected.x && actual.y == expected.y && actual.z == expected.z;
    };
    const LaunchGeometry oneD({7, 1, 1}, {65, 1, 1});
    const LaunchGeometry twoD({3, 4, 1}, {5, 7, 1});
    const LaunchGeometry threeD({3, 4, 5}, {5, 7, 9});
    if (oneD.blockCount() != 7 || oneD.threadsPerBlock() != 65
        || oneD.warpsPerBlock() != 3 || twoD.blockCount() != 12
        || twoD.threadsPerBlock() != 35 || threeD.blockCount() != 60
        || threeD.threadsPerBlock() != 315)
        return 1;

    if (twoD.blockId({2, 3, 0}) != 11
        || !coordinatesEqual(twoD.blockCoordinates(11), {2, 3, 0})
        || threeD.blockId({2, 3, 4}) != 59
        || !coordinatesEqual(threeD.blockCoordinates(59), {2, 3, 4})
        || threeD.threadId({4, 6, 8}) != 314
        || !coordinatesEqual(threeD.threadCoordinates(314), {4, 6, 8}))
        return 2;
    for (std::uint64_t id = 0; id < threeD.threadsPerBlock(); ++id)
        if (threeD.threadId(threeD.threadCoordinates(id)) != id) return 3;
    for (std::uint64_t id = 0; id < threeD.blockCount(); ++id)
        if (threeD.blockId(threeD.blockCoordinates(id)) != id) return 4;

    const std::array<std::uint32_t, 7> sizes = {31, 32, 33, 63, 64, 65, 1};
    for (const auto size : sizes)
    {
        const LaunchGeometry geometry({1, 1, 1}, {size, 1, 1});
        const std::uint64_t expectedWarps = size / WARP_SIZE + (size % WARP_SIZE != 0);
        if (geometry.warpsPerBlock() != expectedWarps) return 5;
        for (std::uint64_t thread = 0; thread < size; ++thread)
        {
            const auto index = geometry.warpLane(thread);
            if (index.warp_id != thread / WARP_SIZE
                || index.lane_id != thread % WARP_SIZE)
                return 5;
        }
        for (std::uint64_t warp = 0; warp < expectedWarps; ++warp)
        {
            const auto first = warp * WARP_SIZE;
            const auto live = size - first < WARP_SIZE ? size - first : WARP_SIZE;
            const auto expectedMask = live == WARP_SIZE
                ? ~std::uint32_t{0} : (std::uint32_t{1} << live) - 1;
            if (geometry.initialActiveMask(warp) != expectedMask) return 6;
        }
    }
    const auto mapping = oneD.warpLane(64);
    if (mapping.warp_id != 2 || mapping.lane_id != 0) return 7;

    const auto rejects = [](auto&& operation, bool overflow)
    {
        try { operation(); }
        catch (const std::overflow_error&) { return overflow; }
        catch (const std::invalid_argument&) { return !overflow; }
        catch (const std::out_of_range&) { return !overflow; }
        return false;
    };
    if (!rejects([] { (void)LaunchGeometry({0, 1, 1}, {1, 1, 1}); }, false)
        || !rejects([] { (void)LaunchGeometry({1, 1, 1}, {1, 0, 1}); }, false)
        || !rejects([] { (void)LaunchGeometry({UINT32_MAX, UINT32_MAX, 2}, {1, 1, 1}); }, true)
        || !rejects([] { (void)LaunchGeometry({1, 1, 1}, {UINT32_MAX, UINT32_MAX, 2}); }, true)
        || !rejects([&] { (void)threeD.blockCoordinates(threeD.blockCount()); }, false)
        || !rejects([&] { (void)threeD.threadCoordinates(threeD.threadsPerBlock()); }, false)
        || !rejects([&] { (void)threeD.blockId({3, 0, 0}); }, false)
        || !rejects([&] { (void)threeD.threadId({0, 7, 0}); }, false)
        || !rejects([&] { (void)threeD.warpLane(threeD.threadsPerBlock()); }, false)
        || !rejects([&] { (void)threeD.initialActiveMask(threeD.warpsPerBlock()); }, false))
        return 8;

    const auto program = parse(
        "SREG r0, TID.X\nSREG r1, TID.Y\nSREG r2, TID.Z\n"
        "SREG r3, CTAID.X\nSREG r4, CTAID.Y\nSREG r5, CTAID.Z\n"
        "SREG r6, NTID.X\nSREG r7, NTID.Y\nSREG r8, NTID.Z\n"
        "SREG r9, GRIDID.X\nSREG r10, GRIDID.Y\nSREG r11, GRIDID.Z\n"
        "SREG r12, LANEID\nSREG r13, WARPID\nEXIT");
    const LaunchGeometry indexed({3, 2, 2}, {5, 2, 4});
    ExecutionState state(program, indexed, indexed.blockId({2, 1, 0}), 0);
    if (state.activeMask() != 0xffffffffu) return 9;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        state.lanes()[lane].general_purpose_registers[14] = 0xdeadbeefu;
    }
    for (std::size_t instruction = 0; instruction < 14; ++instruction) state.step();
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        const auto& gpr = state.lanes()[lane].general_purpose_registers;
        const std::uint32_t thread = static_cast<std::uint32_t>(lane);
        if (gpr[0] != thread % 5 || gpr[1] != (thread / 5) % 2
            || gpr[2] != thread / 10 || gpr[3] != 2 || gpr[4] != 1 || gpr[5] != 0
            || gpr[6] != 5 || gpr[7] != 2 || gpr[8] != 4
            || gpr[9] != 3 || gpr[10] != 2 || gpr[11] != 2
            || gpr[12] != lane || gpr[13] != 0 || gpr[14] != 0xdeadbeefu)
            return 10;
    }

    const LaunchGeometry partial({1, 1, 1}, {33, 1, 1});
    ExecutionState tail(parse("SREG r0, TID.X\nADD r1, r1, 1\nEXIT"), partial, 0, 1);
    if (tail.activeMask() != 1) return 11;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        tail.lanes()[lane].general_purpose_registers[0] = 0xdeadbeefu;
        tail.lanes()[lane].general_purpose_registers[1] = 0xcafebabeu;
    }
    tail.lanes()[0].general_purpose_registers[1] = 0;
    tail.step();
    tail.step();
    if (tail.lanes()[0].general_purpose_registers[0] != 32
        || tail.lanes()[0].general_purpose_registers[1] != 1)
        return 12;
    for (std::size_t lane = 1; lane < WARP_SIZE; ++lane)
        if (tail.lanes()[lane].general_purpose_registers[0] != 0xdeadbeefu
            || tail.lanes()[lane].general_purpose_registers[1] != 0xcafebabeu)
            return 12;

    const LaunchGeometry fullWarp({1, 1, 1}, {32, 1, 1});
    ExecutionState predicated(parse("@p0 SREG r1, TID.X\nEXIT"), fullWarp, 0, 0);
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        predicated.lanes()[lane].predicate_registers[0] = lane % 2 == 0;
        predicated.lanes()[lane].general_purpose_registers[1] = 0xabcdef01u;
    }
    predicated.step();
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (predicated.lanes()[lane].general_purpose_registers[1]
            != (lane % 2 == 0 ? lane : 0xabcdef01u))
            return 13;

    ExecutionState fallsOff(parse("SREG r2, TID.X"), fullWarp, 0, 0);
    std::array<std::uint32_t, WARP_SIZE> previousValues{};
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
    {
        previousValues[lane] = static_cast<std::uint32_t>(1000 + lane);
        fallsOff.lanes()[lane].general_purpose_registers[2] = previousValues[lane];
    }
    try
    {
        fallsOff.step();
        return 14;
    }
    catch (const std::runtime_error& error)
    {
        if (std::string(error.what()).find("program ends while lanes remain active")
            == std::string::npos)
            return 14;
    }
    if (fallsOff.pc() != 0 || fallsOff.activeMask() != 0xffffffffu) return 14;
    for (std::size_t lane = 0; lane < WARP_SIZE; ++lane)
        if (fallsOff.lanes()[lane].general_purpose_registers[2] != previousValues[lane])
            return 14;

    GlobalMemory globalMemory;
    const auto allocation = globalMemory.allocate(sizeof(std::uint32_t));
    SharedMemory sharedMemory(sizeof(std::uint32_t));
    BlockSynchronization wrongBlockSynchronization(1, 1);
    try
    {
        ExecutionState mismatch(parse("EXIT"), WarpLaunchContext(fullWarp, 0, 0),
                                nullptr, nullptr, &wrongBlockSynchronization);
        return 15;
    }
    catch (const std::invalid_argument&)
    {
    }
    const LaunchGeometry twoBlocks({2, 1, 1}, {32, 1, 1});
    ExecutionState compatibleAfterBlockMismatch(
        parse("EXIT"), WarpLaunchContext(twoBlocks, 1, 0), nullptr, nullptr,
        &wrongBlockSynchronization);

    const LaunchGeometry threeWarps({1, 1, 1}, {65, 1, 1});
    BlockSynchronization tooFewParticipants(0, 1);
    try
    {
        ExecutionState mismatch(parse("EXIT"), WarpLaunchContext(threeWarps, 0, 0),
                                nullptr, nullptr, &tooFewParticipants);
        return 18;
    }
    catch (const std::invalid_argument& error)
    {
        if (std::string(error.what()).find("launch warp count") == std::string::npos)
            return 18;
    }
    // A subsequent compatible binding proves the rejected construction did not
    // register its warp in the supplied synchronization object.
    ExecutionState compatibleAfterTooFew(
        parse("EXIT"), WarpLaunchContext(fullWarp, 0, 0), nullptr, nullptr,
        &tooFewParticipants);

    BlockSynchronization tooManyParticipants(0, 4);
    try
    {
        ExecutionState mismatch(parse("EXIT"), WarpLaunchContext(threeWarps, 0, 0),
                                nullptr, nullptr, &tooManyParticipants);
        return 19;
    }
    catch (const std::invalid_argument& error)
    {
        if (std::string(error.what()).find("launch warp count") == std::string::npos)
            return 19;
    }
    const LaunchGeometry fourWarps({1, 1, 1}, {97, 1, 1});
    ExecutionState compatibleAfterTooMany(
        parse("EXIT"), WarpLaunchContext(fourWarps, 0, 0), nullptr, nullptr,
        &tooManyParticipants);

    BlockSynchronization matchingParticipants(0, 3);
    ExecutionState matchingCount(parse("EXIT"), WarpLaunchContext(threeWarps, 0, 2),
                                 nullptr, nullptr, &matchingParticipants);
    if (compatibleAfterBlockMismatch.activeMask() != 0xffffffffu
        || compatibleAfterTooFew.activeMask() != 0xffffffffu
        || compatibleAfterTooMany.activeMask() != 0xffffffffu
        || matchingCount.activeMask() != 1)
        return 20;

    BlockSynchronization synchronization(0, 1);
    ExecutionState bound(parse(
        "SREG r0, TID.X\nSTG [r1], r0, 4\nSTS [r2], r0, 4\nBAR.SYNC 0\nEXIT"),
        WarpLaunchContext(fullWarp, 0, 0), &globalMemory, &sharedMemory, &synchronization);
    for (auto& lane : bound.lanes())
    {
        lane.general_purpose_registers[1] = allocation.base;
        lane.general_purpose_registers[2] = 0;
    }
    for (std::size_t step = 0; step < 4; ++step) bound.step();
    if (bound.pc() != 4 || bound.barrierBlocked()
        || globalMemory.load(allocation.base, 4) != 31
        || sharedMemory.load(0, 4) != 31)
        return 16;
    bound.step();
    if (!bound.terminated()) return 16;

    try
    {
        (void)parse("SREG TID.X, LANEID");
        return 17;
    }
    catch (const std::runtime_error&)
    {
    }
    return 0;
}
