#pragma once

#include "run/logic/core/model/RunState.h"
#include <string>

namespace spire {

class SaveManager {
public:
    static std::string serializeToJson(const RunState& run);
    static bool deserializeFromJson(const std::string& jsonText, RunState& outRun, std::string* outError = nullptr);

    static bool saveToFile(const RunState& run, const std::string& filePath = "save_run.json");
    static bool loadFromFile(RunState& outRun, const std::string& filePath = "save_run.json", std::string* outError = nullptr);
    static bool hasSaveFile(const std::string& filePath = "save_run.json");
    static void deleteSaveFile(const std::string& filePath = "save_run.json");
    static std::string peekSavedRunSummary(const std::string& filePath = "save_run.json");
};

} // namespace spire
