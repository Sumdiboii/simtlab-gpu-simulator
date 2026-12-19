#include <simtlab/cli_json.hpp>

#include <rapidjson/document.h>

#include <array>
#include <cmath>
#include <initializer_list>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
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
    const auto maxReductionBlock = parseJsonRequest(
        R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":1024,"y":1,"z":1}},"dimensions":{"length":1},"inputs":{"values":[7]}})");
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
        && matrix.b == std::vector<std::uint32_t>{3}
        && maxReductionBlock.workload == "reduction"
        && maxReductionBlock.block.x == 1024
        && maxReductionBlock.values == std::vector<std::uint32_t>{7};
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
        && rejects(R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":1025,"y":1,"z":1}},"dimensions":{"length":1},"inputs":{"values":[7]}})")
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

constexpr std::array<const char*, 26> kStatisticCounterNames = {
    "instructionsExecuted", "laneExecutions", "availableLaneOpportunities", "simulatedCycles",
    "arithmeticInstructions", "comparisonInstructions", "memoryInstructions", "controlFlowInstructions",
    "synchronizationInstructions", "specialRegisterInstructions", "globalLoadInstructions",
    "globalStoreInstructions", "globalMemoryBytesRequested", "globalMemorySegmentTransactions",
    "globalMemoryDistinctRequestedBytes", "globalMemoryIdealSegmentTransactions", "sharedLoadInstructions",
    "sharedStoreInstructions", "sharedMemoryBankAccesses", "sharedMemoryBankRequests",
    "sharedMemoryBankConflicts", "sharedMemoryBankConflictRequests", "conditionalBranchInstructions",
    "uniformTakenBranches", "uniformNotTakenBranches", "divergentBranches"};

constexpr std::array<const char*, 4> kStatisticPercentageNames = {
    "warpActiveLaneUtilizationPercent", "globalMemoryCoalescingEfficiencyPercent",
    "sharedMemoryBankConflictRatePercent", "branchDivergenceRatePercent"};

bool hasValidStatisticsSchema(const rapidjson::Value& statistics)
{
    if (!statistics.IsObject()
        || statistics.MemberCount()
            != kStatisticCounterNames.size() + kStatisticPercentageNames.size())
        return false;
    for (const auto* name : kStatisticCounterNames)
        if (!statistics.HasMember(name) || !statistics[name].IsUint64()) return false;
    for (const auto* name : kStatisticPercentageNames)
    {
        if (!statistics.HasMember(name) || !statistics[name].IsNumber()) return false;
        const double value = statistics[name].GetDouble();
        if (!std::isfinite(value) || value < 0.0 || value > 100.0) return false;
    }
    return statistics["instructionsExecuted"].GetUint64() > 0
        && statistics["simulatedCycles"].GetUint64() > 0;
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
    if (document.HasParseError() || !document.IsObject()) return false;
    for (std::size_t i = 0; i < kStatisticCounterNames.size(); ++i)
        if (!document.HasMember(kStatisticCounterNames[i]) || !document[kStatisticCounterNames[i]].IsUint64()
            || document[kStatisticCounterNames[i]].GetUint64() != values[i]) return false;
    simtlab::PerformanceStats zero;
    rapidjson::Document zeroDocument;
    zeroDocument.Parse(simtlab::serializeStatistics(zero).c_str());
    if (!zeroDocument.IsObject()) return false;
    for (const auto* name : kStatisticCounterNames)
        if (!zeroDocument.HasMember(name) || !zeroDocument[name].IsUint64()
            || zeroDocument[name].GetUint64() != 0) return false;
    const std::array<double, 4> percentageValues = {200.0 / 3.0, 50.0, 25.0, 50.0};
    for (std::size_t i = 0; i < kStatisticPercentageNames.size(); ++i)
        if (!document.HasMember(kStatisticPercentageNames[i]) || !document[kStatisticPercentageNames[i]].IsNumber()
            || document[kStatisticPercentageNames[i]].GetDouble() != percentageValues[i]) return false;
    for (const auto* name : kStatisticPercentageNames)
        if (!zeroDocument.HasMember(name) || !zeroDocument[name].IsNumber()
            || zeroDocument[name].GetDouble() != 0.0) return false;
    return true;
}

struct ProcessResult
{
    int exitCode = -1;
    std::string output;
    std::string diagnostics;
};

ProcessResult runSimulator(const char* executable, std::string_view input)
{
    int inputPipe[2] = {-1, -1};
    int outputPipe[2] = {-1, -1};
    int errorPipe[2] = {-1, -1};
    if (pipe(inputPipe) != 0)
        return {};
    if (pipe(outputPipe) != 0)
    {
        close(inputPipe[0]); close(inputPipe[1]);
        return {};
    }
    if (pipe(errorPipe) != 0)
    {
        close(inputPipe[0]); close(inputPipe[1]);
        close(outputPipe[0]); close(outputPipe[1]);
        return {};
    }
    const auto child = fork();
    if (child == 0)
    {
        if (dup2(inputPipe[0], STDIN_FILENO) == -1) _exit(126);
        if (dup2(outputPipe[1], STDOUT_FILENO) == -1) _exit(126);
        if (dup2(errorPipe[1], STDERR_FILENO) == -1) _exit(126);
        close(inputPipe[0]); close(inputPipe[1]); close(outputPipe[0]); close(outputPipe[1]);
        close(errorPipe[0]); close(errorPipe[1]);
        execl(executable, executable, nullptr);
        _exit(127);
    }
    if (child == -1)
    {
        close(inputPipe[0]); close(inputPipe[1]);
        close(outputPipe[0]); close(outputPipe[1]);
        close(errorPipe[0]); close(errorPipe[1]);
        return {};
    }
    close(inputPipe[0]); close(outputPipe[1]); close(errorPipe[1]);
    const auto* bytes = input.data();
    auto remaining = input.size();
    while (remaining != 0)
    {
        const auto written = write(inputPipe[1], bytes, remaining);
        if (written <= 0) break;
        bytes += written;
        remaining -= static_cast<std::size_t>(written);
    }
    close(inputPipe[1]);
    ProcessResult result;
    char buffer[256];
    ssize_t count;
    while ((count = read(outputPipe[0], buffer, sizeof(buffer))) > 0)
        result.output.append(buffer, static_cast<std::size_t>(count));
    while ((count = read(errorPipe[0], buffer, sizeof(buffer))) > 0)
        result.diagnostics.append(buffer, static_cast<std::size_t>(count));
    close(outputPipe[0]); close(errorPipe[0]);
    int status = 0;
    if (waitpid(child, &status, 0) > 0 && WIFEXITED(status)) result.exitCode = WEXITSTATUS(status);
    return result;
}

bool hasSingleLineJsonOutput(const ProcessResult& result, int exitCode,
                              bool expectDiagnostics = false)
{
    const bool diagnosticsOk = expectDiagnostics ? !result.diagnostics.empty()
                                                 : result.diagnostics.empty();
    return result.exitCode == exitCode && diagnosticsOk && !result.output.empty()
        && result.output.back() == '\n'
        && result.output.find('\n') == result.output.size() - 1;
}

bool responseIs(const ProcessResult& result, int exitCode, const char* errorCode,
                bool expectDiagnostics = false)
{
    if (!hasSingleLineJsonOutput(result, exitCode, expectDiagnostics)) return false;
    rapidjson::Document response;
    response.Parse(result.output.data(), result.output.size() - 1);
    if (response.HasParseError() || !response.IsObject() || !response.HasMember("ok")
        || !response["ok"].IsBool() || response["ok"].GetBool()
        || !response.HasMember("error") || !response["error"].IsObject()
        || !response["error"].HasMember("code")
        || !response["error"]["code"].IsString()
        || !response["error"].HasMember("message")
        || !response["error"]["message"].IsString()
        || response["error"]["message"].GetStringLength() == 0) return false;
    return response["error"]["code"].GetString() == std::string_view(errorCode);
}

bool successResponseIs(const ProcessResult& result, const char* workload,
                       std::initializer_list<std::uint32_t> expectedValues)
{
    if (!hasSingleLineJsonOutput(result, 0)) return false;
    rapidjson::Document response;
    response.Parse(result.output.data(), result.output.size() - 1);
    if (response.HasParseError() || !response.IsObject() || !response.HasMember("ok")
        || !response["ok"].IsBool() || !response["ok"].GetBool()
        || !response.HasMember("workload") || !response["workload"].IsString()
        || response["workload"].GetString() != std::string_view(workload)
        || !response.HasMember("result") || !response["result"].IsObject()
        || !response["result"].HasMember("values")
        || !response["result"]["values"].IsArray()
        || !response.HasMember("statistics")
        || !hasValidStatisticsSchema(response["statistics"])) return false;
    const auto& values = response["result"]["values"];
    if (values.Size() != expectedValues.size()) return false;
    std::size_t index = 0;
    for (const auto expected : expectedValues)
    {
        const auto position = static_cast<rapidjson::SizeType>(index++);
        if (!values[position].IsUint() || values[position].GetUint() != expected)
            return false;
    }
    return true;
}

bool reductionResponseIs(const ProcessResult& result,
                         std::initializer_list<std::uint32_t> expectedSums)
{
    if (!hasSingleLineJsonOutput(result, 0)) return false;
    rapidjson::Document response;
    response.Parse(result.output.data(), result.output.size() - 1);
    if (response.HasParseError() || !response.IsObject() || !response.HasMember("ok")
        || !response["ok"].IsBool() || !response["ok"].GetBool()
        || !response.HasMember("workload") || response["workload"] != "reduction"
        || !response.HasMember("result") || !response["result"].IsObject()
        || !response["result"].HasMember("blockSums")
        || !response["result"]["blockSums"].IsArray()
        || !response.HasMember("statistics")
        || !hasValidStatisticsSchema(response["statistics"])) return false;
    const auto& sums = response["result"]["blockSums"];
    if (sums.Size() != expectedSums.size()) return false;
    std::size_t index = 0;
    for (const auto expected : expectedSums)
    {
        const auto position = static_cast<rapidjson::SizeType>(index++);
        if (!sums[position].IsUint() || sums[position].GetUint() != expected) return false;
    }
    return true;
}

std::string repeatedOnesArray(std::size_t count)
{
    std::string json = "[";
    for (std::size_t i = 0; i < count; ++i)
    {
        if (i != 0) json += ',';
        json += '1';
    }
    json += ']';
    return json;
}

bool executableProtocol(const char* executable)
{
    const std::string_view valid = R"({"workload":"vector_add",
"launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},
"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})";
    const auto split = runSimulator(executable, valid);
    if (!successResponseIs(split, "vector_add", {4, 6})) return false;
    const auto trailingWhitespace = runSimulator(executable, std::string(valid) + "\n  \n");
    if (!successResponseIs(trailingWhitespace, "vector_add", {4, 6})) return false;

    const auto vectorAddWrap = runSimulator(executable,
        R"({"workload":"vector_add","launch":{"grid":{"x":3,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":5},"inputs":{"a":[0,4294967295,10,20,4294967295],"b":[4294967295,2,30,40,1]}})");
    if (!successResponseIs(vectorAddWrap, "vector_add", {4294967295u, 1u, 40u, 60u, 0u}))
        return false;

    const auto multiply = runSimulator(executable,
        R"({"workload":"vector_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})");
    if (!successResponseIs(multiply, "vector_mul", {3, 8})) return false;
    const auto vectorMulWrap = runSimulator(executable,
        R"({"workload":"vector_mul","launch":{"grid":{"x":3,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":5},"inputs":{"a":[65536,4294967295,0,3,7],"b":[65536,2,4294967295,5,9]}})");
    if (!successResponseIs(vectorMulWrap, "vector_mul", {0u, 4294967294u, 0u, 15u, 63u}))
        return false;

    const auto reduction = runSimulator(executable,
        R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"values":[1,2]}})");
    if (!reductionResponseIs(reduction, {3})) return false;
    const auto multiBlockReduction = runSimulator(executable,
        R"({"workload":"reduction","launch":{"grid":{"x":3,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":5},"inputs":{"values":[10,20,30,40,4294967295]}})");
    if (!reductionResponseIs(multiBlockReduction, {30u, 70u, 4294967295u})) return false;
    const auto multiWarpReduction = runSimulator(executable,
        std::string(R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":35,"y":1,"z":1}},"dimensions":{"length":35},"inputs":{"values":)")
        + repeatedOnesArray(35) + "}}");
    if (!reductionResponseIs(multiWarpReduction, {35u})) return false;

    const auto matrix = runSimulator(executable,
        R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":1,"columns":1,"inner":1},"inputs":{"a":[2],"b":[3]}})");
    if (!successResponseIs(matrix, "matrix_mul", {6})) return false;
    const auto rectangularMatrix = runSimulator(executable,
        R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":2,"columns":3,"inner":2},"inputs":{"a":[1,2,3,4],"b":[5,6,7,8,9,10]}})");
    if (!successResponseIs(rectangularMatrix, "matrix_mul", {21u, 24u, 27u, 47u, 54u, 61u}))
        return false;
    const auto multiBlockMatrix = runSimulator(executable,
        std::string(R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":2,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":9,"columns":2,"inner":2},"inputs":{"a":)")
        + repeatedOnesArray(18) + R"(,"b":[1,2,3,4]}})");
    if (!successResponseIs(multiBlockMatrix, "matrix_mul",
                           {4u, 6u, 4u, 6u, 4u, 6u, 4u, 6u, 4u, 6u, 4u, 6u, 4u, 6u, 4u, 6u, 4u, 6u}))
        return false;

    const std::array<std::string_view, 12> invalidRequests = {
        std::string_view{},
        std::string_view("{\"workload\":"),
        std::string_view("{\"workload\":\"unknown\"}"),
        std::string_view(R"({"workload":"vector_add","launch":{"grid":{"x":2,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})"),
        std::string_view(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":2,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1,2],"b":[3,4]}})"),
        std::string_view(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[1],"b":[3,4]}})"),
        std::string_view(R"({"workload":"vector_add","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"a":[4294967296,2],"b":[3,4]}})"),
        std::string_view(R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":2,"y":1,"z":1}},"dimensions":{"length":2},"inputs":{"values":[1]}})"),
        std::string_view(R"({"workload":"reduction","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":1025,"y":1,"z":1}},"dimensions":{"length":1},"inputs":{"values":[42]}})"),
        std::string_view(R"({"workload":"matrix_mul","launch":{"grid":{"x":2,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":1,"columns":1,"inner":1},"inputs":{"a":[2],"b":[3]}})"),
        std::string_view(R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":4,"y":8,"z":1}},"dimensions":{"rows":1,"columns":1,"inner":1},"inputs":{"a":[2],"b":[3]}})"),
        std::string_view(R"({"workload":"matrix_mul","launch":{"grid":{"x":1,"y":1,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":2,"columns":1,"inner":1},"inputs":{"a":[2],"b":[3]}})"),
    };
    for (const auto input : invalidRequests)
        if (!responseIs(runSimulator(executable, input), 2, "invalid_request")) return false;

    const std::string trailingInput = std::string(valid) + "{}";
    if (!responseIs(runSimulator(executable, trailingInput), 2, "invalid_request")) return false;

    const std::string ones = repeatedOnesArray(32768);
    const std::string executionErrorInput =
        R"({"workload":"matrix_mul","launch":{"grid":{"x":4096,"y":4096,"z":1},"block":{"x":8,"y":8,"z":1}},"dimensions":{"rows":32768,"columns":32768,"inner":1},"inputs":{"a":)"
        + ones + R"(,"b":)" + ones + "}}";
    const auto executionError = runSimulator(executable, executionErrorInput);
    return responseIs(executionError, 3, "execution_error", true)
        && executionError.diagnostics.find("combined matrix allocations exceed the global address space")
            != std::string::npos;
}

} // namespace

int main(int argc, char** argv)
{
    const auto protocolTests = validRequests() && requestValidation() && malformedAndEmptyRequests()
        && basicResponses() && statisticsResponse();
    if (argc == 1) return protocolTests ? 0 : 1;
    return protocolTests && executableProtocol(argv[1]) ? 0 : 1;
}
