#include "spire/battle/battle_service_api.hpp"
#include "spire/battle/content_loader.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;
using namespace spire::battle;
using Heroes=std::unordered_map<std::string,CharacterPreset>;

static void expect(bool ok,const std::string& test) {
    if (!ok) throw std::runtime_error(test);
}

static void answer(BattleService& s) {
    for (int answers=0; s.status()==ServiceStatus::AwaitChoice; ++answers) {
        auto prompt=s.pendingChoice();
        expect(answers<12 && prompt && prompt->minPick>0,"invalid or endless choices");
        std::vector<EntityId> ids;
        for (int i=0;i<prompt->minPick;++i) ids.push_back(prompt->options.at(i).id);
        expect(s.submitChoice(prompt->requestId,prompt->actor,ids).accepted,"choice rejected");
    }
}
static void verifyOptions(BattleService& s,EntityId id) {
    for (const auto& o : s.options(id)) {
        if (o.needsTarget) {
            expect(!o.targets.empty(),"missing valid target");
            for (auto t : o.targets)
                expect(s.check({o.kind,id,o.itemUid,t}).accepted,"advertised target rejected");
        } else expect(s.check({o.kind,id,o.itemUid,0}).accepted,"advertised action rejected");
    }
}

static void exerciseRoster(ContentRegistry db, const Heroes& heroes) {
    EffectLibrary effects;
    BattleConfig config;
    config.seed=86;
    for (auto name : {"ironclad","silent","regent","necrobinder"}) {
        auto start=ContentLoader::buildSnapshotFromPreset(heroes.at(name),11);
        for (const auto& enc : db.encounters) {
            config.encounter=enc.id;
            BattleService s(start,config,db,effects);
            expect(s.view().encounter==enc.id && s.view().enemies.size()==enc.enemies.size(),"encounter mismatch");
            expect(s.view().party[0].characterId==name,"hero mismatch");
            verifyOptions(s,11);
            expect(s.submit({ActionKind::EndTurn,11,0,0}).accepted,"cannot end first round");
            answer(s);
            expect(s.finished() || s.view().round==2,"did not advance");
        }
    }
    auto start=ContentLoader::buildSnapshotFromPreset(heroes.at("ironclad"),1000);
    config.encounter=0;
    for (int act=1;act<=3;++act) for (auto room : {RoomType::Normal,RoomType::Elite,RoomType::Boss}) {
        config.room=room;
        config.act=act;
        BattleService s(start,config,db,effects);
        const auto& selected=db.encounter(s.view().encounter);
        expect(selected.room==room && selected.act==act,"automatic encounter outside requested pool");
        for (const auto& e:s.view().enemies) expect(e.id!=1000,"player and enemy ID collision");
    }
    config.encounter=1;
    for (const auto& m : db.enemies) {
        db.encounters[0].enemies={m.id};
        BattleService s(start,config,db,effects);
        expect(s.view().enemies.at(0).defId==m.id,"wrong monster "+m.slug);
        for (int i=0;i<3 && !s.finished();++i) {
            expect(s.submit({ActionKind::EndTurn,1000,0,0}).accepted,"enemy action "+m.slug);
            answer(s);
        }
    }
    std::cout<<"Roster OK. "<<heroes.size()<<" characters, "<<db.encounters.size()
             <<" encounters, "<<db.enemies.size()<<" monster definitions\n";
}

static void exerciseCards(const ContentRegistry& db,const Heroes& heroes) {
    EffectLibrary effects;
    auto start=ContentLoader::buildSnapshotFromPreset(heroes.at("ironclad"),11);
    auto& p=start.party.front();
    p.relics.clear();
    p.maxEnergy=12;
    p.deck.resize(5);
    BattleConfig config;
    config.encounter=1;
    int played=0, restricted=0;
    for (const auto& card:db.cards) for (bool upgraded:{false,true}) {
        p.deck.front()={1,card.id,upgraded,0};
        BattleService s(start,config,db,effects);
        verifyOptions(s,11);
        if (!s.checkCard(11,1).accepted) { ++restricted; continue; }
        auto options=s.options(11);
        auto it=std::find_if(options.begin(),options.end(),[](const auto& o){
            return o.kind==ActionKind::PlayCard && o.itemUid==1;
        });
        expect(it!=options.end(),"playable card absent "+card.slug);
        auto target=it->needsTarget ? it->targets.at(0) : 0;
        expect(s.submit({it->kind,11,1,target}).accepted,"play failed "+card.slug);
        answer(s);
        ++played;
    }
    std::cout<<"Card smoke checks. "<<played<<" played, "<<restricted<<" restricted at start\n";
}
static void secondPlayerChoice(const ContentRegistry& db,const Heroes& heroes) {
    EffectLibrary effects;
    auto start=ContentLoader::buildSnapshotFromPreset(heroes.at("ironclad"),11);
    auto other=ContentLoader::buildSnapshotFromPreset(heroes.at("silent"),12).party.at(0);
    other.deck.resize(5);
    other.deck.front().defId=db.cardId("survivor");
    start.party.push_back(other);
    BattleConfig config;
    config.encounter=1;
    BattleService s(start,config,db,effects);
    expect(s.submit({ActionKind::PlayCard,12,1,0}).accepted,"play as second actor");
    auto q=s.pendingChoice();
    expect(q && q->actor==12 && s.options(11).empty(),"second actor choice did not stop whole party");
    expect(!s.submitChoice(q->requestId,11,{q->options.at(0).id}).accepted,"wrong owner");
    expect(s.run()==ServiceStatus::AwaitChoice && s.pendingChoice()->requestId==q->requestId,"query changed choice");
    answer(s);
    expect(s.view().party[0].energy==3 && s.view().party[1].energy==2,"duplicate choice charge");
    expect(s.pile(12,PileType::Discard).size()==2,"discard and played card");
    expect(s.pile(11,PileType::Discard).empty(),"choice affected teammate");
}

static void finalBlow(const ContentRegistry& db, const Heroes& heroes) {
    EffectLibrary effects;
    BattleConfig cfg;
    cfg.encounter=1;
    for (const auto& slug : {"feed","hand_of_greed"}) {
        auto start=ContentLoader::buildSnapshotFromPreset(heroes.at("ironclad"),11);
        auto& player=start.party.front();
        player.relics.clear();
        player.deck.resize(5);
        player.deck.front().defId=db.cardId(slug);
        ContentRegistry scenario=db;
        auto id=scenario.enemyId("jaw_worm");
        for (auto& m : scenario.enemies) if (m.id==id) m.minHp=m.maxHp=6;
        BattleService s(start,cfg,scenario,effects);
        expect(s.submit({ActionKind::PlayCard,11,1,s.view().enemies.front().id}).accepted,"lethal attack rejected");
        expect(s.finished() && s.outcome().victory,"lethal attack did not finish battle");
        bool feed=std::string(slug)=="feed";
        auto& deltas=s.outcome().deltas;
        const auto matches=std::count_if(deltas.begin(),deltas.end(),[&](const auto& d) {
            return d.owner==11 && (feed ? d.kind==RunDelta::Kind::MaxHp && d.a==player.maxHp+3 :
                                         d.kind==RunDelta::Kind::Gold && d.a==20);
        });
        expect(matches==1,std::string("lost finishing bonus ")+slug);
    }
}

static void overlays(const fs::path& src,const fs::path& work) {
    fs::create_directories(work/"data");
    fs::create_directories(work/"mods");
    for (auto& f : fs::directory_iterator(src))
        if (f.path().extension()==".json") fs::copy_file(f.path(),work/"data"/f.path().filename(),fs::copy_options::overwrite_existing);
    const auto file=work/"mods"/"example.json";
    std::ofstream(file) << R"({
      "cards":[{"id":"custom_guard","apiId":60001,"type":"Skill","name":"Guard","rarity":"Common",
        "target":"SingleAlly","cost":1,"upgradedCost":0,"desc":"Guard","effects":[{"op":"block","value":7}]}],
      "monsters":[{"id":"custom_dummy","apiId":60001,"tier":"Normal","name":"Dummy","sprite":"dummy",
        "minHp":20,"maxHp":20,"aiMode":"cycle","moves":[{"moveId":25,"damage":3,"intent":"Attack"}]}],
      "encounters":[{"id":60001,"act":1,"room":"Event","enemies":["custom_dummy"]}],
      "characters":[{"id":"pilot","name":"Pilot","heroClass":"Regent","maxHp":32,"maxEnergy":4,
        "startingDeck":["custom_guard","strike_r","strike_r","strike_r","strike_r"]}],
      "events":[{"id":"start_trial","title":"Trial","body":"Practice","choices":[{"id":"go","label":"Go","effect":"battle:60001"}]}]
    })";
    ContentRegistry db;
    Heroes heroes;
    std::string err;
    auto load=[&](){return ContentLoader::loadFromDirectory((work/"data").string(),db,heroes,&err);};
    if (!load()) throw std::runtime_error(err);
    auto event=db.findEvent("start_trial");
    expect(event && event->choices[0].effect=="battle:60001","event import");
    EffectLibrary effects;
    BattleConfig cfg;
    cfg.encounter=60001;
    auto start=ContentLoader::buildSnapshotFromPreset(heroes.at("pilot"),31);
    BattleService s(start,cfg,db,effects);
    expect(s.view().enemies[0].intentValue==3,"custom move");
    expect(s.view().party[0].energy==4 && s.view().party[0].hp==32,"custom character");
    expect(s.submit({ActionKind::PlayCard,31,1,31}).accepted && s.view().party[0].block==7,"custom effect");
    auto previousView=s.view().party.front().hp;
    const auto enemy=s.view().enemies[0].id;
    const auto hp=s.view().enemies[0].hp;
    expect(!s.previewCard(31,2,31),"invalid target preview");
    const auto preview=s.previewCard(31,2,enemy);
    expect(preview && preview->previewDamage==6 && s.view().enemies[0].hp==hp,"target preview mutated battle");
    expect(s.submit({ActionKind::PlayCard,31,2,enemy}).accepted &&
           s.view().enemies[0].hp==hp-preview->previewDamage,"preview and actual damage");
    std::ofstream(file)<<R"({"encounters":[{"id":9,"act":1,"room":"Normal","enemies":["missing"]}]})";
    expect(!load() && err.find("missing")!=std::string::npos,"bad reference not rejected");
    expect(db.findEvent("start_trial") && heroes.count("pilot"),"failed reload changed active data");
    std::ofstream(file)<<R"({"cards":[{"id":"duplicate","apiId":1,"name":"X","type":"Attack","rarity":"Common","cost":1,"target":"Self","desc":"D"}]})";
    expect(!load() && err.find("Duplicate")!=std::string::npos,"duplicate apiId");
    std::ofstream(file)<<"{}";
    expect(load() && !db.findEvent("start_trial"),"reload original data");
    expect(s.submit({ActionKind::EndTurn,31,0,0}).accepted && s.view().party[0].hp==previousView,
           "live service lost its original database");
    expect(!BattleService::tryCreate(start,cfg,db,effects,&err) && !err.empty(),"bad snapshot accepted");
    std::cout<<"Overlay, validation, reload isolation and named references OK\n";
}
int main(int argc,char** argv) {
    try {
        if (argc!=3) throw std::runtime_error("Usage: battle_integration DATA_DIR TEST_WORK_DIR");
        Heroes heroes;
        ContentRegistry content;
        std::string error;
        if (!ContentLoader::loadFromDirectory(argv[1],content,heroes,&error)) throw std::runtime_error(error);
        expect(content.findEvent("neow")!=nullptr,"missing story");
        finalBlow(content,heroes);
        secondPlayerChoice(content,heroes);
        exerciseRoster(content,heroes);
        exerciseCards(content,heroes);
        overlays(argv[1],argv[2]);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr<<"Integration failure: "<<ex.what()<<'\n';
        return 1;
    }
}
