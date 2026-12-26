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

    /*
        serializeToJson 将用户设置编码为 JSON。
    */
    std::string serializeToJson() const;
    /*
        deserializeFromJson 解析 JSON 并恢复用户设置。
        -jsonText   待读取的 JSON 文本。
        返回 解析成功时为 true。
    */
    bool deserializeFromJson(const std::string& jsonText);

    /*
        saveToFile 将用户设置写入指定文件。
        -filePath   文件路径。
        返回 写入成功时为 true。
    */
    bool saveToFile(const std::string& filePath = "settings.json") const;
    /*
        loadFromFile 读取并解析用户设置。
        -filePath   文件路径。
        返回 加载成功时为 true。
    */
    bool loadFromFile(const std::string& filePath = "settings.json");
};

} // namespace spire
