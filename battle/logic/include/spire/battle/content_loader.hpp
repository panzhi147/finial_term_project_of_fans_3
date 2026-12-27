#pragma once

#include "battle_layer_api.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace spire::battle {

/// 角色初始预设（从 characters.json 加载，不硬编码在 C++ 源码中）。
struct CharacterPreset {
    std::string id;
    std::string nameKey;
    std::int32_t maxHp{80};
    std::int32_t maxEnergy{3};
    std::vector<RelicId> startingRelics;
    std::vector<CardId> startingDeck;
    std::vector<PotionId> startingPotions;
    std::string name, sprite, heroClass;
};

/// 外部数据加载器：从指定目录读取 cards.json / monsters.json / relics.json /
/// potions.json / events.json / encounters.json / characters.json。
class ContentLoader {
public:
    /// 从目录加载全部配置；若任一核心文件缺失或解析失败返回 false。
    static bool loadFromDirectory(
        const std::string& dataDir,
        ContentRegistry& outRegistry,
        std::unordered_map<std::string, CharacterPreset>& outCharacters,
        std::string* outError = nullptr);

    /// 桌面单局从通过校验的战斗内容库初始化原生数据库。仅在主菜单调用。
    static void installCampaignContent(const ContentRegistry& source);

    /// 根据角色预设构建战前快照（供 Run 层或测试使用）。
    static BattleSnapshot buildSnapshotFromPreset(
        const CharacterPreset& preset,
        EntityId entityId = 1);
};

} // namespace spire::battle
