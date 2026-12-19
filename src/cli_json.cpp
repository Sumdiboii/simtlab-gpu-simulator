#include <simtlab/cli_json.hpp>
#include <simtlab/isa/warp.hpp>
#include <simtlab/memory/global_memory.hpp>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
namespace simtlab
{

namespace
{

const rapidjson::Value& requiredMember(const rapidjson::Value& object, const char* name)
{
    if (!object.IsObject() || !object.HasMember(name))
        throw std::invalid_argument(std::string("missing JSON field: ") + name);
    return object[name];
}

std::uint64_t requiredDimension(const rapidjson::Value& object, const char* name)
{
    const auto& value = requiredMember(object, name);
    if (!value.IsUint64() || value.GetUint64() == 0)
        throw std::invalid_argument(std::string("invalid positive dimension: ") + name);
    return value.GetUint64();
}

Dim3 requiredDim3(const rapidjson::Value& object, const char* name)
{
    const auto& value = requiredMember(object, name);
    if (!value.IsObject()) throw std::invalid_argument(std::string("invalid dimension object: ") + name);
    const auto x = requiredDimension(value, "x");
    const auto y = requiredDimension(value, "y");
    const auto z = requiredDimension(value, "z");
    if (x > std::numeric_limits<std::uint32_t>::max()
        || y > std::numeric_limits<std::uint32_t>::max()
        || z > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument(std::string("dimension exceeds uint32_t: ") + name);
    return {static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y),
            static_cast<std::uint32_t>(z)};
}

void requiredArray(const rapidjson::Value& object, const char* name,
                   std::vector<std::uint32_t>& result)
{
    const auto& value = requiredMember(object, name);
    if (!value.IsArray()) throw std::invalid_argument(std::string("invalid input array: ") + name);
    result.clear();
    result.reserve(value.Size());
    for (const auto& element : value.GetArray())
    {
        if (!element.IsUint())
            throw std::invalid_argument(std::string("input is not uint32_t: ") + name);
        result.push_back(element.GetUint());
    }
}

std::uint64_t checkedProduct(std::uint64_t left, std::uint64_t right, const char* name)
{
    if (left > std::numeric_limits<std::uint64_t>::max() / right)
        throw std::invalid_argument(std::string("dimension product overflows: ") + name);
    return left * right;
}

std::uint64_t checkedAllocationBytes(std::uint64_t elements, const char* name)
{
    const auto bytes = checkedProduct(elements, sizeof(std::uint32_t), name);
    if (bytes == 0 || bytes > GLOBAL_ADDRESS_SPACE_SIZE
        || bytes > std::numeric_limits<std::size_t>::max())
        throw std::invalid_argument(std::string("allocation size is not representable: ") + name);
    return bytes;
}

std::uint64_t checkedGeometryProduct(const Dim3& dimensions, const char* name)
{
    return checkedProduct(checkedProduct(dimensions.x, dimensions.y, name), dimensions.z, name);
}

void validateGeometry(const Dim3& grid, const Dim3& block)
{
    checkedGeometryProduct(grid, "grid");
    checkedGeometryProduct(block, "block");
    const auto blockCount = checkedGeometryProduct(grid, "grid block count");
    if (blockCount > std::numeric_limits<std::uint32_t>::max()
        || blockCount > std::numeric_limits<std::size_t>::max())
        throw std::invalid_argument("grid block count is not representable");
}

std::uint64_t requiredGridCount(std::uint64_t length, std::uint32_t block)
{
    return length / block + (length % block != 0 ? 1 : 0);
}

void requireOneDimensional(const Dim3& grid, const Dim3& block)
{
    if (grid.y != 1 || grid.z != 1 || block.y != 1 || block.z != 1)
        throw std::invalid_argument("workload launch must be one-dimensional");
}

void requireLength(const JsonRequest& request, std::size_t size, const char* name)
{
    if (request.length > std::numeric_limits<std::size_t>::max() || request.length != size)
        throw std::invalid_argument(std::string(name) + " length mismatch");
}

} // namespace

JsonRequest parseJsonRequest(std::string_view json)
{
    if (json.empty()) throw std::invalid_argument("invalid JSON request");
    rapidjson::Document document;
    document.Parse(json.data(), json.size());
    if (document.HasParseError() || !document.IsObject())
        throw std::invalid_argument("invalid JSON request");

    JsonRequest request;
    const auto& workload = requiredMember(document, "workload");
    if (!workload.IsString()) throw std::invalid_argument("workload must be a string");
    const std::string_view workloadText(workload.GetString(), workload.GetStringLength());
    request.workload.assign(workloadText);
    if (request.workload != "vector_add" && request.workload != "vector_mul"
        && request.workload != "reduction" && request.workload != "matrix_mul")
        throw std::invalid_argument("unsupported workload: " + request.workload);

    const auto& launch = requiredMember(document, "launch");
    request.grid = requiredDim3(launch, "grid");
    request.block = requiredDim3(launch, "block");
    validateGeometry(request.grid, request.block);
    const auto& dimensions = requiredMember(document, "dimensions");
    const auto& inputs = requiredMember(document, "inputs");
    if (!dimensions.IsObject() || !inputs.IsObject())
        throw std::invalid_argument("dimensions and inputs must be objects");

    if (request.workload == "matrix_mul")
    {
        request.rows = requiredDimension(dimensions, "rows");
        request.columns = requiredDimension(dimensions, "columns");
        request.inner = requiredDimension(dimensions, "inner");
        requiredArray(inputs, "a", request.a);
        requiredArray(inputs, "b", request.b);
        if (request.block.x != 8 || request.block.y != 8 || request.block.z != 1
            || request.grid.x != requiredGridCount(request.columns, 8)
            || request.grid.y != requiredGridCount(request.rows, 8) || request.grid.z != 1)
            throw std::invalid_argument("matrix launch must use the derived 8x8 geometry");
        const auto aElements = checkedProduct(request.rows, request.inner, "rows*inner");
        const auto bElements = checkedProduct(request.inner, request.columns, "inner*columns");
        const auto cElements = checkedProduct(request.rows, request.columns, "rows*columns");
        checkedAllocationBytes(aElements, "matrix A");
        checkedAllocationBytes(bElements, "matrix B");
        checkedAllocationBytes(cElements, "matrix C");
        if (request.a.size() != aElements || request.b.size() != bElements)
            throw std::invalid_argument("matrix input length mismatch");
    }
    else
    {
        request.length = requiredDimension(dimensions, "length");
        auto& firstInput = request.workload == "reduction" ? request.values : request.a;
        requiredArray(inputs, request.workload == "reduction" ? "values" : "a", firstInput);
        if (request.workload != "reduction") requiredArray(inputs, "b", request.b);
        requireOneDimensional(request.grid, request.block);
        if (request.grid.x != requiredGridCount(request.length, request.block.x))
            throw std::invalid_argument("grid does not exactly cover length");
        if (request.workload == "reduction"
            && (static_cast<std::uint64_t>(request.block.x) + WARP_SIZE - 1) / WARP_SIZE > 32)
            throw std::invalid_argument("reduction block requires more than 32 warps");
        checkedAllocationBytes(request.length, "input");
        const auto outputElements = request.workload == "reduction" ? request.grid.x : request.length;
        checkedAllocationBytes(outputElements, "output");
        requireLength(request, firstInput.size(), request.workload == "reduction" ? "values" : "a");
        if (request.workload != "reduction") requireLength(request, request.b.size(), "b");
    }
    return request;
}

std::string serializeSuccessResponse()
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
    writer.Key("ok");
    writer.Bool(true);
    writer.EndObject();
    return buffer.GetString();
}

std::string serializeVectorSuccessResponse(std::string_view workload,
                                           const std::vector<std::uint32_t>& values,
                                           const PerformanceStats& stats)
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
    writer.Key("ok"); writer.Bool(true);
    writer.Key("workload");
    writer.String(workload.data(), static_cast<rapidjson::SizeType>(workload.size()));
    writer.Key("result"); writer.StartObject();
    writer.Key("values"); writer.StartArray();
    for (const auto value : values) writer.Uint(value);
    writer.EndArray(); writer.EndObject();
    const auto statistics = serializeStatistics(stats);
    writer.Key("statistics");
    writer.RawValue(statistics.c_str(), statistics.size(), rapidjson::kObjectType);
    writer.EndObject();
    return buffer.GetString();
}

std::string serializeReductionSuccessResponse(
    std::string_view workload, const std::vector<std::uint32_t>& blockSums,
    const PerformanceStats& stats)
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject(); writer.Key("ok"); writer.Bool(true);
    writer.Key("workload"); writer.String(workload.data(), static_cast<rapidjson::SizeType>(workload.size()));
    writer.Key("result"); writer.StartObject(); writer.Key("blockSums"); writer.StartArray();
    for (const auto value : blockSums) writer.Uint(value);
    writer.EndArray(); writer.EndObject();
    const auto statistics = serializeStatistics(stats);
    writer.Key("statistics"); writer.RawValue(statistics.c_str(), statistics.size(), rapidjson::kObjectType);
    writer.EndObject();
    return buffer.GetString();
}

std::string serializeErrorResponse(std::string_view code, std::string_view message,
                                   std::string_view field)
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
    writer.Key("ok");
    writer.Bool(false);
    writer.Key("error");
    writer.StartObject();
    writer.Key("code");
    writer.String(code.data(), static_cast<rapidjson::SizeType>(code.size()));
    writer.Key("message");
    writer.String(message.data(), static_cast<rapidjson::SizeType>(message.size()));
    if (!field.empty())
    {
        writer.Key("field");
        writer.String(field.data(), static_cast<rapidjson::SizeType>(field.size()));
    }
    writer.EndObject();
    writer.EndObject();
    return buffer.GetString();
}

std::string serializeStatistics(const PerformanceStats& stats)
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
#define COUNTER(name) writer.Key(#name); writer.Uint64(stats.name)
    COUNTER(instructionsExecuted); COUNTER(laneExecutions); COUNTER(availableLaneOpportunities);
    COUNTER(simulatedCycles); COUNTER(arithmeticInstructions); COUNTER(comparisonInstructions);
    COUNTER(memoryInstructions); COUNTER(controlFlowInstructions);
    COUNTER(synchronizationInstructions); COUNTER(specialRegisterInstructions);
    COUNTER(globalLoadInstructions); COUNTER(globalStoreInstructions);
    COUNTER(globalMemoryBytesRequested); COUNTER(globalMemorySegmentTransactions);
    COUNTER(globalMemoryDistinctRequestedBytes); COUNTER(globalMemoryIdealSegmentTransactions);
    COUNTER(sharedLoadInstructions); COUNTER(sharedStoreInstructions);
    COUNTER(sharedMemoryBankAccesses); COUNTER(sharedMemoryBankRequests);
    COUNTER(sharedMemoryBankConflicts); COUNTER(sharedMemoryBankConflictRequests);
    COUNTER(conditionalBranchInstructions); COUNTER(uniformTakenBranches);
    COUNTER(uniformNotTakenBranches); COUNTER(divergentBranches);
#undef COUNTER
#define PERCENT(name) writer.Key(#name); writer.Double(stats.name())
    PERCENT(warpActiveLaneUtilizationPercent);
    PERCENT(globalMemoryCoalescingEfficiencyPercent);
    PERCENT(sharedMemoryBankConflictRatePercent);
    PERCENT(branchDivergenceRatePercent);
#undef PERCENT
    writer.EndObject();
    return buffer.GetString();
}

} // namespace simtlab
