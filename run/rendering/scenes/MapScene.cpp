#include "run/rendering/scenes/MapScene.h"
#include "run/interaction/MapInput.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/MapView.hpp"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/RewardOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"
#include "ui/CocosGUI.h"
#include <algorithm>

USING_NS_CC;

namespace spire {

Scene* MapScene::createScene() {
    return MapScene::create();
}

bool MapScene::init() {
    if (!Scene::init()) return false;

    auto& run = SceneNavigator::instance().run();

    auto* bg = UiTheme::makeSpriteOrFallback("images/bg/bg_map.png", Size(1280, 720), Color4B(40, 32, 24, 255));
    bg->setPosition(Vec2(640.0f, 360.0f));
    if (run.currentAct() == 2) bg->setColor(Color3B(212, 228, 242));
    else if (run.currentAct() == 3) bg->setColor(Color3B(214, 198, 244));
    addChild(bg, 0);

    auto* hud = TopHudBar::create(run);
    hud->setOnDeckClicked([this, &run]() {
        auto* ov = DeckViewerOverlay::create("当前牌组", run.localDeck());
        ov->setName("modal_overlay");
        addChild(ov, 30);
    });
    hud->setOnPotionDiscarded([this]() {
        if (auto* ov = dynamic_cast<RewardOverlay*>(getChildByName("modal_overlay"))) {
            ov->refresh();
        }
    });
    addChild(hud, 20);

    auto* route = render::RouteMap::create();
    route->setName("route_map");
    addChild(route, 1);
    route->present(makeRouteView(run, run.phase() == RunPhase::PostCombatReward));
    route->getChildByName("MapCloseButton")->setVisible(false);
    rooms::bindMapInput(route, false);
    if (run.isMultiplayer()) {
        auto* voteOverlay = route->addAnnotations();
        auto nodePos = [route, voteOverlay](const MapNode& n) {
            auto world = route->nodePosition(std::to_string(n.id.value()));
            return world ? voteOverlay->convertToNodeSpace(*world) : Vec2::ZERO;
        };
        auto* voteStatusLbl = UiTheme::makeLabel("", 15.f, theme::kGoldText);
        voteStatusLbl->setPosition({1145, 606});
        addChild(voteStatusLbl, 5);
        auto* voteRosterLbl = UiTheme::makeLabel("", 14.f, theme::kCreamText);
        voteRosterLbl->setPosition({1145, 144});
        addChild(voteRosterLbl, 5);
        auto refreshVotes = [&run, voteOverlay, voteStatusLbl, voteRosterLbl, nodePos]() {
            if (!voteOverlay) return;
            voteOverlay->removeAllChildren();
            const auto& votes = run.mapVote().votes();
            const int req = run.requiredRoomReadyCount();
            const bool disagree = run.mapVote().hasDisagreement();
            if (voteStatusLbl) {
                if (disagree) {
                    voteStatusLbl->setString("意见分歧！请全员\n选择同一关卡 (" + std::to_string(votes.size()) + "/" + std::to_string(req) + ")");
                    voteStatusLbl->setColor(theme::kRedText);
                } else {
                    voteStatusLbl->setString("路线投票: " + std::to_string(votes.size()) + "/" + std::to_string(req) + "\n(需全员一致进入)");
                    voteStatusLbl->setColor(theme::kBlueText);
                }
            }
            if (voteRosterLbl) {
                std::string roster;
                for (const Player* p : run.partyPlayers()) {
                    if (!p) continue;
                    auto it = votes.find(p->uid.value());
                    std::string targetTxt = run.offline(p->uid) ? "离线" : "未选择";
                    if (it != votes.end() && it->second.isValid()) {
                        if (const MapNode* mn = run.map().findNode(it->second)) {
                            targetTxt = roomTypeNameCn(mn->type);
                        }
                    }
                    if (!roster.empty()) roster += "\n";
                    roster += p->name() + ": " + targetTxt;
                }
                voteRosterLbl->setString(roster);
            }

            std::unordered_map<std::uint32_t, std::vector<const Player*>> votersByNode;
            for (const Player* p : run.partyPlayers()) {
                if (!p) continue;
                auto it = votes.find(p->uid.value());
                if (it != votes.end() && it->second.isValid()) {
                    votersByNode[it->second.value()].push_back(p);
                }
            }
            const PlayerId myId = run.localPlayerId();
            for (const auto& kv : votersByNode) {
                const MapNode* n = run.map().findNode(MapNodeId(kv.first));
                if (!n) continue;
                const auto& voters = kv.second;
                const Vec2 p = nodePos(*n) + Vec2(28.0f, 22.0f);
                auto* b = DrawNode::create();
                b->drawSolidCircle(p, 15.0f, 0.0f, 18,
                                   (static_cast<int>(voters.size()) >= req) ? Color4F(0.16f, 0.68f, 0.34f, 0.95f)
                                                                            : Color4F(0.14f, 0.56f, 0.96f, 0.95f));
                b->drawCircle(p, 15.0f, 0.0f, 18, false, Color4F(0.98f, 0.92f, 0.65f, 0.95f));
                voteOverlay->addChild(b, 0);
                auto* t = UiTheme::makeLabel(std::to_string(voters.size()) + "/" + std::to_string(req), 10.5f, Color3B::WHITE);
                t->setPosition(p);
                voteOverlay->addChild(t, 1);

                float chipY = nodePos(*n).y + 42.0f;
                for (const Player* vp : voters) {
                    const bool isMe = (vp->uid == myId);
                    auto* chip = UiTheme::makeLabel(vp->name(), 11.5f, isMe ? theme::kGoldText : theme::kGreenText);
                    chip->setPosition(Vec2(nodePos(*n).x, chipY));
                    voteOverlay->addChild(chip, 2);
                    chipY += 15.0f;
                }
            }
        };
        refreshVotes();
        if (run.phase() != RunPhase::PostCombatReward) {
            SceneNavigator::instance().setOnCoopStateUpdated([refreshVotes, hud]() {
                if (hud) hud->refresh();
                refreshVotes();
            });
        }
        auto* noticeLbl = UiTheme::makeLabel("", 13.0f, theme::kRedText, TextHAlignment::CENTER, 560.0f);
        noticeLbl->setPosition(Vec2(620.0f, 650.0f));
        addChild(noticeLbl, 21);
        rooms::watchNotice(noticeLbl);
    }

    if (run.phase() == RunPhase::PostCombatReward) {
        auto* ov = RewardOverlay::create(
            run,
            []() { rooms::leave(SceneNavigator::instance()); },
            [hud]() {
                if (hud) hud->refresh();
                rooms::rewardClaimed();
            });
        ov->setName("modal_overlay");
        addChild(ov, 50);
        if (run.isMultiplayer()) {
            SceneNavigator::instance().setOnCoopStateUpdated([hud, ov]() {
                if (hud) hud->refresh();
                if (ov) ov->refresh();
            });
        }
    }

    return true;
}

} // namespace spire
