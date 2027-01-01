/*
 * FairBattleAI.cpp, part of VCMI engine - FairAI
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "../StdInc.h"
#include "FairBattleAI.h"
#include "DuelSearch.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/building/TownFortifications.h"
#include "../../../lib/battle/BattleStateInfoForRetreat.h"
#include "CombatSim.h"
#include "GuardModel.h"
#include "SpellSim.h"
#include "../Adventure/Params.h"
#include "../Status.h"

// components of VCMI's BattleAI (compiled into FairAI, see CMakeLists.txt)
#include "../../BattleAI/BattleAI.h"
#include "../../BattleAI/BattleEvaluator.h"
#include "../../BattleAI/BattleExchangeVariant.h"
#include "../../../lib/battle/BattleUnitTurnReason.h"
#include "../../../lib/CConfigHandler.h"
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/CPlayerState.h"
#include "../../BattleAI/PotentialTargets.h"
#include "../../BattleAI/StackWithBonuses.h"
#include "../../BattleAI/SpellTargetsEvaluator.h"

#include "../../../lib/CStack.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/StartInfo.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/mapObjects/army/CArmedInstance.h"
#include "../../../lib/mapObjects/army/CStackInstance.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/ReachabilityInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/bonuses/BonusEnum.h"
#include "../../../lib/callback/CBattleCallback.h"
#include "../../../lib/callback/IGameInfoCallback.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/mapObjects/CGTownInstance.h"

#include <vcmi/Environment.h>

namespace CAI::Combat
{

namespace
{
/// Tuning knobs. Defaults are the current best settings; the environment variables exist so
/// that variants can be compared in the arena without rebuilding.
int envInt(const char * name, int defaultValue)
{
	const char * value = std::getenv(name);
	return value ? std::atoi(value) : defaultValue;
}

constexpr int PLAN_ROUNDS = 8; ///< battle plan: rounds played ahead when comparing "hold" and "advance"
constexpr int SPELL_ROUNDS = 2; ///< spell search: rounds after the current one
constexpr double MANA_PRICE = 0.004; ///< spell search: price of a scarce spell point, as a share of our army

float strengthRatio(const std::shared_ptr<CBattleInfoCallback> & battle, BattleSide side)
{
	int64_t our = 0;
	int64_t enemy = 0;
	for(const auto * stack : battle->battleGetAllStacks())
	{
		const auto * creature = stack->creatureId().toCreature();
		if(!creature)
			continue;
		(stack->unitSide() == side ? our : enemy) += static_cast<int64_t>(stack->getCount()) * creature->getAIValue();
	}
	return enemy == 0 ? 1.0f : static_cast<float>(our) / enemy;
}

struct Candidate
{
	SimAction sim;
	BattleAction real;
	std::string description;
	std::optional<AttackOutcome> outcome; ///< engine-evaluated result for attacks
	double score = 0;
	const BattleAttackInfo * profile = nullptr; ///< owned by PotentialTargets for the duration of this decision
};

// Model one public chance event in an enemy turn. Do not query or
// reproduce the server's random stream. This is the plain duel search
// only, without combat scripts, extra hero spells or an oracle.
struct ChanceTrials
{
	int morale = 0;
	int lucky = 0;
	int extraAttacks = 0;
	double largestShift = 0;
};

std::optional<double> branchEnemyTurn(SimState position, BattleSide side, int end,
	const CBattleInfoCallback & battle, const std::vector<const battle::Unit *> & units,
	double weight, int kinds, ChanceTrials & stats)
{
	for(int i = 0; i < 128; ++i)
	{
		const int actor = position.nextActiveUnit();
		if(actor < 0 || position.round > end)
			break;
		const auto & u = position.units[actor];
		const double morale = (kinds & 1) && !u.hadMorale && !u.waited && u.canMove && u.active
			? std::clamp(u.turnFactor - 1.0, 0.0, 1.0) : 0;
		const double luck = (kinds & 2) ? std::clamp(u.rangedFactor - 1.0, 0.0, 1.0) : 0;
		if(u.side == side || (morale == 0 && luck == 0))
		{
			position.playDefault(actor);
			continue;
		}
		SimState trial = position;
		trial.playDefault(actor);
		const auto action = trial.lastAction;
		const bool shot = action.type == SimActionType::SHOOT;
		const bool attack = shot || action.type == SimActionType::ATTACK;
		// Luck is rolled for each strike, not for the whole attack.
		// Leave double attacks and area damage on the ordinary estimate.
		const bool sampleLuck = luck > 0 && attack && action.target >= 0
			&& (shot ? !u.areaShot && u.rangedAttacks == 1
				: u.extraCount == 0 && u.reachCount == 0 && u.meleeAttacks == 1);
		if((!attack && action.type != SimActionType::MOVE) || (!sampleLuck && morale == 0))
		{
			position = std::move(trial);
			continue;
		}
		double luckyRatio = 1.0;
		if(sampleLuck)
		{
			// A lucky blow adds one base damage term alongside attack
			// skill and other modifiers. It need not double final damage.
			BattleAttackInfo info(units[actor], units[action.target], 0, shot);
			const auto normal = battle.battleEstimateDamage(info).damage;
			info.luckyStrike = true;
			const auto boosted = battle.battleEstimateDamage(info).damage;
			const double sum = static_cast<double>(normal.min) + normal.max;
			if(sum > 0)
				luckyRatio = (static_cast<double>(boosted.min) + boosted.max) / sum;
		}
		stats.morale += morale > 0;
		stats.lucky += sampleLuck;
		const double luckyShare = sampleLuck ? std::min(1.0, luck * weight) : 0.0;
		double expected = 0;
		for(int lucky = 0; lucky <= static_cast<int>(sampleLuck); ++lucky)
		{
			const double share = lucky ? luckyShare : 1 - luckyShare;
			if(!share)
				continue;
			SimState normal = position;
			auto & acting = normal.units[actor];
			if(morale > 0)
				acting.turnFactor = 1.0;
			if(sampleLuck)
			{
				const double adjust = (lucky ? luckyRatio : 1.0) / (1.0 + luck);
				acting.meleeFactor *= adjust;
				acting.rangedFactor *= adjust;
			}
			normal.apply(actor, action);
			acting.meleeFactor = u.meleeFactor;
			acting.rangedFactor = u.rangedFactor;
			const double extraShare = acting.alive() && acting.active && !normal.battleOver()
				? std::min(1.0, morale * weight) : 0.0;
			if(extraShare > 0)
			{
				// Same stack, right now, from its new position. No refresh
				// of retaliations, shots or the other stacks' turns.
				SimState bonus = normal;
				bonus.units[actor].acted = false;
				bonus.units[actor].hadMorale = true;
				bonus.playDefault(actor);
				stats.extraAttacks += bonus.lastAction.type == SimActionType::ATTACK || bonus.lastAction.type == SimActionType::SHOOT;
				bonus.units[actor].turnFactor = u.turnFactor;
				bonus.playout(end);
				expected += share * extraShare * bonus.evaluate(side);
			}
			acting.turnFactor = u.turnFactor;
			normal.playout(end);
			expected += share * (1 - extraShare) * normal.evaluate(side);
		}
		return expected;
	}
	return std::nullopt;
}
}

struct FairBattleAI::SimCheck
{
	struct Row
	{
		uint32_t id = 0;
		int64_t before = 0;
		int64_t predicted = 0;
		bool activeBefore = true;
		std::set<SpellID> spellsBefore;
		BattleHex posPredicted;
	};
	std::vector<Row> rows;
	uint32_t actor = 0;
	int64_t target = -1;
	std::string kind;
};

namespace
{
bool policyCheckEnabled()
{
	static const bool enabled = std::getenv("FAI_POLICYCHECK") != nullptr;
	return enabled;
}

/// 2: where the fast model of the guards and the oracle disagree, both views are logged side by side
int policyCheckLevel()
{
	static const int level = std::getenv("FAI_POLICYCHECK") ? std::atoi(std::getenv("FAI_POLICYCHECK")) : 0;
	return level;
}

bool simCheckEnabled()
{
	static const bool enabled = std::getenv("FAI_SIMCHECK") != nullptr;
	return enabled;
}

int64_t healthOf(const CStack * stack)
{
	return stack && stack->alive() ? stack->getAvailableHealth() : 0;
}

std::string creatureKey(const CStack * stack)
{
	const auto * creature = stack ? stack->creatureId().toCreature() : nullptr;
	return creature ? creature->getJsonKey() : std::string("?");
}

std::set<SpellID> spellsOn(const CStack * stack)
{
	std::set<SpellID> result;
	if(stack)
		for(const auto & spell : stack->activeSpells())
			result.insert(spell);
	return result;
}
}

FairBattleAI::FairBattleAI() = default;

/// Test bench (CAI_BATTLE_TRACE): every action and every hit of the battle goes to the log, told once by
/// the attacker's side - for battles our own search does not play (sieges) and so leaves no trace of.
static bool battleTraceEnabled()
{
	static const bool wanted = std::getenv("CAI_BATTLE_TRACE") != nullptr;
	return wanted;
}

void FairBattleAI::battleStacksAttacked(const BattleID & battleID, const std::vector<BattleStackAttacked> & bsa, bool ranged)
{
	if(battleTraceEnabled() && side == BattleSide::ATTACKER && cb)
	{
		if(const auto battle = cb->getBattle(battleID))
		{
			for(const auto & hit : bsa)
			{
				const auto * target = battle->battleGetStackByID(hit.stackAttacked, false);
				logAi->info("FairAI trace|  hit|%s|%s|damage %lld|killed %d|count %d", target ? (target->unitSide() == BattleSide::ATTACKER ? "A" : "D") : "?",
					target ? target->creatureId().toCreature()->getJsonKey() : std::string("?"), static_cast<long long>(hit.damageAmount), static_cast<int>(hit.killedAmount), target ? target->getCount() : 0);
			}
		}
	}
	if(!bsa.empty())
		quietDecisions = 0;
	if(siegeFire > 0 && ranged && cb)
	{
		// (siegeFire) what the towers do to the besieger, as everybody at the table sees it
		if(const auto battle = cb->getBattle(battleID))
			for(const auto & hit : bsa)
				if(const auto * tower = battle->battleGetStackByID(hit.attackerID, false); tower && tower->isTurret() && hit.damageAmount > 0)
				{
					const int which = tower->getPosition() == BattleHex(BattleHex::CASTLE_CENTRAL_TOWER) ? 0 : tower->getPosition() == BattleHex(BattleHex::CASTLE_BOTTOM_TOWER) ? 1 : 2;
					towerHealth[which] += static_cast<double>(hit.damageAmount);
					++towerShots[which];
				}
	}
	if(simSwitches.machines && ranged && cb && !bsa.empty())
	{
		// (machines) a ballista acts once a round: a second shot shows advanced Artillery
		const auto battle = cb->getBattle(battleID);
		const auto * shooter = battle ? battle->battleGetStackByID(bsa.front().attackerID, false) : nullptr;
		if(shooter && shooter->unitSide() != side && shooter->creatureId() == CreatureID::BALLISTA)
		{
			const int round = battle->battleGetRound();
			ballistaSeen = round == ballistaRound ? ballistaSeen + 1 : 1;
			ballistaRound = round;
			if(ballistaSeen == 2 && simSwitches.ballistaShots[shooter->unitSide() == BattleSide::ATTACKER ? 0 : 1] == 0)
				setArtillery(shooter->unitSide(), 2);
		}
	}
}

void FairBattleAI::battleSpellCast(const BattleID & battleID, const BattleSpellCast * sc)
{
	// a hero's spell points run out: a battle in which heroes still cast is not standing still
	if(!sc || !sc->castByHero || seenRound < 0 || !cb)
		return;
	if(auto battle = cb->getBattle(battleID))
	{
		lastChangeRound = std::max(lastChangeRound, battle->battleGetRound());
		lastGainRound = std::max(lastGainRound, battle->battleGetRound());
	}
}

void FairBattleAI::watchDeadlock(const BattleID & battleID)
{
	auto battle = cb->getBattle(battleID);
	const int round = battle->battleGetRound();
	if(round == seenRound)
		return;
	const bool first = seenRound < 0;
	seenRound = round;
	int64_t own = 0;
	int64_t enemy = 0;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(unit->alive())
			(unit->unitSide() == side ? own : enemy) += unit->getAvailableHealth();
	}
	if(walled(*battle))
	{
		// (a siege moves while walls come down, even when nobody is hurt)
		int64_t walls = 0;
		for(int part = static_cast<int>(EWallPart::KEEP); part < static_cast<int>(EWallPart::PARTS_COUNT); ++part)
			walls += std::max(0, static_cast<int>(battle->battleGetWallState(static_cast<EWallPart>(part))));
		(side == BattleSide::DEFENDER ? own : enemy) += walls;
	}
	if(first || own < leastOwnHealth)
	{
		leastOwnHealth = own;
		lastChangeRound = round;
	}
	if(first || enemy < leastEnemyHealth)
	{
		leastEnemyHealth = enemy;
		lastChangeRound = round;
		lastGainRound = round;
	}
	// (test) FAI_TEST_DEADLOCK=<round>: from that round on the battle counts as standing still for good -
	// a real one cannot be staged (luck and morale end them), and the way out has to be seen working
	static const int staged = envInt("FAI_TEST_DEADLOCK", 0);
	if(staged > 0 && round >= staged)
	{
		deadlockStaged = true;
		return;
	}
	if(deadlockSince >= 0 || round - lastChangeRound < DEADLOCK_ROUNDS)
		return;
	// (a human who attacks us and then waits is not to be rewarded with our troops leaving their place)
	const PlayerColor enemyOwner = battle->sideToPlayer(side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER);
	if(enemyOwner.isValidPlayer())
	{
		const auto & players = env->game()->getStartInfo()->playerInfos;
		const auto owner = players.find(enemyOwner);
		if(owner == players.end() || owner->second.isControlledByHuman())
			return;
	}
	deadlockSince = round;
	logAi->info("FairAI %s battle stands still: round %d, nobody weaker than before since round %d (we %lld, they %lld) - our units must strike now",
		playerID.toString(), round, lastChangeRound, static_cast<long long>(own), static_cast<long long>(enemy));
}

bool FairBattleAI::deadlockLost(const BattleID & battleID) const
{
	return deadlockStaged || (deadlockSince >= 0 && seenRound - deadlockSince >= DEADLOCK_PATIENCE && seenRound - lastGainRound >= DEADLOCK_PATIENCE);
}

bool FairBattleAI::oracleAction(const std::shared_ptr<CBattleInfoCallback> & real, const SimState & sim, int unit, int baseRound, SimAction & out, std::string * trace)
{
	const auto & actor = sim.units[unit];
	using Clock = std::chrono::steady_clock;
	auto lap = [last = Clock::now()](double & into) mutable
	{
		const auto now = Clock::now();
		into += std::chrono::duration<double, std::milli>(now - last).count();
		last = now;
	};
	++oracleProfile[0];
	auto hb = std::make_shared<HypotheticBattle>(env.get(), real);
	// the unit whose turn it is (this resets what the engine resets when a unit gets its turn;
	// the simulator's own flags are written over it below)
	hb->nextTurn(actor.id, BattleUnitTurnReason::TURN_QUEUE);
	for(const auto & u : sim.units)
	{
		auto state = hb->getForUpdate(u.id);
		if(!state)
			return false;
		if(u.pos.isValid() && state->getPosition() != u.pos)
			state->setPosition(u.pos);
		const int64_t health = state->getAvailableHealth();
		if(health > u.totalHP())
		{
			int64_t lost = health - u.totalHP();
			state->damage(lost);
		}
		else if(health < u.totalHP())
		{
			int64_t gained = u.totalHP() - health;
			state->heal(gained, EHealLevel::OVERHEAL, EHealPower::PERMANENT);
		}
		state->waiting = u.waited && !u.acted;
		state->waitedThisTurn = u.waited;
		state->movedThisRound = u.acted;
		if(sim.round != baseRound || !u.acted)
			state->defending = false;
		state->counterAttacks.reset();
		const int have = state->counterAttacks.available();
		if(have > u.retaliationsLeft && u.retaliationsLeft >= 0)
			state->counterAttacks.use(have - u.retaliationsLeft);
	}
	const battle::Unit * active = hb->battleGetUnitByID(actor.id);
	if(!active || !active->alive())
		return false;
	const BattleSide own = actor.side;
	lap(oracleProfile[1]);

	DamageCache damageCache;
	damageCache.buildDamageCache(hb, own);
	lap(oracleProfile[2]);
	PotentialTargets targets(active, damageCache, hb);
	lap(oracleProfile[3]);
	const int turns = env->game()->getStartInfo()->difficulty < 4 ? 2 : 10; // as BattleAI sets itself up
	BattleExchangeEvaluator scoreEvaluator(hb, env, strengthRatio(hb, own), turns);

	auto answer = [&](SimActionType type, int target = -1, BattleHex hex = BattleHex())
	{
		out = SimAction{type, target, hex};
		return true;
	};

	auto moveTarget = scoreEvaluator.findMoveTowardsUnreachable(active, targets, damageCache, hb);
	lap(oracleProfile[4]);
	if(trace)
	{
		// what BattleAI sees, in the format of GuardModel's own trace
		auto hbWaited = std::make_shared<HypotheticBattle>(env.get(), hb);
		hbWaited->makeWait(active);
		for(int variant = 0; variant < 2; ++variant)
		{
			std::vector<battle::Units> turnOrder;
			(variant ? hbWaited : hb)->battleGetTurnOrder(turnOrder, std::numeric_limits<int>::max(), 2);
			for(size_t t = 0; t < turnOrder.size(); ++t)
			{
				*trace += boost::str(boost::format("\n  order%s%d:") % (variant ? "W" : "") % t);
				for(const auto * u : turnOrder[t])
					*trace += boost::str(boost::format(" %d") % sim.indexOf(u->unitId()));
			}
		}
		*trace += "\n  unreachable:";
		for(const auto * u : targets.unreachableEnemies)
			*trace += boost::str(boost::format(" %d") % sim.indexOf(u->unitId()));
		std::vector<float> waitedScores;
		if(!active->waited())
		{
			scoreEvaluator.updateReachabilityMap(hbWaited);
			for(const auto & ap : targets.possibleAttacks)
				waitedScores.push_back(scoreEvaluator.evaluateExchange(ap, 0, targets, damageCache, hbWaited));
		}
		scoreEvaluator.updateReachabilityMap(hb);
		size_t index = 0;
		for(const auto & ap : targets.possibleAttacks)
		{
			const float now = scoreEvaluator.evaluateExchange(ap, 0, targets, damageCache, hb);
			*trace += boost::str(boost::format("\n  ap|%d|%d|%d|%.1f|%.1f|%d|%.1f|%.1f|") % sim.indexOf(ap.attack.defender->unitId()) % (ap.attack.shooting ? -1 : ap.from.toInt()) % (ap.attack.shooting ? 1 : 0)
				% ap.defenderDamageReduce % ap.attackerDamageReduce % ap.shootersBlockedDmg % now % (index < waitedScores.size() ? waitedScores[index] : 0.0f));
			std::set<int> members;
			for(const auto & [turn, units] : scoreEvaluator.getExchangeUnits(ap, 0, targets, hb).units)
				for(const auto * u : units)
					members.insert(sim.indexOf(u->unitId()));
			for(int member : members)
				*trace += boost::str(boost::format("%d,") % member);
			*trace += boost::str(boost::format("|%.1f") % ap.collateralDamageReduce);
			++index;
		}
		*trace += boost::str(boost::format("\n  move|%.1f|%d|%d") % moveTarget.score % (moveTarget.positions.empty() ? -1 : moveTarget.positions.front().toInt()) % static_cast<int>(moveTarget.turnsToReach));
	}
	float score = EvaluationResult::INEFFECTIVE_SCORE;
	if(!targets.possibleAttacks.empty())
	{
		auto result = scoreEvaluator.findBestTarget(active, targets, damageCache, hb, false);
		lap(oracleProfile[5]);
		const auto & bestAttack = result.bestAttack;
		if(result.score > score)
		{
			score = result.score;
			if(moveTarget.score <= score)
			{
				if(result.wait)
					return answer(SimActionType::WAIT);
				const int target = sim.indexOf(bestAttack.attack.defender->unitId());
				if(target < 0)
					return false;
				if(bestAttack.attack.shooting)
					return answer(SimActionType::SHOOT, target);
				if(bestAttack.collateralDamageReduce && bestAttack.collateralDamageReduce >= bestAttack.defenderDamageReduce / 2 && score < 0)
					return answer(SimActionType::DEFEND);
				return answer(SimActionType::ATTACK, target, bestAttack.from);
			}
		}
	}
	if(moveTarget.score > score)
	{
		if(!active->waited())
			return answer(SimActionType::WAIT);
		// BattleEvaluator::goTowardsNearest, on the hypothetical state
		auto reachability = hb->getReachability(active);
		auto available = hb->battleGetAvailableHexes(reachability, active, false);
		if(available.empty() || moveTarget.positions.empty())
			return answer(SimActionType::DEFEND);
		BattleHexArray wanted = moveTarget.positions;
		wanted.sort([&reachability](const BattleHex & a, const BattleHex & b) { return reachability.distances[a.toInt()] < reachability.distances[b.toInt()]; });
		const BattleHex nearest = wanted.front();
		if(reachability.distances[nearest.toInt()] > GameConstants::BFIELD_SIZE)
			return answer(SimActionType::DEFEND);
		auto moveOrAttack = [&](const BattleHex & hex)
		{
			// an attack from that very hex is taken on the way
			float best = 0;
			const AttackPossibility * onTheWay = nullptr;
			for(const auto & ap : targets.possibleAttacks)
			{
				if(!ap.attack.shooting && ap.from == hex && ap.attackValue() > best)
				{
					best = ap.attackValue();
					onTheWay = &ap;
				}
			}
			if(onTheWay)
			{
				const int target = sim.indexOf(onTheWay->attack.defender->unitId());
				if(target >= 0)
					return answer(SimActionType::ATTACK, target, hex);
			}
			return hex == active->getPosition() ? answer(SimActionType::DEFEND) : answer(SimActionType::MOVE, -1, hex);
		};
		for(const auto & hex : wanted)
		{
			if(available.contains(hex))
				return moveOrAttack(hex);
			if(active->coversPos(hex))
				return answer(SimActionType::DEFEND);
		}
		scoreEvaluator.updateReachabilityMap(hb);
		if(active->hasBonusOfType(BonusType::FLYING))
		{
			BattleHex bestHex;
			int bestDistance = std::numeric_limits<int>::max();
			for(const auto & hex : available)
			{
				int distance = BattleHex::getDistance(nearest, hex);
				if(scoreEvaluator.checkPositionBlocksOurStacks(*hb, active, hex))
					distance += 100;
				if(distance < bestDistance)
				{
					bestDistance = distance;
					bestHex = hex;
				}
			}
			return bestHex.isValid() ? moveOrAttack(bestHex) : answer(SimActionType::DEFEND);
		}
		BattleHex step = nearest;
		for(int guard = 0; guard < GameConstants::BFIELD_SIZE; ++guard)
		{
			if(!step.isValid())
				return answer(SimActionType::DEFEND);
			if(available.contains(step) && !scoreEvaluator.checkPositionBlocksOurStacks(*hb, active, step))
				return moveOrAttack(step);
			step = reachability.predecessors[step.toInt()];
		}
		return answer(SimActionType::DEFEND);
	}
	return answer(active->waited() ? SimActionType::DEFEND : SimActionType::WAIT);
}

void FairBattleAI::policyCheck(const BattleID & battleID, const BattleAction & action)
{
	try
	{
		auto battle = cb->getBattle(battleID);
		if(!battle || walled(*battle))
			return;
		const CStack * actor = battle->battleGetStackByID(action.stackNumber, true);
		if(!actor || actor->unitSide() == side)
			return;
		const auto targets = action.getTarget(battle.get());
		const battle::Unit * target = nullptr;
		BattleHex hex;
		const char * kind = nullptr;
		switch(action.actionType)
		{
		case EActionType::WALK:
			if(targets.empty())
				return;
			hex = targets[0].hexValue;
			kind = "move";
			break;
		case EActionType::WALK_AND_ATTACK:
			if(targets.size() < 2)
				return;
			target = battle->battleGetUnitByPos(targets[1].hexValue, true);
			hex = targets[0].hexValue;
			kind = "attack";
			break;
		case EActionType::SHOOT:
			if(targets.empty())
				return;
			target = targets[0].unitValue ? targets[0].unitValue : battle->battleGetUnitByPos(targets[0].hexValue, true);
			kind = "shoot";
			break;
		case EActionType::WAIT:
			kind = "wait";
			break;
		case EActionType::DEFEND:
			kind = "defend";
			break;
		default:
			return;
		}

		std::vector<const battle::Unit *> units;
		for(const auto * u : battle->battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid(); }))
			units.push_back(u);
		DamageTable table;
		table.switches = simSwitches;
		table.build(*battle, units, simAbilities);
		SimState state;
		state.init(*battle, units, table, simAbilities);
		careForSkeletons(state, *battle);
		const int me = state.indexOf(actor->unitId());
		if(me < 0)
			return;
		const int targetIndex = target ? state.indexOf(target->unitId()) : -1;
		const int enemySide = side == BattleSide::ATTACKER ? 1 : 0;

		auto name = [](SimActionType type)
		{
			switch(type)
			{
			case SimActionType::MOVE: return "move";
			case SimActionType::ATTACK: return "attack";
			case SimActionType::SHOOT: return "shoot";
			case SimActionType::WAIT: return "wait";
			default: return "defend";
			}
		};
		std::string line = boost::str(boost::format("FairAI policycheck|%s|%d|%d|%d|%s|%s|%d") % creatureKey(actor) % actor->getCount() % state.round
			% (actor->waited() ? 1 : 0) % kind % (target ? creatureKey(dynamic_cast<const CStack *>(target)) : std::string("-")) % (hex.isValid() ? hex.toInt() : -1));
		auto add = [&](const SimAction & chosen)
		{
			const bool sameTarget = (chosen.type == SimActionType::ATTACK || chosen.type == SimActionType::SHOOT) && chosen.target == targetIndex && targetIndex >= 0;
			const int apart = chosen.hex.isValid() && hex.isValid() ? static_cast<int>(BattleHex::getDistance(chosen.hex, hex)) : -1;
			line += boost::str(boost::format("|%s|%d|%d") % name(chosen.type) % (sameTarget ? 1 : 0) % apart);
		};
		for(Stance stance : {Stance::CHARGE, Stance::STALK})
		{
			SimState sim = state;
			sim.stance[enemySide] = stance;
			// the guards choose their targets by BattleAI's own measure
			sim.guardValues[enemySide] = stance == Stance::STALK;
			sim.playDefault(me);
			add(sim.lastAction);
		}
		// ... and the oracle: BattleAI's own evaluation on a mirror of this state
		SimAction told;
		const auto started = std::chrono::steady_clock::now();
		const bool haveOracle = oracleAction(battle, state, me, state.round, told);
		if(haveOracle)
			add(told);
		else
			line += "|none|0|-1";
		line += boost::str(boost::format("|%.2f") % std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
		// the shortcut of the play-outs: a unit with nothing to attack that has not waited yet waits
		line += !actor->waited() && state.units[me].active && !state.hasAttack(me) ? "|1" : "|0";
		// ... and the fast copy of BattleAI's rules: the same answer as the oracle, in microseconds?
		SimAction native;
		const auto nativeStarted = std::chrono::steady_clock::now();
		const bool haveNative = guardAction(state, me, env->game()->getStartInfo()->difficulty < 4 ? 2 : 10, native);
		const double micros = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - nativeStarted).count();
		if(haveNative)
			add(native);
		else
			line += "|none|0|-1";
		auto same = [](const SimAction & a, const SimAction & b)
		{
			if(a.type != b.type)
				return false;
			if((a.type == SimActionType::ATTACK || a.type == SimActionType::SHOOT) && a.target != b.target)
				return false;
			return (a.type != SimActionType::ATTACK && a.type != SimActionType::MOVE) || a.hex == b.hex;
		};
		line += boost::str(boost::format("|%.1f|%d|%d|%d|%d|%d") % micros % (haveOracle && haveNative && same(told, native) ? 1 : 0)
			% told.target % (told.hex.isValid() ? told.hex.toInt() : -1) % native.target % (native.hex.isValid() ? native.hex.toInt() : -1));
		if(policyCheckLevel() >= 2 && haveOracle && haveNative && !same(told, native))
		{
			// both views side by side, to find where the copy differs
			std::string oracleView;
			std::string nativeView;
			SimAction again;
			oracleAction(battle, state, me, state.round, again, &oracleView);
			guardAction(state, me, env->game()->getStartInfo()->difficulty < 4 ? 2 : 10, again, &nativeView);
			std::string unitsView;
			for(size_t i = 0; i < state.units.size(); ++i)
			{
				const auto & u = state.units[i];
				unitsView += boost::str(boost::format("\n  unit %d: %s x%d side %d pos %d speed %d init %d hp %d/%d shots %d ret %d acted %d waited %d%s") % i % creatureKey(battle->battleGetStackByID(u.id, false)) % u.count
					% static_cast<int>(u.side) % u.pos.toInt() % u.speed % u.initiative % u.firstHP % u.maxHP % u.shots % u.retaliationsLeft % (u.acted ? 1 : 0) % (u.waited ? 1 : 0) % (static_cast<int>(i) == me ? " <- active" : ""));
			}
			logAi->info("FairAI guardmodel differs for unit %d%s\n oracle:%s\n native:%s", me, unitsView, oracleView, nativeView);
		}
		logAi->info(line);
	}
	catch(const std::exception & e)
	{
		logAi->debug("FairAI policycheck: failed (%s)", e.what());
	}
}

double FairBattleAI::foeStays() const
{
	return foeTurns >= fieldLeast / 10.0 ? foeStayed / foeTurns : 0;
}

bool FairBattleAI::standingCosts(SimState stand)
{
	if(foeShooters < 0)
	{
		double all = 0;
		double shooting = 0;
		for(const auto & u : stand.units)
			if(u.side != side && u.canMove)
			{
				all += u.remainingValue();
				shooting += u.shooter ? u.remainingValue() : 0;
			}
		foeShooters = shooting / std::max(1.0, all);
	}
	if(foeShooters < fieldShooters / 100.0)
		return false;
	if(foeCost > 0)
		return true;
	const double army = stand.sideValue(side);
	const double before = stand.evaluate(side);
	stand.stance = {Stance::HOLD, Stance::HOLD};
	stand.playout(stand.round + 1);
	foeCost = (before - stand.evaluate(side)) / std::max(1.0, army);
	return foeCost > 0;
}

void FairBattleAI::watchFoe(const BattleID & battleID, const BattleAction & action)
{
	const auto battle = cb ? cb->getBattle(battleID) : nullptr;
	const auto * unit = battle ? battle->battleGetStackByID(action.stackNumber, true) : nullptr;
	if(!unit || unit->hasBonusOfType(BonusType::SIEGE_WEAPON) || unit->getMovementRange() <= 0 || (unit->isShooter() && unit->shots.available() > 0))
		return;
	bool stayed = action.actionType == EActionType::DEFEND;
	if(action.actionType == EActionType::WALK)
	{
		const auto targets = action.getTarget(battle.get());
		if(targets.empty())
			return;
		const auto gap = [&](const BattleHex & hex)
		{
			int nearest = GameConstants::BFIELD_SIZE;
			for(const auto * other : battle->battleGetAllStacks(false))
				if(other->alive() && other->unitSide() == side)
					nearest = std::min<int>(nearest, BattleHex::getDistance(hex, other->getPosition()));
			return nearest;
		};
		stayed = 2 * (gap(unit->getPosition()) - gap(targets.front().hexValue)) <= static_cast<int>(unit->getMovementRange());
	}
	else if(!stayed) // (who waits has yet to show what it is up to, and a blow may be struck by one that came or by one we came to)
		return;
	const int round = battle->battleGetRound();
	const double fade = std::pow(0.5, std::max(0, round - foeWatchRound));
	foeWatchRound = round;
	const double weight = unit->getCount() > 1 ? 1.0 : 0.5;
	foeTurns = foeTurns * fade + weight;
	foeStayed = foeStayed * fade + (stayed ? weight : 0);
}

void FairBattleAI::actionStarted(const BattleID & battleID, const BattleAction & action)
{
	if(battleTraceEnabled() && side == BattleSide::ATTACKER && cb)
	{
		if(const auto battle = cb->getBattle(battleID))
		{
			static const char * const names[] = {"none", "tactics end", "retreat", "surrender", "hero spell", "walk", "wait", "defend", "attack", "shoot", "wall shot", "creature spell", "bad morale", "heal"};
			const int type = static_cast<int>(action.actionType);
			const auto * unit = battle->battleGetStackByID(action.stackNumber, false);
			std::string where;
			for(const auto & destination : action.getTarget(battle.get()))
				where += " " + std::to_string(destination.hexValue.toInt()) + (destination.unitValue ? "(" + destination.unitValue->creatureId().toCreature()->getJsonKey() + ")" : "");
			logAi->info("FairAI trace|R%d|%s|%s x%d @%d|%s|%s", battle->battleGetRound(), action.side == BattleSide::ATTACKER ? "A" : "D",
				unit ? unit->creatureId().toCreature()->getJsonKey() : std::string("hero"), unit ? unit->getCount() : 0, unit ? unit->getPosition().toInt() : -1,
				type >= 0 && type < 14 ? names[type] : "?", where);
		}
	}
	if(fieldSearch > 0 && action.side != side && action.side != BattleSide::NONE)
		watchFoe(battleID, action);
	pendingCheck.reset();
	if(policyCheckEnabled())
		policyCheck(battleID, action);
	if(!simCheckEnabled() || side != BattleSide::ATTACKER)
		return;
	try
	{
		auto battle = cb->getBattle(battleID);
		if(!battle || walled(*battle))
			return;

		// what changed while nobody acted: regeneration, poison, effects at the start of a turn
		for(const auto * stack : battle->battleGetAllStacks(false))
		{
			auto known = lastHealth.find(stack->unitId());
			const int64_t now = healthOf(stack);
			if(known != lastHealth.end() && known->second != now && !lastActionWasSpell)
				logAi->info("FairAI simidle|%s|%d|%lld|%lld", creatureKey(stack), stack->getCount(), static_cast<long long>(known->second), static_cast<long long>(now));
			lastHealth[stack->unitId()] = now;
		}
		lastActionWasSpell = action.actionType == EActionType::HERO_SPELL || action.actionType == EActionType::MONSTER_SPELL;

		const CStack * actor = battle->battleGetStackByID(action.stackNumber, true);
		if(!actor)
			return;
		const auto targets = action.getTarget(battle.get());
		const battle::Unit * target = nullptr;
		SimAction simAction;
		std::string kind;
		switch(action.actionType)
		{
		case EActionType::WALK:
			if(targets.empty())
				return;
			simAction = {SimActionType::MOVE, -1, targets[0].hexValue};
			kind = "move";
			break;
		case EActionType::WALK_AND_ATTACK:
			if(targets.size() < 2)
				return;
			target = battle->battleGetUnitByPos(targets[1].hexValue, true);
			simAction = {SimActionType::ATTACK, -1, targets[0].hexValue};
			kind = "attack";
			break;
		case EActionType::SHOOT:
			if(targets.empty())
				return;
			target = targets[0].unitValue ? targets[0].unitValue : battle->battleGetUnitByPos(targets[0].hexValue, true);
			simAction = {SimActionType::SHOOT, -1, BattleHex()};
			kind = "shoot";
			break;
		case EActionType::WAIT:
			simAction = {SimActionType::WAIT, -1, BattleHex()};
			kind = "wait";
			break;
		case EActionType::DEFEND:
			simAction = {SimActionType::DEFEND, -1, BattleHex()};
			kind = "defend";
			break;
		default:
			return;
		}
		if((kind == "attack" || kind == "shoot") && !target)
			return;

		std::vector<const battle::Unit *> units;
		for(const auto * u : battle->battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid(); }))
			units.push_back(u);
		DamageTable table;
		table.switches = simSwitches;
		table.build(*battle, units, simAbilities);
		SimState state;
		state.init(*battle, units, table, simAbilities);
		careForSkeletons(state, *battle);
		const int me = state.indexOf(actor->unitId());
		if(me < 0)
			return;
		if(target)
		{
			simAction.target = state.indexOf(target->unitId());
			if(simAction.target < 0)
				return;
		}

		auto check = std::make_unique<SimCheck>();
		check->actor = actor->unitId();
		check->target = target ? static_cast<int64_t>(target->unitId()) : -1;
		check->kind = kind;
		for(const auto & u : state.units)
		{
			SimCheck::Row row;
			row.id = u.id;
			row.before = u.totalHP();
			const CStack * stack = battle->battleGetStackByID(u.id, false);
			row.activeBefore = stack && !stack->hasBonusOfType(BonusType::NOT_ACTIVE);
			row.spellsBefore = spellsOn(stack);
			check->rows.push_back(row);
		}
		state.apply(me, simAction);
		for(size_t i = 0; i < check->rows.size(); ++i)
		{
			check->rows[i].predicted = state.units[i].totalHP();
			check->rows[i].posPredicted = state.units[i].pos;
		}
		pendingCheck = std::move(check);
	}
	catch(const std::exception & e)
	{
		logAi->debug("FairAI simcheck: prediction failed (%s)", e.what());
	}
}

void FairBattleAI::actionFinished(const BattleID & battleID, const BattleAction & action)
{
	if(!simCheckEnabled() || side != BattleSide::ATTACKER)
		return;
	try
	{
		auto battle = cb->getBattle(battleID);
		if(!battle)
			return;
		if(pendingCheck)
		{
			const auto & check = *pendingCheck;
			long long targetPred = 0, targetReal = 0, actorPred = 0, actorReal = 0, othersPred = 0, othersReal = 0;
			std::string targetCreature = "-", actorCreature = "?", targetSpells, actorSpells;
			int targetCount = 0, actorCount = 0, targetInactive = 0, positionOk = 1;
			auto newSpells = [](const std::set<SpellID> & before, const CStack * stack)
			{
				std::string text;
				for(const auto & spell : spellsOn(stack))
					if(!before.count(spell))
						text += (text.empty() ? "" : ",") + spell.toSpell()->getJsonKey();
				return text;
			};
			for(const auto & row : check.rows)
			{
				const CStack * stack = battle->battleGetStackByID(row.id, false);
				const long long pred = row.before - row.predicted;
				const long long real = row.before - healthOf(stack);
				if(row.id == check.actor)
				{
					actorPred = pred;
					actorReal = real;
					actorCreature = creatureKey(stack);
					actorCount = stack ? stack->getCount() : 0;
					actorSpells = newSpells(row.spellsBefore, stack);
					positionOk = stack && stack->alive() ? (stack->getPosition() == row.posPredicted ? 1 : 0) : 1;
				}
				else if(static_cast<int64_t>(row.id) == check.target)
				{
					targetPred = pred;
					targetReal = real;
					targetCreature = creatureKey(stack);
					targetCount = stack ? stack->getCount() : 0;
					targetSpells = newSpells(row.spellsBefore, stack);
					targetInactive = stack && stack->alive() && row.activeBefore && stack->hasBonusOfType(BonusType::NOT_ACTIVE) ? 1 : 0;
				}
				else
				{
					othersPred += std::abs(pred);
					othersReal += std::abs(real);
				}
			}
			const bool interesting = check.kind == "attack" || check.kind == "shoot" || !positionOk || actorPred != actorReal || othersReal != 0;
			if(interesting)
				logAi->info("FairAI simcheck|%s|%s|%d|%s|%d|%lld|%lld|%lld|%lld|%lld|%lld|%s|%s|%d|%d", check.kind, actorCreature, actorCount,
					targetCreature, targetCount, targetPred, targetReal, actorPred, actorReal, othersPred, othersReal,
					targetSpells.empty() ? "-" : targetSpells, actorSpells.empty() ? "-" : actorSpells, targetInactive, positionOk);
			pendingCheck.reset();
		}
		for(const auto * stack : battle->battleGetAllStacks(false))
			lastHealth[stack->unitId()] = healthOf(stack);
	}
	catch(const std::exception & e)
	{
		logAi->debug("FairAI simcheck: comparison failed (%s)", e.what());
	}
}

FairBattleAI::~FairBattleAI()
{
	fallback.reset(); // restores the callback state it saved, then we restore ours
	if(cb)
		cb->waitTillRealize = wasWaitingForRealize;
}

bool FairBattleAI::walled(const CBattleInfoEssentials & battle) const
{
	// (fieldTowns) Until 23.12.2026 every battle in a town counted as a siege and went to VCMI's
	// BattleAI - also in a town without a fort, where the game puts up neither walls nor moat nor
	// towers and the fight is one in the open field.
	if(!battle.battleGetDefendedTown())
		return false;
	return !fieldTowns || battle.battleGetFortifications().wallsHealth > 0;
}

void FairBattleAI::readSiegeFire(const BattleID & battleID)
{
	simSwitches.towerMen = siegeFire >= 2;
	simSwitches.gateOpens = siegeDefence >= 2;
	simSwitches.towerKeep = 0;
	simSwitches.towerSide = {0.0f, 0.0f};
	simSwitches.moatDamage = 0;
	const auto battle = cb->getBattle(battleID);
	if(siegeFire <= 0 || (side == BattleSide::DEFENDER && siegeDefence <= 0) || !battle || !walled(*battle))
		return;
	const auto forts = battle->battleGetFortifications();
	if(forts.hasMoat)
	{
		// (the game's own moats: lava, boiling oil and boiling tar burn for 90, the mines before a Tower town for 150, the rest take 70)
		const FactionID faction = battle->battleGetDefendedTown()->getFactionID();
		simSwitches.moatDamage = faction == FactionID::TOWER ? 150.0f : faction == FactionID::INFERNO || faction == FactionID::DUNGEON || faction == FactionID::FORTRESS ? 90.0f : 70.0f;
	}
	// a tower that has shot shoots like that again; before its first shot: a town of ten buildings (keep 30 to 60, side tower 16 to 32)
	const auto shot = [this](int which, double guess)
	{
		return static_cast<float>(towerShots[which] > 0 ? towerHealth[which] / towerShots[which] : guess);
	};
	if(forts.citadelHealth > 0 && battle->battleGetWallState(EWallPart::KEEP) != EWallState::DESTROYED)
		simSwitches.towerKeep = shot(0, 45);
	if(forts.lowerTowerHealth > 0 && battle->battleGetWallState(EWallPart::BOTTOM_TOWER) != EWallState::DESTROYED)
		simSwitches.towerSide[0] = shot(1, 24);
	if(forts.upperTowerHealth > 0 && battle->battleGetWallState(EWallPart::UPPER_TOWER) != EWallState::DESTROYED)
		simSwitches.towerSide[1] = shot(2, 24);
}

void FairBattleAI::setArtillery(BattleSide which, int mastery)
{
	const auto [shots, factor] = artilleryEffect(mastery);
	const int index = which == BattleSide::ATTACKER ? 0 : 1;
	simSwitches.ballistaShots[index] = shots;
	simSwitches.ballistaDamage[index] = static_cast<float>(factor);
}

void FairBattleAI::initBattleInterface(std::shared_ptr<Environment> ENV, std::shared_ptr<CBattleCallback> CB)
{
	env = ENV;
	cb = CB;
	playerID = *CB->getPlayerID();
	wasWaitingForRealize = CB->waitTillRealize;
	CB->waitTillRealize = false; // actions are sent from the event thread

	fallback = std::make_shared<CBattleAI>();
	fallback->initBattleInterface(ENV, CB, preferences);

	Params params;
	const auto * game = env ? env->game() : nullptr;
	const int3 mapSize = game ? game->getMapSize() : int3(0, 0, 0);
	params.loadOverrides(playerID.getNum(), startFaction(game ? game->getStartInfo() : nullptr, playerID), std::max(mapSize.x, mapSize.y), game ? game->getDate(Date::DAY) : 1);
	spellSearch = params.spellSearch != 0;
	spellMode = params.spellSearch;
	manaShare = params.manaShare;
	spellForecast = params.spellForecast != 0;
	simAbilities = params.simAbilities != 0;
	simSwitches.multiHex = params.simMultiHex != 0;
	simSwitches.afterHit = params.simAfterHit != 0;
	simSwitches.wholeCreatures = params.wholeCreatures != 0;
	simSwitches.siegePath = params.siegePath != 0;
	simSwitches.machines = params.machines != 0;
	battlePlan = params.battlePlan != 0;
	areaAim = params.areaAim != 0;
	useTactics = params.useTactics != 0;
	ambushPlan = params.battlePlan >= 2;
	guardPlan = params.battlePlan >= 3;
	cornerMove = params.battlePlan >= 4;
	guardModel = params.guardModel;
	ownCasters = params.ownCasters != 0;
	shooterStay = params.shooterStay != 0;
	shooterStayLevel = params.shooterStay;
	spellCharge = params.spellCharge != 0;
	raiseDead = params.raiseDead;
	drainPlan = params.drainPlan != 0;
	skeletonCare = params.skeletonCare != 0;
	raiseHold = params.raiseHold;
	raiseNeutral = params.raiseNeutral;
	chanceWeight = params.chanceWeight;
	chanceKinds = params.chanceKinds;
	battleNextPct = params.battleNextPct;
	fieldTowns = params.fieldTowns;
	siegeShots = params.siegeShots;
	siegeWalkers = params.siegeWalkers;
	siegeSearch = params.siegeSearch;
	siegeDefence = params.siegeDefence;
	siegeFire = params.siegeFire;
	siegeFlee = params.siegeFlee;
	siegeOverrun = params.siegeOverrun;
	siegePath = params.siegePath;
	planSamples = std::clamp(params.planSamples, 0, 16);
	duelSearch = params.duelSearch;
	duelRules = params.duelRules;
	duelRounds = params.duelRounds;
	duelNextPct = params.duelNextPct;
	duelPower = params.duelPower;
	duelPlain = params.duelPlain;
	outcome = {params.evalSlope, params.evalBase, params.evalMost, params.evalMatch, params.evalShooter, params.evalLate, params.evalSize, params.evalMachine};
	siegeOutcome = {};
	if(params.siegeEval > 0)
	{
		siegeOutcome = outcome;
		siegeOutcome.siege = params.siegeEval * params.evalSiege;
		siegeOutcome.fire = params.siegeEval * params.evalFire;
		siegeOutcome.fireWay = params.siegeEval * params.evalFireWay;
		siegeOutcome.fireShut = params.siegeEval * params.evalFireShut;
		siegeOutcome.shut = params.siegeEval * params.evalShut;
		siegeOutcome.way = params.siegeEval * params.evalWay;
		siegeOutcome.walls = true;
	}
	duelPasses = params.duelPasses;
	duelTop = params.duelTop;
	duelMix = params.duelMix;
	duelBudget = params.duelBudget;
	duelSweeps = params.duelSweeps;
	duelSpells = params.duelSpells;
	duelFoe = params.duelFoe;
	playRule = params.playRule & 15;
	ruleBesieges = (params.playRule & 16) != 0;
	fieldSearch = params.fieldSearch;
	fieldDoubt = params.fieldDoubt;
	fieldSweeps = params.fieldSweeps;
	fieldTop = params.fieldTop;
	fieldBudget = params.fieldBudget;
	fieldRules = params.fieldRules;
	fieldLeast = params.fieldLeast;
	fieldShooters = params.fieldShooters;
	duelSamples = params.duelSamples;
	duelThink = params.duelThink;
	duelThinkTop = params.duelThinkTop;
	duelThinkRounds = params.duelThinkRounds;
	duelThinkPct = params.duelThinkPct;
	freeKite = params.freeKite;
}

void FairBattleAI::initBattleInterface(std::shared_ptr<Environment> ENV, std::shared_ptr<CBattleCallback> CB, AutocombatPreferences prefs)
{
	preferences = prefs;
	initBattleInterface(ENV, CB);
}

void FairBattleAI::battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide Side, bool replayAllowed)
{
	side = Side;
	{
		// (skeletonCare) our hero raises the dead after the battle: known from the start (the battle
		// callbacks of the look-ahead do not hand out the heroes)
		const CGHeroInstance * ours = Side == BattleSide::ATTACKER ? hero1 : hero2;
		ourNecromancer = ours && ours->hasBonusOfType(BonusType::IMPROVED_NECROMANCY) && ours->valOfBonuses(BonusType::UNDEAD_RAISE_PERCENTAGE) > 0;
		ourHero = ours;
		if(simSwitches.machines)
		{
			// (machines) ours as it is; the enemy's as its hero type starts, until its ballista shows more
			const CGHeroInstance * theirs = Side == BattleSide::ATTACKER ? hero2 : hero1;
			int known = 0;
			if(theirs)
				for(const auto & [skill, mastery] : theirs->getHeroType()->secSkillsInit)
					if(skill == SecondarySkill::ARTILLERY)
						known = mastery;
			setArtillery(Side, ours ? ours->getSecSkillLevel(SecondarySkill::ARTILLERY) : 0);
			setArtillery(Side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER, known);
			ballistaRound = -1;
			ballistaSeen = 0;
		}
	}
	towerHealth = {};
	towerShots = {};
	simSwitches.towerKeep = 0;
	simSwitches.towerSide = {0.0f, 0.0f};
	simSwitches.moatDamage = 0;
	foeTurns = 0;
	foeStayed = 0;
	foeCost = 0;
	foeShooters = -1;
	foeWatchRound = 0;
	quietDecisions = 0;
	seenRound = -1;
	deadlockStaged = false;
	lastChangeRound = 0;
	lastGainRound = 0;
	deadlockSince = -1;
	setBattleVerdict(playerID, BattleVerdict()); // (BattleAI asks the adventure AI too: never with the verdict of an earlier battle)
	forecastLogged = false;
	holdLogged = false;
	spellCheckDone = false;
	lastHealth.clear();
	if(fallback)
		fallback->battleStart(battleID, army1, army2, tile, hero1, hero2, Side, replayAllowed);
}

void FairBattleAI::yourTacticPhase(const BattleID & battleID, int distance)
{
	auto battle = cb->getBattle(battleID);
	if(useTactics && battle)
	{
		// (useTactics) Owner's word of 27.11.2026: the shooters go to the two corners on our side, the
		// single creatures - then the weakest stacks - take the hexes beside them as their shell. The
		// hexes are chosen from the start of the phase at once: none is given twice, none taken now.
		const BattleSide side = battle->battleGetMySide();
		std::vector<const CStack *> shooters;
		std::vector<const CStack *> shields;
		std::set<BattleHex> taken;
		for(const CStack * stack : battle->battleGetAllStacks())
		{
			if(!stack || !stack->alive() || stack->unitSide() != side || stack->isTurret() || stack->hasBonusOfType(BonusType::SIEGE_WEAPON))
				continue;
			for(const BattleHex & h : stack->getHexes())
				taken.insert(h);
			if(stack->isShooter())
				shooters.push_back(stack);
			else
				shields.push_back(stack);
		}
		for(const CStack * stack : battle->battleGetAllStacks())
			if(stack && stack->alive())
				for(const BattleHex & h : stack->getHexes())
					taken.insert(h);
		auto worth = [](const CStack * s) { return static_cast<double>(s->unitType()->getAIValue()) * s->getCount(); };
		// (owner's word of 27.11.2026) a blast hits everything around its target: against area shooters
		// (Magogs, Liches and the like) or an enemy hero - whose spells we do not know - nothing stands
		// packed beside the shooters; they still go to the corners, apart from each other
		bool spread = false;
		for(const CStack * stack : battle->battleGetAllStacks())
			if(stack && stack->alive() && stack->unitSide() != side && stack->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK))
				spread = true;
		if(spread)
			shields.clear();
		std::sort(shooters.begin(), shooters.end(), [&](auto * a, auto * b) { return worth(a) > worth(b); });
		std::sort(shields.begin(), shields.end(), [&](auto * a, auto * b)
		{
			if((a->getCount() == 1) != (b->getCount() == 1))
				return a->getCount() == 1; // singles first
			return worth(a) < worth(b);
		});
		const int backX = side == BattleSide::ATTACKER ? 1 : GameConstants::BFIELD_WIDTH - 2;
		const std::array<int, 2> rows = {0, GameConstants::BFIELD_HEIGHT - 1};
		std::vector<BattleAction> moves;
		std::set<const CStack *> moved;
		for(size_t k = 0; k < shooters.size() && k < 2; ++k)
		{
			const CStack * shooter = shooters[k];
			const BattleHex corner(backX, rows[k]);
			BattleHex best;
			int bestDist = 1000;
			for(const BattleHex & h : battle->battleGetAvailableHexes(shooter, false))
			{
				if(taken.count(h) && !vstd::contains(shooter->getHexes(), h))
					continue;
				const int d = BattleHex::getDistance(h, corner);
				if(d < bestDist)
				{
					bestDist = d;
					best = h;
				}
			}
			if(!best.isValid())
				continue;
			if(best != shooter->getPosition())
				moves.push_back(BattleAction::makeMove(shooter, best));
			moved.insert(shooter);
			taken.insert(best);
			// the shell: the free hexes beside the shooter, singles first, then weak stacks worth less than the shooter
			for(const BattleHex & around : best.getNeighbouringTiles())
			{
				if(!around.isAvailable() || taken.count(around))
					continue;
				const CStack * guard = nullptr;
				for(const CStack * candidate : shields)
				{
					if(moved.count(candidate) || candidate->doubleWide())
						continue;
					if(candidate->getCount() > 1 && worth(candidate) >= worth(shooter))
						continue;
					if(!vstd::contains(battle->battleGetAvailableHexes(candidate, false), around))
						continue;
					guard = candidate;
					break;
				}
				if(!guard)
					continue;
				moves.push_back(BattleAction::makeMove(guard, around));
				moved.insert(guard);
				taken.insert(around);
			}
		}
		// The moves are sent at once and carried out one after the other: a hex free at the start of the
		// phase may no longer be reachable once the units before have moved (the server refused such moves:
		// "Stack failed movement", owner's evening game of 3.12.2026). Each move is checked on a copy of the
		// field where the moves before it were made.
		auto state = std::make_shared<HypotheticBattle>(env.get(), battle);
		int sent = 0;
		int dropped = 0;
		for(const auto & move : moves)
		{
			const battle::Unit * unit = state->battleGetUnitByID(move.stackNumber);
			const auto targets = move.getTarget(battle.get());
			const BattleHex dest = targets.empty() ? BattleHex() : targets.front().hexValue;
			if(!unit || !dest.isValid())
			{
				++dropped;
				continue;
			}
			const auto reach = state->getReachability(unit);
			if(!state->battleGetAvailableHexes(reach, unit, false).contains(dest))
			{
				++dropped;
				continue;
			}
			state->moveUnit(move.stackNumber, dest);
			cb->battleMakeTacticAction(battleID, move);
			++sent;
		}
		if(sent || dropped)
			logAi->info("FairAI battle: tactics phase - %d moves (shooters to the corners, their shell beside them)%s", sent,
				dropped ? " - " + std::to_string(dropped) + " left out, the hex was no longer reachable" : std::string());
	}
	cb->battleMakeTacticAction(battleID, BattleAction::makeEndOFTacticPhase(battle ? battle->battleGetTacticsSide() : BattleSide::ATTACKER));
}


bool FairBattleAI::needsFallback(const CStack * stack) const
{
	return stack->creatureId() == CreatureID::CATAPULT
		|| stack->hasBonusOfType(BonusType::HEALER)
		|| stack->hasBonusOfType(BonusType::ATTACKS_NEAREST_CREATURE) // berserk: forced action
		|| (stack->canCast() && !ownCasters)
		|| !stack->getPosition().isValid();
}

std::optional<BattleAction> FairBattleAI::creatureSpell(const BattleID & battleID, const CStack * stack, const BattleAction & chosen)
{
	if(chosen.actionType == EActionType::WAIT)
		return std::nullopt; // its turn comes again in this round
	const bool attacking = chosen.actionType == EActionType::WALK_AND_ATTACK || chosen.actionType == EActionType::SHOOT;
	auto battle = cb->getBattle(battleID);

	// Spells that harm the enemy, heal, raise or summon: BattleAI counts the health they are worth.
	// Instead of a blow only if that AI itself would rather cast.
	BattleEvaluator evaluator(env, cb, stack, playerID, battleID, side, strengthRatio(battle, side), 10);
	if(auto cast = evaluator.findBestCreatureSpell(stack))
	{
		if(!attacking || evaluator.selectStackAction(stack).actionType == EActionType::MONSTER_SPELL)
			return BattleAction::makeCreatureSpellcast(stack, cast->dest, cast->spell->id);
		return std::nullopt;
	}
	if(attacking)
		return std::nullopt;

	// nor instead of a step towards guards that shoot: every round on the way is another volley
	if(chosen.actionType == EActionType::WALK && battle->sideToPlayer(battle->otherSide(side)) == PlayerColor::NEUTRAL && !battle->battleGetUnitsIf([this](const battle::Unit * u)
		{ return u->alive() && !u->isGhost() && u->unitSide() != side && !u->hasBonusOfType(BonusType::SIEGE_WEAPON) && u->isShooter() && u->acquireState()->shots.available() > 0; }).empty())
		return std::nullopt;

	// Blessings and curses, which BattleAI does not count: a blessing on the most valuable unit of
	// ours that can take it, a curse on the most valuable of theirs
	auto worth = [](const battle::Unit * unit)
	{
		const auto * type = unit->creatureId().toCreature();
		return type && !unit->hasBonusOfType(BonusType::SIEGE_WEAPON) ? static_cast<double>(unit->getCount()) * type->getAIValue() : 0.0;
	};
	double bestWorth = 0;
	std::optional<BattleAction> best;
	if(stack->hasBonusOfType(BonusType::RANDOM_SPELLCASTER))
	{
		// (master genies: the game draws the blessing once the target is named)
		for(const auto * unit : battle->battleGetUnitsIf([this](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid() && u->unitSide() == side; }))
		{
			// (a generator of our own, seeded by round and unit: the choice repeats when a battle is repeated -
			// the process-wide generator made runs with the same seed differ; evaluation of 23.12.2026, finding 12)
			CRandomGenerator drawRng(static_cast<int>(battle->battleGetRound() * 7919 + stack->unitId() * 31 + unit->unitId()));
			const SpellID drawn = battle->getRandomBeneficialSpell(drawRng, stack, unit);
			if(drawn == SpellID::NONE || worth(unit) <= bestWorth)
				continue;
			bestWorth = worth(unit);
			best = BattleAction::makeCreatureSpellcast(stack, battle::Target{battle::Destination(unit)}, drawn);
		}
		return best;
	}
	for(const auto & bonus : *stack->getBonusesOfType(BonusType::SPELLCASTER))
	{
		const SpellID id = bonus->subtype.as<SpellID>();
		if(!id.hasValue())
			continue;
		const CSpell * spell = id.toSpell();
		// (only the spells of the mage guilds: what a creature's own ability does is not ours to guess -
		// the automaton's "ignition" is a blessing by its flag, and blows the stack up after its next blow)
		if(!spell || spell->isCreatureAbility() || spell->isSpecial() || !spell->canBeCast(battle.get(), spells::Mode::CREATURE_ACTIVE, stack))
			continue;
		spells::BattleCast temp(battle.get(), stack, spells::Mode::CREATURE_ACTIVE, spell);
		for(const auto & target : SpellTargetEvaluator::getViableTargets(spell->battleMechanics(&temp).get()))
		{
			if(target.empty())
				continue;
			const battle::Unit * unit = target[0].unitValue ? target[0].unitValue : battle->battleGetUnitByPos(target[0].hexValue, true);
			if(!unit || (unit->unitSide() == side) != spell->isPositive())
				continue;
			// (not twice on the same unit)
			if(unit->hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(id))))
				continue;
			// a blessing where it does something: Bloodlust raises the attack hand to hand
			// only, Precision the attack of shots only
			if((id == SpellID::BLOODLUST && unit->canShoot()) || (id == SpellID::PRECISION && !unit->canShoot()))
				continue;
			if(worth(unit) <= bestWorth)
				continue;
			bestWorth = worth(unit);
			best = BattleAction::makeCreatureSpellcast(stack, target, id);
		}
	}
	return best;
}

bool FairBattleAI::spellSearchEnabled() const
{
	if(const char * flag = std::getenv("FAI_SPELL_SEARCH"))
		return std::string(flag) != "0";
	return spellSearch;
}

double FairBattleAI::outcomeScore(const std::shared_ptr<HypotheticBattle> & battle, double manaLeft) const
{
	// How the fight ends from here if nobody casts anything more: what is left of our army when we
	// win, minus what is left of theirs when we lose. Our plan is ours to choose (advance or hold),
	// the enemy's is not (the worse case counts).
	std::vector<const battle::Unit *> units;
	for(const auto * u : battle->battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid(); }))
		units.push_back(u);
	DamageTable table;
	table.switches = simSwitches;
	table.build(*battle, units, simAbilities);
	SimState base;
	base.init(*battle, units, table, simAbilities);
	careForSkeletons(base, *battle);
	const int ownSide = side == BattleSide::ATTACKER ? 0 : 1;
	const int enemySide = 1 - ownSide;
	double best = -std::numeric_limits<double>::max();
	// (spellCharge) guards are played by the game's battle AI: they come at us - waiting for us is not
	// their way, and judged by it a Slow on walkers that must cross the field looked worthless
	std::vector<Stance> enemyStances = {Stance::CHARGE, Stance::STALK};
	const bool neutral = battle->sideToPlayer(side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER) == PlayerColor::NEUTRAL;
	if(spellCharge && neutral)
		enemyStances = {Stance::CHARGE};
	for(Stance ownStance : {Stance::CHARGE, Stance::HOLD})
	{
		double worst = std::numeric_limits<double>::max();
		for(Stance enemyStance : enemyStances)
		{
			SimState sim = base;
			sim.stance[ownSide] = ownStance;
			sim.stance[enemySide] = enemyStance;
			sim.playout(base.round + 40);
			worst = std::min(worst, sim.evaluate(side));
		}
		best = std::max(best, worst);
	}
	return best;
}

void FairBattleAI::careForSkeletons(SimState & state, const CBattleInfoCallback & /*battle*/) const
{
	// (skeletonCare) owner's rule 8 of 4.12.2026: the skeleton farm is the strength of Necropolis - a
	// necromancer does not throw its skeletons away; among living troops they are the fodder that goes first
	if(!skeletonCare)
		return;
	const bool necromancer = ourNecromancer;
	double living = 0;
	double undead = 0;
	for(const auto & u : state.units)
		if(u.side == side && u.alive())
			(u.living ? living : undead) += u.value * u.count;
	const double scale = necromancer ? 1.5 : living > undead ? 0.5 : 1.0;
	if(scale == 1.0)
		return;
	for(auto & u : state.units)
	{
		if(u.side != side || !u.creature.hasValue())
			continue;
		const std::string & key = u.creature.toCreature()->getJsonKey();
		if(key == "core:skeleton" || key == "core:skeletonWarrior")
			u.worthScale = scale;
	}
}

bool FairBattleAI::trySpellByOutcome(const BattleID & battleID, const CStack * stack)
{
	// One spell per round, and spell points are not free: a spell is cast when it changes how the
	// fight ENDS - fewer of our troops lost, or a fight won that would be lost - by more than the
	// spell points are worth. A bolt into guards we beat without a scratch changes nothing and is
	// not cast; the same bolt is cast at once when it saves a stack.
	auto battle = cb->getBattle(battleID);
	const CGHeroInstance * hero = battle->battleGetMyHero();
	if(!hero || battle->battleCanCastSpell(hero, spells::Mode::HERO) != ESpellCastProblem::OK)
		return false;

	double ourValue = 0;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(unit->alive() && !unit->isTurret() && unit->unitSide() == side)
			ourValue += static_cast<double>(unit->getCount()) * unit->creatureId().toCreature()->getAIValue();
	}
	const double baseline = outcomeScore(std::make_shared<HypotheticBattle>(env.get(), battle), hero->mana);
	// What a spell point is worth: a full store about manaShare of the army it fights for. Nothing
	// when the fight is lost anyway - then every point that hurts the enemy is well spent.
	const double manaPrice = baseline > 0 ? manaShare * manaUrgency(hero->id.getNum()) * ourValue / std::max<double>(30.0, hero->manaLimit()) : 0.0;
	const double threshold = baseline > 0 ? 0.003 * ourValue : 0.0;

	struct Cast
	{
		const CSpell * spell;
		spells::Target target;
	};
	int tried = 0;
	std::optional<Cast> best;
	double bestGain = threshold;
	std::string bestWhat;
	// (duelSearch 8) against the army of a hero in the field the forecast above only picks the casts worth a closer
	// look: how two equal armies end forty rounds from now turns on a hair. What a cast is worth is what the search
	// over all units' rules makes of the battlefield after it, against the battlefield as it is.
	const PlayerColor foeOwner = battle->sideToPlayer(side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER);
	const bool bySearch = (duelSearch & 1) && (duelSearch & 8) && foeOwner.isValidPlayer() && (!walled(*battle) || (duelSearch & 16));
	struct Weighed
	{
		Cast cast;
		double gain;
		double price;
	};
	std::vector<Weighed> weighed;
	// (raiseDead) owner's rule 7 of 4.12.2026: bringing the dead back is what spell points are for when
	// creeping - Thant, who starts with Mysticism, in every fight. Their points count at a quarter of the
	// price (an eighth with Mysticism, which brings them back by the next day).
	// (the units as the hypothetical battles have them: battleGetAllStacks would give the real stacks)
	// (no lambda inside the loop head of another: MSVC cannot take it)
	const BattleSide ownSide = side;
	const auto ownAlive = [ownSide](const battle::Unit * u) { return u->alive() && !u->isGhost() && !u->isTurret() && u->unitSide() == ownSide; };
	const auto ourHealthIn = [&ownAlive](const CBattleInfoCallback & state)
	{
		double health = 0;
		const auto units = state.battleGetUnitsIf(ownAlive);
		for(const auto * unit : units)
			health += static_cast<double>(unit->getAvailableHealth());
		return health;
	};
	const double ourHealth = ourHealthIn(*battle);
	double enemyValue = 0;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(unit->alive() && !unit->isTurret() && unit->unitSide() != side)
			enemyValue += static_cast<double>(unit->getCount()) * unit->creatureId().toCreature()->getAIValue();
	}
	// (raiseNeutral) owner's word of 7.12.2026 19:10: against neutral troops no losses is the aim - bringing the
	// dead back costs nothing here, and any other spell twice the usual while the hero could still raise someone
	const bool neutralFoe = raiseNeutral && battle->sideToPlayer(side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER) == PlayerColor::NEUTRAL;
	const bool couldRaise = neutralFoe && raiseChance(*battle).has_value();
	const double raisePrice = neutralFoe ? 0.0 : (hero->getSecSkillLevel(SecondarySkill::MYSTICISM) > 0 ? 0.125 : 0.25);
	const double otherPrice = couldRaise ? 2.0 : 1.0;
	const bool nearlyOver = enemyValue <= 0.3 * ourValue; // (what is not raised before the last blow stays dead)
	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell->isCombat() || spell->isCreatureAbility() || !spell->canBeCast(battle.get(), spells::Mode::HERO, hero))
			continue;
		const bool raising = raiseDead && (spell->id == SpellID::ANIMATE_DEAD || spell->id == SpellID::RESURRECTION);
		// (raiseDead) Resurrection below Earth Magic advanced: the raised vanish after the battle
		if(raiseDead && spell->id == SpellID::RESURRECTION && hero->getSpellSchoolLevel(spell.get()) < 2)
			continue;
		const double cost = battle->battleGetSpellCost(spell.get(), hero);
		spells::BattleCast probe(battle.get(), hero, spells::Mode::HERO, spell.get());
		const auto mechanics = spell->battleMechanics(&probe);
		// what the spell can bring back at most (health), to cast it when it is not half wasted
		const double potential = raising ? static_cast<double>(mechanics->getEffectValue()) : 0.0;
		for(const auto & target : SpellTargetEvaluator::getViableTargets(mechanics.get()))
		{
			if(++tried > 250)
				break;
			auto state = std::make_shared<HypotheticBattle>(env.get(), battle);
			spells::BattleCast apply(state.get(), hero, spells::Mode::HERO, spell.get());
			apply.castEval(state->getServerCallback(), target);
			if(raising && raiseDead >= 2)
			{
				// (raiseDead 2) not while it would bring back less than 60 % of what it can - unless the fight is nearly over
				const double restored = ourHealthIn(*state) - ourHealth;
				if(restored <= 0 || (restored < 0.6 * potential && !nearlyOver))
					continue;
			}
			const double gain = outcomeScore(state, hero->mana - cost) - baseline - (raising ? raisePrice : otherPrice) * manaPrice * cost;
			if(bySearch)
				weighed.push_back({Cast{spell.get(), target}, gain, (raising ? raisePrice : otherPrice) * manaPrice * cost});
			if(gain > bestGain)
			{
				bestGain = gain;
				best = Cast{spell.get(), target};
				bestWhat = spell->getNameTranslated();
				if(!target.empty() && target.front().unitValue)
					bestWhat += " on " + target.front().unitValue->getDescription();
			}
		}
	}
	if(bySearch && !weighed.empty())
	{
		std::stable_sort(weighed.begin(), weighed.end(), [](const Weighed & a, const Weighed & b) { return a.gain > b.gain; });
		const auto nameOf = [](const Cast & cast)
		{
			std::string what = cast.spell->getNameTranslated();
			if(!cast.target.empty() && cast.target.front().unitValue)
				what += " on " + cast.target.front().unitValue->getDescription();
			return what;
		};
		// the best three, and the best cast of every other spell, up to duelSpells
		std::vector<const Weighed *> closer;
		std::set<SpellID> seen;
		for(const auto & w : weighed)
		{
			if(static_cast<int>(closer.size()) >= std::max(1, duelSpells))
				break;
			if(closer.size() >= 3 && seen.count(w.cast.spell->id))
				continue;
			closer.push_back(&w);
			seen.insert(w.cast.spell->id);
		}
		const double asItIs = bestUnitAction(std::make_shared<HypotheticBattle>(env.get(), battle), stack).score;
		const std::string byForecast = best ? bestWhat : std::string("none");
		best.reset();
		bestGain = 0.003 * ourValue;
		std::string shown;
		for(const Weighed * w : closer)
		{
			auto state = std::make_shared<HypotheticBattle>(env.get(), battle);
			spells::BattleCast apply(state.get(), hero, spells::Mode::HERO, w->cast.spell);
			apply.castEval(state->getServerCallback(), w->cast.target);
			const double gain = bestUnitAction(state, stack).score - asItIs - w->price;
			shown += boost::str(boost::format(" | %s %.0f (forecast %.0f)") % nameOf(w->cast) % gain % w->gain);
			if(gain > bestGain)
			{
				bestGain = gain;
				best = w->cast;
				bestWhat = nameOf(w->cast);
			}
		}
		logAi->debug("FairBattleAI: spell by search for %s: %s instead of %s%s", stack->getDescription(), best ? bestWhat : std::string("none"), byForecast, shown);
	}
	logAi->debug("FairBattleAI: spell by outcome for %s: %d casts tried, fight ends at %.0f without, best %s (gain %.0f beyond the price, a spell point costs %.1f, mana %d)",
		stack->getDescription(), tried, baseline, best ? bestWhat : std::string("none"), best ? bestGain : 0.0, manaPrice, hero->mana);
	if(!best)
		return false;

	BattleAction spellcast;
	spellcast.actionType = EActionType::HERO_SPELL;
	spellcast.spell = best->spell->id;
	spellcast.setTarget(best->target);
	spellcast.side = side;
	spellcast.stackNumber = -1;
	cb->battleMakeSpellAction(battleID, spellcast);
	return true;
}

bool FairBattleAI::trySpellSearch(const BattleID & battleID, const CStack * stack)
{
	auto battle = cb->getBattle(battleID);
	const CGHeroInstance * hero = battle->battleGetMyHero();
	if(!hero || battle->battleCanCastSpell(hero, spells::Mode::HERO) != ESpellCastProblem::OK)
		return false;

	struct Cast
	{
		const CSpell * spell;
		spells::Target target;
	};
	std::vector<Cast> casts;
	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell->isCombat() || spell->isCreatureAbility() || !spell->canBeCast(battle.get(), spells::Mode::HERO, hero))
			continue;
		spells::BattleCast probe(battle.get(), hero, spells::Mode::HERO, spell.get());
		for(const auto & target : SpellTargetEvaluator::getViableTargets(spell->battleMechanics(&probe).get()))
			casts.push_back({spell.get(), target});
	}
	if(casts.empty())
		return false;

	const int rounds = SPELL_ROUNDS;
	auto baseState = std::make_shared<HypotheticBattle>(env.get(), battle);
	const double baseline = bestUnitAction(baseState, stack, rounds).score;

	// what is at stake decides how much a spell must achieve; scarce mana is worth keeping
	double ourValue = 0;
	double enemyValue = 0;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(!unit->alive() || unit->isTurret())
			continue;
		const double value = static_cast<double>(unit->getCount()) * unit->creatureId().toCreature()->getAIValue();
		(unit->unitSide() == side ? ourValue : enemyValue) += value;
	}
	const double mana = hero->mana;
	const double scarcity = std::clamp(1.0 - mana / 60.0, 0.0, 1.0);
	const double manaPrice = MANA_PRICE * ourValue * scarcity; // per spell point
	const double threshold = 0.005 * (ourValue + enemyValue);

	int best = -1;
	double bestGain = threshold;
	std::string bestWhat;
	for(size_t i = 0; i < casts.size(); ++i)
	{
		const auto & cast = casts[i];
		auto state = std::make_shared<HypotheticBattle>(env.get(), battle);
		spells::BattleCast apply(state.get(), hero, spells::Mode::HERO, cast.spell);
		apply.castEval(state->getServerCallback(), cast.target);
		const double value = bestUnitAction(state, stack, rounds).score;
		const double cost = battle->battleGetSpellCost(cast.spell, hero);
		const double gain = value - baseline - manaPrice * cost;
		if(gain > bestGain)
		{
			bestGain = gain;
			best = static_cast<int>(i);
			bestWhat = cast.spell->getNameTranslated();
			if(!cast.target.empty() && cast.target.front().unitValue)
				bestWhat += " on " + cast.target.front().unitValue->getDescription();
		}
	}
	logAi->debug("FairBattleAI: spell search for %s: %d casts, best %s (gain %.0f, threshold %.0f, mana %.0f)", stack->getDescription(),
		static_cast<int>(casts.size()), best >= 0 ? bestWhat : std::string("none"), best >= 0 ? bestGain : 0.0, threshold, mana);
	if(best < 0)
		return false;

	BattleAction spellcast;
	spellcast.actionType = EActionType::HERO_SPELL;
	spellcast.spell = casts[best].spell->id;
	spellcast.setTarget(casts[best].target);
	spellcast.side = side;
	spellcast.stackNumber = -1;
	cb->battleMakeSpellAction(battleID, spellcast);
	return true;
}

const battle::Unit * FairBattleAI::lastEnemyStack(const CBattleInfoCallback & battle) const
{
	const battle::Unit * last = nullptr;
	for(const auto * unit : battle.battleGetUnitsIf([this](const battle::Unit * u) { return u->alive() && !u->isGhost() && !u->isTurret() && u->unitSide() != side; }))
	{
		if(unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
			continue; // (a war machine does not hold a battle open)
		if(last)
			return nullptr;
		last = unit;
	}
	return last;
}

std::optional<FairBattleAI::RaiseChance> FairBattleAI::raiseChance(const CBattleInfoCallback & battle) const
{
	const CGHeroInstance * hero = ourHero;
	if(!hero || !hero->hasSpellbook())
		return std::nullopt;
	std::optional<RaiseChance> best;
	for(SpellID id : {SpellID(SpellID::ANIMATE_DEAD), SpellID(SpellID::RESURRECTION)})
	{
		const CSpell * spell = id.toSpell();
		if(!spell || !hero->canCastThisSpell(spell) || hero->mana < battle.battleGetSpellCost(spell, hero))
			continue;
		// Resurrection below Earth Magic advanced: the raised vanish after the battle
		if(id == SpellID::RESURRECTION && hero->getSpellSchoolLevel(spell) < 2)
			continue;
		spells::BattleCast probe(&battle, hero, spells::Mode::HERO, spell);
		const double power = static_cast<double>(spell->battleMechanics(&probe)->getEffectValue());
		double lost = 0;
		for(const auto * unit : battle.battleGetUnitsIf([this](const battle::Unit * u) { return u->unitSide() == side && !u->isGhost() && !u->isTurret(); }))
		{
			const bool undead = unit->hasBonusOfType(BonusType::UNDEAD);
			const bool raisable = id == SpellID::ANIMATE_DEAD ? undead
				: !undead && !unit->hasBonusOfType(BonusType::NON_LIVING) && !unit->hasBonusOfType(BonusType::MECHANICAL)
					&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON);
			if(!raisable || unit->isClone() || unit->unitBaseAmount() <= 0)
				continue;
			// a dead stack whose place another took cannot be raised
			if(!unit->alive() && (!unit->getPosition().isValid() || battle.battleGetUnitByPos(unit->getPosition(), true)))
				continue;
			const double missing = static_cast<double>(unit->unitBaseAmount()) * unit->getMaxHealth() - static_cast<double>(unit->alive() ? unit->getAvailableHealth() : 0);
			// (a whole creature at least: the spell brings back no fraction)
			if(missing >= unit->getMaxHealth() && power >= unit->getMaxHealth())
				// For the decision to delay, a single cast can help one
				// stack. Spreading casualties does not increase that gain.
				lost = raiseHold >= 3 ? std::max(lost, missing) : lost + missing;
		}
		if(lost > 0 && (!best || lost > best->lostHealth))
			best = RaiseChance{spell, lost, power};
	}
	return best;
}

bool FairBattleAI::holdLastBlow(const CBattleInfoCallback & battle) const
{
	if(!raiseHold || !preferences.enableSpellsUsage || !ourHero)
		return false;
	const battle::Unit * last = lastEnemyStack(battle);
	if(!last)
		return false;
	const auto canCast = battle.battleCanCastSpell(ourHero, spells::Mode::HERO);
	if(canCast != ESpellCastProblem::OK && canCast != ESpellCastProblem::CASTS_PER_TURN_LIMIT)
		return false;
	const auto chance = raiseChance(battle);
	if(!chance)
		return false;
	// it could fall this round: what all of ours can do to it at most
	double reach = 0;
	double harm = 0;
	for(const auto * unit : battle.battleGetUnitsIf([this](const battle::Unit * u) { return u->alive() && !u->isGhost() && !u->isTurret() && u->unitSide() == side; }))
	{
		BattleAttackInfo ours(unit, last, 0, battle.battleCanShoot(unit));
		reach += static_cast<double>(battle.battleEstimateDamage(ours).damage.max);
		// what it does to us in a round at most (against the weakest of ours, in the worst case)
		BattleAttackInfo theirs(last, unit, 0, last->isShooter());
		harm = std::max(harm, static_cast<double>(battle.battleEstimateDamage(theirs).damage.max));
	}
	if(reach < static_cast<double>(last->getAvailableHealth()))
		return false;
	// not while it takes more from us in a round than one cast brings back
	const double risk = raiseHold == 4 ? 1.5 : raiseHold == 5 ? 0.75 : 1.0;
	if(risk * harm >= std::min(chance->power, chance->lostHealth))
		return false;
	return true;
}

bool FairBattleAI::castRaiseFirst(const BattleID & battleID)
{
	auto battle = cb->getBattle(battleID);
	const CGHeroInstance * hero = battle->battleGetMyHero();
	if(!hero || battle->battleCanCastSpell(hero, spells::Mode::HERO) != ESpellCastProblem::OK)
		return false;
	const auto chance = raiseChance(*battle);
	if(!chance || !chance->spell->canBeCast(battle.get(), spells::Mode::HERO, hero))
		return false;
	// where it brings back most
	const BattleSide ownSide = side;
	const auto ownAlive = [ownSide](const battle::Unit * u) { return u->alive() && !u->isGhost() && !u->isTurret() && u->unitSide() == ownSide; };
	// Healing an injured survivor alone saves no creature after victory.
	// Let the engine evaluate the cast, then value the restored bodies.
	auto material = [](const battle::Unit * unit)
	{
		const auto * type = unit->creatureId().toCreature();
		return type ? static_cast<double>(unit->getCount()) * type->getAIValue() : 0.0;
	};
	double before = 0;
	double beforeValue = 0;
	const auto unitsBefore = battle->battleGetUnitsIf(ownAlive);
	for(const auto * unit : unitsBefore)
	{
		before += static_cast<double>(unit->getAvailableHealth());
		if(raiseHold >= 2)
			beforeValue += material(unit);
	}
	spells::BattleCast probe(battle.get(), hero, spells::Mode::HERO, chance->spell);
	const auto mechanics = chance->spell->battleMechanics(&probe);
	std::optional<spells::Target> best;
	double bestGain = 0;
	double bestValue = 0;
	for(const auto & target : SpellTargetEvaluator::getViableTargets(mechanics.get()))
	{
		auto state = std::make_shared<HypotheticBattle>(env.get(), battle);
		spells::BattleCast apply(state.get(), hero, spells::Mode::HERO, chance->spell);
		apply.castEval(state->getServerCallback(), target);
		double after = 0;
		double afterValue = 0;
		const auto unitsAfter = state->battleGetUnitsIf(ownAlive);
		for(const auto * unit : unitsAfter)
		{
			after += static_cast<double>(unit->getAvailableHealth());
			if(raiseHold >= 2)
				afterValue += material(unit);
		}
		const double value = afterValue - beforeValue;
		if(raiseHold >= 2 && value <= 0)
			continue;
		if(value > bestValue || (value == bestValue && after - before > bestGain))
		{
			bestValue = value;
			bestGain = after - before;
			best = target;
		}
	}
	if(!best)
		return false;
	if(raiseHold >= 2)
		logAi->debug("FairBattleAI: recovered material %.0f for %.0f health before last blow", bestValue, bestGain);
	logAi->info("FairBattleAI: before the last blow %s brings back %.0f health (mana %d)", chance->spell->getNameTranslated(), bestGain, hero->mana);
	BattleAction spellcast;
	spellcast.actionType = EActionType::HERO_SPELL;
	spellcast.spell = chance->spell->id;
	spellcast.setTarget(*best);
	spellcast.side = side;
	spellcast.stackNumber = -1;
	cb->battleMakeSpellAction(battleID, spellcast);
	return true;
}

bool FairBattleAI::tryHeroSpell(const BattleID & battleID, const CStack * stack)
{
	if(!preferences.enableSpellsUsage)
		return false;
	// (raiseHold) owner's rule 4 of 5.12.2026: before the last blow the dead are raised
	if(raiseHold && holdLastBlow(*cb->getBattle(battleID)) && castRaiseFirst(battleID))
		return true;
	if(spellMode >= 2)
		return trySpellByOutcome(battleID, stack);
	if(spellSearchEnabled())
		return trySpellSearch(battleID, stack);

	auto battle = cb->getBattle(battleID);
	// always the deep setting: VCMI's BattleAI plays its spells weaker below the highest difficulty,
	// FairAI's strength must not depend on the difficulty the human picked
	const int simulationTurns = 10;
	BattleEvaluator evaluator(env, cb, stack, playerID, battleID, side, strengthRatio(battle, side), simulationTurns);
	return evaluator.canCastSpell() && evaluator.attemptCastingSpell(stack);
}

std::optional<BattleAction> FairBattleAI::siegeWallShot(const BattleID & battleID, const CStack * stack) const
{
	// (siegeShots) A siege we lead: our creatures that shoot walls - cyclops one shot a turn, cyclops kings two -
	// shoot at the gate until it is down, and at troops again from then on. Behind the gate there is no moat
	// (the bridge covers it), and the catapult, which the game aims itself unless the hero has Ballistics,
	// never hits the gate while a wall stands. Measured on the siege benchmark (STATUS.md): the gate beats a
	// wall as the target, and going on at towers and keep afterwards adds nothing.
	if(siegeShots <= 0 || stack->unitSide() != BattleSide::ATTACKER || !stack->hasBonusOfType(BonusType::CATAPULT)
		|| stack->creatureId() == CreatureID::CATAPULT)
		return std::nullopt;
	auto battle = cb->getBattle(battleID);
	// Only where the creature could shoot at all: not blocked, shots left. The engine does not ask for it
	// (its own note: "TODO: check shots"); we do not use that gap.
	if(!battle->battleCanShoot(stack))
		return std::nullopt;

	// our troops that need a way in: those that neither fly nor shoot
	double walkers = 0;
	double all = 0;
	double rows = 0;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(!unit->alive() || unit->unitSide() != stack->unitSide() || unit->isTurret() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
			continue;
		const double value = static_cast<double>(unit->getCount()) * unit->creatureId().toCreature()->getAIValue();
		all += value;
		if(!unit->hasBonusOfType(BonusType::FLYING) && !unit->isShooter())
		{
			walkers += value;
			rows += value * unit->getPosition().getY();
		}
	}
	if(all <= 0 || walkers <= 0 || walkers < siegeWalkers * all)
		return std::nullopt;

	static const std::array<EWallPart, 4> walls{EWallPart::BELOW_GATE, EWallPart::OVER_GATE, EWallPart::BOTTOM_WALL, EWallPart::UPPER_WALL};
	std::optional<EWallPart> target;
	if(battle->isWallPartAttackable(EWallPart::GATE))
		target = EWallPart::GATE;
	else if(battle->battleGetGateState() != EGateState::DESTROYED)
	{
		// a gate that cannot be shot at and is not down: a wall then, unless one is down already - the one
		// nearest to falling, among equals the one nearest to the rows our walkers stand in
		const double row = rows / walkers;
		double best = std::numeric_limits<double>::max();
		for(EWallPart part : walls)
		{
			if(battle->battleGetWallState(part) == EWallState::DESTROYED)
				return std::nullopt;
			if(!battle->isWallPartAttackable(part))
				continue;
			const double cost = 100.0 * static_cast<int>(battle->battleGetWallState(part)) + std::abs(battle->wallPartToBattleHex(part).getY() - row);
			if(cost < best)
			{
				best = cost;
				target = part;
			}
		}
	}
	if(!target)
		return std::nullopt;

	BattleAction shot;
	shot.aimToHex(battle->wallPartToBattleHex(*target));
	shot.actionType = EActionType::CATAPULT;
	shot.side = side;
	shot.stackNumber = stack->unitId();
	logAi->debug("FairBattleAI: %s shoots at wall part %d (hex %d), walkers %.0f of %.0f", stack->getDescription(), static_cast<int>(*target),
		battle->wallPartToBattleHex(*target).toInt(), walkers, all);
	return shot;
}

bool FairBattleAI::overrunsTown(const BattleID & battleID)
{
	const auto battle = cb->getBattle(battleID);
	if(siegeOverrun <= 0 || side != BattleSide::ATTACKER || !walled(*battle))
		return false;
	double own = 0;
	double foe = 0;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(unit->alive() && !unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
			(unit->unitSide() == side ? own : foe) += static_cast<double>(unit->getCount()) * unit->unitType()->getAIValue();
	}
	// Decided once: our own search finishes a siege it has begun better than a storm late in the battle does.
	if(!overrunJudged)
	{
		overrunJudged = true;
		overrunning = foe <= siegeOverrun * own;
		logAi->debug("FairAI %s: siege: %s - defenders %.0f, our army %.0f", playerID.toString(), overrunning ? "storm" : "no storm", foe, own);
	}
	else if(overrunning && foe > 1.75 * siegeOverrun * own)
	{
		overrunning = false;
		logAi->debug("FairAI %s: siege, round %d: the storm is broken off - defenders %.0f, our army %.0f", playerID.toString(), battle->battleGetRound(), foe, own);
	}
	return overrunning;
}

double FairBattleAI::siegeOutlook(const BattleID & battleID) const
{
	const auto battle = cb->getBattle(battleID);
	if(!battle || side != BattleSide::ATTACKER || !walled(*battle))
		return 99;
	double own = 0;
	double health = 0;
	double foes = 0;
	int walkers = 0;
	const CGHeroInstance * enemyHero = nullptr;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(!unit->alive() || unit->isTurret() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
			continue;
		const double value = static_cast<double>(unit->getAvailableHealth()) / std::max<double>(1.0, unit->getMaxHealth()) * unit->creatureId().toCreature()->getAIValue();
		if(unit->unitSide() != side)
		{
			foes += value;
			enemyHero = battle->battleGetOwnerHero(unit);
			continue;
		}
		own += value;
		health += static_cast<double>(unit->getAvailableHealth());
		walkers += !unit->hasBonusOfType(BonusType::FLYING) && !unit->isShooter() ? 1 : 0;
	}
	if(foes <= 0 || own <= 0 || health <= 0)
		return 99;
	// attack and defence of both heroes, as everybody at the table sees them, and the offence and armourer of our own
	if(const auto * hero = battle->battleGetMyHero())
	{
		const double melee = hero->valOfBonuses(BonusType::PERCENTAGE_DAMAGE_BOOST, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee)) / 100.0;
		const double armour = std::clamp(hero->valOfBonuses(BonusType::GENERAL_DAMAGE_REDUCTION) / 100.0, 0.0, 0.7);
		own *= hero->getFightingStrength() * std::sqrt((1.0 + std::max(0.0, melee)) / (1.0 - armour));
	}
	if(enemyHero)
		own /= enemyHero->getFightingStrength();
	// the towers shoot for some three rounds more once there is a way in, for some six before; the moat takes its toll of
	// two of the stacks that walk; behind the walls the defenders count a quarter more
	const double fire = (simSwitches.towerKeep + simSwitches.towerSide[0] + simSwitches.towerSide[1]) * (wayIn(*battle) ? 3 : 6) + simSwitches.moatDamage * std::min(2, walkers);
	const double toll = std::min(1.5, fire / health) * own;
	const double held = 1.25 * foes;
	return own / std::sqrt(toll * toll + held * held);
}

bool FairBattleAI::wayIn(const CBattleInfoEssentials & battle) const
{
	if(battle.battleGetGateState() == EGateState::DESTROYED)
		return true;
	for(EWallPart part : {EWallPart::BOTTOM_WALL, EWallPart::BELOW_GATE, EWallPart::OVER_GATE, EWallPart::UPPER_WALL})
		if(battle.battleGetWallState(part) == EWallState::DESTROYED)
			return true;
	return false;
}

std::optional<BattleAction> FairBattleAI::siegeWalkerAction(const BattleID & battleID, const CStack * stack) const
{
	auto battle = cb->getBattle(battleID);
	if(stack->unitSide() != BattleSide::ATTACKER || stack->isShooter() || stack->hasBonusOfType(BonusType::FLYING))
		return std::nullopt;
	// a way in: broken gate or a breach in the wall (a gate a defender opened closes again)
	if(battle->battleGetGateState() == EGateState::DESTROYED)
		return std::nullopt;
	for(EWallPart part : {EWallPart::BOTTOM_WALL, EWallPart::BELOW_GATE, EWallPart::OVER_GATE, EWallPart::UPPER_WALL})
		if(battle->battleGetWallState(part) == EWallState::DESTROYED)
			return std::nullopt;

	BattleHexArray moat;
	for(const auto & obstacle : battle->battleGetAllObstacles())
		if(obstacle->obstacleType == CObstacleInstance::MOAT)
			for(const auto & hex : obstacle->getAffectedTiles())
				moat.insert(hex);

	// a defender came out: hit the most valuable one we reach without standing in the moat
	ReachabilityInfo reach = battle->getReachability(stack);
	const uint32_t range = stack->getMovementRange();
	std::optional<BattleAction> best;
	int64_t bestValue = 0;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(!unit->alive() || unit->unitSide() == stack->unitSide() || unit->isTurret())
			continue;
		for(const auto & hex : unit->getSurroundingHexes())
		{
			if(!hex.isValid() || moat.contains(hex) || !reach.isReachable(hex) || reach.distances[hex.toInt()] > range)
				continue;
			const int64_t value = static_cast<int64_t>(unit->getCount()) * unit->creatureId().toCreature()->getAIValue();
			if(!best || value > bestValue)
			{
				best = BattleAction::makeMeleeAttack(stack, unit->getPosition(), hex);
				bestValue = value;
			}
			break;
		}
	}
	if(best)
		return best;
	return BattleAction::makeDefend(stack);
}

void FairBattleAI::spellCheck(const BattleID & battleID)
{
	// Forecasts on the adventure map have no battle to ask what a spell does to a unit, so FairAI
	// carries its own copy of the game's rules (SpellSim). Here, in a battle, both can be asked:
	// every combat spell of the game against every unit on the field, and - if we have a hero - the
	// damage of each of its spells on each unit. Differences are logged.
	const auto battle = cb->getBattle(battleID);
	std::vector<const battle::Unit *> units;
	for(const auto * unit : battle->battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid(); }))
		units.push_back(unit);
	if(units.empty())
		return;
	const battle::Unit * anyCaster = nullptr;
	for(const auto * unit : units)
	{
		if(unit->unitSide() == side)
			anyCaster = unit;
	}
	if(!anyCaster)
		return;

	int pairs = 0;
	int differ = 0;
	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell || !spell->isCombat())
			continue;
		try
		{
			spells::BattleCast event(battle.get(), anyCaster, spells::Mode::HERO, spell.get());
			const auto mechanics = spell->battleMechanics(&event);
			for(const auto * unit : units)
			{
				const IBonusBearer & bearer = *unit->getBonusBearer();
				const bool mine = spellWorksOn(*spell, bearer, unit->creatureId());
				const bool game = mechanics->isReceptive(unit);
				double mineShare = 1.0;
				double gameShare = 1.0;
				if(spell->isDamage() && game)
				{
					mineShare = spellDamageShare(*spell, bearer, unit->creatureId());
					gameShare = spell->adjustRawDamage(anyCaster, unit, 1000000) / 1000000.0;
				}
				++pairs;
				if(mine != game || std::abs(mineShare - gameShare) > 0.001)
				{
					++differ;
					logAi->info("FairAI spellcheck|rule|%s|%s|%d|%d|%.3f|%.3f", spell->getJsonKey(), unit->creatureId().toCreature()->getJsonKey(), mine ? 1 : 0, game ? 1 : 0, mineShare, gameShare);
				}
			}
		}
		catch(const std::exception & e)
		{
			logAi->info("FairAI spellcheck|error|%s|%s", spell->getJsonKey(), e.what());
		}
	}

	// our hero's damage spells: the number a forecast would use against the game's
	int casts = 0;
	int castsDiffer = 0;
	if(const CGHeroInstance * hero = battle->battleGetMyHero())
	{
		std::vector<StackSpec> stacks;
		for(const auto * unit : units)
			stacks.push_back({unit, unit->unitType(), unit->getCount(), unit->unitSide()});
		HeroSpec spec;
		spec.hero = hero;
		int mana = 0;
		for(const SimSpell & entry : describeSpells(spec, side, stacks, mana))
		{
			const CSpell * spell = SpellID(entry.id).toSpell();
			spells::BattleCast event(battle.get(), hero, spells::Mode::HERO, spell);
			const auto mechanics = spell->battleMechanics(&event);
			const int cost = battle->battleGetSpellCost(spell, hero);
			for(size_t i = 0; i < units.size(); ++i)
			{
				const double game = mechanics->isReceptive(units[i]) ? static_cast<double>(mechanics->adjustEffectValue(units[i])) : 0.0;
				++casts;
				if(std::abs(entry.damage[i] - game) > std::max(1.0, 0.005 * game) || entry.cost != cost)
				{
					++castsDiffer;
					logAi->info("FairAI spellcheck|damage|%s|%s|%.0f|%.0f|%d|%d", spell->getJsonKey(), units[i]->creatureId().toCreature()->getJsonKey(), entry.damage[i], game, entry.cost, cost);
				}
			}
		}
	}
	logAi->info("FairAI spellcheck|sum|%d|%d|%d|%d", pairs, differ, casts, castsDiffer);
}

void FairBattleAI::activeStack(const BattleID & battleID, const CStack * stack)
{
	if(!spellCheckDone)
	{
		spellCheckDone = true;
		static const bool wanted = std::getenv("FAI_SPELLCHECK") != nullptr;
		if(wanted)
		{
			try
			{
				spellCheck(battleID);
			}
			catch(const std::exception & e)
			{
				logAi->info("FairAI spellcheck|error|-|%s", e.what());
			}
		}
	}
	try
	{
		watchDeadlock(battleID);
		const bool standsStill = deadlockLost(battleID);
		if(standsStill)
		{
			if(auto end = considerRetreat(battleID))
			{
				cb->battleMakeUnitAction(battleID, *end);
				return;
			}
		}
		// sieges: our simulator knows no walls, moat or towers - VCMI's BattleAI handles them until FairAI
		// models sieges itself, except that our walkers do not wade into the moat while there is no way in
		// test bench (CAI_SIEGE_FORECAST): what the forecasts say of a siege, to compare with how it ends
		// (arena/siege_bench.py) - the simulator and the adventure AI's forecast know nothing of walls and towers
		if(!forecastLogged && side == BattleSide::ATTACKER && walled(*cb->getBattle(battleID)))
		{
			static const bool wanted = std::getenv("CAI_SIEGE_FORECAST") != nullptr;
			if(wanted)
			{
				forecastLogged = true;
				try
				{
					logForecast(battleID);
				}
				catch(const std::exception & e)
				{
					logAi->info("FairAI forecast: failed in a siege (%s)", e.what());
				}
			}
		}
		const bool byRule = playRule > 0 && ruleBesieges && side == BattleSide::ATTACKER;
		if(!byRule && overrunsTown(battleID))
		{
			fallback->activeStack(battleID, stack);
			return;
		}
		// (siegeShots) ... and that our cyclops shoot at the gate
		if(siegeShots > 0 && !byRule && walled(*cb->getBattle(battleID)))
		{
			if(auto shot = siegeWallShot(battleID, stack))
			{
				cb->battleMakeUnitAction(battleID, *shot);
				return;
			}
		}
		if(!byRule && !needsFallback(stack) && !(siegeSearch & 8) && walled(*cb->getBattle(battleID)))
		{
			if(auto action = siegeWalkerAction(battleID, stack))
			{
				cb->battleMakeUnitAction(battleID, *action);
				return;
			}
		}
		if(siegeFire > 0)
			readSiegeFire(battleID);
		if(siegeFire > 0 && side == BattleSide::ATTACKER && battleTraceEnabled() && walled(*cb->getBattle(battleID)))
			logAi->info("FairAI outlook|R%d|%.2f", cb->getBattle(battleID)->battleGetRound(), siegeOutlook(battleID));
		// (siegeSearch, siegeDefence) the turns of a siege that our own search plays after all
		bool siegeByFallback = walled(*cb->getBattle(battleID));
		if(siegeByFallback && !needsFallback(stack))
		{
			if(side == BattleSide::DEFENDER)
			{
				if(siegeDefence == 1 || (siegeDefence >= 2 && cb->getBattle(battleID)->battleGetFortifications().upperTowerHealth <= 0))
					siegeByFallback = false;
			}
			else if(siegeSearch > 0)
			{
				const bool shooter = stack->isShooter() && cb->getBattle(battleID)->battleCanShoot(stack);
				const bool flyer = stack->hasBonusOfType(BonusType::FLYING);
				if(shooter ? (siegeSearch & 1) : flyer ? (siegeSearch & 2) : (siegeSearch & 4))
					siegeByFallback = false;
			}
		}
		if(needsFallback(stack) || siegeByFallback)
		{
			// A siege bypasses our normal wait filter. Ask the public battle queue
			// who would play after a wait, preserving side priority on speed ties.
			if(!needsFallback(stack) && !stack->waited())
			{
				auto preview = std::make_shared<HypotheticBattle>(env.get(), cb->getBattle(battleID));
				preview->makeWait(stack);
				std::vector<battle::Units> order;
				preview->battleGetTurnOrder(order, 1, 1, 0, stack->unitSide());
				if(!order.empty() && !order.front().empty() && order.front().front()->unitId() == stack->unitId())
				{
					logAi->debug("FairBattleAI: siege wait would return to %s immediately", stack->getDescription());
					fallback->playStack(battleID, stack, false);
					return;
				}
			}
			fallback->activeStack(battleID, stack);
			return;
		}

		if(!forecastLogged)
		{
			forecastLogged = true;
			logForecast(battleID);
		}

		if(!standsStill) // (asked above already)
		{
			if(auto retreat = considerRetreat(battleID))
			{
				cb->battleMakeUnitAction(battleID, *retreat);
				return;
			}
		}

		if(tryHeroSpell(battleID, stack))
			return; // the same unit gets activated again after the spell

		// The attacker has to bring a battle to an end: when nobody has been hurt for about two
		// rounds (both sides waiting for the other to come), standing still is no longer an option.
		int ownUnits = 0;
		for(const auto * unit : cb->getBattle(battleID)->battleGetAllStacks(false))
			ownUnits += unit->alive() && unit->unitSide() == side ? 1 : 0;
		const bool pressure = side == BattleSide::ATTACKER && quietDecisions > 4 * ownUnits + 1; // (wait + act) x 2 rounds
		++quietDecisions;
		int urgency = deadlockSince >= 0 ? 2 : pressure ? 1 : 0;
		BattleAction chosen = searchUnitAction(battleID, stack, urgency);
		if(stack->canCast())
		{
			if(auto cast = creatureSpell(battleID, stack, chosen))
			{
				logAi->debug("FairBattleAI: %s casts instead (spell %d)", stack->getDescription(), cast->spell.getNum());
				chosen = *cast;
			}
		}
		cb->battleMakeUnitAction(battleID, withinReach(battleID, stack, chosen));
	}
	catch(const std::exception & e)
	{
		logAi->error("FairBattleAI: search failed (%s), falling back to BattleAI", e.what());
		fallback->activeStack(battleID, stack);
	}
}

BattleAction FairBattleAI::withinReach(const BattleID & battleID, const CStack * stack, const BattleAction & order) const
{
	// An order the engine turns down costs the unit its turn (and once ended a whole game: the server
	// threw on a destination it had no way to, mirror test 24.11.2026). Plans come out of our own
	// simulator; whatever it does not know about the field must not reach the engine as an order.
	if(order.actionType != EActionType::WALK && order.actionType != EActionType::WALK_AND_ATTACK)
		return order;
	auto battle = cb->getBattle(battleID);
	if(!battle)
		return order;
	const auto target = order.getTarget(battle.get());
	if(target.empty())
		return order;
	const BattleHex wanted = target.at(0).hexValue;
	if(!wanted.isValid() || wanted == stack->getPosition())
		return order;
	const auto reach = battle->getReachability(stack);
	const auto hexes = battle->battleGetAvailableHexes(reach, stack, true);
	if(hexes.contains(wanted))
		return order;

	// as near to where it was sent as it gets
	BattleHex best;
	int bestDistance = BattleHex::getDistance(stack->getPosition(), wanted);
	for(const auto & hex : hexes)
	{
		const int distance = BattleHex::getDistance(hex, wanted);
		if(distance < bestDistance)
		{
			bestDistance = distance;
			best = hex;
		}
	}
	logAi->info("FairAI battle: %s has no way to hex %d, %s", stack->getDescription(), wanted.toInt(),
		best.isValid() ? "goes to hex " + std::to_string(best.toInt()) : std::string("stands"));
	return best.isValid() ? BattleAction::makeMove(stack, best) : BattleAction::makeDefend(stack);
}

std::optional<BattleAction> FairBattleAI::considerRetreat(const BattleID & battleID)
{
	auto battle = cb->getBattle(battleID);
	BattleStateInfoForRetreat bs;
	bs.canFlee = battle->battleCanFlee();
	bs.canSurrender = battle->battleCanSurrender(playerID);
	if(!bs.canFlee && !bs.canSurrender)
		return std::nullopt;
	bs.ourSide = battle->battleGetMySide();
	bs.ourHero = battle->battleGetMyHero();
	bs.enemyHero = nullptr;
	for(const auto * unit : battle->battleGetAllStacks(false))
	{
		if(!unit->alive())
			continue;
		if(unit->unitSide() == bs.ourSide)
			bs.ourStacks.push_back(unit);
		else
		{
			bs.enemyStacks.push_back(unit);
			bs.enemyHero = battle->battleGetOwnerHero(unit);
		}
	}
	bs.turnsSkippedByDefense = 0;
	// Is the battle lost? Both sides played on by the simulator, our side once holding and once
	// advancing. Lost means: we end with nothing either way and the enemy keeps a good part.
	BattleVerdict verdict;
	try
	{
		if(!walled(*battle))
		{
			std::vector<const battle::Unit *> units;
			for(const auto * u : battle->battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid(); }))
				units.push_back(u);
			DamageTable table;
			table.switches = simSwitches;
			table.build(*battle, units, simAbilities);
			SimState base;
			base.init(*battle, units, table, simAbilities);
			careForSkeletons(base, *battle);
			const BattleSide other = side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
			const int ownSide = side == BattleSide::ATTACKER ? 0 : 1;
			const double enemyNow = base.sideValue(other);
			verdict.ownValue = base.sideValue(side);
			verdict.lost = true;
			double enemyLeft = enemyNow;
			for(Stance stance : {Stance::HOLD, Stance::CHARGE})
			{
				SimState sim = base;
				sim.stance[ownSide] = stance;
				sim.playout(base.round + 30);
				if(sim.sideValue(side) > 0 || sim.sideValue(other) < 0.3 * enemyNow)
					verdict.lost = false;
				enemyLeft = std::min(enemyLeft, sim.sideValue(other));
			}
			verdict.enemyLoss = enemyNow - enemyLeft;
		}
	}
	catch(const std::exception & e)
	{
		logAi->debug("FairBattleAI: no verdict on the battle (%s)", e.what());
		verdict = BattleVerdict();
	}
	verdict.deadlock = deadlockLost(battleID);
	verdict.siegeLost = siegeFlee > 0 && siegeFire > 0 && siegeOutlook(battleID) < siegeFlee;
	setBattleVerdict(playerID, verdict);
	// the adventure AI decides: it knows what the hero, the army and our gold are worth
	auto decision = cb->makeSurrenderRetreatDecision(battleID, bs);
	if(!decision && verdict.deadlock && bs.canFlee)
	{
		// (an adventure AI other than ours knows nothing of battles that stand still)
		logAi->info("FairAI %s: battle stands still since round %d and our attacks change nothing - we leave it", playerID.toString(), deadlockSince);
		decision = BattleAction::makeRetreat(bs.ourSide);
	}
	return decision;
}

void FairBattleAI::logForecast(const BattleID & battleID)
{
	// How will this battle end? Both sides played by the simulator's default policy, our side once
	// holding and once advancing. Logged once per battle; the arena compares it with the real result
	// (guard_bench.py): a simulator that forecasts battles well can also plan them, and the adventure
	// AI needs exactly this number before it picks a fight.
	auto battle = cb->getBattle(battleID);
	std::vector<const battle::Unit *> units;
	for(const auto * u : battle->battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid(); }))
		units.push_back(u);
	DamageTable table;
	table.switches = simSwitches;
	table.build(*battle, units, simAbilities);
	SimState base;
	base.init(*battle, units, table, simAbilities);
	careForSkeletons(base, *battle);
	const BattleSide other = side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
	const int ownSide = side == BattleSide::ATTACKER ? 0 : 1;
	std::string text;
	for(Stance stance : {Stance::HOLD, Stance::CHARGE})
	{
		SimState sim = base;
		sim.stance[ownSide] = stance;
		sim.stance[1 - ownSide] = Stance::CHARGE;
		sim.playout(base.round + 30);
		text += boost::str(boost::format("|%.0f|%.0f|%d") % sim.sideValue(side) % sim.sideValue(other) % (sim.round - base.round));
	}
	// The same battle as the adventure AI would see it beforehand: armies and creature types only,
	// FairAI's own damage formula, default starting positions.
	try
	{
		std::vector<StackSpec> stacks;
		// our own stacks with everything our hero adds ...
		if(const CArmedInstance * army = battle->battleGetArmyObject(side))
		{
			for(const auto & [slot, stack] : army->Slots())
			{
				if(stack && stack->getCreature() && stack->getCount() > 0)
					stacks.push_back({stack.get(), stack->getCreature(), stack->getCount(), side});
			}
		}
		// ... the enemy as plain creatures: type and number, as seen on the field
		for(const auto * unit : units)
		{
			const CCreature * type = unit->creatureId().toCreature();
			if(unit->unitSide() != side && type && !unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
				stacks.push_back({type, type, unit->getCount(), unit->unitSide()});
		}
		const JsonNode & layout = LIBRARY->engineSettings()->getValue(EGameSettings::COMBAT_LAYOUTS)["default"];
		// (spellForecast) with our hero's damage spells: two more plans, and the spell points each uses
		HeroSpec spec;
		spec.hero = spellForecast ? battle->battleGetMyHero() : nullptr;
		ForecastOptions plain;
		plain.switches = simSwitches;
		const Forecast map = forecastBattle(stacks, side, layout, 30, Stance::CHARGE,
			spec.hero && spec.hero->hasSpellbook() ? &spec : nullptr, nullptr, plain);
		text += boost::str(boost::format("|%.0f|%.0f|%.0f|%.0f|%.0f|%.0f") % map.ownBefore % map.enemyBefore % map.ownAfter[0] % map.enemyAfter[0] % map.ownAfter[1] % map.enemyAfter[1]);
		if(map.plans > 2)
			text += boost::str(boost::format("|%.0f|%.0f|%d|%.0f|%.0f|%d") % map.ownAfter[2] % map.enemyAfter[2] % map.manaSpent[2] % map.ownAfter[3] % map.enemyAfter[3] % map.manaSpent[3]);
		if(battle->sideToPlayer(other) == PlayerColor::NEUTRAL && !walled(*battle))
		{
			// ... and played the way the combat AI plays guards: four plans for our side, the guards by
			// the model of VCMI's BattleAI. Logged on a line of its own, with the time it took.
			ForecastOptions options;
			options.switches = simSwitches;
			options.ownStances = 4;
			options.guardTurns = env->game()->getStartInfo()->difficulty < 4 ? 2 : 10;
			const auto started = std::chrono::steady_clock::now();
			const Forecast planned = forecastBattle(stacks, side, layout, 30, Stance::STALK, nullptr, nullptr, options);
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
			const int plan = planned.bestPlan();
			logAi->info("FairAI planforecast|%.0f|%.0f|%.0f|%.0f|%d|%.2f", planned.ownBefore, planned.enemyBefore, planned.ownAfter[plan], planned.enemyAfter[plan], plan, ms);
		}
	}
	catch(const std::exception & e)
	{
		logAi->debug("FairAI forecast: map-style forecast failed (%s)", e.what());
	}
	logAi->info("FairAI forecast|%.0f|%.0f%s", base.sideValue(side), base.sideValue(other), text);

	if(simCheckEnabled())
	{
		// unit lab: FairAI's damage formula against the game's estimate, for every pair on the field
		for(const auto * attacker : units)
		{
			for(const auto * defender : units)
			{
				if(attacker->unitSide() == defender->unitSide())
					continue;
				for(bool shooting : {false, true})
				{
					if(shooting && !attacker->isShooter())
						continue;
					BattleAttackInfo info(attacker, defender, 0, shooting);
					const auto engine = battle->battleEstimateDamage(info).damage;
					double game = (engine.min + engine.max) / 2.0 / std::max(1, attacker->getCount());
					if(shooting && battle->battleHasDistancePenalty(attacker, attacker->getPosition(), defender->getPosition()))
						game *= 2;
					const double own = DamageTable::formula(*attacker, attacker->creatureId().toCreature(), *defender, defender->creatureId().toCreature(), shooting);
					if(std::abs(own - game) > 0.03 * std::max(1.0, game) + 0.6 / std::max(1, attacker->getCount()))
						logAi->info("FairAI dmgcheck|%s|%s|%s|%.2f|%.2f", creatureKey(dynamic_cast<const CStack *>(attacker)), creatureKey(dynamic_cast<const CStack *>(defender)),
							shooting ? "ranged" : "melee", game, own);
				}
			}
		}
	}
}

BattleAction FairBattleAI::searchUnitAction(const BattleID & battleID, const CStack * stack, int urgency)
{
	const auto started = std::chrono::steady_clock::now();
	auto state = std::make_shared<HypotheticBattle>(env.get(), cb->getBattle(battleID));
	auto choice = bestUnitAction(state, stack, -1, urgency);
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
	logAi->debug("FairBattleAI: %s -> %s (score %.0f, %.1f ms)%s", stack->getDescription(), choice.description, choice.score, ms,
		urgency >= 2 ? " [must strike]" : urgency == 1 ? " [must act]" : "");
	return choice.action;
}

FairBattleAI::UnitChoice FairBattleAI::bestUnitAction(const std::shared_ptr<HypotheticBattle> & battle, const CStack * realStack, int roundsAhead, int urgency)
{
	const bool forbidPassive = urgency >= 1;
	// the unit as it is in this (possibly hypothetical) state: spells change its speed and position
	const battle::Unit * stack = battle->battleGetUnitByID(realStack->unitId());
	if(!stack || !stack->alive())
		return {BattleAction::makeDefend(realStack), -1e18, "gone"};

	std::vector<const battle::Unit *> units;
	for(const auto * u : battle->battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost() && u->getPosition().isValid(); }))
		units.push_back(u);

	DamageTable table;
	table.switches = simSwitches;
	table.build(*battle, units, simAbilities);
	SimState base;
	base.init(*battle, units, table, simAbilities);
	careForSkeletons(base, *battle);

	const int me = base.indexOf(stack->unitId());
	if(me < 0)
		return {BattleAction::makeDefend(stack), base.evaluate(side), "defend"};

	const bool behindWalls = walled(*battle);
	if(playRule > 0 && roundsAhead < 0 && battle->sideToPlayer(battle->otherSide(side)).isValidPlayer() && (!behindWalls || (ruleBesieges && side == BattleSide::ATTACKER)))
	{
		const std::array<Stance, 7> known = {Stance::HOLD, Stance::STALK, Stance::AMBUSH, Stance::LATE, Stance::GUARD, Stance::HUNT, Stance::CHARGE};
		SimState sim = base;
		sim.stance[static_cast<int>(side)] = playRule == 8 ? Stance::GUARD : known[std::clamp<int>(playRule, 1, known.size()) - 1];
		sim.playDefault(me);
		SimAction action = sim.lastAction;
		if(playRule == 8 && action.type == SimActionType::WAIT)
			action.type = SimActionType::DEFEND;
		const auto * target = action.target >= 0 ? battle->battleGetUnitByID(base.units[action.target].id) : nullptr;
		switch(action.type)
		{
			case SimActionType::SHOOT:
				return {BattleAction::makeShotAttack(stack, target), 0, "shoot (rule)"};
			case SimActionType::ATTACK:
				return {BattleAction::makeMeleeAttack(stack, target->getPosition(), action.hex), 0, "attack (rule)"};
			case SimActionType::MOVE:
				return {BattleAction::makeMove(stack, action.hex), 0, "advance (rule)"};
			case SimActionType::WAIT:
				return {BattleAction::makeWait(stack), 0, "wait (rule)"};
			default:
				return {BattleAction::makeDefend(stack), 0, "defend (rule)"};
		}
	}

	// (fieldSearch) an enemy that lets us come, and standing still costs us more than them
	const bool goForThem = fieldSearch > 0 && roundsAhead < 0 && battle->sideToPlayer(battle->otherSide(side)).isValidPlayer() && (!behindWalls || (side == BattleSide::DEFENDER && siegeDefence >= 2))
		&& foeStays() >= fieldDoubt / 100.0 && standingCosts(base);


	std::vector<Candidate> candidates;

	// legal attacks and shots, as enumerated by the engine-based targeting code
	auto hypothetic = battle;
	DamageCache damageCache;
	damageCache.buildDamageCache(hypothetic, side);
	PotentialTargets targets(stack, damageCache, hypothetic);
	for(const auto & ap : targets.possibleAttacks)
	{
		int target = base.indexOf(ap.attack.defender->unitId());
		if(target < 0)
			continue;
		AttackOutcome outcome;
		outcome.from = ap.from;
		outcome.shooting = ap.attack.shooting;
		outcome.target = target;
		outcome.attackerCount = ap.attackerState ? ap.attackerState->getCount() : stack->getCount();
		outcome.attackerFirstHP = ap.attackerState ? ap.attackerState->getFirstHPleft() : stack->getFirstHPleft();
		for(const auto & affected : ap.affectedUnits)
			outcome.affected.emplace_back(base.indexOf(affected->unitId()), affected->getCount(), affected->getFirstHPleft());

		// The engine's quick attack estimate uses the original attacker
		// for each strike. Use sequential damage for the projected target
		// when retaliation actually reduced the number of attacking wolves.
		if(base.units[me].sequentialMelee && base.units[me].meleeAttacks > 1 && !ap.attack.shooting
			&& outcome.attackerCount < base.units[me].count && outcome.affected.size() == 1
			&& std::get<0>(outcome.affected.front()) == target)
		{
			SimState projected = base;
			projected.apply(me, {SimActionType::ATTACK, target, ap.from});
			const auto & victim = projected.units[target];
			outcome.affected.front() = std::make_tuple(target, victim.count, victim.firstHP);
		}

		if(ap.attack.shooting)
			candidates.push_back({{SimActionType::SHOOT, target, BattleHex()}, BattleAction::makeShotAttack(stack, ap.attack.defender), "shoot " + ap.attack.defender->getDescription(), outcome});
		else
			candidates.push_back({{SimActionType::ATTACK, target, ap.from}, BattleAction::makeMeleeAttack(stack, ap.attack.defenderPos, ap.from), "attack " + ap.attack.defender->getDescription() + " from " + std::to_string(ap.from.toInt()), outcome});
		candidates.back().profile = &ap.attack;
		// (siegeFire) The engine's estimate knows nothing of the end of the walk: who steps into the moat (or on Quicksand
		// we see) stands there, is hurt and strikes nobody this turn. Such an "attack" is judged by our own rules, and is
		// no blow. (Five wolf riders walked into the moat to strike the griffin in the breach and drowned there.)
		if(siegeFire > 0 && !ap.attack.shooting && ap.from != stack->getPosition() && base.stoppedAt(me, ap.from))
		{
			candidates.back().outcome.reset();
			candidates.back().profile = nullptr;
			candidates.back().description += " [through the moat]";
		}
	}

	// (areaAim) An area shot - Magog's fireball, Lich's death cloud - hits every unit the blast covers,
	// ours too. Aimed at each hex from which the blast still reaches an enemy (beside it, where the rules
	// let a shot land on an empty hex), every unit in the blast takes its shot's damage; the look-ahead
	// weighs what the enemy loses against what we lose. (Owner, 27.11.2026: Magogs often hit their own
	// troops - a player aims so that the blast spares them.)
	if(areaAim && battle->battleCanShoot(stack) && stack->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK))
	{
		const auto bonus = stack->getBonus(Selector::type()(BonusType::SPELL_LIKE_ATTACK));
		const CSpell * spell = bonus && bonus->subtype.hasValue() ? bonus->subtype.as<SpellID>().toSpell() : nullptr;
		const bool emptyHexes = battle->battleCanTargetEmptyHex(stack);
		std::set<BattleHex> aims;
		for(const auto & e : base.units)
		{
			if(!e.alive() || e.side == base.units[me].side)
				continue;
			const auto * enemy = battle->battleGetUnitByID(e.id);
			if(!enemy)
				continue;
			for(const auto & hex : enemy->getHexes())
			{
				aims.insert(hex);
				if(emptyHexes)
					for(const auto & next : hex.getNeighbouringTiles())
						if(next.isValid())
							aims.insert(next);
			}
		}
		for(const auto & aim : aims)
		{
			if(!spell || !battle->battleCanShoot(stack, aim))
				continue;
			const auto * standing = battle->battleGetUnitByPos(aim, true);
			if(!emptyHexes && (!standing || standing->unitSide() == stack->unitSide()))
				continue;
			spells::BattleCast cast(battle.get(), stack, spells::Mode::SPELL_LIKE_ATTACK, spell);
			cast.setSpellLevel(bonus->val);
			auto mechanics = spell->battleMechanics(&cast);
			if(!mechanics)
				continue;
			spells::Target where;
			where.emplace_back(aim);
			const auto hit = mechanics->getAffectedStacks(where);
			AttackOutcome outcome;
			outcome.shooting = true;
			outcome.attackerCount = stack->getCount();
			outcome.attackerFirstHP = stack->getFirstHPleft();
			int64_t bestDamage = -1;
			bool enemyHit = false;
			for(const battle::Unit * u : hit)
			{
				const int index = base.indexOf(u->unitId());
				if(index < 0 || !u->alive())
					continue;
				BattleAttackInfo info(stack, u, 0, true);
				const auto estimate = battle->battleEstimateDamage(info);
				auto state = u->acquireState();
				int64_t damage = std::min<int64_t>((estimate.damage.min + estimate.damage.max) / 2, state->getAvailableHealth());
				const int64_t dealt = damage;
				state->damage(damage);
				outcome.affected.emplace_back(index, state->getCount(), state->getFirstHPleft());
				if(u->unitSide() != stack->unitSide())
				{
					enemyHit = true;
					if(dealt > bestDamage)
					{
						bestDamage = dealt;
						outcome.target = index;
					}
				}
			}
			if(!enemyHit || outcome.target < 0)
				continue;
			BattleAction shot;
			shot.side = stack->unitSide();
			shot.actionType = EActionType::SHOOT;
			shot.stackNumber = stack->unitId();
			shot.aimToHex(aim);
			candidates.push_back({{SimActionType::SHOOT, outcome.target, BattleHex()}, shot, "aimed shot at hex " + std::to_string(aim.toInt()) + " (" + std::to_string(outcome.affected.size()) + " units in the blast)", outcome});
		}
	}

	BattleHex supportHex;
	// a few movement targets
	auto reachability = battle->getReachability(stack);
	auto moveHexes = battle->battleGetAvailableHexes(reachability, stack, true);
	if(!moveHexes.empty() && base.units[me].canMove)
	{
		auto closestEnemyDistance = [&](const BattleHex & hex, bool onlyShooters, bool onlyMelee) {
			int best = 1000;
			for(const auto & e : base.units)
			{
				if(!e.alive() || e.side == base.units[me].side)
					continue;
				if(onlyShooters && !e.shooter)
					continue;
				if(onlyMelee && e.shooter)
					continue;
				best = std::min<int>(best, BattleHex::getDistance(hex, e.pos));
			}
			return best;
		};

		auto addMove = [&](const BattleHex & hex, const std::string & what) {
			if(!hex.isValid() || hex == stack->getPosition())
				return;
			for(const auto & c : candidates)
				if(c.sim.type == SimActionType::MOVE && c.sim.hex == hex)
					return;
			candidates.push_back({{SimActionType::MOVE, -1, hex}, BattleAction::makeMove(stack, hex), what + " " + std::to_string(hex.toInt())});
		};

		auto pick = [&](auto scoreOf) {
			BattleHex best;
			int bestScore = std::numeric_limits<int>::max();
			for(const auto & hex : moveHexes)
			{
				int score = scoreOf(hex);
				if(score < bestScore)
				{
					bestScore = score;
					best = hex;
				}
			}
			return best;
		};

		// (shooterStay) a unit that can shoot from where it stands does not walk towards the enemy: there it
		// is shot at in full and hit sooner (owner's evening game of 3.12.2026: archers walked into the elves' range)
		const bool holdFire = shooterStay && base.units[me].shooter && base.units[me].shots > 0 && battle->battleCanShoot(stack);
		// (siegePath) a siege we lead: the way in goes round the walls - as far as the unit gets, and as far as it gets without
		// stepping into the moat; no way in, no advance
		const bool walls = siegePath > 0 && side == BattleSide::ATTACKER && !base.units[me].flying && walled(*battle);
		if(walls && !holdFire)
		{
			std::array<int16_t, FIELD_SIZE> away;
			const bool shut = (siegeSearch & 8) && base.wallsShut();
			if(shut)
			{
				// (siegeSearch 8) no way in yet: towards the parts of the wall that can fall
				SimState open = base;
				open.openWalls();
				open.onFoot(me, -1, away);
			}
			else
				base.onFoot(me, -1, away);
			const auto left = [&](const BattleHex & h) { return away[h.toInt()] < 0 ? 10000 : static_cast<int>(away[h.toInt()]); };
			const int here = left(stack->getPosition());
			const BattleHex near = pick(left);
			if(!shut && near.isValid() && left(near) < here)
				addMove(near, "advance round the walls");
			if(shut)
			{
				// ... and as near as their shooters still shoot at half strength
				const BattleHex far = pick([&](const BattleHex & h) { return base.stoppedAt(me, h) || closestEnemyDistance(h, true, false) <= 10 ? 10000 : left(h); });
				if(far.isValid() && left(far) < here && !base.stoppedAt(me, far) && closestEnemyDistance(far, true, false) > 10)
					addMove(far, "advance to the edge of their range");
			}
			const BattleHex dry = pick([&](const BattleHex & h) { return base.stoppedAt(me, h) ? 10000 : left(h); });
			if(dry.isValid() && left(dry) < here && !base.stoppedAt(me, dry))
				addMove(dry, "advance to the moat");
		}
		if(!holdFire && !walls)
			addMove(pick([&](const BattleHex & h) { return closestEnemyDistance(h, false, false); }), "advance");
		// (only when the enemy has shooters: without any, every hex scored the same and the unit was sent
		// to the first hex of the field - royal griffins flew into the top corner)
		bool enemyShoots = false;
		for(const auto & e : base.units)
			enemyShoots = enemyShoots || (e.alive() && e.side != base.units[me].side && e.shooter);
		if(enemyShoots && !holdFire && !walls)
			addMove(pick([&](const BattleHex & h) { return closestEnemyDistance(h, true, false); }), "advance to shooters");
		if(SimAction hunt; ((goForThem ? fieldRules : duelRules) & 64) && roundsAhead < 0 && battle->sideToPlayer(battle->otherSide(side)).isValidPlayer() && enemyShoots && !holdFire && !walls && base.huntAction(me, hunt) && hunt.type == SimActionType::MOVE)
			addMove(hunt.hex, "advance at the shooters' shield");
		// (shooterStay) closing ranks is for those who guard the shooters, not for a shooter that can shoot
		// (owner's question of 3.12.2026: shooters walked forward for no reason - to the gathering point)
		if((guardPlan) && !holdFire)
			addMove(base.rallyHex(me), "close ranks");
		if((cornerMove) && !(holdFire && shooterStayLevel >= 2))
		{
			// Into the corner of our side of the field that lies nearer to our troops: there an enemy
			// reaches us from fewer hexes, and our troops stand together. (Found by accident: a bug sent
			// units to the first hex of the field, and the battle plan lost less with it than without.)
			double rows = 0;
			int own = 0;
			for(const auto & u : base.units)
			{
				if(u.alive() && u.side == base.units[me].side)
				{
					rows += u.pos.getY();
					++own;
				}
			}
			const int cornerY = own && rows / own > (GameConstants::BFIELD_HEIGHT - 1) / 2.0 ? GameConstants::BFIELD_HEIGHT - 1 : 0;
			const int cornerX = base.units[me].side == BattleSide::ATTACKER ? 1 : GameConstants::BFIELD_WIDTH - 2;
			const BattleHex corner(cornerX, cornerY);
			addMove(pick([&](const BattleHex & h) { return static_cast<int>(BattleHex::getDistance(h, corner)); }), "to the corner");
		}
		// (shooterStay 2) a shooter that can shoot shoots: walking away costs it the shot (owner's game of 4.12.2026)
		if(base.units[me].shooter && !(holdFire && shooterStayLevel >= 2))
			addMove(pick([&](const BattleHex & h) { return -closestEnemyDistance(h, false, true); }), "keep distance");
	}

	if(urgency >= 2)
	{
		// The battle stands still: only blows count now, and with none in reach the way to the enemy
		const bool blow = std::any_of(candidates.begin(), candidates.end(), [](const Candidate & c) { return c.sim.type != SimActionType::MOVE; });
		std::erase_if(candidates, [blow](const Candidate & c)
		{
			return c.sim.type == SimActionType::MOVE && (blow || c.description.rfind("advance", 0) != 0);
		});
	}

	// (raiseHold) owner's rule 4 of 5.12.2026: nobody strikes the last enemy stack while our hero can still
	// raise our dead - it is spared until the mana is gone or everything is back
	bool holding = false;
	// If we could cast now, tryHeroSpell already tried raising and found no
	// usable target. Do not keep waiting for the same impossible cast.
	if(raiseHold && roundsAhead < 0 && urgency < 2 && ourHero
		&& battle->battleCanCastSpell(ourHero, spells::Mode::HERO) == ESpellCastProblem::CASTS_PER_TURN_LIMIT
		&& holdLastBlow(*battle))
	{
		if(const battle::Unit * last = lastEnemyStack(*battle))
		{
			const auto before = candidates.size();
			vstd::erase_if(candidates, [&base, last](const Candidate & c)
			{
				if(c.sim.type != SimActionType::ATTACK && c.sim.type != SimActionType::SHOOT)
					return false;
				if(c.sim.target >= 0 && c.sim.target < static_cast<int>(base.units.size()) && base.units[c.sim.target].id == last->unitId())
					return true;
				// a blast that reaches it as well
				return c.outcome && std::any_of(c.outcome->affected.begin(), c.outcome->affected.end(), [&base, last](const auto & hit)
					{ return std::get<0>(hit) >= 0 && std::get<0>(hit) < static_cast<int>(base.units.size()) && base.units[std::get<0>(hit)].id == last->unitId(); });
			});
			holding = candidates.size() != before;
			if(holding && !holdLogged)
			{
				holdLogged = true;
				logAi->info("FairBattleAI: the last blow waits - our hero can still raise our dead");
			}
		}
	}

	if(!forbidPassive || candidates.empty() || holding)
	{
		bool mayWait = !stack->waited();
		if(mayWait && roundsAhead < 0)
		{
			// A wait that hands control straight back to this stack reveals nothing.
			SimState queue = base;
			queue.apply(me, {SimActionType::WAIT, -1, BattleHex()});
			mayWait = queue.nextActiveUnit() != me;
			// A machine and a normal stack can belong to different queue phases.
			// Check the public queue too, retaining the conservative simulator veto.
			if(mayWait)
			{
				auto preview = std::make_shared<HypotheticBattle>(env.get(), battle);
				preview->makeWait(stack);
				std::vector<battle::Units> order;
				preview->battleGetTurnOrder(order, 1, 1, 0, stack->unitSide());
				if(!order.empty() && !order.front().empty() && order.front().front()->unitId() == stack->unitId())
				{
					logAi->debug("FairBattleAI: field wait would return to %s immediately", stack->getDescription());
					mayWait = false;
				}
			}
		}
		if(mayWait)
			candidates.push_back({{SimActionType::WAIT, -1, BattleHex()}, BattleAction::makeWait(stack), "wait"});
		candidates.push_back({{SimActionType::DEFEND, -1, BattleHex()}, BattleAction::makeDefend(stack), "defend"});
	}

	// look ahead: every candidate is played out against an attacking and a waiting opponent,
	// the worse of both counts (robust against opponents that do not walk into our traps)
	const int lastRound = base.round + std::max(0, roundsAhead);
	const int enemySide = side == BattleSide::ATTACKER ? 1 : 0;
	std::vector<Stance> enemyStances = {Stance::CHARGE};
	Candidate * best = nullptr;
	const BattleSide otherSide = side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
	auto bestAttack = [&]() -> Candidate *
	{
		Candidate * blow = nullptr;
		for(auto & c : candidates)
			if(c.outcome && (!blow || c.score > blow->score + 1e-6))
				blow = &c;
		return blow;
	};
	// Owner's word of 7.12.2026 19:10: units stepped beside the enemy without striking although they
	// could kill a stack without a strike back. The look-ahead let the others finish what they left, and a hair's
	// breadth of the evaluation decided between equal outcomes. A blow now is certain: a step, a wait or a defence
	// has to be clearly better to be taken instead (half a per cent of our side).
	auto preferBlow = [&](Candidate * chosen) -> Candidate *
	{
		if(!chosen || chosen->outcome)
			return chosen;
		Candidate * blow = bestAttack();
		if(!blow)
			return chosen;
		const double margin = std::max(1.0, 0.005 * base.sideValue(side));
		if(chosen->score - blow->score < margin)
			return blow;
		return chosen;
	};
	std::vector<Stance> ownPlans = {Stance::HOLD, Stance::CHARGE};
	if(ambushPlan)
		ownPlans.push_back(Stance::AMBUSH);
	if(guardPlan)
		ownPlans.push_back(Stance::GUARD);
	if(drainPlan)
	{
		// (drainPlan) owner's rule 5 of 4.12.2026: the vampire lords beat a stack alone and heal on it,
		// the others hold back and lose nothing
		bool drainer = false;
		bool other = false;
		for(const auto & u : base.units)
		{
			if(u.side != base.units[me].side || !u.alive())
				continue;
			(u.lifeDrain > 0 ? drainer : other) = true;
		}
		if(drainer && other)
			ownPlans.push_back(Stance::DRAIN);
	}
	// Whom GuardModel can play for us: neutral troops - VCMI's BattleAI plays them unless the game is
	// set up otherwise - and, from level 2 on, the troops of a computer player, which the game's battle
	// AI for computer players plays (taken to be BattleAI; its hero's spells are not foreseen). A human
	// plays as he likes. No guessing between "they advance" and "they lie in wait" then.
	const int modelLevel = guardModel;
	const PlayerColor enemyOwner = battle->sideToPlayer(otherSide);
	bool modelGuards = false;
	if(modelLevel > 0 && !walled(*battle))
	{
		if(enemyOwner == PlayerColor::NEUTRAL)
		{
			{
				const char * arenaNeutral = std::getenv("ARENA_NEUTRAL_AI"); // (the test bench names the guards' combat AI per process)
				modelGuards = (arenaNeutral && *arenaNeutral ? std::string(arenaNeutral) : settings["ai"]["combatNeutralAI"].String()) == "BattleAI";
			}
		}
		else if(modelLevel >= 2 && enemyOwner.isValidPlayer())
		{
			// (who is human is part of the game's set-up, known to everybody)
			const auto & players = env->game()->getStartInfo()->playerInfos;
			const auto owner = players.find(enemyOwner);
			modelGuards = owner != players.end() && !owner->second.isControlledByHuman();
		}
	}
	const auto guardTurns = static_cast<uint8_t>(env->game()->getStartInfo()->difficulty < 4 ? 2 : 10); // as BattleAI sets itself up
	// (the plan is made against neutral troops only; against the army of a hero it lost badly as long as
	// the enemy was guessed - 498 battles against BattleAI with heroes: 60 % won instead of 74 %)
	if(battlePlan && roundsAhead < 0 && enemyOwner == PlayerColor::NEUTRAL)
	{
		// Battle plan: every candidate is played on for several rounds, once with our troops advancing
		// and once with them holding their ground (shooting, hitting only what comes into reach). The
		// better of the two counts - the plan is ours to choose. This is what tells "let them come
		// while our shooters work" from "close in before their shooters wear us down".
		const int ownSide = side == BattleSide::ATTACKER ? 0 : 1;
		const int planEnd = base.round + PLAN_ROUNDS;
		if(modelGuards)
			enemyStances = {Stance::STALK};
		static const bool showCandidates = std::getenv("FAI_CANDIDATES") != nullptr;
		// (test) FAI_PLAN_TRACE=<part of a unit's description>: for the turns of such a unit every candidate
		// is played on step by step under every plan and written down - who does what, who is left where
		static const char * const tracedUnit = std::getenv("FAI_PLAN_TRACE");
		const bool tracePlans = tracedUnit && stack->getDescription().find(tracedUnit) != std::string::npos;
		const auto tracePlayout = [&](SimState sim, int lastRound)
		{
			static const char * const names[] = {"move", "attack", "shoot", "wait", "defend"};
			std::string trace;
			for(int step = 0; step < 60; ++step)
			{
				const int unit = sim.nextActiveUnit();
				if(unit < 0 || sim.round > lastRound)
					break;
				if(sim.heroCast(sim.units[unit].side) && (sim.battleOver() || !sim.units[unit].alive()))
					continue;
				sim.playDefault(unit);
				const auto & a = sim.lastAction;
				trace += boost::str(boost::format("\n      r%d %s%d(%s) %s") % sim.round % (sim.units[unit].side == side ? "our " : "their ") % unit
					% (sim.units[unit].creature.hasValue() ? sim.units[unit].creature.toCreature()->getJsonKey() : std::string("?")) % names[std::clamp(static_cast<int>(a.type), 0, 4)]);
				if(a.target >= 0)
					trace += " ->" + std::to_string(a.target);
				if(a.hex.isValid())
					trace += " @" + std::to_string(a.hex.toInt());
				trace += " |";
				for(int i = 0; i < static_cast<int>(sim.units.size()); ++i)
					if(sim.units[i].alive())
						trace += boost::str(boost::format(" %d:%dx@%d") % i % sim.units[i].count % sim.units[i].pos.toInt());
			}
			return trace;
		};
		std::string shown;
		for(auto & c : candidates)
		{
			double bestPlan = -std::numeric_limits<double>::max();
			if(showCandidates)
				shown += "\n  " + c.description + ":";
			for(Stance ownStance : ownPlans)
			{
				double worst = std::numeric_limits<double>::max();
				for(Stance enemyStance : enemyStances)
				{
					SimState sim = base;
					sim.stance[ownSide] = ownStance;
					sim.stance[enemySide] = enemyStance;
					if(modelGuards)
						sim.guardModel[enemySide] = guardTurns;
					if(c.outcome)
						sim.applyOutcome(me, *c.outcome);
					else
						sim.apply(me, c.sim);
					if(tracePlans)
						logAi->info("FairAI plantrace %s, plan %d:%s", c.description, static_cast<int>(ownStance), tracePlayout(sim, planEnd));
					if(planSamples > 0 && enemyOwner == PlayerColor::NEUTRAL)
					{
						// (planSamples) the rest of the battle several times with rolled damage, the same dice for every
						// action, instead of once with the expected damage: how one battle ends turns on single creatures
						double sum = 0;
						for(int run = 0; run < planSamples; ++run)
						{
							SimState rolled = sim;
							uint64_t z = (0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(base.round + 1) << 32) ^ static_cast<uint64_t>(stack->unitId())) + 0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(run + 1);
							z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
							z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
							z ^= z >> 31;
							rolled.noiseState = z ? z : 1;
							rolled.playout(planEnd);
							sum += rolled.evaluate(side);
						}
						worst = std::min(worst, sum / planSamples);
						if(showCandidates)
							shown += boost::str(boost::format(" %.0f") % (sum / planSamples));
						continue;
					}
					sim.playout(planEnd);
					worst = std::min(worst, sim.evaluate(side));
					if(showCandidates)
						shown += boost::str(boost::format(" %.0f (own %.0f, round %d%s)") % sim.evaluate(side) % sim.sideValue(side) % sim.round % (sim.battleOver() ? ", over" : ""));
				}
				bestPlan = std::max(bestPlan, worst);
			}
			c.score = bestPlan;
			if(!best || c.score > best->score + 1e-6)
				best = &c;
		}
		best = preferBlow(best);
		// (freeKite) One more plan, "strike and stay out of reach", with troops nothing strikes back at:
		// they wait while the enemy cannot reach them, strike when it has moved, and are gone before it
		// moves again. It pays over many rounds only, so it is played to the end of the battle, and it is
		// taken when the battle ends better with it than with the best action of the other plans, played as far.
		if(freeKite > 0 && best && urgency == 0)
		{
			bool shots = false;
			for(int i = 0; i < static_cast<int>(base.units.size()) && !shots; ++i)
			{
				const auto & own = base.units[i];
				if(!own.alive() || own.side != base.units[me].side)
					continue;
				shots = base.kiteStriker(i);
			}
			if(shots)
			{
				const int kiteEnd = base.round + KITE_ROUNDS;
				SimState sim = base;
				sim.stance[ownSide] = Stance::KITE;
				sim.stance[enemySide] = Stance::STALK;
				sim.guardModel[enemySide] = guardTurns;
				sim.stopAtKiteEnd = true;
				sim.kiteDeep = true;
				sim.playDefault(me);
				sim.kiteDeep = false;
				const SimAction first = sim.lastAction;
				// (cornered at once, or no shot left: there is no such plan now)
				const bool noKite = sim.kiteOver[ownSide];
				static const bool traced = std::getenv("FAI_KITE_TRACE") != nullptr;
				if(traced && !noKite)
				{
					// (test) the plan step by step: who does what, and where everybody stands afterwards
					std::string trace;
					const auto note = [&](int unit)
					{
						static const char * const names[] = {"move", "attack", "shoot", "wait", "defend"};
						const auto & a = sim.lastAction;
						trace += boost::str(boost::format("\n  r%d %s%d %s") % sim.round % (sim.units[unit].side == side ? "our " : "their ") % unit % names[std::clamp(static_cast<int>(a.type), 0, 4)]);
						if(a.target >= 0)
							trace += " ->" + std::to_string(a.target);
						if(a.hex.isValid())
							trace += " @" + std::to_string(a.hex.toInt());
						trace += " |";
						for(int i = 0; i < static_cast<int>(sim.units.size()); ++i)
							if(sim.units[i].alive())
								trace += boost::str(boost::format(" %d:%dx@%d") % i % sim.units[i].count % sim.units[i].pos.toInt());
					};
					note(me);
					SimState copy = sim;
					copy.stopAtKiteEnd = false;
					for(int step = 0; step < 400; ++step)
					{
						const int unit = copy.nextActiveUnit();
						if(unit < 0 || copy.round > kiteEnd)
							break;
						copy.playDefault(unit);
						std::swap(copy, sim);
						note(unit);
						std::swap(copy, sim);
					}
					logAi->info("FairAI kitetrace for %s:%s", stack->getDescription(), trace);
				}
				// (how long to keep it up - see playKite)
				double kiteValue = -std::numeric_limits<double>::max();
				bool kiteWhole = false; // nothing of ours is lost under the plan
				int bestTurn = -1;
				int lasted = -1;
				if(!noKite)
				{
					std::string report;
					SimState turned = sim;
					const SimState end = playKite(sim, side, ownPlans, KITE_TURNS, kiteEnd, &bestTurn, &lasted, traced ? &report : nullptr, traced ? &turned : nullptr);
					kiteValue = end.evaluate(side);
					kiteWhole = end.sideValue(side) > base.sideValue(side) - 1e-6;
					if(traced)
					{
						// ... and the best way on from where we turn, step by step
						static const char * const names[] = {"move", "attack", "shoot", "wait", "defend"};
						for(int step = 0; step < 300; ++step)
						{
							const int unit = turned.nextActiveUnit();
							if(unit < 0 || turned.round > kiteEnd)
								break;
							turned.playDefault(unit);
							const auto & a = turned.lastAction;
							report += boost::str(boost::format("\n  r%d %s%d %s") % turned.round % (turned.units[unit].side == side ? "our " : "their ") % unit % names[std::clamp(static_cast<int>(a.type), 0, 4)]);
							if(a.target >= 0)
								report += " ->" + std::to_string(a.target);
							if(a.hex.isValid())
								report += " @" + std::to_string(a.hex.toInt());
							report += " |";
							for(int i = 0; i < static_cast<int>(turned.units.size()); ++i)
								if(turned.units[i].alive())
									report += boost::str(boost::format(" %d:%dx@%d") % i % turned.units[i].count % turned.units[i].pos.toInt());
						}
						logAi->info("FairAI kitevalues for %s:%s", stack->getDescription(), report);
					}
				}
				if(showCandidates && !noKite)
					shown += boost::str(boost::format("\n  shoot and stay out of reach (type %d, target %d, hex %d): %.0f (best kept up to round %d; it lasts to round %d)") % static_cast<int>(first.type) % first.target
						% first.hex.toInt() % kiteValue % bestTurn % lasted);
				// The plan must be better by one per cent of our army (FAI_KITE_MARGIN, for tests): 213
				// battles against walking guards with shooters of our own lost 1.5 +- 0.9 points of the
				// army less with it than without the plan - as with no margin (1.8 +- 1.0) -, but against
				// weak guards, the usual case, only with the margin fewer battles got worse (3 of 68
				// instead of 6; 0.5 +- 0.3 points less instead of none). Three per cent: 0.9 +- 0.8.
				static const double marginShare = envInt("FAI_KITE_MARGIN", 1) / 100.0;
				// A plan under which nothing of ours is ever struck wins a tie: it does not depend on the
				// forecast of the blows we would take otherwise.
				const double margin = kiteWhole ? -1e-6 : marginShare * base.sideValue(side) + 1e-6;
				// (finish) Owner's word of 27.11.2026: a blow that kills the stack outright is struck at once -
				// when the battle is won with it, or when nothing of theirs can strike the striker afterwards.
				// (Six efreets flew about before the last forty imps they killed with every blow, until the
				// imps had good morale and killed one.)
				bool finishes = false;
				if(best->sim.target >= 0 && (static_cast<int>(best->sim.type) == 1 || static_cast<int>(best->sim.type) == 2))
				{
					SimState after = base;
					if(best->outcome)
						after.applyOutcome(me, *best->outcome);
					else
						after.apply(me, best->sim);
					const int target = best->sim.target;
					if(target < static_cast<int>(after.units.size()) && !after.units[target].alive() && after.units[me].alive())
					{
						bool enemyLeft = false;
						bool danger = false;
						std::array<int8_t, FIELD_SIZE> dist;
						for(int e = 0; e < static_cast<int>(after.units.size()) && !danger; ++e)
						{
							const auto & u = after.units[e];
							if(!u.alive() || u.side == after.units[me].side)
								continue;
							enemyLeft = true;
							if(after.canShoot(e))
							{
								danger = true;
								break;
							}
							if(!u.canMove)
								continue;
							after.reachable(e, dist);
							for(const auto & around : battle::Unit::getSurroundingHexes(after.units[me].pos, after.units[me].doubleWide, after.units[me].side))
							{
								if(around.isValid() && dist[around.toInt()] >= 0 && after.adjacent(e, around, me))
								{
									danger = true;
									break;
								}
							}
						}
						finishes = !enemyLeft || !danger;
					}
				}
				if(!noKite && !finishes && kiteValue > best->score + margin)
				{
					// (the same horizon for the best of the others)
					double rival = -std::numeric_limits<double>::max();
					for(Stance ownStance : ownPlans)
					{
						SimState other = base;
						other.stance[ownSide] = ownStance;
						other.stance[enemySide] = Stance::STALK;
						other.guardModel[enemySide] = guardTurns;
						if(best->outcome)
							other.applyOutcome(me, *best->outcome);
						else
							other.apply(me, best->sim);
						other.playout(kiteEnd);
						rival = std::max(rival, other.evaluate(side));
					}
					if(showCandidates)
						shown += boost::str(boost::format(" against %.0f for %s played as far") % rival % best->description);
					std::optional<BattleAction> real;
					std::string what;
					for(const auto & c : candidates)
					{
						if(c.sim.type == first.type && c.sim.target == first.target && (c.sim.hex == first.hex || first.type == SimActionType::SHOOT
							|| first.type == SimActionType::WAIT || first.type == SimActionType::DEFEND))
						{
							real = c.real;
							what = c.description;
						}
					}
					if(!real && first.type == SimActionType::MOVE && moveHexes.contains(first.hex))
					{
						real = BattleAction::makeMove(stack, first.hex);
						what = "step aside to " + std::to_string(first.hex.toInt());
					}
					// Kiting used to override even a clean shot on a tie after
					// preferBlow. Require a gain on the same horizon to skip it.
					const bool passes = first.type != SimActionType::ATTACK && first.type != SimActionType::SHOOT;
					const double required = passes && best->outcome
						? std::max(margin, 0.005 * base.sideValue(side)) : margin;
					if(real && kiteValue > rival + required)
					{
						if(showCandidates)
							logAi->info("FairAI candidates for %s (plans hold, advance%s%s%s; guards by model):%s", stack->getDescription(), ownPlans.size() > 2 ? ", lie in wait" : "",
								ownPlans.size() > 3 ? ", close ranks" : "", "", shown);
						return {*real, kiteValue, what + " [out of reach]"};
					}
				}
			}
		}
		if(showCandidates)
			logAi->info("FairAI candidates for %s (plans hold, advance%s%s%s; guards by %s):%s", stack->getDescription(), ownPlans.size() > 2 ? ", lie in wait" : "", ownPlans.size() > 3 ? ", close ranks" : "", "",
				modelGuards ? "model" : "stance", shown);
		static const bool moveDiag = std::getenv("FAI_MOVEDIAG") != nullptr;
		if(moveDiag && best->sim.type == SimActionType::MOVE)
		{
			// (test) a step that ends beside an enemy while a blow that kills its target without a strike back was there
			bool beside = false;
			for(const auto & e : base.units)
				if(e.alive() && e.side != base.units[me].side && BattleHex::getDistance(e.pos, best->sim.hex) <= 1)
					beside = true;
			for(const auto & c : candidates)
			{
				if(!c.outcome || (c.sim.type != SimActionType::ATTACK && c.sim.type != SimActionType::SHOOT))
					continue;
				bool kills = false;
				for(const auto & [index, count, hp] : c.outcome->affected)
					if(index == c.outcome->target && count == 0)
						kills = true;
				if(kills)
					logAi->info("FairAI movediag: %s chose %s (%.0f, beside an enemy: %s) - %s kills its target (%.0f)%s", stack->getDescription(), best->description, best->score,
						beside ? "yes" : "no", c.description, c.score, shown);
			}
		}
		return {best->real, best->score, best->description};
	}
	// An older opponent sharing this process retains its own environment.
	const double lookAheadWeight = std::clamp(battleNextPct, 0, 100) / 100.;
	const bool checkChance = chanceWeight > 0 && simAbilities && enemyOwner.isValidPlayer()
		&& roundsAhead < 0 && !walled(*battle);
	ChanceTrials trials;
	for(auto & c : candidates)
	{
		double worst = std::numeric_limits<double>::max();
		for(Stance enemyStance : enemyStances)
		{
			SimState sim = base;
			sim.stance[enemySide] = enemyStance;
			if(c.outcome)
				sim.applyOutcome(me, *c.outcome);
			else
				sim.apply(me, c.sim);
			std::optional<double> current, following;
			if(checkChance)
			{
				const double weight = std::clamp(chanceWeight, 1, 200) / 100.0;
				current = branchEnemyTurn(sim, side, lastRound, *battle, units, weight, chanceKinds, trials);
				if(lookAheadWeight > 0)
					following = branchEnemyTurn(sim, side, lastRound + 1, *battle, units, weight, chanceKinds, trials);
			}
			sim.playout(lastRound);
			double value = sim.evaluate(side);
			if(current)
			{
				trials.largestShift = std::max(trials.largestShift, std::abs(*current - value));
				value = *current;
			}
			if(lookAheadWeight > 0 && (following || !sim.battleOver()))
			{
				sim.playout(lastRound + 1);
				value += lookAheadWeight * (following.value_or(sim.evaluate(side)) - value);
			}
			worst = std::min(worst, value);
		}
		c.score = worst;
		if(!best || c.score > best->score + 1e-6)
			best = &c;
	}

	// (duelSearch) Against the army of a hero: every unit gets a rule of its own - strike or advance, hold,
	// strike late, lie in wait -, ours for each promising action, theirs as the answer (DuelSearch.h).
	if((duelSearch & 1) && roundsAhead < 0 && enemyOwner.isValidPlayer() && (!walled(*battle) || (duelSearch & 16)) && best && candidates.size() > 1)
	{
		const auto began = std::chrono::steady_clock::now();
		DuelOptions options;
		options.side = side;
		options.lastRound = base.round;
		options.rounds = std::max(0, duelRounds);
		options.next = std::clamp(duelNextPct, 1, 200) / 100.0;
		options.power = std::clamp(duelPower, 0.5, 4.0);
		options.plain = duelPlain != 0;
		if(!walled(*battle))
			options.outcome = outcome;
		else if(siegeOutcome.slope > 0)
			options.outcome = siegeOutcome;
		options.passes = std::max(0, duelPasses);
		options.top = std::max(1, duelTop);
		options.mix = std::clamp(duelMix, 0, 100) / 100.0;
		options.budget = std::max(50, duelBudget);
		options.sweeps = std::max(1, duelSweeps);
		options.seed = (duelSearch & 2) != 0;
		options.forethought = (duelSearch & 4) != 0;
		options.think = duelThink;
		options.samples = std::clamp(duelSamples, 0, 16);
		options.diceSeed = 0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(base.round + 1) << 32) ^ static_cast<uint64_t>(stack->unitId());
		options.thinkTop = std::max(1, duelThinkTop);
		options.thinkRounds = std::max(1, duelThinkRounds);
		options.thinkNext = lookAheadWeight;
		options.thinkShare = std::clamp(duelThinkPct, 0, 100) / 100.0;
		int ruleSet = duelRules;
		if(goForThem)
		{
			options.rounds = fieldSearch;
			options.next = 1.0;
			options.passes = 0;
			options.sweeps = std::max(1, fieldSweeps);
			options.top = std::max(1, fieldTop);
			options.budget = std::max(50, fieldBudget);
			options.seed = true;
			options.forethought = false;
			options.think = 0;
			options.mix = 0;
			ruleSet = fieldRules;
		}
		const std::array<Stance, 7> known = {Stance::HOLD, Stance::STALK, Stance::AMBUSH, Stance::LATE, Stance::GUARD, Stance::LATE_ONCE, Stance::HUNT};
		options.enemyStance = goForThem ? Stance::GUARD : duelFoe == 1 ? Stance::STALK : duelFoe == 2 ? Stance::LATE : duelFoe == 3 ? Stance::LATE_ONCE : duelFoe == 4 ? Stance::HOLD : Stance::CHARGE;
		for(size_t i = 0; i < known.size(); ++i)
			if(ruleSet & (1 << i))
				options.rules.push_back(known[i]);
		std::vector<SimState> after;
		after.reserve(candidates.size());
		for(auto & c : candidates)
		{
			SimState sim = base;
			if(c.outcome)
				sim.applyOutcome(me, *c.outcome);
			else
				sim.apply(me, c.sim);
			after.push_back(std::move(sim));
		}
		std::vector<double> values;
		DuelSearch search(options);
		search.judge(after, values, &base);
		Candidate * const before = best;
		best = nullptr;
		for(size_t i = 0; i < candidates.size(); ++i)
		{
			candidates[i].score = values[i];
			if(!best || values[i] > best->score + 1e-6)
				best = &candidates[i];
		}
		if(static const bool showDuel = std::getenv("FAI_CANDIDATES") != nullptr; showDuel)
			for(const auto & c : candidates)
				logAi->info("FairAI choice|R%d|%s|%s|%.0f", base.round, stack->getDescription(), c.description, c.score);
		logAi->debug("FairBattleAI: %s duel search %s %s (%.0f) over %s (%.0f), %d play-outs, %d thoughts, %d rules changed, %.1f ms, enemy stays %.2f, standing costs %.3f%s", stack->getDescription(), best != before ? "takes" : "confirms",
			best->description, best->score, before->description, before->score, search.playouts, search.thoughts, search.changes,
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), foeStays(), foeCost, goForThem ? ", go for them" : "");
	}

	best = preferBlow(best);
	if(checkChance && (trials.morale || trials.lucky))
		logAi->debug("FairBattleAI: enemy branches for %s, morale %d luck %d extra blows %d largest shift %.1f",
			stack->getDescription(), trials.morale, trials.lucky, trials.extraAttacks, trials.largestShift);
	return {best->real, best->score, best->description};
}

}
