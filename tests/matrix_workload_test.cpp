#include <simtlab/workloads/matrix_workloads.hpp>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace
{

using namespace simtlab;

bool check(bool condition, const char* message)
{
    if (!condition) std::cerr << message << '\n';
    return condition;
}

std::uint32_t inputA(std::size_t row, std::size_t column)
{
    return static_cast<std::uint32_t>((row * 3 + column * 5 + 1) % 11);
}

std::uint32_t inputB(std::size_t row, std::size_t column)
{
    return static_cast<std::uint32_t>((row * 7 + column * 2 + 3) % 13);
}

bool runMatrix(std::size_t rows, std::size_t columns, std::size_t inner)
{
    std::vector<std::uint32_t> a(rows * inner);
    std::vector<std::uint32_t> b(inner * columns);
    for (std::size_t row = 0; row < rows; ++row)
        for (std::size_t column = 0; column < inner; ++column)
            a[row * inner + column] = inputA(row, column);
    for (std::size_t row = 0; row < inner; ++row)
        for (std::size_t column = 0; column < columns; ++column)
            b[row * columns + column] = inputB(row, column);
    const auto result = runMatrixMul(
        a, b, rows, columns, inner,
        {static_cast<std::uint32_t>((columns + 7) / 8),
         static_cast<std::uint32_t>((rows + 7) / 8), 1}, {8, 8, 1});

    for (std::size_t row = 0; row < rows; ++row)
        for (std::size_t column = 0; column < columns; ++column)
        {
            std::uint32_t expected = 0;
            for (std::size_t k = 0; k < inner; ++k)
                expected += inputA(row, k) * inputB(k, column);
            const auto actual = result.values[row * columns + column];
            if (actual != expected) return false;
        }

    return result.statistics.instructionsExecuted > 0
        && result.statistics.simulatedCycles > 0
        && result.statistics.globalLoadInstructions > 0
        && result.statistics.globalStoreInstructions > 0
        && result.statistics.sharedLoadInstructions > 0
        && result.statistics.sharedStoreInstructions > 0
        && result.statistics.globalMemoryCoalescingEfficiencyPercent() > 0.0;
}

bool rejectsInvalidMatrix(const std::vector<std::uint32_t>& a,
                          const std::vector<std::uint32_t>& b,
                          std::uint64_t rows, std::uint64_t columns,
                          std::uint64_t inner, Dim3 grid, Dim3 block)
{
    try
    {
        runMatrixMul(a, b, rows, columns, inner, grid, block);
    }
    catch (const std::invalid_argument&)
    {
        return true;
    }
    return false;
}

bool invalidProductionInputs()
{
    const std::vector<std::uint32_t> one = {1};
    bool aggregateRejected = false;
    try
    {
        runMatrixMul({}, {}, 32768, 32768, 32768,
                     {4096, 4096, 1}, {8, 8, 1});
    }
    catch (const std::invalid_argument& error)
    {
        aggregateRejected = std::string_view(error.what())
            == "combined matrix allocations exceed the global address space";
    }
    return check(rejectsInvalidMatrix({}, one, 1, 1, 1, {1, 1, 1}, {8, 8, 1}),
                 "mismatched matrix A size was accepted")
        && check(rejectsInvalidMatrix(one, {}, 1, 1, 1, {1, 1, 1}, {8, 8, 1}),
                 "mismatched matrix B size was accepted")
        && check(rejectsInvalidMatrix(one, one, 0, 1, 1, {1, 1, 1}, {8, 8, 1}),
                 "zero matrix dimension was accepted")
        && check(rejectsInvalidMatrix(one, one, 1, 1, 1, {1, 1, 1}, {4, 8, 1}),
                 "invalid matrix block geometry was accepted")
        && check(rejectsInvalidMatrix(one, one, 1, 1, 1, {1, 1, 2}, {8, 8, 1}),
                 "non-unit matrix grid z was accepted")
        && check(rejectsInvalidMatrix(one, one, 1, 1, 1, {2, 1, 1}, {8, 8, 1}),
                 "incorrect matrix grid was accepted")
        && check(rejectsInvalidMatrix(one, one, 1, 1, 1, {1, 1, 1}, {8, 8, 2}),
                 "non-unit matrix block z was accepted")
        && check(rejectsInvalidMatrix({}, {}, std::numeric_limits<std::uint64_t>::max(),
                                      2, 1, {1, 1, 1}, {8, 8, 1}),
                 "overflowing matrix dimensions were accepted")
        && check(rejectsInvalidMatrix({}, {}, std::numeric_limits<std::uint32_t>::max(),
                                      1, 1, {1, 1, 1}, {8, 8, 1}),
                 "matrix address-space overflow was accepted")
        && check(aggregateRejected, "aggregate matrix allocation overflow was not rejected");
}

bool exactTile()
{
    return check(runMatrix(8, 8, 8), "8x8x8 matrix multiplication failed");
}

bool irregularDimensions()
{
    return check(runMatrix(10, 13, 11), "10x13x11 matrix multiplication failed");
}

bool kTail()
{
    return check(runMatrix(9, 7, 13), "9x7x13 matrix multiplication failed");
}

bool multipleBlocks()
{
    return check(runMatrix(17, 19, 10), "17x19x10 matrix multiplication failed");
}

} // namespace

int main()
{
    if (!invalidProductionInputs()) return 1;
    if (!exactTile()) return 2;
    if (!irregularDimensions()) return 3;
    if (!kTail()) return 4;
    if (!multipleBlocks()) return 5;
    return 0;
}
