#include <simtlab/cli_json.hpp>

#include <rapidjson/document.h>

#include <array>
#include <stdexcept>
#include <string_view>
#include <vector>
namespace
{

using simtlab::parseJsonRequest;

bool validRequests()
{
    const auto add = parseJsonRequest(
        R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})");
    const auto multiply = parseJsonRequest(
        R"({"workload":"vector_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})");
    const auto reduction = parseJsonRequest(
        R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"values":[1,2]}})");
    const auto matrix = parseJsonRequest(
        R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":1,"columns":1,"inner":1},"inputs":{"a":[2],"b":[3]}})");
    return add.workload == "vector_add" && add.grid.x == 1 && add.grid.y == 1
        && add.grid.z == 1 && add.block.x == 2 && add.block.y == 1 && add.block.z == 1
        && add.length == 2 && add.a == std::vector<std::uint32_t>{1, 2}
        && add.b == std::vector<std::uint32_t>{3, 4}
        && multiply.workload == "vector_mul" && multiply.grid.x == 1
        && multiply.grid.y == 1 && multiply.grid.z == 1 && multiply.block.x == 2
        && multiply.block.y == 1 && multiply.block.z == 1 && multiply.length == 2
        && multiply.a == std::vector<std::uint32_t>{1, 2}
        && multiply.b == std::vector<std::uint32_t>{3, 4}
        && reduction.workload == "reduction" && reduction.grid.x == 1
        && reduction.grid.y == 1 && reduction.grid.z == 1 && reduction.block.x == 2
        && reduction.block.y == 1 && reduction.block.z == 1 && reduction.length == 2
        && reduction.values == std::vector<std::uint32_t>{1, 2}
        && matrix.workload == "matrix_mul" && matrix.grid.x == 1 && matrix.grid.y == 1
        && matrix.grid.z == 1 && matrix.block.x == 8 && matrix.block.y == 8
        && matrix.block.z == 1 && matrix.rows == 1 && matrix.columns == 1
        && matrix.inner == 1 && matrix.a == std::vector<std::uint32_t>{2}
        && matrix.b == std::vector<std::uint32_t>{3};
}

bool rejects(std::string_view json)
{
    try
    {
        parseJsonRequest(json);
    }
    catch (const std::invalid_argument&)
    {
        return true;
    }
    return false;
}

bool requestValidation()
{
    return rejects("{\"workload\":\"vector_add\"}")
        && rejects(R"({"workload":"vector_add","dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2}})")
        && rejects(R"({"workload":"unknown","launch":{},"dimensions":{},"inputs":{}})")
        && rejects(R"({"workload":7,"launch":{},"dimensions":{},"inputs":{}})")
        && rejects(R"({"workload":"vector_add","launch":7,"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":[],"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":7},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":[],"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":[]})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":["bad",2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[-1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1.5,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":0,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":0,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":"1","y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":-1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1.5,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":4294967296,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[4294967296,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":2,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"reduction","launch":{"grid":{"x":2,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"values":[1,2]}})")
        && rejects(R"({"workload":"matrix_mul","launch":{"grid":{"x":2,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":1,"columns":1,"inner":1},"inputs":{"a":[2],"b":[3]}})")
        && rejects(R"({"workload":"vector_add\u0000suffix","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":4294967295,"y":2,"z":1},"block":{"x":1,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":4294967295,"y":4294967295,"z":4294967295},"block":{"x":1,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":4294967295,"y":4294967295,"z":4294967295}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":4294967295,"y":1,"z":1}},"dimensions":{"length":4294967295},"inputs":{"a":[],"b":[]}})")
        && rejects(R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":2,"columns":1,"inner":18446744073709551615},"inputs":{"a":[],"b":[]}})")
        && rejects(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":0},"inputs":{"a":[],"b":[]}})")
        && rejects(R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":2,"columns":1,"inner":1},"inputs":{"a":[2],"b":[3]}})");
}

bool malformedAndEmptyRequests()
{
    if (!rejects("{\"workload\":")) return false;
    const std::string_view empty;
    return rejects(empty);
}

bool basicResponses()
{
    rapidjson::Document success;
    success.Parse(simtlab::serializeSuccessResponse().c_str());
    rapidjson::Document error;
    error.Parse(simtlab::serializeErrorResponse("invalid_request", "bad input").c_str());
    return !success.HasParseError() && success["ok"].GetBool()
        && !error.HasParseError() && !error["ok"].GetBool()
        && error["error"]["code"] == "invalid_request"
        && error["error"]["message"] == "bad input";
}

bool statisticsResponse()
{
    simtlab::PerformanceStats stats;
    const std::array<simtlab::PerformanceStats::Counter, 26> values = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 2, 15, 1,
        17, 18, 19, 4, 21, 1, 2, 24, 25, 1};
    stats.instructionsExecuted = values[0]; stats.laneExecutions = values[1];
    stats.availableLaneOpportunities = values[2]; stats.simulatedCycles = values[3];
    stats.arithmeticInstructions = values[4]; stats.comparisonInstructions = values[5];
    stats.memoryInstructions = values[6]; stats.controlFlowInstructions = values[7];
    stats.synchronizationInstructions = values[8]; stats.specialRegisterInstructions = values[9];
    stats.globalLoadInstructions = values[10]; stats.globalStoreInstructions = values[11];
    stats.globalMemoryBytesRequested = values[12]; stats.globalMemorySegmentTransactions = values[13];
    stats.globalMemoryDistinctRequestedBytes = values[14]; stats.globalMemoryIdealSegmentTransactions = values[15];
    stats.sharedLoadInstructions = values[16]; stats.sharedStoreInstructions = values[17];
    stats.sharedMemoryBankAccesses = values[18]; stats.sharedMemoryBankRequests = values[19];
    stats.sharedMemoryBankConflicts = values[20]; stats.sharedMemoryBankConflictRequests = values[21];
    stats.conditionalBranchInstructions = values[22]; stats.uniformTakenBranches = values[23];
    stats.uniformNotTakenBranches = values[24]; stats.divergentBranches = values[25];
    rapidjson::Document document;
    document.Parse(simtlab::serializeStatistics(stats).c_str());
    const std::array<const char*, 26> names = {
        "instructionsExecuted", "laneExecutions", "availableLaneOpportunities", "simulatedCycles",
        "arithmeticInstructions", "comparisonInstructions", "memoryInstructions", "controlFlowInstructions",
        "synchronizationInstructions", "specialRegisterInstructions", "globalLoadInstructions",
        "globalStoreInstructions", "globalMemoryBytesRequested", "globalMemorySegmentTransactions",
        "globalMemoryDistinctRequestedBytes", "globalMemoryIdealSegmentTransactions", "sharedLoadInstructions",
        "sharedStoreInstructions", "sharedMemoryBankAccesses", "sharedMemoryBankRequests",
        "sharedMemoryBankConflicts", "sharedMemoryBankConflictRequests", "conditionalBranchInstructions",
        "uniformTakenBranches", "uniformNotTakenBranches", "divergentBranches"};
    if (document.HasParseError() || !document.IsObject()) return false;
    for (std::size_t i = 0; i < names.size(); ++i)
        if (!document.HasMember(names[i]) || !document[names[i]].IsUint64()
            || document[names[i]].GetUint64() != values[i]) return false;
    simtlab::PerformanceStats zero;
    rapidjson::Document zeroDocument;
    zeroDocument.Parse(simtlab::serializeStatistics(zero).c_str());
    if (!zeroDocument.IsObject()) return false;
    for (const auto* name : names)
        if (!zeroDocument.HasMember(name) || !zeroDocument[name].IsUint64()
            || zeroDocument[name].GetUint64() != 0) return false;
    const std::array<const char*, 4> percentageNames = {
        "warpActiveLaneUtilizationPercent", "globalMemoryCoalescingEfficiencyPercent",
        "sharedMemoryBankConflictRatePercent", "branchDivergenceRatePercent"};
    const std::array<double, 4> percentageValues = {200.0 / 3.0, 50.0, 25.0, 50.0};
    for (std::size_t i = 0; i < percentageNames.size(); ++i)
        if (!document.HasMember(percentageNames[i]) || !document[percentageNames[i]].IsNumber()
            || document[percentageNames[i]].GetDouble() != percentageValues[i]) return false;
    for (const auto* name : percentageNames)
        if (!zeroDocument.HasMember(name) || !zeroDocument[name].IsNumber()
            || zeroDocument[name].GetDouble() != 0.0) return false;
    return true;
}

} // namespace

int main()
{
    return validRequests() && requestValidation() && malformedAndEmptyRequests()
        && basicResponses() && statisticsResponse() ? 0 : 1;
}
