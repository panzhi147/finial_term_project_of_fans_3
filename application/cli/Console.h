#pragma once
#include "global/logic/GameSession.h"
#include "shared/EventLog.h"
#include <iostream>
#include <stdexcept>
namespace spire::cli {
using Args = std::vector<std::string>;
int number(const std::string& text, int maximum); // 1..maximum, throws on error
CharacterClass hero(const std::string&);
std::string heroName(CharacterClass);
uint64_t seed(const std::string& text = {});
class Console : public GameSession {
public:
    int loop();
    void execute(const Args&);
    void status();
    void changed(); // called after each successful command and network update
    void party();
    void deck();
    void relics();
    void potions();
    void stats();
    void submit(GameCommand); // throws on failure, prints submitted message for coop
    void confirm(std::string action, std::string question, std::function<void()> apply);
    void room(const Args&);
    void showRoom();
    void battle(const Args&);
    void showBattle();
    void updateBattle(); // called by changed(), drain events, settle single, auto-summary
    Args battleHistory, selected;
    std::unordered_map<uint32_t,std::string> cardNames;
    struct BattleRecord {
        bool active = false;
        uint32_t request = 0;
        int dealt = 0, taken = 0, block = 0, healing = 0, changes = 0, actions = 0;
        Args played;
    } record;
    std::vector<TypedEventBus::ScopedSubscription> battleSubscriptions;
    std::vector<NetVisualEvent> extraBattleEvents;
    std::string lastSummary;
    void lobby(const Args&);
    void showLobby();
    void poll(); // calls changed() and status() on network updates
    bool inLobby=false;
    std::string nickname, lobbyState;
    int port=27555;
    std::string saveFilePath() const override;
    std::string settingsFilePath() const override;
    std::string pending, question;
    std::function<void()> apply;
    bool closing=false, abandoned=false;
};
int runConsole();
}
