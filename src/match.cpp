//单局层

#include "match.hpp"
#include <algorithm>
#include <iomanip>
#include <istream>
#include <ostream>
#include <unordered_set>
#include <utility>

namespace spire {
using namespace battle;

/*
    Match 创建单局对象。
    -content  只读内容库，须比本局对象活得更久。
    -effects  效果库，须比本局对象活得更久。
    -config   包含初始队伍和种子。整章先选路，单场直接开战。
*/
Match::Match(const ContentRegistry &content, const EffectLibrary &effects, MatchConfig config)
    : content_(content), config_(std::move(config)),
      run_(config_.party, content, effects), claimed_(config_.party.size())
{
	// 初始副本用于回放，战斗和领奖只修改 RunSession 中的队伍。
	if (config_.party.empty()) {
		page_ = Page::Error;
		reject("初始队伍不能为空");
	} else if (!config_.chapter && !begin(config_.encounter)) {
		page_ = Page::Error;
	}
}

/*
    routes 获取当前可选的两条路线。
    返回 根据种子和关卡生成的两个遭遇 ID。
*/
std::array<EncounterId, 2> Match::routes() const
{
	if (stage_ == 0)
		return config_.seed % 2 ? std::array<EncounterId, 2>{1, 2} : std::array<EncounterId, 2>{2, 1};
	return {static_cast<EncounterId>((config_.seed / 3) % 2 + 1), 4};
}

/*
    prizes 生成本场战斗的候选奖励。
    返回 三张候选卡牌的定义 ID。
*/
std::array<CardId, 3> Match::prizes() const
{
	return (config_.seed + stage_) % 2 ? std::array<CardId, 3>{6, 7, 8}
	                                   : std::array<CardId, 3>{6, 10, 11};
}

/*
    playerIndex 按角色 ID 查找队员。
    -id  角色实体 ID。
    返回 队员下标，未找到时返回队伍人数。
*/
std::size_t Match::playerIndex(EntityId id) const
{
	for (std::size_t i = 0; i < party().size(); ++i)
		if (party()[i].character.id == id)
			return i;
	return party().size();
}

/*
    claimed 判断指定队员是否已领取本场奖励。
    -id  角色实体 ID。
    返回 已领取时为 true，未领取或角色不存在时为 false。
*/
bool Match::claimed(EntityId id) const
{
	const auto i = playerIndex(id);
	return i < claimed_.size() && claimed_[i];
}

/*
    begin 创建战斗并进入战斗房间。
    -encounter  本场遭遇 ID。
    返回 开战成功时为 true，创建失败时记录原因并返回 false。
*/
bool Match::begin(EncounterId encounter)
{
	// 遭遇编号不等于数组下标。确认编号存在后，使用内容库中的幕和房间类型。
	const auto &rooms = content_.encounters;
	const auto room = std::find_if(rooms.begin(), rooms.end(),
								   [&](const auto &r) { return r.id == encounter; });
	if (room == rooms.end() || encounter == kNoEncounter)
		return reject("遭遇编号无效");
	BattleConfig config{config_.seed + std::uint64_t(stage_) * 9137, room->act,
						static_cast<std::uint16_t>(stage_ + 1), room->room, encounter};
	if (!run_.startBattle(config, !config_.chapter || room->room == RoomType::Boss))
		return reject(run_.startError());
	// 即使构造后战斗已结束，也要等场景完成收尾再结算。
	page_ = Page::Battle;
	return true;
}

/*
    reject 记录指令被拒绝的原因。
    -reason  错误提示。
    返回 false。
*/
bool Match::reject(std::string reason)
{
	error_ = std::move(reason);
	return false;
}

// 房间与奖励
/*
    apply 处理一次单局操作。
    -c  队首角色选择路线，或队员领取自己的奖励。
    返回 成功时记录操作并返回 true。页面、角色或下标无效时返回 false。
*/
bool Match::apply(Command c)
{
	if (page_ == Page::Error)
		return false;
	if (c.actor == kNoEntity || playerIndex(c.actor) == party().size())
		return reject("该玩家不在房间内");

	error_.clear();
	if (page_ == Page::Route && c.type == CommandType::Route) {
		if (c.actor != party().front().character.id)
			return reject("只有队首角色可以选择路线");
		const auto choices = routes();
		if (c.value >= choices.size())
			return reject("路线不存在");
		if (!begin(choices[c.value]))
			return false;
	} else if (page_ == Page::Reward && c.type == CommandType::Reward) {
		if (!reward(c.actor, c.value))
			return false;
	} else {
		return reject("当前阶段无法执行这项操作");
	}
	history_.push_back(c);
	return true;
}

/*
    reward 给指定角色发放战后奖励。
    -actor  领奖角色的 ID。
    -index  候选卡牌下标，从 0 开始。
    返回 奖励写入成功时为 true。
        下标越界、重复领取或写入失败时为 false。
*/
bool Match::reward(EntityId actor, std::uint32_t index)
{
	const auto i = playerIndex(actor);
	if (i == party().size() || index >= prizes().size() || claimed_[i])
		return reject("本次奖励已领取或无效");
	const auto &playerData = party()[i].character;
	// 外部队伍的卡牌编号没有固定区间，奖励牌不能与任一队员的牌重复。
	std::unordered_set<std::uint32_t> used;
	for (const auto &player : party())
		for (const auto &card : player.character.deck)
			used.insert(card.uid);
	std::uint32_t rewardUid = 1;
	while (used.count(rewardUid))
		++rewardUid;
	// 先限制实际回复量，避免生命值接近上限时加法溢出。
	const int heal = std::min(23, playerData.maxHp - playerData.hp);
	using Delta = RunDelta::Kind;
	std::vector<RunDelta> deltas{
	    {Delta::AddCard, actor, 0, 0, {rewardUid, prizes()[index]}},
	    {Delta::Hp, actor, playerData.hp + heal}};
	if (stage_ == 0)
		deltas.push_back({Delta::AddRelic, actor, 3});
	if (!run_.applyRoomDeltas(deltas))
		return reject("奖励结算失败");
	claimed_[i] = true;
	// 等所有角色领完奖励再推进关卡，第二场领奖后直接进入首领战。
	if (std::all_of(claimed_.begin(), claimed_.end(), [](bool value) { return value; })) {
		++stage_;
		page_ = Page::Route;
		if (stage_ == 2) {
			// 第一幕首领由内容库决定，不再假定 3 号遭遇是首领。
			const auto &rooms = content_.encounters;
			const auto boss = std::find_if(rooms.begin(), rooms.end(), [](const auto &r) {
				return r.act == 1 && r.room == RoomType::Boss;
			});
			if (boss == rooms.end()) {
				page_ = Page::Error;
				reject("第一幕缺少首领遭遇");
			} else if (!begin(boss->id)) {
				page_ = Page::Error;
			}
		}
	}
	return true;
}

// 战斗接入
/*
    battleFinished 判断战斗逻辑是否结束。
    返回 有战斗且已结束时为 true，不改变当前页面。
*/
bool Match::battleFinished()
{
	const auto *service = run_.battle();
	return service && service->finished();
}

/*
    finishBattle 在各层解除引用后结算战斗。
    返回 尚未开战或已结算时为 NoBattle，仍在战斗时为 Pending。
        写回失败时为 InvalidDelta，成功时为 Applied。
*/
run::Settlement Match::finishBattle()
{
	auto *service = run_.battle();
	if (!service)
		return run::Settlement::NoBattle;
	if (!service->finished())
		return run::Settlement::Pending;

	// settle 成功后会释放服务，先复制本场结果。回写失败时不更新统计。
	const BattleOutcome outcome = service->outcome();
	const auto result = run_.settle();
	if (result != run::Settlement::Applied) {
		page_ = Page::Error;
		error_ = "战斗结算数据无效";
		return result;
	}

	++battlesSettled_;
	victory_ = outcome.victory;
	stats_ = outcome.stats;
	error_.clear();
	page_ = run_.ended() ? Page::Result : Page::Reward;
	std::fill(claimed_.begin(), claimed_.end(), false);
	return result;
}

/*
    abandonBattle 放弃当前战斗，保留战前队伍。
    返回 放弃成功时为 true，没有战斗或战斗已结束时为 false。
*/
bool Match::abandonBattle()
{
	if (!run_.abandonBattle())
		return false;
	page_ = Page::Abandoned;
	error_.clear();
	return true;
}

/*
    subscribe 将全局层的结算回调交给单局对象管理。
    -listener  接收结算事件的回调。
*/
void Match::subscribe(run::RunSession::Listener listener)
{
	run_.subscribe(std::move(listener));
}

// 单局记录
/*
    writeReplay 保存初始队伍、配置及选路和领奖记录，不含战斗操作。
    -out  回放输出流。
    返回 仅在选路、奖励或结果页允许写入，写入成功时返回 true。
*/
bool Match::writeReplay(std::ostream &out) const
{
	if (page_ == Page::Battle || page_ == Page::Error || page_ == Page::Abandoned)
		return false;
	out << "RUN2 " << config_.seed << ' ' << config_.chapter << ' ' << config_.encounter << ' '
	    << config_.party.size() << ' ' << history_.size() << ' '
	    << std::quoted(config_.contentVersion) << ' ' << std::quoted(config_.ruleVersion) << '\n';
	for (std::size_t i = 0; i < config_.party.size(); ++i) {
		const auto &member = config_.party[i];
		const auto &p = member.character;
		const auto name = i < config_.names.size() ? config_.names[i] : std::string{};
		out << std::quoted(name) << ' ' << p.gold << ' ' << p.id << ' ' << p.hp << ' '
		    << p.maxHp << ' ' << std::quoted(p.characterId) << ' ' << p.maxEnergy << ' ' << std::quoted(p.heroClass)
		    << ' ' << p.deck.size() << ' ' << p.relics.size() << ' ' << p.potions.size() << '\n';
		for (const auto &card : p.deck)
			out << card.uid << ' ' << card.defId << ' ' << card.upgraded << ' ' << static_cast<int>(card.costDelta) << '\n';
		for (const auto &relic : p.relics)
			out << relic.defId << ' ' << relic.counter << '\n';
		for (const auto &potion : p.potions)
			out << potion.defId << ' ' << potion.consumed << '\n';
	}
	for (const auto &c : history_)
		out << static_cast<int>(c.type) << ' ' << c.actor << ' ' << c.value << '\n';
	return static_cast<bool>(out);
}

/*
    readReplay 读取并检查单局记录，完整重演还需要战斗层的操作记录。
    -in        回放输入流。
    -config    输出初始队伍和配置，调用方须核对内容及规则版本。
    -commands  输出选路和领奖记录。
    返回 数据格式及基本范围检查通过时为 true。
        读取失败时返回 false，保留原有输出参数。
*/
bool Match::readReplay(std::istream &in, MatchConfig &config, std::vector<Command> &commands)
{
	MatchConfig next;
	std::string magic;
	int players{}, count{};
	if (!(in >> magic >> next.seed >> next.chapter >> next.encounter >> players >> count) ||
	    magic != "RUN2" || players < 1 || players > 4 || count < 0 || count > 10000 ||
	    (!next.chapter && next.encounter == kNoEncounter) ||
	    !(in >> std::quoted(next.contentVersion) >> std::quoted(next.ruleVersion)))
		return false;

	// 按记录顺序恢复队员。先读入临时对象，整份回放有效后再交给调用方。
	std::unordered_set<EntityId> ids;
	for (int i = 0; i < players; ++i) {
		run::RunPlayer member{};
		auto &p = member.character;
		std::string name;
		int deck{}, relics{}, potions{};
		if (!(in >> std::quoted(name) >> p.gold >> p.id >> p.hp >> p.maxHp >> std::quoted(p.characterId)
		         >> p.maxEnergy >> std::quoted(p.heroClass) >> deck >> relics >> potions) ||
		    p.id == kNoEntity || !ids.insert(p.id).second || p.maxEnergy <= 0 || p.maxHp <= 0 || p.hp < 0 ||
		    p.hp > p.maxHp || deck < 0 || relics < 0 || potions < 0)
			return false;
		std::unordered_set<std::uint32_t> cards;
		for (int j = 0; j < deck; ++j) {
			CardInstance card{};
			int cost{};
			if (!(in >> card.uid >> card.defId >> card.upgraded >> cost) ||
			    cost < -128 || cost > 127 || !card.uid ||
			    !cards.insert(card.uid).second)
				return false;
			card.costDelta = static_cast<std::int8_t>(cost);
			p.deck.push_back(card);
		}
		for (int j = 0; j < relics; ++j) {
			RelicInstance relic{};
			if (!(in >> relic.defId >> relic.counter))
				return false;
			p.relics.push_back(relic);
		}
		for (int j = 0; j < potions; ++j) {
			PotionInstance potion{};
			if (!(in >> potion.defId >> potion.consumed))
				return false;
			p.potions.push_back(potion);
		}
		next.names.push_back(std::move(name));
		next.party.push_back(std::move(member));
	}
	std::vector<Command> list(count);
	for (auto &c : list) {
		int type;
		if (!(in >> type >> c.actor >> c.value) || type < 0 ||
		    type > static_cast<int>(CommandType::Reward) || !ids.count(c.actor) ||
		    c.value >= (type == static_cast<int>(CommandType::Route) ? 2u : 3u))
			return false;
		c.type = static_cast<CommandType>(type);
	}
	std::string trailing;
	if (in >> trailing)
		return false;
	config = std::move(next);
	commands = std::move(list);
	return true;
}
}
