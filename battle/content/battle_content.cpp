#include "battle_content_api.hpp"

#include <cassert>
#include <vector>

namespace spire::battle::content {
namespace {

const std::vector<CharacterDefView>& CharacterTable() {
    static const std::vector<CharacterDefView> kTable = {
        CharacterDefView{
            kCharacterIronclad,
            "character.ironclad.name",
            "character.ironclad.desc",
            "character.ironclad.portrait",
            80,
            {kCardStrike, kCardStrike, kCardStrike, kCardStrike, kCardStrike,
             kCardDefend, kCardDefend, kCardDefend, kCardDefend, kCardBash},
            {kRelicBurningBlood},
            "mechanic.ironclad.name",
            "mechanic.ironclad.desc",
        },
        CharacterDefView{
            kCharacterSilent,
            "character.silent.name",
            "character.silent.desc",
            "character.silent.portrait",
            70,
            {kCardStrike, kCardStrike, kCardStrike, kCardStrike, kCardStrike,
             kCardDefend, kCardDefend, kCardDefend, kCardDefend,
             kCardDefend, kCardNeutralize, kCardSurvivor},
            {kRelicRingOfSnake},
            "mechanic.silent.name",
            "mechanic.silent.desc",
        },
    };
    return kTable;
}

const std::vector<CardDefView>& CardTable() {
    static const std::vector<CardDefView> kTable = {
        CardDefView{
            kCardStrike,
            kNoCharacter,
            CardCategory::General,
            CardType::Attack,
            TargetType::SingleEnemy,
            Rarity::Basic,
            1,
            1,
            "card.strike.name",
            "card.strike.desc",
            "card.strike.desc.upgraded",
            "card.strike.art",
            {CardEffectView{kEffectDamage, 6, 0, 0, 0}},
            {CardEffectView{kEffectDamage, 9, 0, 0, 0}},
        },
        CardDefView{
            kCardDefend,
            kNoCharacter,
            CardCategory::General,
            CardType::Skill,
            TargetType::Self,
            Rarity::Basic,
            1,
            1,
            "card.defend.name",
            "card.defend.desc",
            "card.defend.desc.upgraded",
            "card.defend.art",
            {CardEffectView{kEffectGainBlock, 5, 0, 0, 0}},
            {CardEffectView{kEffectGainBlock, 8, 0, 0, 0}},
        },
        CardDefView{
            kCardBash,
            kCharacterIronclad,
            CardCategory::CharacterSpecific,
            CardType::Attack,
            TargetType::SingleEnemy,
            Rarity::Basic,
            2,
            2,
            "card.bash.name",
            "card.bash.desc",
            "card.bash.desc.upgraded",
            "card.bash.art",
            {CardEffectView{kEffectDamage, 8, 0, 0, 0},
             CardEffectView{kEffectApplyStatus, 2, 0, kStatusVulnerable, 0}},
            {CardEffectView{kEffectDamage, 10, 0, 0, 0},
             CardEffectView{kEffectApplyStatus, 3, 0, kStatusVulnerable, 0}},
        },
        CardDefView{
            kCardNeutralize,
            kCharacterSilent,
            CardCategory::CharacterSpecific,
            CardType::Attack,
            TargetType::SingleEnemy,
            Rarity::Basic,
            0,
            0,
            "card.neutralize.name",
            "card.neutralize.desc",
            "card.neutralize.desc.upgraded",
            "card.neutralize.art",
            {CardEffectView{kEffectDamage, 3, 0, 0, 0},
             CardEffectView{kEffectApplyStatus, 1, 0, kStatusWeak, 0}},
            {CardEffectView{kEffectDamage, 4, 0, 0, 0},
             CardEffectView{kEffectApplyStatus, 2, 0, kStatusWeak, 0}},
        },
        CardDefView{
            kCardSurvivor,
            kCharacterSilent,
            CardCategory::CharacterSpecific,
            CardType::Skill,
            TargetType::Self,
            Rarity::Basic,
            1,
            1,
            "card.survivor.name",
            "card.survivor.desc",
            "card.survivor.desc.upgraded",
            "card.survivor.art",
            {CardEffectView{kEffectGainBlock, 8, 0, 0, 0}},
            {CardEffectView{kEffectGainBlock, 11, 0, 0, 0}},
        },
        CardDefView{
            kCardSwiftStrike,
            kNoCharacter,
            CardCategory::General,
            CardType::Attack,
            TargetType::SingleEnemy,
            Rarity::Common,
            0,
            0,
            "card.swift_strike.name",
            "card.swift_strike.desc",
            "card.swift_strike.desc.upgraded",
            "card.swift_strike.art",
            {CardEffectView{kEffectDamage, 7, 0, 0, 0}},
            {CardEffectView{kEffectDamage, 10, 0, 0, 0}},
        },
        CardDefView{
            kCardSlimed,
            kNoCharacter,
            CardCategory::Special,
            CardType::Status,
            TargetType::None,
            Rarity::Special,
            1,
            1,
            "card.slimed.name",
            "card.slimed.desc",
            "card.slimed.desc.upgraded",
            "card.slimed.art",
            {},
            {},
        },
        CardDefView{
            kCardRegret,
            kNoCharacter,
            CardCategory::Special,
            CardType::Curse,
            TargetType::None,
            Rarity::Special,
            -1,
            -1,
            "card.regret.name",
            "card.regret.desc",
            "card.regret.desc.upgraded",
            "card.regret.art",
            {},
            {},
        },
    };
    return kTable;
}

const CharacterDefView* FindCharacter(CharacterId id) {
    for (const CharacterDefView& def : CharacterTable()) {
        if (def.id == id) return &def;
    }
    return nullptr;
}

const CardDefView* FindCard(CardId id) {
    for (const CardDefView& def : CardTable()) {
        if (def.id == id) return &def;
    }
    return nullptr;
}

class PlaceholderContentCatalog final : public IContentCatalog {
public:
    std::vector<CharacterId> playableCharacters() const override {
        std::vector<CharacterId> ids;
        for (const CharacterDefView& def : CharacterTable()) {
            ids.push_back(def.id);
        }
        return ids;
    }

    const CharacterDefView& character(CharacterId id) const override {
        const CharacterDefView* def = FindCharacter(id);
        assert(def != nullptr);
        return def != nullptr ? *def : CharacterTable().front();
    }

    const CardDefView& card(CardId id) const override {
        const CardDefView* def = FindCard(id);
        assert(def != nullptr);
        return def != nullptr ? *def : CardTable().front();
    }

    const CardDefView* findCard(CardId id) const override {
        return FindCard(id);
    }

    std::vector<CardId> getGeneralCards() const override {
        std::vector<CardId> ids;
        for (const CardDefView& def : CardTable()) {
            if (def.category == CardCategory::General) {
                ids.push_back(def.id);
            }
        }
        return ids;
    }

    std::vector<CardId> getCharacterCards(CharacterId character) const override {
        std::vector<CardId> ids;
        for (const CardDefView& def : CardTable()) {
            if (def.category == CardCategory::CharacterSpecific &&
                def.owner == character) {
                ids.push_back(def.id);
            }
        }
        return ids;
    }

    std::vector<CardId> getSpecialCards() const override {
        std::vector<CardId> ids;
        for (const CardDefView& def : CardTable()) {
            if (def.category == CardCategory::Special) {
                ids.push_back(def.id);
            }
        }
        return ids;
    }

    std::vector<CardId> getCardsForCharacter(CharacterId character,
                                             bool includeGeneral) const override {
        std::vector<CardId> ids;
        for (const CardDefView& def : CardTable()) {
            if (def.category == CardCategory::Special) continue;
            const bool isOwnedCard =
                def.category == CardCategory::CharacterSpecific &&
                def.owner == character;
            const bool isGeneral =
                includeGeneral && def.category == CardCategory::General;
            if (isOwnedCard || isGeneral) {
                ids.push_back(def.id);
            }
        }
        return ids;
    }
};

}  // namespace

const IContentCatalog& placeholderContentCatalog() {
    static const PlaceholderContentCatalog kCatalog;
    return kCatalog;
}

}  // namespace spire::battle::content
