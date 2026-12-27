//单局层

#pragma once
#include "run_session.hpp"
#include <array>
#include <cstddef>
#include <iosfwd>
#include <string>

namespace spire {
enum class Page {
	Route,      // 选择房间。
	Battle,     // 战斗进行中或等待离场。
	Reward,     // 等待各队员领取奖励。
	Result,     // 整局胜负已确定。
	Abandoned,  // 已放弃，不产生胜负结果。
	Error       // 开战或结算失败。
};

enum class CommandType { Route, Reward };

struct Command {
	CommandType type{};
	battle::EntityId actor{}; // 发起操作的角色 ID。
	std::uint32_t value{};    // 路线或奖励下标，从 0 开始。
};

struct MatchConfig {
	std::uint64_t seed{};
	std::vector<run::RunPlayer> party; // 初始队伍，顺序与出战顺序一致。
	bool chapter{true}; // true 为整章冒险，false 为单场战斗。
	battle::EncounterId encounter{1}; // 单场模式使用的遭遇 ID。
	std::vector<std::string> names; // 可选，按队伍顺序提供显示名称。
	std::string contentVersion, ruleVersion; // 由加载方提供，回放时核对。
};

// Match 管理房间流程，战斗服务由 RunSession 独占。所有操作在逻辑线程执行。
class Match {
public:
	/*
	    Match 创建单局对象。
	    -content  只读内容库，须比本局对象活得更久。
	    -effects  效果库，须比本局对象活得更久。
	    -config   包含初始队伍和种子。整章先选路，单场直接开战。
	*/
	Match(const battle::ContentRegistry &content, const battle::EffectLibrary &effects, MatchConfig config);

	// 单局状态
	const auto &party() const { return run_.party(); }
	const MatchConfig &config() const { return config_; }
	const std::vector<Command> &history() const { return history_; }
	const std::string &error() const { return error_; }
	Page page() const;
	/*
	    stage 读取当前路线进度。
	    返回 当前楼层编号。
	*/
	int stage() const { return run_.stage(); }

	// 最近一次成功结算的结果。整局胜负以进入 Result 页为准。
	bool victory() const { return victory_; }
	const battle::BattleStats &stats() const { return stats_; }
	std::size_t battlesSettled() const { return battlesSettled_; }

	// 房间与奖励
	/*
	    apply 处理一次单局操作。
	    -c  队首角色选择路线，或队员领取自己的奖励。
	    返回 成功时记录操作并返回 true。页面、角色或下标无效时返回 false。
	*/
	bool apply(Command c);

	// 角色不存在或尚未领取时返回 false。
	bool claimed(battle::EntityId id) const;

	/*
	    routes 获取当前可选的两条路线。
	    返回 根据种子和关卡生成的两个遭遇 ID。
	*/
	std::array<battle::EncounterId, 2> routes() const;

	/*
	    prizes 生成本场战斗的候选奖励。
	    返回 三张候选卡牌的定义 ID。
	*/
	std::array<battle::CardId, 3> prizes() const;
    // 多人领奖须按领奖者查询。无效角色或候选不足时，对应位置为 0。
    /*
        prizesFor 按角色职业和队伍人数筛选奖励牌。
        -actor   领奖角色的实体 ID。
        返回 三个卡牌定义 ID，角色无效或候选不足时空位为 0。
    */
    std::array<battle::CardId, 3> prizesFor(battle::EntityId actor) const;

	// 战斗接入
	/*
	    battle 借出当前服务供战斗交互层和渲染层使用。
	    返回 无战斗时为 nullptr。离场前须解除回调并归还所有引用。
	*/
	battle::BattleService *battle() { return run_.battle(); }

	/*
	    battleFinished 判断战斗逻辑是否结束，不读取结果或销毁服务。
	    返回 有战斗且已结束时为 true，等待收尾期间仍为 true。
	*/
	bool battleFinished();

	/*
	    finishBattle 在收尾完成或跳过、各层解除引用后结算本场战斗。
	    返回 NoBattle      无待结算的战斗，重复调用不会再次写回。
	         Pending       战斗尚未结束。
	         InvalidDelta  结算失败，保留服务和结算前的队伍。
	         Applied       写回成功，进入奖励页或结果页。
	*/
	run::Settlement finishBattle();

	/*
	    abandonBattle 在各层解除引用后放弃未结束的战斗。
	    返回 成功时进入放弃状态，不发胜负事件。无战斗或已结束时返回 false。
	*/
	bool abandonBattle();

	/*
	    subscribe 注册单局结算通知。
	    -listener  全局层提供的回调，接收战斗胜负与整局结束事件。
	*/
	void subscribe(run::RunSession::Listener listener);

	// 单局记录
	/*
	    writeReplay 保存初始队伍、配置及选路和领奖记录，不含战斗操作。
	    -out  回放输出流。
	    返回 仅在选路、奖励或结果页允许写入，写入成功时返回 true。
	*/
	bool writeReplay(std::ostream &out) const;

	/*
	    readReplay 读取并检查单局记录，完整重演还需要战斗层的操作记录。
	    -in        回放输入流。
	    -config    输出初始队伍和配置，调用方须核对内容及规则版本。
	    -commands  输出选路和领奖记录。
	    返回 数据格式及基本范围检查通过时为 true。
	        读取失败时返回 false，保留原有输出参数。
	*/
	static bool readReplay(std::istream &in, MatchConfig &config, std::vector<Command> &commands);

private:
	// 找不到角色时返回队伍人数，不能直接用角色 ID 作为下标。
	std::size_t playerIndex(battle::EntityId id) const;

	const battle::ContentRegistry &content_;
	MatchConfig config_;
	run::RunSession run_;
	bool failed_{};
	bool abandoned_{};
	bool victory_{};
	std::vector<bool> claimed_;
	std::size_t battlesSettled_{};
	battle::BattleStats stats_;
	std::vector<Command> history_;
	std::string error_;

	/*
	    begin 创建战斗并进入战斗房间。
	    -encounter  本场遭遇 ID。
	    返回 开战成功时为 true，创建失败时记录原因并返回 false。
	*/
	bool begin(battle::EncounterId encounter);

	/*
	    reward 给指定角色发放战后奖励。
	    -actor  领奖角色的 ID。
	    -index  候选卡牌下标，从 0 开始。
	    返回 奖励写入成功时为 true。
	        下标越界、重复领取或写入失败时为 false。
	*/
	bool reward(battle::EntityId actor, std::uint32_t index);

	/*
	    reject 记录指令被拒绝的原因。
	    -reason  错误提示。
	    返回 false。
	*/
	bool reject(std::string reason);
};
} // namespace spire
