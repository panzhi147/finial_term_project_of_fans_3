#pragma once

#include "run/logic/core/model/RunState.h"
#include <string>

namespace spire {

class SaveManager {
public:
    /*
        serializeToJson 将单局存档编码为 JSON。
        -run   当前单局状态。
    */
    static std::string serializeToJson(const RunState& run);
    /*
        deserializeFromJson 解析 JSON 并恢复单局存档。
        -jsonText   待读取的 JSON 文本。
        -outRun     接收恢复的单局状态。
        -outError   可选输出，接收失败原因。
        返回 解析成功时为 true。
    */
    static bool deserializeFromJson(const std::string& jsonText, RunState& outRun, std::string* outError = nullptr);

    /*
        saveToFile 将单局存档写入指定文件。
        -run        当前单局状态。
        -filePath   文件路径。
        返回 写入成功时为 true。
    */
    static bool saveToFile(const RunState& run, const std::string& filePath = "save_run.json");
    /*
        loadFromFile 读取并解析单局存档。
        -outRun     接收恢复的单局状态。
        -filePath   文件路径。
        -outError   可选输出，接收失败原因。
        返回 加载成功时为 true。
    */
    static bool loadFromFile(RunState& outRun, const std::string& filePath = "save_run.json", std::string* outError = nullptr);
    /*
        hasSaveFile 检查存档文件能否打开。
        -filePath   文件路径。
        返回 可读取时为 true，未验证存档内容。
    */
    static bool hasSaveFile(const std::string& filePath = "save_run.json");
    /*
        deleteSaveFile 删除指定存档。
        -filePath   文件路径。
    */
    static void deleteSaveFile(const std::string& filePath = "save_run.json");
    /*
        peekSavedRunSummary 读取存档摘要供继续游戏页面显示。
        -filePath   文件路径。
    */
    static std::string peekSavedRunSummary(const std::string& filePath = "save_run.json");
};

} // namespace spire
