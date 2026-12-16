#pragma once

#include <string>
#include <string_view>
namespace simtlab
{

struct JsonRequest
{
    std::string workload;
};

JsonRequest parseJsonRequest(std::string_view json);
std::string serializeSuccessResponse();
std::string serializeErrorResponse(std::string_view code, std::string_view message);

} // namespace simtlab
