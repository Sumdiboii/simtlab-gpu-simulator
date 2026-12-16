#include <simtlab/cli_json.hpp>

#include <rapidjson/document.h>

#include <iostream>
#include <stdexcept>
namespace
{

bool validRequest()
{
    return simtlab::parseJsonRequest(R"({"workload":"vector_add"})").workload
        == "vector_add";
}

bool malformedRequest()
{
    try
    {
        simtlab::parseJsonRequest("{\"workload\":");
    }
    catch (const std::invalid_argument&)
    {
        return true;
    }
    return false;
}

bool emptyRequest()
{
    try
    {
        const std::string_view json;
        simtlab::parseJsonRequest(json);
    }
    catch (const std::invalid_argument&)
    {
        return true;
    }
    return false;
}

bool successResponse()
{
    rapidjson::Document document;
    document.Parse(simtlab::serializeSuccessResponse().c_str());
    return !document.HasParseError() && document["ok"].GetBool();
}

bool errorResponse()
{
    rapidjson::Document document;
    document.Parse(simtlab::serializeErrorResponse("invalid_request", "bad input").c_str());
    return !document.HasParseError() && !document["ok"].GetBool()
        && document["error"]["code"] == "invalid_request"
        && document["error"]["message"] == "bad input";
}

} // namespace

int main()
{
    return validRequest() && malformedRequest() && emptyRequest() && successResponse()
        && errorResponse() ? 0 : 1;
}
