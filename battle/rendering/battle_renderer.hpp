#pragma once
#include "battle/rendering/battle_board.hpp"
#include "battle/interaction/battle_interaction_api.hpp"
#include <functional>

namespace spire::render {
class Playback;
class BattleRenderer final : public battle::ui::IBattleLayoutQuery,
                             public battle::ui::IBattleUiFeedback {
    using Id = battle::EntityId;
    using Uid = std::uint32_t;
    using Hit = std::optional<Uid>;

  public:
    // owner 是交互层本身。先解除交互绑定，再销毁本对象。
    explicit BattleRenderer(Node &owner, Appearance look = {});
    ~BattleRenderer() override;
    BattleRenderer(const BattleRenderer &) = delete;
    BattleRenderer &operator=(const BattleRenderer &) = delete;
    // 宿主可接入 BattleService::previewCard，仅在拖拽目标改变时查询。
    std::function<std::optional<battle::BattleCardView>(Id, Uid, Id)> previewCard;
    // 交互层在指针移动时传入世界坐标，离开窗口时传空值。
    void hoverAt(std::optional<Vec2> world);
    bool inspectAt(const Vec2& world) override;
    void clearInspect() override;
    void resize();
    void present(const battle::BattleView &snapshot);
    void setAppearance(Appearance look);
    const Board &layout() const { return board; }
    std::string displayText(const std::string &key) const override { return style.tr(key, key); }
    std::string entityName(Id id) const override {
        const auto it = style.names.find(id);
        return it == style.names.end() ? std::to_string(id) : it->second;
    }
    Node *canvas() const { return root; }

    Id hitEntity(const Vec2 &) const override;
    Hit hitCard(const Vec2 &) const override;
    Hit hitPotion(const Vec2 &) const override;
    Hit hitReward(const Vec2 &) const override;
    bool hitDeckScrollArea(const Vec2 &) const override;
    void setHoveredActor(Id, const std::vector<battle::ActionOption> &) override;
    void setSelectedActor(Id) override;
    void beginDrag(battle::ActionKind, Id, Uid, const std::vector<Id> &) override;
    void moveDrag(const Vec2 &, Id, bool) override;
    // QA 版交互新增的虚函数。兼容旧版未声明该函数的接口。
    void setDragPreview(std::optional<battle::BattleCardView> preview) override;
    void endDrag() override;
    void showReject(battle::RejectReason) override;
    void showRewardReject(battle::ui::RewardRejectReason) override;
    void showRewardWindow(const std::vector<battle::ui::RewardView> &) override;
    void hideRewardWindow() override;
    void setHoveredReward(Uid) override;
    bool deckClick(Vec2) override;
    bool viewingDeck() const { return window == Window::Deck; }
    void openDeck(const std::vector<battle::BattleCardView> &) override;
    // B-I 确认可见角色后传入 pile() 副本。关闭及刷新均不改变战斗状态。
    void openPile(Id actor, battle::PileType type, const std::vector<battle::BattleCardView> &cards);
    std::optional<battle::PileType> hitPile(const Vec2 &world) const override;
    bool presentPile(Id actor, battle::PileType type,
                     const std::vector<battle::BattleCardView>& cards) override {
        openPile(actor, type, cards);
        return viewingDeck();
    }
    void closeDeck() override;
    void scrollDeck(float) override;
    void showChoicePrompt(const battle::ChoicePrompt &) override;
    void hideChoicePrompt() override;
    void setChoiceSelection(const std::vector<Id>& picks) override { setChoiceHighlights(prompt.requestId, picks); }
    void setChoiceHighlights(Uid request, const std::vector<Id> &ids);

  private:
    friend class Playback;
    enum class Window { None, Deck, Reward, Choice };
    Window window = Window::None;
    bool busy = false, dragging = false;
    Node *host, *root, *field, *hover, *drag, *cursor, *modal, *toast, *effects;
    Appearance style;
    battle::BattleView snapshot;
    Board board;
    std::vector<Node *> proxies;
    std::map<string, Rect> modalButtons;
    std::vector<Area> rewardAreas;
    std::vector<battle::ui::RewardView> rewards;
    std::vector<battle::BattleCardView> deck;
    battle::ChoicePrompt prompt;
    std::optional<std::vector<Id>> highlights;
    Uid hotReward = 0;
    Id selected = battle::kNoEntity;
    string hoverText;
    Hit lifted;
    void liftCard(Hit uid = {});
    Id pileOwner = battle::kNoEntity;
    std::optional<battle::PileType> pileTab;
    std::map<battle::PileType, Rect> tabs;
    bool resumeChoice = false;
    float offset = 0;
    std::optional<battle::BattleCardView> draggedCard;
    std::optional<battle::BattleCardView> displayedPreview;
    Id dragActor = battle::kNoEntity, previewTarget = battle::kNoEntity;
    Vec2 start;
    Node *ghost = nullptr;
    void clearProxies();
    void syncButtons();
    void lock(bool);
    void redrawWindow();
    void drawDeck();
    void deckHover(std::optional<Vec2>);
    int dragEnergy = -1, sortKey = -1, focusIndex = -1;
    bool descending = false, plus = false;
    std::vector<battle::BattleCardView> shown;
    void drawRewards();
    void drawChoice();
    void closeWindow(Window);
    void message(const string &);
    bool blocked() const { return busy || window != Window::None; }
};
} // namespace spire::render
