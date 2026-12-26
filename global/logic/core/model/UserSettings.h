#pragma once

#include <string>
#include "core/multiplayer/MultiplayerTypes.h"

namespace spire {

// Optional public relay offered by MySpire v2.4.1.
inline constexpr const char* kMySpireCloudServerAddress = "47.111.227.221:27555";

struct UserSettings {
    bool fullscreen = false;
    bool fastMode = false;
    bool screenShake = true;
    bool showHoverTooltip = true;
    std::string cloudServer = kDefaultCloudServerAddress;

    std::string serializeToJson() const;
    bool deserializeFromJson(const std::string& jsonText);

    bool saveToFile(const std::string& filePath = "settings.json") const;
    bool loadFromFile(const std::string& filePath = "settings.json");
};

} // namespace spire
