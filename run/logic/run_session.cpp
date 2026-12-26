//单局层

#include "run/logic/run_session.hpp"
#include "core/model/RunState.h"
#include <algorithm>
#include <limits>
#include <unordered_set>
#include <utility>

namespace spire {
/*
    beginSnapshot 使用战前快照创建战斗服务。
    -snapshot   战前队伍快照。
    -config     本场战斗配置。
    -content    战斗内容库。
    -effects    战斗效果库。
    -error      接收失败原因。
    返回 已有战斗或创建失败时返回 false。
*/
bool RunState::beginSnapshot(battle::BattleSnapshot snapshot, battle::BattleConfig config,
                             const battle::ContentRegistry& content, const battle::EffectLibrary& effects,
                             std::string& error) {
    if (combat_ || localBattle_) return false;
    localBattle_ = battle::BattleService::tryCreate(std::move(snapshot), config, content, effects, &error);
    if (!localBattle_) return false;
    setPhase(RunPhase::InCombat);
    return true;
}
/*
    closeSnapshot 释放快照战斗服务并切换单局阶段。
    -next   释放战斗服务后进入的阶段。
*/
void RunState::closeSnapshot(RunPhase next) {
    localBattle_.reset();
    setPhase(next);
}
}
namespace spire::run {
namespace {
/*
    validParty 检查队伍是否有效。
    -party  待检查的队伍。
    返回 队伍非空、ID 唯一且生命值合法时为 true。
*/
bool validParty(const std::vector<RunPlayer> &party)
{
	// 角色 ID 全队唯一，卡牌 UID 只要求在所属角色的牌组内唯一。
	std::unordered_set<b::EntityId> ids;
	for (const auto &member : party) {
		const auto &p = member.character;
		if (p.id == b::kNoEntity || !ids.insert(p.id).second ||
			p.maxEnergy <= 0 || p.maxHp <= 0 || p.hp < 0 || p.hp > p.maxHp)
			return false;
		std::unordered_set<std::uint32_t> cards;
		for (const auto &c : p.deck)
			if (!c.uid || !cards.insert(c.uid).second)
				return false;
	}
	return !party.empty() && party.size() <= 4;
}

enum class ApplyResult {
	Ok,                 // 增量已写入。
	OwnerNotFound,      // d.owner 对应的角色不在队伍中。
	GoldOverflow,       // 金币加减后的余额超出 32 位有符号整数范围。
	CardNotFound,       // 删卡或升级时，角色牌组中找不到 d.card.uid。
	PotionNotFound,     // 没有定义 ID 为 d.a 且尚未消耗的药水。
	RelicIdOutOfRange,  // d.a 为负数或超出 RelicId 的最大值。
	InvalidPotionSlot,  // 新药水的槽位越界或已被占用。
	RelicNotFound,      // 计数器对应的遗物不存在。
	UnsupportedKind     // d.kind 未匹配到任何受支持的增量。
};

/*
    apply 按角色 ID 写入一条增量。
    -party  要修改的队伍。
    -d      战斗增量。
    返回 Ok 表示写入成功，其余值表示具体失败原因。
*/
ApplyResult apply(std::vector<RunPlayer> &party, const b::RunDelta &d)
{
	// owner 是开战前就确定的角色 ID。即使角色 ID 与队伍下标不同，也能找到正确的背包和牌组。
	const auto owner = std::find_if(party.begin(), party.end(),
									[&](const RunPlayer &p) { return p.character.id == d.owner; });
	if (owner == party.end())
		return ApplyResult::OwnerNotFound;
	auto &p = owner->character;
	using Kind = b::RunDelta::Kind;
	switch (d.kind) {
		// 生命与上限直接取结算后的值；金币则在原余额上累加有符号变化量。
		case Kind::Hp:
			p.hp = d.a;
			return ApplyResult::Ok;
		case Kind::MaxHp:
			p.maxHp = d.a;
			return ApplyResult::Ok;
		case Kind::Gold: {
			// 检查新余额能否存入 32 位金币字段。
			const std::int64_t total = std::int64_t(p.gold) + d.a;
			if (total < std::numeric_limits<std::int32_t>::min() ||
				total > std::numeric_limits<std::int32_t>::max())
				return ApplyResult::GoldOverflow;

			p.gold = static_cast<std::int32_t>(total);
			return ApplyResult::Ok;
		}
		case Kind::AddCard:
			// 保留新增卡的实例编号和升级状态，清除仅对本场有效的费用修正。
			p.deck.push_back(d.card);
			p.deck.back().costDelta = 0;
			return ApplyResult::Ok;
		case Kind::RemoveCard:
		case Kind::UpgradeCard: {
			// 同名牌可以有多张，升级或移除时只能匹配这一张牌的实例 UID。
			const auto card = std::find_if(p.deck.begin(), p.deck.end(),
										   [&](const auto &c) { return c.uid == d.card.uid; });
			if (card == p.deck.end())
				return ApplyResult::CardNotFound;
			if (d.kind == Kind::RemoveCard)
				p.deck.erase(card);
			else
				card->upgraded = true;
			return ApplyResult::Ok;
		}
		case Kind::ConsumePotion: {
			// 新接口用 a 表示药水定义，b 表示原槽位。保留槽位，避免后续增量错位。
			if (d.b < 0 || static_cast<std::size_t>(d.b) >= p.potions.size())
				return ApplyResult::PotionNotFound;
			auto &item = p.potions[d.b];
			if (item.consumed || item.defId != d.a)
				return ApplyResult::PotionNotFound;
			item.consumed = true;
			return ApplyResult::Ok;
		}
		case Kind::GainPotion: {
			// 允许补充已消耗的槽位，或紧接最后一格追加药水。
			if (d.a < 0 || d.a > std::numeric_limits<b::PotionId>::max() || d.b < 0)
				return ApplyResult::InvalidPotionSlot;
			const auto slot = static_cast<std::size_t>(d.b);
			if (slot > p.potions.size() || (slot < p.potions.size() && !p.potions[slot].consumed))
				return ApplyResult::InvalidPotionSlot;
			const b::PotionInstance potion{static_cast<b::PotionId>(d.a), false};
			if (slot == p.potions.size())
				p.potions.push_back(potion);
			else
				p.potions[slot] = potion;
			return ApplyResult::Ok;
		}
		case Kind::RelicCounter: {
			// b 是结算后的计数，不是本次增加的数量。
			const auto it = std::find_if(p.relics.begin(), p.relics.end(),
										 [&](const auto &r) { return r.defId == d.a; });
			if (it == p.relics.end())
				return ApplyResult::RelicNotFound;
			it->counter = d.b;
			return ApplyResult::Ok;
		}
		case Kind::AddRelic: {
			// 遗物定义 ID 的取值范围比增量参数小，转换前检查可避免截断后拿到另一件遗物。
			if (d.a < 0 || d.a > std::numeric_limits<b::RelicId>::max())
				return ApplyResult::RelicIdOutOfRange;
			b::RelicInstance relic{};
			relic.defId = static_cast<b::RelicId>(d.a);
			p.relics.push_back(relic);
			return ApplyResult::Ok;
		}
	}
	return ApplyResult::UnsupportedKind;
}
} // namespace

// 辅助函数
/*
    RunSession 创建单局对象。
    -party     初始队伍，按出战顺序传入。
    -content   内容库，须比单局对象活得更久。
    -effects   效果库，须比单局对象活得更久。
    -config    初始房间配置，可省略。
*/
RunSession::RunSession(std::vector<RunPlayer> party, const b::ContentRegistry &content,
					   const b::EffectLibrary &effects, b::BattleConfig config)
	: state_(std::make_unique<RunState>()), content_(content), effects_(effects), config_(config)
{
    state_->snapshotParty_ = std::move(party);
    state_->setPhase(RunPhase::MapScreen);
}

RunSession::~RunSession() = default;
RunSession::RunSession(RunSession&&) noexcept = default;
const std::vector<RunPlayer>& RunSession::party() const { return state_->snapshotParty_; }
b::BattleService* RunSession::battle() { return state_->battleService(); }
/*
    inBattle 检查当前是否持有战斗服务。
    返回 持有服务时为 true，战斗可能已结束。
*/
bool RunSession::inBattle() const { return state_->battleService() != nullptr; }
bool RunSession::ended() const {
    return state_->phase() == RunPhase::Victory || state_->phase() == RunPhase::Defeat;
}
/*
    awaitingReward 判断当前是否处于战后奖励阶段。
*/
bool RunSession::awaitingReward() const { return state_->phase() == RunPhase::PostCombatReward; }
/*
    stage 读取当前路线进度。
    返回 当前楼层编号。
*/
int RunSession::stage() const { return state_->currentFloor(); }
/*
    advanceRoute 在奖励阶段推进一层并返回地图，其他阶段不处理。
*/
void RunSession::advanceRoute() {
    if (!awaitingReward()) return;
    state_->setCurrentFloor(stage() + 1);
    state_->setPhase(RunPhase::MapScreen);
}

// 构建输入
/*
    BuildSnapshot 生成开战所需的队伍快照。
    返回 按原顺序复制的队伍数据，快照中的卡牌临时费用修正已清零。
*/
b::BattleSnapshot RunSession::BuildSnapshot() const
{
	b::BattleSnapshot snapshot{};
	// 按队伍原顺序复制角色，只在副本中清除上场的临时费用修正。
	for (const auto &member : state_->snapshotParty_) {
		snapshot.party.push_back(member.character);
		for (auto &card : snapshot.party.back().deck)
			card.costDelta = 0;
	}
	return snapshot;
}

// 开始战斗
/*
    startBattle 创建并持有一场战斗。
    -config           本场战斗的房间配置。
    -endsRunOnVictory 为 true 时，获胜后结束整局，默认为 false。
    返回 成功开战时为 true。
        整局已结束、正在通知订阅者、已有战斗、
        上批结算待确认，或队伍无效时，返回 false。
*/
bool RunSession::startBattle(b::BattleConfig config, bool endsRunOnVictory)
{
	startError_.clear();
	if (ended() || publishing_ || battle() || invalidDelta_ || beforeApply_ || !validParty(state_->snapshotParty_)) {
		startError_ = "单局状态或队伍数据无效";
		return false;
	}
	// 只有创建成功才更新房间配置，失败时保留上一次有效配置。
	if (!state_->beginSnapshot(BuildSnapshot(), config, content_, effects_, startError_))
		return false;
	config_ = config;
	endsRunOnVictory_ = endsRunOnVictory;
	return true;
}

// 放弃
/*
    abandonBattle 放弃正在进行的战斗。
    返回 成功时为 true，释放服务、保留战前队伍且不发布胜负事件。
        没有战斗或战斗已结束时，返回 false。
*/
bool RunSession::abandonBattle()
{
	if (!battle() || battle()->finished())
		return false;
	state_->closeSnapshot(RunPhase::MapScreen);
	return true;
}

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
Settlement RunSession::settle()
{
	if (!battle())
		return Settlement::NoBattle;
	if (!battle()->finished())
		return Settlement::Pending;

	// 若调用方已经手动应用过部分结果，先恢复原队伍，再按手册顺序结算整场。
	rollbackSettlement();
	const b::BattleOutcome &out = battle()->outcome();
	for (const b::RunDelta &delta : out.deltas) {
		if (!Apply(delta)) {
			rollbackSettlement();
			return Settlement::InvalidDelta;
		}
	}
	return PublishBattleFinished(out) ? Settlement::Applied : Settlement::InvalidDelta;
}

// 应用结果
/*
    applyRoomDeltas 在战斗外一次写入房间奖励。
    -deltas  按顺序应用的增量列表。
    返回 全部有效时为 true，否则保留原队伍并返回 false。
*/
bool RunSession::applyRoomDeltas(const std::vector<b::RunDelta> &deltas)
{
	if (ended() || battle() || publishing_ || beforeApply_ || invalidDelta_)
		return false;
	auto next = state_->snapshotParty_;
	for (const auto &delta : deltas)
		if (apply(next, delta) != ApplyResult::Ok)
			return false;
	if (!validParty(next))
		return false;
	state_->snapshotParty_.swap(next);
	return true;
}

/*
    Apply 按角色 ID 应用一条战斗增量。
    -delta     战斗增量，delta.owner 指定受影响的角色。
    返回 该条成功应用时为 true，整批仍需 PublishBattleFinished 确认:
        增量无效时撤回整批并返回 false。
        整局已结束、正在通知订阅者、持有的战斗仍在进行，
        或本批已有增量失败时，也返回 false。
*/
bool RunSession::Apply(const b::RunDelta &delta)
{
	if (ended() || publishing_ || invalidDelta_)
		return false;
	if (battle() && !battle()->finished())
		return false;

	// 首条增量到来时保存队伍。同批后续增量沿用这份备份。
	if (!beforeApply_)
		beforeApply_ = state_->snapshotParty_;
	// 调试时可在下面的判断处查看 result、delta.kind 和 delta.owner。
	const ApplyResult result = apply(state_->snapshotParty_, delta);
	if (result == ApplyResult::Ok)
		return true;

	// 任一增量失败都撤回本批已写入的结果。
	rollbackSettlement();
	invalidDelta_ = true;
	return false;
}

// 发布事件
/*
    PublishBattleFinished 确认结算并发布胜负事件。
    -out       本场战斗结果。若由本对象持有战斗，须传入该服务的结果引用。
    返回 成功时为 true，发布 BattleWon 或 BattleLost，整局结束时再发布 RunEnded。
        增量或最终队伍无效时，撤回整批并返回 false。
        整局已结束、正在通知订阅者、持有的战斗未结束，
        或传入的结果与持有的战斗不匹配时，返回 false。
*/
bool RunSession::PublishBattleFinished(const b::BattleOutcome &out)
{
	if (ended() || publishing_)
		return false;
	if (battle() && (!battle()->finished() || &out != &battle()->outcome()))
		return false;
	// 同批增量可先提高生命、再提高上限，故在整批结束时检查最终队伍。
	if (invalidDelta_ || !validParty(state_->snapshotParty_)) {
		rollbackSettlement();
		return false;
	}
	beforeApply_.reset();
	// outcome 的引用随服务销毁而失效，先把通知所需的数据复制到事件里。
	RunEvent event{out.victory ? RunEventType::BattleWon : RunEventType::BattleLost,
				   out.victory, config_, out.stats, out.finalSeed};
	// 固定本次通知的订阅者名单；回调里新加入的订阅者从下一场战斗开始接收通知。
	const auto listeners = listeners_;
	state_->closeSnapshot(!out.victory ? RunPhase::Defeat :
            endsRunOnVictory_ ? RunPhase::Victory : RunPhase::PostCombatReward);
	// 此时回调已能读取结算后的队伍。通知期间阻止开启下一场，保证所有订阅者看到同一场的结果。
	publishing_ = true;
	for (const auto &listener : listeners)
		(*listener)(event);
	// 先让订阅者收到这一场的胜负，再通知整局结束，便于全局层按顺序记录结果。
	if (ended()) {
		event.type = RunEventType::RunEnded;
		for (const auto &listener : listeners)
			(*listener)(event);
	}
	publishing_ = false;
	return true;
}

/*
    subscribe 注册结算事件回调。
    -listener  接收 RunEvent 只读引用的回调，空回调会被忽略。
    结算成功后同步调用。回调中新增的订阅从下一次结算生效。
    若要在回调结束后继续使用事件数据，请复制事件。
*/
void RunSession::subscribe(Listener listener)
{
	if (listener)
		listeners_.push_back(std::make_shared<Listener>(std::move(listener)));
}

// 内部辅助函数
/*
    rollbackSettlement 撤回尚未确认的结算。
    有备份时恢复队伍并清除备份，同时清除本批的失败标记。
*/
void RunSession::rollbackSettlement()
{
	if (beforeApply_) {
		state_->snapshotParty_.swap(*beforeApply_);
		beforeApply_.reset();
	}
	invalidDelta_ = false;
}

} // namespace spire::run
