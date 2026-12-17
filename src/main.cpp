#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

#include <simtlab/cli_json.hpp>
#include <simtlab/workloads/vector_workloads.hpp>
#include <simtlab/workloads/reduction_workloads.hpp>
#include <simtlab/workloads/matrix_workloads.hpp>

namespace
{

constexpr int invalidRequestExitCode = 2;
constexpr int executionErrorExitCode = 3;

int dispatch(const simtlab::JsonRequest& request)
{
    if (request.workload == "vector_add")
    {
        const auto result = simtlab::runVectorAdd(request.a, request.b,
                                                  request.grid, request.block);
        std::cout << simtlab::serializeVectorSuccessResponse(
                         request.workload, result.values, result.statistics)
                  << '\n';
        return 0;
    }
    else if (request.workload == "vector_mul")
    {
        const auto result = simtlab::runVectorMul(request.a, request.b,
                                                  request.grid, request.block);
        std::cout << simtlab::serializeVectorSuccessResponse(
                         request.workload, result.values, result.statistics)
                  << '\n';
        return 0;
    }
    else if (request.workload == "reduction")
    {
        const auto result = simtlab::runReduction(request.values, request.grid,
                                                  request.block);
        std::cout << simtlab::serializeReductionSuccessResponse(
                         request.workload, result.blockSums, result.statistics)
                  << '\n';
        return 0;
    }
    else if (request.workload == "matrix_mul")
    {
        const auto result = simtlab::runMatrixMul(
            request.a, request.b, request.rows, request.columns, request.inner,
            request.grid, request.block);
        std::cout << simtlab::serializeVectorSuccessResponse(
                         request.workload, result.values, result.statistics)
                  << '\n';
        return 0;
    }
    else
    {
        throw std::invalid_argument("unsupported workload");
    }
}

} // namespace

int main()
{
    const std::string input((std::istreambuf_iterator<char>(std::cin)),
                            std::istreambuf_iterator<char>());
    simtlab::JsonRequest request;
    try
    {
        request = simtlab::parseJsonRequest(input);
    }
    catch (const std::invalid_argument& error)
    {
        std::cout << simtlab::serializeErrorResponse("invalid_request", error.what()) << '\n';
        return invalidRequestExitCode;
    }
    catch (const std::exception& error)
    {
        std::cout << simtlab::serializeErrorResponse("invalid_request", error.what()) << '\n';
        return invalidRequestExitCode;
    }

    try
    {
        return dispatch(request);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::cout << simtlab::serializeErrorResponse("execution_error", error.what()) << '\n';
        return executionErrorExitCode;
    }
}
