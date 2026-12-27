#pragma once

#include "battle/interaction/battle_interaction_api.hpp"

#include "base/CCEventListenerMouse.h"
#include "base/CCEventListenerTouch.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventMouse.h"
#include "base/CCTouch.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace spire::battle::ui {

/// 输入来源。
enum class InputSource : std::uint8_t {
    Mouse,  ///< 鼠标左键。
    Touch,  ///< 单指触摸。
};

/// 输入状态机。
enum class InputState : std::uint8_t {
    Idle,          ///< 空闲。
    CardSelected,  ///< 已点击拿起一张牌/药水，等待再次点击或拖动。
    Dragging,      ///< 鼠标按下/手指按下并移动，处于拖动中。
    Choosing,      ///< 正在回答选择请求。
    DeckOpen,      ///< 牌组窗口打开。
    RewardOpen,    ///< 战利品窗口打开。
    Finished,      ///< 战斗结束。
};

/// 统一指针事件处理器，由 BattleInteractionLayer::Impl 实现。
/// 鼠标左键和触摸都转换成同一套按下/移动/抬起/取消事件；
/// 鼠标滚轮单独走 onWheel。
class IBattleInputHandler {
public:
    virtual ~IBattleInputHandler() = default;

    /// 指针按下：鼠标左键或单指触摸。
    /// @param world  世界坐标。
    /// @param source 输入来源。
    virtual void onPointerDown(const cocos2d::Vec2& world,
                               InputSource source) = 0;

    /// 指针移动：鼠标移动或手指滑动。
    /// @param world  世界坐标。
    /// @param source 输入来源。
    virtual void onPointerMove(const cocos2d::Vec2& world,
                               InputSource source) = 0;

    /// 指针抬起：鼠标左键或手指抬起。
    /// @param world  世界坐标。
    /// @param source 输入来源。
    virtual void onPointerUp(const cocos2d::Vec2& world,
                             InputSource source) = 0;

    /// 指针取消：触摸被系统打断。
    /// @param source 输入来源。
    virtual void onPointerCancel(InputSource source) = 0;

    /// 鼠标滚轮。
    /// @param deltaY 滚轮增量，正数向上、负数向下。
    /// @param world  鼠标世界坐标。
    virtual void onWheel(float deltaY, const cocos2d::Vec2& world) = 0;
};

/// 输入感知模块：注册 EventListenerMouse 与 EventListenerTouchOneByOne，
/// 把鼠标/触摸原始事件转换为 IBattleInputHandler 的统一指针事件。
/// 只支持单指触摸；不处理多指缩放、旋转。
class BattleInputPerception {
public:
    /// 构造并绑定处理器。
    /// @param handler 交互层实现的事件处理器，非拥有。
    explicit BattleInputPerception(IBattleInputHandler* handler);

    /// 析构：不自动 detach，调用方应在 onExit() 显式调用。
    virtual ~BattleInputPerception() = default;

    /// 注册鼠标与触摸监听。
    /// @param owner 挂载节点，非拥有；用于场景图优先级注册。
    /// @note 应在交互层 onEnter 调用；重复 attach 应先 detach。
    void attach(cocos2d::Node* owner);

    /// 注销鼠标与触摸监听。
    /// @note 应在交互层 onExit 调用；不销毁 handler。
    void detach();

    /// 是否允许鼠标输入。
    /// @param enabled true 开启，false 忽略鼠标事件。
    void setMouseEnabled(bool enabled);

    /// 是否允许触摸输入。
    /// @param enabled true 开启，false 忽略触摸事件。
    void setTouchEnabled(bool enabled);

private:
    /// 鼠标按下：只处理左键，转换为 onPointerDown(Mouse)。
    void handleMouseDown(cocos2d::Event* event);

    /// 鼠标移动：转换为 onPointerMove(Mouse)。
    void handleMouseMove(cocos2d::Event* event);

    /// 鼠标抬起：只处理左键，转换为 onPointerUp(Mouse)。
    void handleMouseUp(cocos2d::Event* event);

    /// 鼠标滚轮：转换为 onWheel(getScrollY(), world)。
    void handleMouseScroll(cocos2d::Event* event);

    /// 触摸开始：只接受第一根手指，返回 true 捕获触摸。
    bool handleTouchBegan(cocos2d::Touch* touch, cocos2d::Event* event);

    /// 触摸移动：转换为 onPointerMove(Touch)。
    void handleTouchMoved(cocos2d::Touch* touch, cocos2d::Event* event);

    /// 触摸结束：转换为 onPointerUp(Touch)。
    void handleTouchEnded(cocos2d::Touch* touch, cocos2d::Event* event);

    /// 触摸取消：转换为 onPointerCancel(Touch)。
    void handleTouchCancelled(cocos2d::Touch* touch, cocos2d::Event* event);

private:
    IBattleInputHandler* handler_{nullptr};  ///< 事件处理器，非拥有。
    cocos2d::EventListenerMouse* mouseListener_{nullptr};  ///< 鼠标监听器。
    cocos2d::EventListenerTouchOneByOne* touchListener_{nullptr};  ///< 触摸监听器。
    cocos2d::EventDispatcher* dispatcher_{nullptr};  ///< 注册监听时使用的分发器，非拥有。
    int activeTouchId_{-1};  ///< 当前活动手指 id，-1 表示无。
    std::optional<unsigned int> detachedTouchFrame_;
    cocos2d::Vec2 detachedTouchWorld_{};
    bool mouseDown_{false};
    bool mouseEnabled_{true};  ///< 是否启用鼠标输入。
    bool touchEnabled_{true};  ///< 是否启用触摸输入。
};

/// BattleInteractionLayer 的私有实现。
/// 实现 IBattleInputHandler，内部持有 BattleInputPerception；
/// 所有流程步骤函数都在这里声明，不在公共头暴露。
struct BattleInteractionLayer::Impl : public IBattleInputHandler {
    /// 构造：保存所属交互层节点指针（非拥有）。
    explicit Impl(BattleInteractionLayer* owner);

    /// 析构：确保输入感知模块注销监听。
    ~Impl() override;

    // ---------- 生命周期 ----------
    /// 创建输入感知模块并调用 scheduleUpdate。
    bool init();

    /// 注册鼠标/触摸监听。
    void attach();
    void changeDispatcher(cocos2d::EventDispatcher* dispatcher);

    /// 注销鼠标/触摸监听。
    void detach();

    /// 保存其他层注入的非拥有接口指针。
    void bind(BattleService* service,
              IBattleLayoutQuery* layout,
              IBattleUiFeedback* feedback,
              IDeckViewData* deckData,
              IBattleSessionFlow* session,
              IRewardSelectionHandler* rewardHandler,
              IMapLayoutQuery* mapLayout,
              IMapSelectionHandler* mapHandler,
              IInteractionEventSink* events,
              IGameFlowHandler* gameFlow = nullptr);

    /// 清空依赖指针和本地状态。
    void unbind();

    /// 切换地图/战斗模式。
    void setMode(InteractionMode mode);
    void setInputSuspended(bool suspended);
    bool handleBackAction();

    /// 每帧刷新输入可用性和鼠标停留状态。
    void update(float dt);

    // ---------- 输入入口（编排） ----------
    void onPointerDown(const cocos2d::Vec2& world,
                       InputSource source) override;
    void onPointerMove(const cocos2d::Vec2& world,
                       InputSource source) override;
    void onPointerUp(const cocos2d::Vec2& world, InputSource source) override;
    void onPointerCancel(InputSource source) override;
    void onWheel(float deltaY, const cocos2d::Vec2& world) override;

    // ---------- 编排步骤（返回 bool 表示该事件是否已被处理） ----------
    bool handleMapPointerDown(const cocos2d::Vec2& world);
    bool handleModalPointerDown(const cocos2d::Vec2& world);
    bool handleDeckPointerDown(const cocos2d::Vec2& world);
    bool handlePendingSelectionPointerDown(const cocos2d::Vec2& world);
    void handleBattleFirstPointerDown(const cocos2d::Vec2& world,
                                      InputSource source);
    void handleChoicePointerDown(const cocos2d::Vec2& world);
    bool tryPickCard(const cocos2d::Vec2& world);
    bool tryPickPotion(const cocos2d::Vec2& world);
    bool tryClickBattleButton(const cocos2d::Vec2& world);
    bool trySelectActor(const cocos2d::Vec2& world, InputSource source);

    // ---------- 地图与鼠标停留 ----------
    void updateMapHover(const cocos2d::Vec2& world);
    void handleMapClick(const cocos2d::Vec2& world);
    void updateActorHover(const cocos2d::Vec2& world);
    void clearActorHover();
    void onActorSelected(EntityId actor);

    // ---------- 战斗动作 ----------
    void onCardPressed(EntityId actor, std::uint32_t cardUid);
    void onPotionPressed(EntityId actor, std::uint32_t slot);
    void onEndTurnClicked(EntityId actor);
    void onDeckToggleClicked();
    void onChoiceConfirm();
    void onChoiceCancel();
    void onChoiceOptionClicked(EntityId optionId);
    void onAbandonClicked();
    void onPauseClicked();

    // ---------- 拖动 ----------
    void beginDrag(const ActionOption& option);
    void updateDrag(const cocos2d::Vec2& worldPos);
    void finishDrag(EntityId target);
    void cancelDrag(bool cancelled = true);
    std::string choiceNames() const;
    std::string selectedName_;
    EntityId previewedTarget_ = kNoEntity;

    // ---------- 选择请求 / 战利品 / 牌组 ----------
    void showPendingChoice();
    void closeChoice();
    void closeDeck();
    void clearSessionUi();
    bool synchronizePointer();
    void commitChoice(std::uint32_t requestId,
                      EntityId actor,
                      const std::vector<EntityId>& picks);
    void showRewardWindow();
    void closeRewardWindow();
    void updateRewardHover(const cocos2d::Vec2& world);
    void onRewardClicked(std::uint32_t rewardId);
    void onRewardSkipClicked();
    void updateDeckScrollByPointer(const cocos2d::Vec2& world, InputSource source);

    // ---------- 服务适配 ----------
    std::vector<ActionOption> fetchOptions(EntityId actor) const;
    IntentResult canPickCard(EntityId actor, std::uint32_t cardUid) const;
    IntentResult canPickPotion(EntityId actor, std::uint32_t slot) const;
    IntentResult canSubmit(const IntentRequest& intent) const;
    void commitIntent(const IntentRequest& intent);
    void validateAndSubmitIntent(const IntentRequest& intent);
    void handlePostSubmitStatus();
    void handleBattleFinished();
    void handleReject(RejectReason reason, ActionKind kind = ActionKind::EndTurn,
                      const std::string& item = {});
    std::string itemName(EntityId actor, ActionKind kind, std::uint32_t uid) const;
    void refreshInputEnabled();
    void resetInteractionState();
    void syncFromService();
    void closeTransientWindows();

    // ---------- 内部辅助 ----------
    /// 是否已拿起卡牌/药水；使用状态判断以兼容药水槽位 0。
    bool hasActiveDrag() const;

    /// 固定按钮命中测试（通过交互层挂载节点下的命名子节点）。
    bool isEndTurnButtonHit(const cocos2d::Vec2& world) const;
    bool isDeckButtonHit(const cocos2d::Vec2& world) const;
    bool isAbandonButtonHit(const cocos2d::Vec2& world) const;
    bool isPauseButtonHit(const cocos2d::Vec2& world) const;
    bool isCancelDragButtonHit(const cocos2d::Vec2& world) const;
    bool isRewardSkipButtonHit(const cocos2d::Vec2& world) const;

private:
    /// 点击/拖动判定阈值（逻辑像素）。
    static constexpr float kDragThreshold = 6.0f;
    static constexpr float kTouchDragThreshold = 18.0f;
    /// 触摸牌组滑动增量缩放系数。
    static constexpr float kTouchScrollScale = 1.0f;
    static constexpr float kDeckScrollTapThreshold = 14.0f;

    // A callback can replace the binding or leave the scene synchronously.
    std::uint64_t generation_{0};
    std::uint64_t bindingVersion_{0};
    bool bound_{false};
    bool reschedule_{false};
    bool entered_{false};
    BattleInteractionLayer* owner_{nullptr};
    BattleService* service_{nullptr};
    IBattleLayoutQuery* layout_{nullptr};
    IBattleUiFeedback* feedback_{nullptr};
    IDeckViewData* deckData_{nullptr};
    IBattleSessionFlow* session_{nullptr};
    IRewardSelectionHandler* rewardHandler_{nullptr};
    IMapLayoutQuery* mapLayout_{nullptr};
    IMapSelectionHandler* mapHandler_{nullptr};
    IInteractionEventSink* events_{nullptr};
    IGameFlowHandler* gameFlow_{nullptr};

    InteractionMode mode_{InteractionMode::None};
    InputState inputState_{InputState::Idle};

    EntityId selectedActor_{kNoEntity};
    EntityId hoveredActor_{kNoEntity};

    ActionKind dragKind_{ActionKind::EndTurn};
    EntityId dragActor_{kNoEntity};
    std::uint32_t dragItemUid_{0};
    bool dragNeedsTarget_{false};
    std::vector<EntityId> legalTargets_;
    bool pointerDown_{false};
    bool dragging_{false};
    InputSource activeDragSource_{InputSource::Mouse};
    cocos2d::Vec2 pressPos_{cocos2d::Vec2::ZERO};
    cocos2d::Vec2 lastMouseWorld_{cocos2d::Vec2::ZERO};

    bool deckOpen_{false};
    bool deckScrollActive_{false};
    bool deckScrollDragged_{false};
    float lastDeckScrollY_{0.0f};
    ChoicePrompt choicePrompt_{};
    std::vector<EntityId> choicePicks_;
    bool choiceOpen_{false};
    bool rewardOpen_{false};
    std::vector<RewardView> rewards_;
    std::uint32_t hoveredRewardId_{0};

    std::uint32_t hoveredMapNode_{0};
    bool inputEnabled_{false};
    bool battleFinishedNotified_{false};
    bool battleVictory_{false};

    /// 鼠标/触摸输入感知模块，生命周期随 Impl。
    std::unique_ptr<BattleInputPerception> inputPerception_;
};

}  // namespace spire::battle::ui
