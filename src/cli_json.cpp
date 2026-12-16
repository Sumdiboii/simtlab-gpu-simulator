#include <simtlab/cli_json.hpp>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <stdexcept>
namespace simtlab
{

JsonRequest parseJsonRequest(std::string_view json)
{
    if (json.empty()) throw std::invalid_argument("invalid JSON request");
    rapidjson::Document document;
    document.Parse(json.data(), json.size());
    if (document.HasParseError() || !document.IsObject())
        throw std::invalid_argument("invalid JSON request");

    JsonRequest request;
    if (document.HasMember("workload") && document["workload"].IsString())
        request.workload = document["workload"].GetString();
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

std::string serializeErrorResponse(std::string_view code, std::string_view message)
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
    writer.EndObject();
    writer.EndObject();
    return buffer.GetString();
}

} // namespace simtlab
