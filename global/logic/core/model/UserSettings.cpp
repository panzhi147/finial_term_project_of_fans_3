#include "global/logic/core/model/UserSettings.h"
#include "json/document.h"
#include "json/prettywriter.h"
#include "json/stringbuffer.h"
#include <fstream>
#include <sstream>

namespace spire {

std::string UserSettings::serializeToJson() const {
    rapidjson::StringBuffer sb;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("fullscreen"); w.Bool(fullscreen);
    w.Key("fastMode"); w.Bool(fastMode);
    w.Key("screenShake"); w.Bool(screenShake);
    w.Key("showHoverTooltip"); w.Bool(showHoverTooltip);
    w.Key("cloudServer"); w.String(cloudServer.c_str());
    w.EndObject();
    return sb.GetString();
}

bool UserSettings::deserializeFromJson(const std::string& jsonText) {
    rapidjson::Document doc;
    doc.Parse(jsonText.c_str());
    if (doc.HasParseError() || !doc.IsObject()) {
        return false;
    }
    if (doc.HasMember("fullscreen") && doc["fullscreen"].IsBool()) {
        fullscreen = doc["fullscreen"].GetBool();
    }
    if (doc.HasMember("fastMode") && doc["fastMode"].IsBool()) {
        fastMode = doc["fastMode"].GetBool();
    }
    if (doc.HasMember("screenShake") && doc["screenShake"].IsBool()) {
        screenShake = doc["screenShake"].GetBool();
    }
    if (doc.HasMember("showHoverTooltip") && doc["showHoverTooltip"].IsBool()) {
        showHoverTooltip = doc["showHoverTooltip"].GetBool();
    }
    if (doc.HasMember("cloudServer") && doc["cloudServer"].IsString()) {
        cloudServer = doc["cloudServer"].GetString();
    }
    return true;
}

bool UserSettings::saveToFile(const std::string& filePath) const {
    std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs << serializeToJson();
    return ofs.good();
}

bool UserSettings::loadFromFile(const std::string& filePath) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return deserializeFromJson(ss.str());
}

} // namespace spire
