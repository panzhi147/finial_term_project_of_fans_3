#include "audio/include/AudioEngine.h"
#include "render/route_map.hpp"
#include "run/match.hpp"
#include "render/run_visuals.hpp"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <algorithm>
using namespace spire::render;
using namespace spire::battle;
using namespace cocos2d;
namespace spire::render {
size_t testEventPanels();
}
class Game : public Application {
  public:
    ContentRegistry db;
    HeroPresets heroes;
    Appearance look;
    EffectLibrary lib;
    using State = spire::Page;
    std::unique_ptr<spire::Match> run;
    BattleService *svc = nullptr;
    unsigned testSeed = 86;
    bool chapter = true;
    int attempts = 0, wins = 0;
    std::unique_ptr<BattleRenderer> r;
    std::unique_ptr<Playback> fx;
    Scene *scene = nullptr;
    Node *page = nullptr, *host = nullptr, *popup = nullptr;
    string hero = "ironclad";
    int n = 0;
    bool deck = false, testing = false;
    std::vector<int> fights;
    std::optional<ActionOption> drag;
    std::optional<ChoicePrompt> choice;
    std::vector<EntityId> picks;
    std::vector<BattleCardView> initial;
    std::ofstream log;
    void applicationDidEnterBackground() override {}
    void applicationWillEnterForeground() override {}
    RouteMap *chart = nullptr;
    MapDrawing drawing;
    RouteView path;
    std::map<string, unsigned> offers;
    string previous;

    void hideMap() {
        if (chart) {
            drawing = chart->drawing();
            chart->removeFromParent();
            chart = nullptr;
        }
    }
    RouteNode encounterNode(EncounterId id, string key, int floor, RouteState state) {
        auto &e = db.encounter(id);
        string label;
        for (auto enemy : e.enemies) {
            if (!label.empty())
                label += " · ";
            label += db.enemy(enemy).name;
        }
        return {key,
                floor,
                e.room == RoomType::Boss       ? RoomIcon::Boss
                : e.room == RoomType::Event    ? RoomIcon::Event
                : e.room == RoomType::Shop     ? RoomIcon::Shop
                : e.room == RoomType::Treasure ? RoomIcon::Chest
                : e.room == RoomType::Rest     ? RoomIcon::Rest
                : e.room == RoomType::Elite    ? RoomIcon::Elite
                                               : RoomIcon::Monster,
                state,
                label,
                e.room == RoomType::Boss ? bossMapImage(db.enemy(e.enemies.front()).slug) : ""};
    }
    void showMap(bool battle) {
        chart = RouteMap::create();
        scene->addChild(chart, 20);
        chart->setDrawing(drawing);
        RouteView v = path;
        v.hero = hero;
        v.readOnly = battle;
        v.overScene = host != nullptr;
        v.title = chapter ? "第一幕   ·   攀登路线" : "单场练习";
        auto &p = run->party().front().character;
        v.subtitle = battle ? "当前战斗   ·   按 Esc 返回"
                            : heroName(heroes.at(hero)) + "   ·   生命 " + std::to_string(p.hp) + "/" +
                                  std::to_string(p.maxHp) + "\n选择下一个房间";
        if (!chapter) {
            v.nodes.push_back(encounterNode(fights[n], "practice", 0, RouteState::Current));
            chart->present(v);
            mapHud();
            return;
        }
        v.nodes.push_back({"entry", -1, RoomIcon::Start, RouteState::Locked, "起点"});
        if (!battle) {
            offers.clear();
            auto routes = run->routes();
            for (unsigned i = 0; i < routes.size(); i++) {
                auto key = std::to_string(run->stage()) + "-" + std::to_string(i);
                offers[key] = i;
                v.nodes.push_back(encounterNode(routes[i], key, run->stage(), RouteState::Available));
                if (!previous.empty())
                    v.edges.push_back({previous, key});
            }
        }
        for (auto &rn : v.nodes)
            if (rn.floor == 0)
                v.edges.push_back({"entry", rn.id,
                                   rn.state == RouteState::Current || rn.state == RouteState::Visited});
        if (svc) {
            const auto encounter = svc->view().encounter;
            if (encounter != kNoEncounter && db.encounter(encounter).room == RoomType::Boss) {
                for (auto &node : v.nodes)
                    if (node.state == RouteState::Current)
                        node.state = RouteState::Visited;
                v.nodes.push_back(encounterNode(encounter, "boss", run->stage(), RouteState::Current));
                if (!previous.empty())
                    v.edges.push_back({previous, "boss", true});
            }
        }
        chart->present(v);
        mapHud();
    }
    void pickRoute(const string &id) {
        auto routes = run->routes();
        unsigned i = offers.at(id);
        int floor = run->stage();
        if (!run->apply({spire::CommandType::Route, 11, i}))
            return;
        for (auto &a : path.nodes)
            if (a.state == RouteState::Current)
                a.state = RouteState::Visited;
        for (unsigned j = 0; j < routes.size(); j++) {
            auto key = std::to_string(floor) + "-" + std::to_string(j);
            path.nodes.push_back(
                encounterNode(routes[j], key, floor, j == i ? RouteState::Current : RouteState::Locked));
            if (!previous.empty())
                path.edges.push_back({previous, key, j == i});
        }
        journal += "R " + id + "\n";
        previous = id;
        room();
    }
    void clear() {
        hotCard = -1;
        closeExtra();
        hideMap();
        drag.reset();
        choice.reset();
        picks.clear();
        deck = false;
        fx.reset();
        r.reset();
        svc = nullptr;
        for (auto p : {page, host, popup})
            if (p)
                p->removeFromParent();
        host = page = popup = nullptr;
    }
    bool hit(Node *p, string name, Vec2 w) {
        auto c = p->getChildByName(name);
        return c && c->getBoundingBox().containsPoint(p->convertToNodeSpace(w));
    }
    void room() {
        if (run->page() == State::Route && host) {
            if (page)
                page->removeFromParent();
            page = nullptr;
        } else if (run->page() != State::Reward)
            clear();
        auto state = run->page();
        if (state == State::Battle) {
            if (run->stage() == 2)
                for (auto &a : path.nodes)
                    if (a.state == RouteState::Current)
                        a.state = RouteState::Visited;
            enter();
            return;
        }
        if (state == State::Route) {
            showMap(false);
            return;
        }
        page = group(scene, "Settlement", 9);
        fit(page);
        if (state != State::Reward) {
            art(page, "bg/bg_title", screen, true);
            art(page, "bg/tower", screen, true);
            button(page, "leave", box(1135, 667, 170, 44), "返回主菜单")->setLocalZOrder(2);
        }
        fill(group(page, "shade", state == State::Reward ? -1 : 0), screen, ink,
             state == State::Reward ? 223 : 110);
        if (state == State::Result || state == State::Error) {
            plate(page, box(640, 360, 670, 400));
            caption(page,
                    state == State::Error ? "结算异常"
                    : run->victory()      ? (chapter ? "第一幕通关" : "挑战成功")
                                          : "冒险结束",
                    box(640, 471, 510, 70), 42, gold);
            caption(page,
                    state == State::Error
                        ? run->error()
                        : "本次完成 " + std::to_string(run->battlesSettled()) + " 场战斗",
                    box(640, 368, 590, 60), 24);
            button(page, "again", box(640, 251, 266, 60), "再次出发", true);
            return;
        }
        art(page, "menu/reward_banner", box(640, 603, 631, 111), true);
        caption(page, "选择一张牌", box(640, 619, 480, 53), 32);
        {
            for (int i = 0; i < 3; i++) {
                auto id = run->prizes()[i];
                auto &def = db.card(id);
                float x = 335 + 305 * i;
                auto tile = group(page, "pick" + std::to_string(i));
                tile->setAnchorPoint({.5f, .5f});
                tile->setPosition(x, 335);
                tile->setContentSize({240, 330});
                tile->setScale(.90f);
                BattleCardView c;
                c.defId = id;
                c.type = def.type;
                c.cost = def.cost;
                c.nameKey = def.key;
                c.starCost = def.starCost;
                c.exhaust = def.exhaust;
                c.xCost = def.xCost;
                c.retain = def.retain;
                c.ethereal = def.ethereal;
                cardFace(tile, {0, 0, 240, 330}, c, look, hero == "silent");
            }
        }
    }
    void rewardHover(Vec2 w) {
        int next = -1;
        for (int i = 0; i < 3; i++)
            if (hit(page, "pick" + std::to_string(i), w))
                next = i;
        if (hotCard == next)
            return;
        hotCard = next;
        page->removeChildByName("Terms");
        for (int i = 0; i < 3; i++) {
            auto tile = page->getChildByName("pick" + std::to_string(i));
            tile->stopAllActions();
            tile->setLocalZOrder(i == next ? 2 : 0);
            tile->runAction(ScaleTo::create(.11f, i == next ? 1.18f : .90f));
        }
        if (next >= 0) {
            sound("card_select.mp3");
            BattleCardView c;
            c.defId = run->prizes()[next];
            auto &d = db.card(c.defId);
            c.exhaust = d.exhaust;
            c.ethereal = d.ethereal;
            c.retain = d.retain;
            cardHints(group(page, "Terms", 4), c, look, 335 + 305 * next + (next == 2 ? -290 : 290),
                      480);
        }
    }
    void example() {
        clear();
        drawing.clear();
        run.reset();
        RouteView v;
        v.title = "多路线预览";
        v.hero = "regent";
        v.subtitle = "滚轮浏览 · 点击深色图标\n预览不影响冒险";
        v.nodes = {{"start", -1, RoomIcon::Start, RouteState::Locked, "起点"},
                   {"gate", 0, RoomIcon::Monster, RouteState::Current, "敌人", "", 2},
                   {"o", 0, RoomIcon::Monster, RouteState::Locked, "", "", 3},
                   {"p", 0, RoomIcon::Monster, RouteState::Locked, "", "", 5},
                   {"a", 1, RoomIcon::Monster, RouteState::Locked, "", "", 1},
                   {"b", 1, RoomIcon::Monster, RouteState::Locked, "", "", 3},
                   {"c", 1, RoomIcon::Event, RouteState::Locked, "", "", 6},
                   {"d", 2, RoomIcon::Event, RouteState::Locked, "", "", 0},
                   {"e", 2, RoomIcon::Monster, RouteState::Locked, "", "", 1},
                   {"f", 2, RoomIcon::Monster, RouteState::Locked, "", "", 3},
                   {"g", 2, RoomIcon::Event, RouteState::Locked, "", "", 5},
                   {"i", 2, RoomIcon::Monster, RouteState::Locked, "", "", 6},
                   {"j", 3, RoomIcon::Monster, RouteState::Locked, "", "", 0},
                   {"k", 3, RoomIcon::Event, RouteState::Locked, "", "", 1},
                   {"l", 3, RoomIcon::Monster, RouteState::Locked, "", "", 2},
                   {"m", 3, RoomIcon::Monster, RouteState::Locked, "", "", 4},
                   {"n", 3, RoomIcon::Shop, RouteState::Locked, "", "", 6},
                   {"q", 4, RoomIcon::Shop},
                   {"r", 4, RoomIcon::Monster},
                   {"s", 4, RoomIcon::Elite},
                   {"t", 4, RoomIcon::Elite},
                   {"u", 5, RoomIcon::Rest, RouteState::Locked, "", "", 1},
                   {"w", 5, RoomIcon::Rest, RouteState::Locked, "", "", 5},
                   {"h", 6, RoomIcon::Boss, RouteState::Locked, "瀑布巨人", "map/waterfall"}};
        v.nodes.front().lane = 3;
        v.nodes.back().lane = 3;
        for (auto &node : v.nodes)
            if (node.floor == 4)
                node.lane = (node.id[0] - 'q') * 2;
        v.edges = {{"start", "gate", true},
                   {"start", "o"},
                   {"start", "p"},
                   {"gate", "a"},
                   {"gate", "b"},
                   {"o", "b"},
                   {"p", "c"},
                   {"a", "d"},
                   {"a", "e"},
                   {"b", "f"},
                   {"c", "g"},
                   {"c", "i"},
                   {"d", "j"},
                   {"d", "k"},
                   {"e", "k"},
                   {"f", "l"},
                   {"g", "m"},
                   {"i", "n"},
                   {"j", "q"},
                   {"k", "q"},
                   {"l", "r"},
                   {"m", "s"},
                   {"n", "t"},
                   {"q", "u"},
                   {"r", "u"},
                   {"s", "w"},
                   {"t", "w"},
                   {"u", "h"},
                   {"w", "h"}};
        path = v;
        chart = RouteMap::create();
        scene->addChild(chart, 20);
        chart->setDrawing(drawing);
        exampleSelect("gate");
    }
    void exampleSelect(string id) {
        for (auto &a : path.nodes) {
            if (a.state == RouteState::Current)
                a.state = RouteState::Visited;
            if (a.state == RouteState::Available)
                a.state = RouteState::Locked;
            if (a.id == id)
                a.state = RouteState::Current;
        }
        for (auto &e : path.edges) {
            if (e.from == previous && e.to == id)
                e.traversed = true;
            if (e.from == id)
                for (auto &n : path.nodes)
                    if (n.id == e.to)
                        n.state = RouteState::Available;
        }
        previous = id;
        if (id == "h")
            path.subtitle = "已抵达首领房间   ·   预览结束";
        chart->present(path);
        art(chart, "hud/top_bar", box(640, 689, 1280, 62), true);
        caption(chart, path.title, box(640, 694, 640, 40), 24, gold);
    }
    Node *extra = nullptr;
    string section, journal;
    unsigned seed = 0;
    float elapsed = 0;
    int sheetIndex = 0, width = 1280;
    bool restoring = false, loadedSave = false;
    const std::vector<int> sizes = {960, 1120, 1280, 1440, 1600, 1920};
    void resize(int px) {
        if (std::find(sizes.begin(), sizes.end(), px) == sizes.end())
            return;
        auto gl = Director::getInstance()->getOpenGLView();
        gl->setFrameZoomFactor(px / 1280.f);
        width = px;
        if (!testing)
            std::ofstream("window.txt") << width;
    }
    Node *link(Node *p, string key, Rect area, string title, string texture = "", string icon = "") {
        auto item = group(p, key);
        item->setPosition(area.origin);
        item->setContentSize(area.size);
        float w = area.size.width, h = area.size.height;
        if (!texture.empty()) {
            auto bg = art(item, "menu/" + texture, {0, 0, w, h}, true);
            if (bg && key == "abandon")
                bg->setColor({255, 100, 90});
        }
        if (!icon.empty())
            art(item, "menu/" + icon, box(38, h / 2, 47, 45));
        Rect text = icon.empty() ? box(w / 2, h / 2, w - 22, h - 6) : Rect(70, 0, w - 85, h);
        if (auto l = caption(item, title, text, texture.empty() ? 26 : 22, ivory, !icon.empty())) {
            l->setName("Title");
            l->enableShadow({0, 0, 0, 220}, {2, -2});
        }
        return item;
    }
    void back(Node *p) {
        auto b = link(p, "back", box(58, 68, 116, 76), "", "back_button");
        art(b, "menu/back_button_arrow", box(48, 38, 43, 43));
    }
    void closeExtra() {
        if (extra)
            extra->removeFromParent();
        extra = nullptr;
    }
    void show(string key, int index = 0) {
        closeExtra();
        section = key;
        sheetIndex = index;
        extra = group(scene, "Details", 40);
        fit(extra);
        fill(extra, screen, {0, 4, 11}, 185);
        plate(extra, box(640, 360, 926, 570));
        back(extra);
        caption(extra, key, box(640, 580, 660, 60), 38, gold);
        std::vector<string> rows;
        if (key == "设置") {
            caption(extra, "窗口大小", box(640, 491, 500, 50), 27);
            for (int i = 0; i < int(sizes.size()); i++) {
                int x = sizes[i];
                button(extra, std::to_string(x), box(398 + 242 * (i % 3), 404 - 86 * (i / 3), 218, 58),
                       std::to_string(x) + " × " + std::to_string(x * 9 / 16), width == x);
            }
            caption(extra, "点击尺寸立即应用，下次启动时保留。", box(640, 210, 650, 46), 21, muted);
            return;
        }
        if (key == "统计数据") {
            rows = {
                "第一幕结算局数     " + std::to_string(attempts), "通关次数     " + std::to_string(wins),
                "未通关     " + std::to_string(attempts - wins),
                "通关率     " + (attempts ? std::to_string(100 * wins / attempts) + "%" : string("—"))};
        } else if (key == "牌组") {
            for (auto &c : run->party().front().character.deck)
                rows.push_back(look.cardNames.at(c.defId) + (c.upgraded ? "+    ·    " : "    ·    ") +
                               cardText(c.upgraded ? look.upgradedDescription.at(c.defId)
                                                   : look.description.at(c.defId)));
        } else if (key == "记录") {
            std::ifstream in("history.tsv");
            string line;
            while (std::getline(in, line))
                rows.push_back(line);
            std::reverse(rows.begin(), rows.end());
            if (rows.empty())
                rows.push_back("暂无记录，完成第一幕挑战后可在这里查看。");
        } else if (key == "放弃当前游戏") {
            caption(extra, "放弃后将无法继续这局游戏。", box(640, 390, 640, 60), 26);
            button(extra, "confirm", box(640, 250, 234, 55), "确认放弃");
            return;
        } else {
            rows = encyclopediaRows(db, look);
        }
        int pages = std::max(1, (int(rows.size()) + 6) / 7);
        for (int i = 0; i < 7 && index * 7 + i < int(rows.size()); i++) {
            auto line = rows[index * 7 + i];
            std::replace(line.begin(), line.end(), '\n', ' ');
            if (auto row = caption(extra, line, box(640, 499 - i * 50, 815, 39), 21, ivory, true))
                row->setName("Entry" + std::to_string(i));
        }
        if (index > 0)
            button(extra, "prev", box(404, 141, 145, 42), "上一页");
        if (index + 1 < pages)
            button(extra, "next", box(876, 141, 145, 42), "下一页");
        if (pages > 1)
            caption(extra, std::to_string(index + 1) + " / " + std::to_string(pages),
                    box(640, 141, 150, 40), 20, gold);
    }
    void record(bool victory, bool abandon = false) {
        if (testing || restoring)
            return;
        if (!chapter && !loadedSave)
            return;
        std::remove("resume.txt");
        if (!chapter)
            return;
        attempts++;
        wins += victory;
        std::ofstream("profile.txt") << attempts << " " << wins;
        SYSTEMTIME t;
        GetLocalTime(&t);
        char time[64];
        sprintf_s(time, "%04d-%02d-%02d    %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
        std::ofstream("history.tsv", std::ios::app)
            << time << "      " << heroName(heroes.at(hero)) << "      "
            << (victory   ? "通关"
                : abandon ? "放弃"
                          : "失败")
            << "      第 " << run->stage() + 1 << " 场      " << int(elapsed) << " 秒\n";
    }
    void clockOn(Node *p) {
        art(p, "menu/stats_stopwatch", box(995, 694, 30, 30));
        auto l = caption(p, "00:00", box(1052, 694, 87, 34), 22, gold);
        auto update = [this, l](float) {
            char t[32];
            sprintf_s(t, "%02d:%02d", int(elapsed) / 60, int(elapsed) % 60);
            l->setString(t);
        };
        if (l) {
            update(0);
            l->schedule(update, .5f, "clock");
        }
    }
    void mapHud(Node *parent = nullptr) {
        auto bar = group(parent ? parent : chart, "Hud", 6);
        auto style = look;
        auto &p = run->party().front().character;
        style.goldCount = p.gold;
        style.deckSize = int(p.deck.size());
        if (chapter)
            style.floor = run->stage() + 1;
        BattleView v;
        if (svc)
            v = svc->view();
        else {
            BattleActorView a;
            a.id = 11;
            a.characterId = hero;
            a.hp = p.hp;
            a.maxHp = p.maxHp;
            for (auto &x : p.relics)
                a.relics.push_back(x.defId);
            unsigned slot = 0;
            for (auto &x : p.potions)
                a.potions.push_back({slot++, x.defId, x.consumed});
            v.party.push_back(a);
        }
        Board b;
        b.hud(bar, v, v.party.front(), style);
        clockOn(bar);
    }
    int hotCard = -1, trackId = -1;
    string musicName;
    void sound(const string &file) {
        if (!testing && !restoring && FileUtils::getInstance()->isFileExist("sounds/" + file))
            experimental::AudioEngine::play2d("sounds/" + file, false, .46f);
    }
    void music(const string &file) {
        if (testing || restoring || file == musicName)
            return;
        if (trackId >= 0)
            experimental::AudioEngine::stop(trackId);
        auto path = "sounds/" + file + ".ogg";
        trackId = FileUtils::getInstance()->isFileExist(path)
                      ? experimental::AudioEngine::play2d(path, true, .22f) : -1;
        musicName = file;
    }
    void menu() {
        music("MenuTheme");
        clear();
        loadedSave = false;
        run.reset();
        page = group(scene);
        fit(page);
        art(page, "bg/bg_title", box(640, 360, 1350, 750), true);
        art(page, "bg/tower", box(640, 360, 1350, 750), true);
        auto logo = box(640, 548, 554, 283);
        if (auto shadow = art(page, "menu/sts2_logo_static", box(638, 543, 558, 285)))
            shadow->setColor({15, 22, 31});
        for (bool numeral : {false, true}) {
            auto clip = ClippingRectangleNode::create(numeral ? Rect(769, 395, 171, 308)
                                                              : Rect(340, 395, 429, 308));
            page->addChild(clip);
            if (auto title = art(clip, "menu/sts2_logo_static", logo))
                title->setColor(numeral ? Color3B{62, 214, 226} : Color3B{255, 221, 41});
        }
        bool saved = !testing && std::ifstream("resume.txt").good();
        float y = 372;
        auto row = [&](string k, string t) {
            link(page, k, box(640, y, 310, 39), t);
            y -= 42;
        };
        if (saved) {
            row("continue", "继续游戏");
            row("abandon", "放弃当前游戏");
        } else
            row("go", "开始冒险");
        row("practice", "单场练习");
        row("example", "多路线预览");
        row("记录", "记录");
        row("统计数据", "统计数据");
        row("设置", "设置");
        row("百科大全", "百科大全");
        row("quit", "退出游戏");
    }
    void selectHero() {
        clear();
        run.reset();
        GlobalView g;
        g.page = Page::Heroes;
        g.focus = hero;
        g.entries = heroEntries(heroes);
        auto &enc = db.encounter(fights[n]);
        string title;
        for (auto id : enc.enemies) {
            if (!title.empty())
                title += " + ";
            title += db.enemy(id).name;
        }
        g.difficulty = chapter ? "第一幕  ·  三场战斗" : "敌人  ·  " + title + "  ›";
        page = globalPage(g);
        scene->addChild(page);
        caption(page,
                chapter ? "选择角色并确认出发     ·     拖动卡牌至目标，按 Esc 暂停"
                        : "点击左侧敌人名称切换遭遇     ·     拖牌至敌人或战场上方出牌",
                box(640, 40, 890, 34), 19);
    }
    void start() {
        path = {};
        offers.clear();
        previous.clear();
        clear();
        drawing.clear();
        spire::MatchConfig cfg;
        journal.clear();
        elapsed = 0;
        if (!restoring)
            seed = testing ? testSeed : GetTickCount();
        cfg.seed = seed;
        cfg.chapter = chapter;
        cfg.encounter = fights[n];
        auto snap = ContentLoader::buildSnapshotFromPreset(heroes.at(hero), 11);
        cfg.party.push_back({snap.party.front()});
        run = std::make_unique<spire::Match>(db, lib, cfg);
        room();
    }
    void enter() {
        music(run->stage() == 2 ? "Boss1" : "Level1");
        svc = run->battle();
        auto appearance = look;
        auto &player = run->party().front().character;
        appearance.goldCount = player.gold;
        appearance.deckSize = int(player.deck.size());
        if (chapter)
            appearance.floor = run->stage() + 1;
        host = group(scene);
        clockOn(group(host, "Timer", 8));
        r = std::make_unique<BattleRenderer>(*host, appearance);
        r->previewCard = [this](auto actor, auto uid, auto target) {
            return svc->previewCard(actor, uid, target);
        };
        fx = std::make_unique<Playback>(*r);
        fx->speed = 2.5f;
        fx->volume = testing ? 0.f : .3f;
        fx->tick(*svc, 0, true);
        r->setSelectedActor(11);
        initial = svc->pile(11, PileType::Draw);
        auto initialView = svc->view();
        for (auto c : initialView.party.front().hand)
            initial.push_back(c);
        std::sort(initial.begin(), initial.end(), [](auto &a, auto &b) { return a.defId < b.defId; });
    }
    void cancel() {
        if (drag) {
            drag.reset();
            r->endDrag();
        }
    }
    string saveData() {
        return hero + " " + std::to_string(n) + " " + std::to_string(chapter) + " " +
               std::to_string(seed) + " " + std::to_string(elapsed) + "\n" + journal + "E\n";
    }
    bool resumeData(std::istream &in) {
        float seconds;
        if (!(in >> hero >> n >> chapter >> seed >> seconds) || !heroes.count(hero) || n < 0 ||
            n >= int(fights.size()) || seconds < 0 || seconds > 1e8)
            return false;
        restoring = true;
        start();
        char op;
        while (in >> op) {
            if (op == 'E' && svc && !svc->finished()) {
                fx->tick(*svc, 0, true);
                elapsed = seconds;
                restoring = false;
                loadedSave = true;
                music(run->stage() == 2 ? "Boss1" : "Level1");
                tick(0);
                return true;
            }
            if (op == 'R' && chart) {
                string id;
                if (!(in >> id) || !offers.count(id))
                    break;
                pickRoute(id);
            } else if (op == 'A' && svc) {
                int k;
                IntentRequest req;
                req.actor = 11;
                if (!(in >> k >> req.itemUid >> req.target))
                    break;
                req.kind = ActionKind(k);
                if (!svc->submit(req).accepted)
                    break;
                logAction(req);
            } else if (op == 'C' && svc) {
                auto q = svc->pendingChoice();
                int count;
                if (!q || !(in >> count) || count < 0 || count > int(q->options.size()))
                    break;
                std::vector<EntityId> ids(count);
                for (auto &id : ids)
                    in >> id;
                if (!in || !svc->submitChoice(q->requestId, q->actor, ids).accepted)
                    break;
                logChoice(ids);
            } else if (op == 'W' && svc && svc->finished()) {
                unsigned reward;
                if (!(in >> reward) || reward > 3)
                    break;
                clear();
                run->finishBattle();
                if (!award(reward))
                    break;
            } else
                break;
        }
        restoring = false;
        return false;
    }
    void logAction(IntentRequest r) {
        journal += "A " + std::to_string(int(r.kind)) + " " + std::to_string(r.itemUid) + " " +
                   std::to_string(r.target) + "\n";
    }
    void logChoice(const std::vector<EntityId> &ids) {
        journal += "C " + std::to_string(ids.size());
        for (auto id : ids)
            journal += " " + std::to_string(id);
        journal += "\n";
    }
    bool award(unsigned code) {
        if (!run->apply({spire::CommandType::Reward, 11, code}))
            return false;
        journal += "W " + std::to_string(code) + "\n";
        room();
        return true;
    }
    void panel() {
        cancel();
        r->hoverAt({});
        popup = group(scene, "Overlay", 10);
        fit(popup);
        fill(popup, screen, {0, 0, 4}, 207);
        if (svc->finished()) {
            mapHud(popup);
            if (chapter && svc->outcome().victory && run->stage() < 2) {
                long long income = 0;
                for (auto &delta : svc->outcome().deltas)
                    if (delta.kind == RunDelta::Kind::Gold && delta.owner == 11)
                        income += delta.a;
                if (auto bg = art(popup, "menu/reward_panel", box(640, 338, 400, 510), true))
                    bg->setColor({90, 172, 232});
                fill(popup, box(640, 332, 333, 380), {3, 14, 22}, 202);
                art(popup, "menu/reward_banner", box(640, 563, 542, 96), true);
                caption(popup, "搜刮！", box(640, 578, 310, 56), 37);
                if (income)
                    link(popup, "money", box(640, 449, 326, 69),
                         std::to_string(income) + " 金币（自动结算）", "reward_item_button",
                         "reward_icon_money");
                link(popup, "resume", box(640, income ? 366 : 449, 326, 69), "将一张牌添加到你的牌组。",
                     "reward_item_button", "reward_icon_card");

            } else {
                caption(popup, svc->outcome().victory ? "战斗胜利" : "战斗失败", box(640, 471, 490, 74),
                        45, gold);
                link(popup, "resume", box(640, 366, 275, 56), "继续结算", "reward_item_button");
            }
            return;
        }
        caption(popup, "已暂停", box(640, 548, 490, 72), 48, gold);
        float y = 463;
        for (auto key : {"resume", "设置", "百科大全", "abandon", "save"}) {
            string k = key;
            link(popup, k, box(640, y, 276, 56),
                 k == "resume"    ? "继续"
                 : k == "abandon" ? "放弃"
                 : k == "save"    ? "保存并退出"
                                  : k,
                 "reward_item_button");
            y -= 68;
        }
        back(popup);
    }

    void handleExtra(Vec2 w) {
        if (hit(extra, "back", w))
            closeExtra();
        else if (hit(extra, "prev", w))
            show(section, sheetIndex - 1);
        else if (hit(extra, "next", w))
            show(section, sheetIndex + 1);
        else if (hit(extra, "confirm", w)) {
            if (run)
                record(false, true);
            else if (!testing)
                std::remove("resume.txt");
            menu();
        } else
            for (int px : sizes)
                if (hit(extra, std::to_string(px), w)) {
                    resize(px);
                    show("设置");
                    return;
                }
    }
    void overlayClick(Vec2 w) {
        if (svc->finished()) {
            if (box(1137, 694, 48, 48).containsPoint(w)) {
                showMap(true);
                return;
            }
            if (box(1244, 694, 48, 48).containsPoint(w)) {
                show("设置");
                return;
            }
            if (box(1190, 694, 48, 48).containsPoint(w)) {
                show("牌组");
                return;
            }
        }
        if (hit(popup, "resume", w) || hit(popup, "back", w))
            escape();
        else if (hit(popup, "设置", w))
            show("设置");
        else if (hit(popup, "百科大全", w))
            show("百科大全");
        else if (hit(popup, "abandon", w))
            show("放弃当前游戏");
        else if (hit(popup, "save", w) && !testing) {
            if (!loadedSave && std::ifstream("resume.txt").good()) {
                caption(popup, "已有存档，请先完成或放弃原对局", box(640, 95, 480, 34), 20, coral);
                return;
            }
            std::ofstream out("resume.tmp");
            out << saveData();
            out.close();
            if (out && MoveFileExW(L"resume.tmp", L"resume.txt", MOVEFILE_REPLACE_EXISTING))
                menu();
            else
                caption(popup, "保存失败，请检查目录权限", box(640, 95, 420, 34), 20, coral);
        }
    }
    void tick(float dt) {
        if (extra)
            return;
        if (run && !popup && (svc || chart))
            elapsed += dt;
        if (!svc || popup || chart)
            return;
        fx->tick(*svc, dt, testing);
        if (fx->playing())
            return;
        if (svc->finished()) {
            panel();
            return;
        }
        if (!choice && svc->pendingChoice()) {
            choice = svc->pendingChoice();
            picks.clear();
            r->showChoicePrompt(*choice);
            r->setChoiceHighlights(choice->requestId, picks);
        }
    }
    void submit(IntentRequest req) {
        auto result = svc->submit(req);
        if (!result.accepted)
            r->showReject(result.reason);
        else {
            logAction(req);
            tick(0);
        }
    }
    void escape() {
        if (extra) {
            closeExtra();
            return;
        }
        if (chart) {
            if (chart->stopTool())
                return;
            if (svc)
                hideMap();
            else
                menu();
            return;
        }
        if (page) {
            if (page->getChildByName("quit"))
                Director::getInstance()->end();
            else if (!run || run->page() == State::Result)
                menu();
            return;
        }
        if (fx && fx->playing() && !popup) {
            fx->tick(*svc, 0, true);
            tick(0);
            return;
        }
        if (drag) {
            cancel();
            return;
        }
        if (deck) {
            deck = false;
            r->closeDeck();
            return;
        }
        if (popup) {
            if (svc->finished())
                settle();
            else {
                popup->removeFromParent();
                popup = nullptr;
            }
            return;
        }
        panel();
    }
    void settle() {
        fx.reset();
        svc = nullptr;
        popup->removeFromParent();
        popup = nullptr;
        run->finishBattle();
        if (run->page() == State::Result)
            record(run->victory());
        room();
    }
    void down(Vec2 w) {
        if (extra) {
            handleExtra(w);
            return;
        }
        if (chart) {
            if (run && box(1244, 694, 48, 48).containsPoint(w)) {
                if (svc && !popup) {
                    hideMap();
                    panel();
                } else
                    show("设置");
                return;
            }
            if (run && box(1190, 694, 48, 48).containsPoint(w)) {
                if (svc && !popup) {
                    hideMap();
                    deck = r->viewingDeck();
                    r->openDeck(initial);
                } else
                    show("牌组");
                return;
            }
            if (hit(chart, "MapCloseButton", w) || (svc && box(1137, 694, 48, 48).containsPoint(w))) {
                chart->stopTool();
                escape();
                return;
            }
            if (chart->beginMark(w))
                return;
            if (auto id = chart->hitRoute(w)) {
                if (run)
                    pickRoute(*id);
                else
                    exampleSelect(*id);
            }
            return;
        }
        if (page) {

            if (hit(page, "leave", w)) {
                menu();
                return;
            }
            if (hit(page, "again", w)) {
                selectHero();
                return;
            }
            if (run) {
                for (unsigned i = 0; i < run->prizes().size(); i++)
                    if (hit(page, "pick" + std::to_string(i), w)) {
                        if (!award(i))
                            caption(page, run->error(), box(640, 24, 960, 38), 17, coral);
                        return;
                    }
                return;
            }
            for (auto k : {"记录", "统计数据", "设置", "百科大全"})
                if (hit(page, k, w)) {
                    show(k);
                    return;
                }
            if (hit(page, "abandon", w)) {
                show("放弃当前游戏");
                return;
            }
            if (hit(page, "continue", w)) {
                std::ifstream in("resume.txt");
                if (!resumeData(in)) {
                    hero = "ironclad";
                    n = 0;
                    menu();
                    caption(page, "存档不兼容", box(1000, 141, 330, 50), 21, coral);
                }
                return;
            }
            if (hit(page, "go", w) || hit(page, "practice", w)) {
                chapter = hit(page, "go", w);
                selectHero();
                return;
            }
            if (hit(page, "example", w)) {
                previous.clear();
                example();
                return;
            }
            if (hit(page, "quit", w)) {
                Director::getInstance()->end();
                return;
            }
            if (hit(page, "Back", w)) {
                menu();
                return;
            }
            if (!chapter && hit(page, "Difficulty", w)) {
                n = (n + 1) % fights.size();
                selectHero();
                return;
            }
            if (hit(page, "Start", w)) {
                start();
                return;
            }
            for (auto &h : heroes)
                if (hit(page, h.first, w)) {
                    hero = h.first;
                    selectHero();
                    return;
                }
            return;
        }
        if (popup) {
            overlayClick(w);
            return;
        }
        if (fx->playing())
            return;
        if (choice) {
            for (auto &o : choice->options)
                if (hit(host, "ChoiceOption_" + std::to_string(o.id), w)) {
                    auto i = std::find(picks.begin(), picks.end(), o.id);
                    if (i != picks.end())
                        picks.erase(i);
                    else {
                        if (choice->maxPick == 1)
                            picks.clear();
                        if (int(picks.size()) < choice->maxPick)
                            picks.push_back(o.id);
                    }
                    r->setChoiceHighlights(choice->requestId, picks);
                    return;
                }
            bool skip = hit(host, "ChoiceCancelButton", w);
            if (skip)
                picks.clear();
            if (skip || hit(host, "ChoiceConfirmButton", w)) {
                auto ok = svc->submitChoice(choice->requestId, choice->actor, picks);
                if (ok.accepted) {
                    logChoice(picks);
                    choice.reset();
                    r->hideChoicePrompt();
                    tick(0);
                } else
                    r->showReject(ok.reason);
            }
            return;
        }
        if (auto t = r->hitPile(w)) {
            showPile(*r, svc, 11, *t);
            deck = r->viewingDeck();
            return;
        }
        if (deck) {
            if (!r->deckClick(w))
                escape();
            return;
        }
        if (hit(host, "MapButton", w)) {
            cancel();
            r->hoverAt({});
            showMap(true);
            return;
        }
        if (hit(host, "DeckButton", w)) {
            deck = r->viewingDeck();
            r->openDeck(initial);
            return;
        }
        if (hit(host, "PauseButton", w) || hit(host, "AbandonButton", w)) {
            panel();
            return;
        }
        if (hit(host, "EndTurnButton", w)) {
            submit({ActionKind::EndTurn, 11, 0, kNoEntity});
            return;
        }
        auto card = r->hitCard(w), pot = r->hitPotion(w);
        if (!card && !pot)
            return;
        for (auto &a : svc->options(11))
            if ((card && a.kind == ActionKind::PlayCard && a.itemUid == *card) ||
                (pot && a.kind == ActionKind::UsePotion && a.itemUid == *pot)) {
                drag = a;
                r->beginDrag(a.kind, 11, a.itemUid, a.targets);
                return;
            }
        r->showReject(RejectReason::ForbiddenByRule);
    }
    EntityId target(Vec2 w) { return drag->needsTarget ? r->hitEntity(w) : kNoEntity; }
    bool legal(Vec2 w) {
        return drag->needsTarget ? std::find(drag->targets.begin(), drag->targets.end(), target(w)) !=
                                       drag->targets.end()
                                 : w.y > 220 && w.y < 650;
    }
    void move(Vec2 w) {
        if (!chart && page && run && run->page() == State::Reward) {
            rewardHover(w);
            return;
        }
        if (extra)
            return;
        if (!chart && (popup || page)) {
            auto parent = popup ? popup : page;
            for (auto c : parent->getChildren())
                if (auto l = dynamic_cast<Label *>(c->getChildByName("Title"))) {
                    bool hover = c->getBoundingBox().containsPoint(parent->convertToNodeSpace(w));
                    l->setTextColor(Color4B(hover ? gold : ivory));
                }
            return;
        }
        if (chart) {
            chart->moveMark(w);
            chart->hoverAt(w);
            return;
        }
        if (svc && r && !popup && !drag)
            r->hoverAt(w);
        if (drag)
            r->moveDrag(w, target(w), legal(w));
    }
    void up(Vec2 w) {
        if (chart) {
            chart->moveMark(w);
            chart->endMark();
            return;
        }
        if (!drag)
            return;
        bool ok = legal(w);
        IntentRequest req{drag->kind, 11, drag->itemUid, target(w)};
        cancel();
        if (ok)
            submit(req);
    }
    void mouse(Vec2 w, EventMouse::MouseEventType t) {
        EventMouse e(t);
        e.setCursorPosition(w.x, w.y);
        e.setMouseButton(EventMouse::MouseButton::BUTTON_LEFT);
        Director::getInstance()->getEventDispatcher()->dispatchEvent(&e);
    }
    void click(Vec2 w) {
        mouse(w, EventMouse::MouseEventType::MOUSE_DOWN);
        mouse(w, EventMouse::MouseEventType::MOUSE_UP);
    }
    Vec2 routePos(string id) {
        chart->focus(id);
        for (auto *child : chart->getChildren())
            if (auto *tile = child->getChildByName("Routes")) {
                auto *node = tile->getChildByName("Room_" + id);
                if (node)
                    return node->convertToWorldSpace(Vec2::ZERO);
            }
        throw std::runtime_error("missing " + id);
    }
    void testGold() {
        auto scenario = db;
        for (auto &enemy : scenario.enemies)
            enemy.minHp = enemy.maxHp = 1;
        hero = "ironclad";
        chapter = true;
        auto snap = ContentLoader::buildSnapshotFromPreset(heroes.at(hero), 11);
        auto &player = snap.party.front();
        player.deck.resize(5);
        player.deck.front().defId = db.cardId("hand_of_greed");
        spire::MatchConfig cfg;
        cfg.seed = 86;
        cfg.chapter = true;
        cfg.party.push_back({player});
        clear();
        path = {};
        previous.clear();
        run = std::make_unique<spire::Match>(scenario, lib, cfg);
        room();
        pickRoute("0-0");
        submit({ActionKind::PlayCard, 11, player.deck.front().uid, svc->view().enemies.front().id});
        if (!popup || !popup->getChildByName("money"))
            throw std::runtime_error("money display");
        click({1137, 694});
        if (!chart)
            throw std::runtime_error("loot map");
        escape();
        if (!popup || chart)
            throw std::runtime_error("loot return");
        click({640, 366});
        move({335, 335});
        click({335, 335});
        auto &after = run->party().front().character;
        if (after.gold != player.gold + 20 || after.deck.size() != player.deck.size() + 1)
            throw std::runtime_error("gold and reward");
        log << "PASS Hand of Greed " << player.gold << " -> " << after.gold << " and reward"
            << std::endl;
        menu();
    }
    void testEncyclopedia() {
        AutoreleasePool catalogPool;
        auto rows = encyclopediaRows(db, look);
        if (rows.size() != db.cards.size() + db.relics.size())
            throw std::runtime_error("encyclopedia count");
        auto checkItem = [&](const auto& item, const string& type) {
            const auto key = type + "." + std::to_string(item.id);
            const auto detail = look.tr(key + ".desc");
            if (detail.empty() || detail == "暂无说明" || detail != look.tr(type + "." + item.slug + ".desc") ||
                look.tr(item.key) != look.tr(key))
                throw std::runtime_error("invalid catalog text " + key);
        };
        for (auto& item : db.potions) checkItem(item, "potion");
        for (auto& item : db.relics) checkItem(item, "relic");
        for (auto& item : db.cards) checkItem(item, "card");
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i % 7 == 0) show("百科大全", int(i / 7));
            auto row = dynamic_cast<Label*>(extra->getChildByName("Entry" + std::to_string(i % 7)));
            auto line = rows[i];
            std::replace(line.begin(), line.end(), '\n', ' ');
            if (!row || row->getString() != line || line.find(".desc") != string::npos ||
                line.find(".name") != string::npos || line.find("暂无说明") != string::npos ||
                line.find_first_of("{}") != string::npos)
                throw std::runtime_error("invalid encyclopedia row " + std::to_string(i));
        }
        closeExtra();
        if (look.tr("relic.unknown.name.desc", "暂无说明") != "暂无说明" ||
            look.tr("选择手牌", "请选择") != "选择手牌")
            throw std::runtime_error("translation fallback");
        log << "PASS encyclopedia rows=" << rows.size() << " pages=" << (rows.size()+6)/7
            << " relics=" << db.relics.size() << " potions=" << db.potions.size() << std::endl;
    }
    void test() {
        testEncyclopedia();
        auto tested = testEventPanels();
        log << "PASS event panels " << tested << std::endl;
        testGold();
        click({640, 162});
        click({398, 404});
        if (width != 960 || Director::getInstance()->getOpenGLView()->getFrameZoomFactor() != .75f)
            throw std::runtime_error("resize");
        click({882, 404});
        escape();
        for (int y : {246, 204, 120}) {
            click({640, float(y)});
            if (!extra)
                throw std::runtime_error("menu");
            escape();
        }
        log << "PASS menu and resize" << std::endl;
        click({640, 288});
        if (!chart)
            throw std::runtime_error("example");
        click({26, 42});
        down({301, 250});
        move({433, 250});
        up({450, 250});
        if (chart->drawing().size() != 1 || chart->hitRoute(routePos("a")))
            throw std::runtime_error("pen");
        chart->focus("h");
        chart->focus("gate");
        click({68, 42});
        click({380, 250});
        if (chart->drawing().size() != 2)
            throw std::runtime_error("erase");
        click({110, 42});
        if (!chart->drawing().empty())
            throw std::runtime_error("clear");
        log << "PASS drawing" << std::endl;
        click(routePos("b"));
        if (previous != "b")
            throw std::runtime_error("branch");
        click(routePos("f"));
        if (previous != "f")
            throw std::runtime_error("merge");
        for (auto id : {"l", "r", "u", "h"})
            click(routePos(id));
        if (previous != "h")
            throw std::runtime_error("boss");
        escape();
        log << "PASS branches" << std::endl;
        click({640, 372});
        if (!page || !page->getChildByName("Start"))
            throw std::runtime_error("menu");
        click({777, 389});
        if (hero != "regent")
            throw std::runtime_error("hero");
        click({790, 104});
        if (!chart)
            throw std::runtime_error("no map");
        click({26, 42});
        down({202, 322});
        move({212, 366});
        up({250, 378});
        escape();
        click(routePos("0-1"));
        if (!svc)
            throw std::runtime_error("start");
        click({1137, 694});
        if (!chart || chart->hitRoute({660, 156}))
            throw std::runtime_error("battle map");
        if (chart->drawing().empty())
            throw std::runtime_error("persist");
        click({58, 110});
        if (chart)
            throw std::runtime_error("return");
        RouteView stress;
        for (int f = 0; f < 15; f++)
            for (int i = 0; i <= f % 9; i++) {
                auto id = std::to_string(f) + "_" + std::to_string(i);
                stress.nodes.push_back({id, f, RoomIcon(i % 7), RouteState::Available, id});
                if (f)
                    stress.edges.push_back({std::to_string(f - 1) + "_0", id});
            }
        auto *testMap = RouteMap::create();
        scene->addChild(testMap);
        testMap->present(stress);
        for (auto &node : stress.nodes) {
            if (!testMap->focus(node.id))
                throw std::runtime_error("focus");
            auto tile = testMap->getChildByName("Routes");
            auto c = testMap->getChildren();
            for (auto child : c)
                if (child->getChildByName("Routes"))
                    tile = child->getChildByName("Routes");
            auto w = tile->getChildByName("Room_" + node.id)->convertToWorldSpace(Vec2::ZERO);
            if (testMap->hitRoute(w) != node.id)
                throw std::runtime_error("scroll " + node.id);
        }
        testMap->removeFromParent();
        log << "PASS dynamic map" << std::endl;
        auto area = r->layout().cards.front();
        auto position = center(area.bounds);
        auto *original =
            r->canvas()->getChildByName("Field")->getChildByName("Hand_" + std::to_string(area.id));
        r->hoverAt(position);
        if (original->isVisible())
            throw std::runtime_error("hover duplicate");
        r->beginDrag(ActionKind::PlayCard, 11, area.id, {});
        r->moveDrag({500, 306}, kNoEntity, false);
        if (original->isVisible())
            throw std::runtime_error("drag duplicate");
        auto copy = svc->view().party.front().hand.front();
        copy.previewDamage = 41;
        r->setDragPreview(copy);
        r->setDragPreview(std::nullopt);
        r->endDrag();
        if (!original->isVisible())
            throw std::runtime_error("restore");
        log << "PASS lift, drag, restore" << std::endl;
        ChoicePrompt probe;
        probe.requestId = 45;
        probe.actor = 11;
        probe.promptKey = "选择手牌";
        probe.options = {{30, "打击"}, {31, "防御"}, {32, "打击"}};
        for (auto bounds : std::vector<std::pair<int, int>>{{0, 2}, {1, 3}, {2, 2}}) {
            probe.minPick = bounds.first;
            probe.maxPick = bounds.second;
            r->showChoicePrompt(probe);
            if (bool(host->getChildByName("ChoiceCancelButton")) != (probe.minPick == 0))
                throw std::runtime_error("skip");
            for (int count = 0; count <= 3; count++) {
                std::vector<EntityId> ids = {99};
                for (int i = 0; i < count; i++)
                    ids.push_back(30 + i);
                if (count)
                    ids.push_back(30);
                r->setChoiceHighlights(45, ids);
                if (bool(host->getChildByName("ChoiceConfirmButton")) !=
                    (count >= probe.minPick && count <= probe.maxPick))
                    throw std::runtime_error("confirm");
            }
            r->hideChoicePrompt();
        }
        log << "PASS range selection" << std::endl;
        log << "PASS mouse menu -> regent -> battle" << std::endl;
        BattleCardView v;
        v.previewDamage = 7;
        v.previewBlock = 0;
        v.starCost = 2;
        if (cardText("{D}/{B}/{S}/{M}/{D}", &v) != "7/0/2/?/7" || cardText("固定 6 点") != "固定 6 点" ||
            cardText("{D}") != "?")
            throw std::runtime_error("display");
        for (auto &c : db.cards)
            if (cardText(look.upgradedDescription.at(c.id)).find_first_of("{?") != string::npos ||
                cardText(look.description.at(c.id)).find_first_of("{?") != string::npos ||
                cardText("{D:6}", &v) != "7" || cardText("{B:5}", &v) != "0" || cardText("{D:6}") != "6")
                throw std::runtime_error("upgrade");
        log << "PASS text " << db.cards.size() << std::endl;
        chapter = false;
        for (int i = 0; i < int(fights.size()); ++i) {
            n = i;
            for (auto &h : heroes) {
                AutoreleasePool encounterPool;
                hero = h.first;
                start();
                if (hero == "necrobinder") {
                    auto a = svc->view().party.front();
                    log << "Osty hp=" << a.ostyHp << std::endl;
                    if (!a.ostyHp || !host->getChildByName("BattleCanvas")
                                          ->getChildByName("Field")
                                          ->getChildByName("Osty"))
                        throw std::runtime_error("Osty");
                }
                log << hero << " " << fights[n] << " ok" << std::endl;
            }
        }
        // 自测在一帧中连续运行多局，每局结束时释放临时节点。
        for (testSeed = 86; testSeed <= 94; testSeed++) {
            AutoreleasePool chapterPool;
            chapter = true;
            n = 0;
            hero = testSeed == 86 || testSeed == 94 ? "ironclad"
                   : testSeed % 3 == 0              ? "regent"
                   : testSeed % 3 == 1              ? "silent"
                                                    : "necrobinder";
            selectHero();
            click({790, 104});
            for (int stage = 0; stage < 3; stage++) {
                if (stage < 2)
                    click(routePos(std::to_string(stage) + "-0"));
                if (!svc)
                    throw std::runtime_error("no battle");
                if (stage == 1 && testSeed == 86) {
                    escape();
                    click({640, 395});
                    if (!extra || !popup)
                        throw std::runtime_error("pause settings");
                    escape();
                    escape();
                    auto before = saveData();
                    std::istringstream in(before);
                    if (!resumeData(in) || saveData() != before || run->stage() != 1)
                        throw std::runtime_error("resume");
                    log << "PASS resume after rewards" << std::endl;
                }
                click({1230, 47});
                if (deck)
                    throw std::runtime_error("empty discard");
                click({1142, 47});
                if (deck)
                    throw std::runtime_error("empty exhaust");
                click({49, 47});
                move({241, 453});
                if (!deck)
                    throw std::runtime_error("pile");
                escape();
                int moves = 0;
                while (!svc->finished() && moves++ < 240) {
                    if (moves >= 89 && moves % 10 == 0)
                        log << "progress " << moves << " round " << svc->view().round << " picks "
                            << picks.size() << " enemy " << svc->view().enemies.front().hp << std::endl;
                    if (moves == 3 && testSeed == 86) {
                        auto a = svc->view().party.front();
                        std::istringstream in(saveData());
                        if (!resumeData(in))
                            throw std::runtime_error("resume turn");
                        auto b = svc->view().party.front();
                        if (a.hp != b.hp || a.hand.size() != b.hand.size() || a.energy != b.energy)
                            throw std::runtime_error("resume mismatch");
                    }
                    if (choice) {
                        auto c = *choice;
                        for (int i = 0; i < c.minPick; i++)
                            picks.push_back(c.options[i].id);
                        r->setChoiceHighlights(c.requestId, picks);
                        down({c.minPick == 0 ? 765.f : 640.f, 128});
                        continue;
                    }
                    bool played = false;
                    auto opts = svc->options(11);
                    if (testSeed > 86)
                        std::stable_sort(opts.begin(), opts.end(), [](auto &a, auto &b) {
                            auto score = [](auto &o) {
                                return o.defId == 10   ? 10
                                       : o.defId == 6  ? 9
                                       : o.defId == 3  ? 8
                                       : o.needsTarget ? 2
                                                       : 1;
                            };
                            return score(a) > score(b);
                        });
                    for (auto &a : opts)
                        if (a.kind == ActionKind::PlayCard) {
                            for (auto &area : r->layout().cards)
                                if (area.id == a.itemUid) {
                                    Vec2 dest = a.needsTarget
                                                    ? center(r->layout().units.at(a.targets.front()))
                                                    : Vec2(640, 425);
                                    mouse(center(area.bounds), EventMouse::MouseEventType::MOUSE_DOWN);
                                    mouse(dest, EventMouse::MouseEventType::MOUSE_MOVE);
                                    mouse(dest, EventMouse::MouseEventType::MOUSE_UP);
                                    played = true;
                                    break;
                                }
                            if (played)
                                break;
                        }
                    if (!played)
                        click({1165, 169});
                }
                if (!popup || !svc->finished())
                    throw std::runtime_error("battle unfinished");
                log << "PASS " << moves << " moves victory=" << svc->outcome().victory << std::endl;
                auto balance = run->party()[0].character.gold;
                for (auto &d : svc->outcome().deltas)
                    if (d.kind == RunDelta::Kind::Gold && d.owner == 11)
                        balance += d.a;
                click(center(popup->getChildByName("resume")->getBoundingBox()));
                if (run->party()[0].character.gold != balance)
                    throw std::runtime_error("settlement gold");
                if (run->page() == State::Result)
                    break;
                if (run->page() != State::Reward)
                    throw std::runtime_error("no reward");
                auto coins = run->party()[0].character.gold;
                auto count = run->party()[0].character.deck.size();
                auto expected = run->prizes()[testSeed > 86 && (testSeed + stage) % 2 == 0 ? 1 : 0];
                move({335, 335});
                click({testSeed > 86 && (testSeed + stage) % 2 == 0 ? 640.f : 335.f, 225});
                if (run->party()[0].character.gold != coins)
                    throw std::runtime_error("gold");
                if (run->party()[0].character.deck.size() != count + 1)
                    throw std::runtime_error("reward");
                if (run->party()[0].character.deck.back().defId != expected)
                    throw std::runtime_error("award");
                log << "PASS reward " << hero << " " << db.card(expected).slug << " " << stage
                    << std::endl;
            }
            if (run->page() != State::Result || run->battlesSettled() != 3)
                throw std::runtime_error("chapter");
            log << "PASS chapter " << testSeed << " victory=" << run->victory() << std::endl;
            bool won = run->victory();
            click({1135, 667});
            if (!page || !page->getChildByName("go"))
                throw std::runtime_error("menu return");
            if (won)
                break;
        }
        Director::getInstance()->end();
    }
    bool applicationDidFinishLaunching() override {
        auto d = Director::getInstance();
        auto gl = GLViewImpl::createWithRect("Spire", {0, 0, 1280, 720});
        d->setOpenGLView(gl);
        gl->setDesignResolutionSize(1280, 720, ResolutionPolicy::SHOW_ALL);
        FileUtils::getInstance()->addSearchPath("Resources/", true);
        string error;
        if (!ContentLoader::loadFromDirectory("data", db, heroes, &error))
            throw std::runtime_error(error);
        for (auto &e : db.encounters)
            fights.push_back(e.id);
        if (fights.empty())
            throw std::runtime_error("No encounters");
        look = battleAppearance(db, heroes);
        std::ifstream("profile.txt") >> attempts >> wins;
        int px;
        if (!testing && std::ifstream("window.txt") >> px)
            resize(px);
        scene = Scene::create();
        d->runWithScene(scene);
        menu();
        auto m = EventListenerMouse::create();
        m->onMouseDown = [this](EventMouse *e) {
            if (e->getMouseButton() == EventMouse::MouseButton::BUTTON_LEFT)
                down(Vec2(e->getCursorX(), e->getCursorY()));
            else if (chart)
                chart->stopTool();
            else
                cancel();
        };
        m->onMouseUp = [this](EventMouse *e) { up(Vec2(e->getCursorX(), e->getCursorY())); };
        m->onMouseMove = [this](EventMouse *e) { move(Vec2(e->getCursorX(), e->getCursorY())); };
        m->onMouseScroll = [this](EventMouse *e) {
            if (extra)
                return;
            if (chart)
                chart->scrollBy({e->getScrollX() * 50, e->getScrollY() * 50});
            else if (deck)
                r->scrollDeck(e->getScrollY() * 40);
        };
        d->getEventDispatcher()->addEventListenerWithSceneGraphPriority(m, scene);
        auto k = EventListenerKeyboard::create();
        k->onKeyPressed = [this](EventKeyboard::KeyCode c, Event *) {
            using K = EventKeyboard::KeyCode;
            if (c == K::KEY_ESCAPE)
                escape();
            else if (chart && !extra) {
                if (c == K::KEY_LEFT_ARROW)
                    chart->scrollBy({-120, 0});
                if (c == K::KEY_RIGHT_ARROW)
                    chart->scrollBy({120, 0});
                if (c == K::KEY_UP_ARROW)
                    chart->scrollBy({0, 120});
                if (c == K::KEY_DOWN_ARROW)
                    chart->scrollBy({0, -120});
            }
        };
        d->getEventDispatcher()->addEventListenerWithSceneGraphPriority(k, scene);
        scene->schedule([this](float dt) { tick(dt); }, 0, "play");
        if (testing) {
            log.open("spire-test.log");
            scene->scheduleOnce([this](float) { test(); }, .1f, "test");
        }
        return true;
    }
};
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR args, int) {
    wchar_t path[32768];
    GetModuleFileNameW(nullptr, path, 32768);
    *wcsrchr(path, L'\\') = 0;
    SetCurrentDirectoryW(path);
    Game game;
    game.testing = string(args).find("--test") != string::npos;
    try {
        return game.Application::run();
    } catch (const std::exception &e) {
        std::ofstream("spire-error.log") << e.what();
        if (!game.testing)
            MessageBoxA(nullptr, e.what(), "Spire", MB_OK);
        return 1;
    }
}
