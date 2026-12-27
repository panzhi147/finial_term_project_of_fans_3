//单局层

#pragma once
#include <spire/battle/battle_service_api.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "RunPlayer.hpp"
namespace spire { class RunState; }
namespace spire::run {
namespace b = spire::battle;

enum class RunEventType {
	BattleWon, // 本场战斗胜利
	BattleLost, // 本场战斗失败
	RunEnded // 整局结束
};
// 事件携带房间配置、全队统计和结束时的随机状态，供全局层记录本场结果。
struct RunEvent {
	RunEventType type; // 事件类型
	bool victory; // 本场战斗是否获胜
	b::BattleConfig config; // 本场战斗的房间配置
	b::BattleStats stats; // 战斗统计
	std::uint64_t finalSeed; // 种子复现
};

enum class Settlement {
	NoBattle, // 当前没有战斗
	Pending, // 战斗尚未结束
	InvalidDelta, // 增量无效，整批结算撤回
	Applied // 结算成功，已发布事件
};

// RunSession 管理整局冒险，可以依次进入多场战斗。所有方法都在逻辑线程调用。
// 内容库和效果库由调用方持有，它们的生命周期必须覆盖整个单局。
class RunSession {
public:
	// 辅助函数
	/*
	    RunSession 创建单局对象。
	    -party     初始队伍，按出战顺序传入。
	    -content   内容库，须比单局对象活得更久。
	    -effects   效果库，须比单局对象活得更久。
	    -config    初始房间配置，可省略。
	*/
	RunSession(std::vector<RunPlayer> party, const b::ContentRegistry &content,
	           const b::EffectLibrary &effects, b::BattleConfig config = {});
	/*
	    party 查看当前队伍。
	    返回 队伍的只读引用，手动结算期间可能包含待确认的修改。
	*/
	const std::vector<RunPlayer> &party() const;
    ~RunSession();
    RunSession(RunSession&&) noexcept;
    /*
        stage 读取当前路线进度。
        返回 当前楼层编号。
    */
    int stage() const;
    /*
        advanceRoute 在奖励阶段推进一层并返回地图，其他阶段不处理。
    */
    void advanceRoute();
    /*
        awaitingReward 判断当前是否处于战后奖励阶段。
    */
    bool awaitingReward() const;
    /*
        inBattle 检查当前是否持有战斗服务。
        返回 持有服务时为 true，战斗可能已结束。
    */
    bool inBattle() const;
	/*
	    ended 判断整局冒险是否结束。
	    返回 战败或赢下标记为最终战的战斗后为 true，其余情况为 false。
	*/
	bool ended() const;

	// 构建输入
	/*
	    BuildSnapshot 生成开战所需的队伍快照。
	    返回 按原顺序复制的队伍数据，快照中的卡牌临时费用修正已清零。
	*/
	b::BattleSnapshot BuildSnapshot() const;
	/*
	    BuildConfig 获取当前房间的战斗配置。
	    返回 构造时传入的配置，或最近一次成功开战使用的配置副本。
	*/
	b::BattleConfig BuildConfig() const { return config_; }

	// 开始战斗
	/*
	    startBattle 创建并持有一场战斗。
	    -config           本场战斗的房间配置。
	    -endsRunOnVictory 为 true 时，获胜后结束整局，默认为 false。
	    返回 成功开战时为 true。
	        整局已结束、正在通知订阅者、已有战斗、
	        上批结算待确认，或队伍无效时，返回 false。
	*/
	bool startBattle(b::BattleConfig config, bool endsRunOnVictory = false);
	// 最近一次开战失败的原因，成功后清空。
	const std::string &startError() const { return startError_; }

	// 暂停和恢复
	/*
	    battle 借出当前战斗服务。
	    返回 当前服务的指针，无服务时返回 nullptr。
	        结算成功或放弃战斗后，借出的指针失效。
	*/
	b::BattleService *battle();

	// 放弃
	/*
	    abandonBattle 放弃正在进行的战斗。
	    返回 成功时为 true，释放服务、保留战前队伍且不发布胜负事件。
	        没有战斗或战斗已结束时，返回 false。
	*/
	bool abandonBattle();

	// 读取结果
	/*
	    settle 结算由本对象持有的战斗。
	    返回
	        NoBattle      没有战斗服务。
	        Pending       战斗尚未结束。
	        InvalidDelta  结算无效，已恢复结算前的队伍。
	        Applied       已写回队伍、释放服务并发布事件。
	    若此前已手动应用部分增量，先撤回，再从第一条开始处理。
	*/
	Settlement settle();

	// 应用结果
	/*
	    Apply 按角色 ID 应用一条战斗增量。
	    -delta     战斗增量，delta.owner 指定受影响的角色。
	    返回 该条成功应用时为 true，整批仍需 PublishBattleFinished 确认:
	        增量无效时撤回整批并返回 false。
	        整局已结束、正在通知订阅者、持有的战斗仍在进行，
	        或本批已有增量失败时，也返回 false。
	*/
	bool Apply(const b::RunDelta &delta);
	/*
	    applyRoomDeltas 在战斗外一次写入房间奖励。
	    -deltas  按顺序应用的增量列表。
	    返回 全部有效时为 true，否则保留原队伍并返回 false。
	*/
	bool applyRoomDeltas(const std::vector<b::RunDelta> &deltas);

	// 发布事件
	/*
	    PublishBattleFinished 确认结算并发布胜负事件。
	    -outcome   本场战斗结果。若由本对象持有战斗，须传入该服务的结果引用。
	    返回 成功时为 true，发布 BattleWon 或 BattleLost，整局结束时再发布 RunEnded。
	        增量或最终队伍无效时，撤回整批并返回 false。
	        整局已结束、正在通知订阅者、持有的战斗未结束，
	        或传入的结果与持有的战斗不匹配时，返回 false。
	*/
	bool PublishBattleFinished(const b::BattleOutcome &outcome);
	using Listener = std::function<void(const RunEvent &)>;

	/*
	    subscribe 注册结算事件回调。
	    -listener  接收 RunEvent 只读引用的回调，空回调会被忽略。
	    结算成功后同步调用。回调中新增的订阅从下一次结算生效。
	    若要在回调结束后继续使用事件数据，请复制事件。
	*/
	void subscribe(Listener listener);

private:
	/*
	    rollbackSettlement 撤回尚未确认的结算。
	    有备份时恢复队伍并清除备份，同时清除本批的失败标记。
	*/
	void rollbackSettlement();

	std::unique_ptr<RunState> state_;
	const b::ContentRegistry &content_;
	const b::EffectLibrary &effects_;
	b::BattleConfig config_{};
	std::string startError_;
	bool endsRunOnVictory_{};
	std::optional<std::vector<RunPlayer>> beforeApply_;
	bool invalidDelta_{};
	bool publishing_{};
	std::vector<std::shared_ptr<Listener>> listeners_;
};
} // namespace spire::run
