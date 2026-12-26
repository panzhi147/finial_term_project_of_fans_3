#include "catalog.hpp"
#include "core/model/DeveloperApi.h"

namespace spire::battle::detail {
using NativeTarget = ::spire::TargetType;
using Op = EffectLibrary::Op;

TargetType publicTarget(NativeTarget t) {
    switch (t) {
        case NativeTarget::SingleEnemy: return TargetType::SingleEnemy;
        case NativeTarget::AllEnemies: return TargetType::AllEnemies;
        case NativeTarget::Self: return TargetType::Self;
        case NativeTarget::SingleAlly: return TargetType::SingleAlly;
        case NativeTarget::AllAllies: return TargetType::AllAllies;
        default: return TargetType::None;
    }
}

static NativeTarget nativeTarget(TargetType t) {
    switch (t) {
        case TargetType::SingleEnemy: return NativeTarget::SingleEnemy;
        case TargetType::AllEnemies: return NativeTarget::AllEnemies;
        case TargetType::Self: return NativeTarget::Self;
        case TargetType::SingleAlly: return NativeTarget::SingleAlly;
        case TargetType::AllAllies: return NativeTarget::AllAllies;
        default: return NativeTarget::None;
    }
}
static std::string statusName(StatusId id) {
    require(id>0 && id<=unsigned(PowerId::Count),"Unknown power "+std::to_string(id));
    return DeveloperApi::powerIdKey(static_cast<PowerId>(id-1));
}
static std::string nativeKey(std::unordered_map<CardId,std::string>& index, CardId id, const char* type) {
    const std::string slug=std::string("memory.")+type+"."+std::to_string(id);
    require(id && index.emplace(id,slug).second, "Missing or duplicate "+slug);
    return slug;
}
static std::vector<CardEffectOp> translate(const CardDef& c, bool upgraded,
        const EffectLibrary& effects, int& damage, int& block) {
    const auto& list=upgraded ? c.upgradedEffects : c.effects;
    std::vector<CardEffectOp> ops;
    for (const auto& spec : list) {
        CardEffectOp op;
        op.value=op.upgradedValue=spec.a;
        const auto kind=effects.resolve(spec.tag);
        switch (kind) {
            case Op::Damage:
                damage=spec.a;
                op.op=c.target==TargetType::AllEnemies ? "damage_all" :
                    c.target==TargetType::RandomEnemy ? "damage_random" : "damage";
                break;
            case Op::Block: op.op="block"; block=spec.a; break;
            case Op::Status:
                op.param=statusName(spec.status);
                op.op=c.target==TargetType::AllEnemies ? "apply_power_all" :
                    c.target==TargetType::SingleEnemy ? "apply_power_target" : "apply_power_self";
                break;
            case Op::Draw: op.op="draw"; break;
            case Op::GainEnergy: op.op="gain_energy"; break;
            case Op::ChooseDiscard:
            case Op::ChooseExhaust:
                op.op=kind==Op::ChooseDiscard ? "choose_discard" : "choose_exhaust";
                require(validPickPair(spec.minPick,spec.maxPick),c.key+" invalid effect minPick/maxPick");
                require(spec.minPick || c.minPick || (upgraded && c.upgradedMinPick) || spec.a>0,
                        c.key+" missing choice count");
                op.minPick=spec.minPick;
                op.maxPick=spec.maxPick;
                break;
            case Op::Heal: op.op="heal"; break;
            default: throw std::invalid_argument("Unknown effect tag "+std::to_string(spec.tag));
        }
        ops.push_back(std::move(op));
    }
    return ops;
}

// Both input paths ultimately execute CombatEngine actions. No duplicate combat simulator.
std::shared_ptr<const Catalog> compileRegistry(const ContentRegistry& source, const EffectLibrary& effects) {
    if (source.catalog) return source.catalog;
    auto cat=std::make_shared<Catalog>();
    auto& db=cat->database;
    for (const auto& c : source.cards) {
        ::spire::CardDef def;
        def.apiId=c.id;
        def.id=nativeKey(cat->cards,c.id,"card");
        def.name=c.key;
        def.cost=c.cost;
        def.upgradedCost=c.upgradedCost;
        def.type=static_cast<::spire::CardType>(c.type);
        def.target=nativeTarget(c.target);
        def.exhaust=c.exhaust;
        def.upgradedExhaust=c.upgradedExhaust;
        def.innate=c.innate;
        def.ethereal=c.ethereal;
        def.retain=c.retain;
        def.xCost=c.xCost;
        def.starCost=c.starCost;
        def.upgradedStarCost=c.upgradedStarCost;
        require(validPickPair(c.minPick,c.maxPick) && validPickPair(c.upgradedMinPick,c.upgradedMaxPick),
                c.key+" invalid card minPick/maxPick");
        def.minPick=c.minPick;
        def.maxPick=c.maxPick;
        def.upgradedMinPick=c.upgradedMinPick;
        def.upgradedMaxPick=c.upgradedMaxPick;
        def.customEffects=translate(c,false,effects,def.damage,def.block);
        if (c.upgradedEffects.empty()) {
            def.upgradedDamage=def.damage;
            def.upgradedBlock=def.block;
        } else {
            def.upgradedEffects=translate(c,true,effects,def.upgradedDamage,def.upgradedBlock);
        }
        db.upsertCard(std::move(def));
    }
    for (const auto& e : source.enemies) {
        ::spire::MonsterDef def;
        def.apiId=e.id;
        def.id=nativeKey(cat->enemies,e.id,"monster");
        def.name=e.key;
        def.minHp=e.minHp;
        def.maxHp=e.maxHp;
        def.aiMode="cycle";
        require(!e.pattern.empty() && e.minHp>0 && e.maxHp>=e.minHp,"Invalid monster "+e.key);
        for (MoveId id : e.pattern) {
            const auto& spec=source.move(id);
            MonsterMoveSpec move;
            move.moveId=id;
            move.name=spec.key;
            for (const auto& op : spec.effects) {
                switch (effects.resolve(op.tag)) {
                    case Op::Damage: move.damage+=op.a; break;
                    case Op::Block: move.block+=op.a; break;
                    case Op::Status: move.debuffPower=statusName(op.status); move.debuffAmount=op.a; break;
                    default: throw std::invalid_argument("Unsupported move effect "+spec.key);
                }
            }
            move.intent=move.damage ? (move.block?IntentType::AttackDefend:IntentType::Attack) :
                        (move.block ? IntentType::Defend : IntentType::Debuff);
            def.moves.push_back(std::move(move));
        }
        db.upsertMonster(std::move(def));
    }
    for (const auto& r : source.relics) {
        ::spire::RelicDef def;
        def.id=nativeKey(cat->relics,r.id,"relic");
        def.apiId=r.id;
        def.name=r.key;
        require(r.triggers.empty(),"Use named JSON relic triggers for "+r.key);
        db.upsertRelic(std::move(def));
    }
    for (const auto& p : source.potions) {
        ::spire::PotionDef def;
        def.apiId=p.id;
        def.id=nativeKey(cat->potions,p.id,"potion");
        def.target=nativeTarget(p.target);
        require(p.effects.size()==1,"Expected a single potion effect for "+p.key);
        const auto& op=p.effects.front();
        def.value=op.a;
        switch (effects.resolve(op.tag)) {
            case Op::Damage: def.effect="fire_potion"; break;
            case Op::Block: def.effect="block_potion"; break;
            case Op::GainEnergy: def.effect="energy_potion"; break;
            case Op::Draw: def.effect="swift_potion"; break;
            case Op::Heal: def.effect="blood_potion"; break;
            default: throw std::invalid_argument("Unsupported potion effect "+p.key);
        }
        db.upsertPotion(std::move(def));
    }
    return cat;
}
} // namespace spire::battle::detail
