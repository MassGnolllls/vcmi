/*
 * CombatSim.cpp, part of VCMI engine - FairAI
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "../StdInc.h"
#include "CombatSim.h"
#include "../../../lib/entities/building/TownFortifications.h"
#include "GuardModel.h"
#include "SpellSim.h"

#include "../../../lib/CBonusTypeHandler.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/CSkillHandler.h"
#include "../../../lib/battle/AccessibilityInfo.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/CBattleInfoCallback.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/Unit.h"
#include "../../../lib/bonuses/BonusEnum.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/bonuses/BonusSelector.h"
#include "../../../lib/bonuses/BonusCustomTypes.h"
#include "../../../lib/bonuses/IBonusBearer.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/constants/EntityIdentifiers.h"

#include <bit>

namespace CAI::Combat
{

namespace
{
double average(const DamageRange & range)
{
	return (range.min + range.max) / 2.0;
}

constexpr int MAX_SIM_STEPS = 3000; // (a battle of shooting and stepping aside takes dozens of rounds)

/// The hexes of the field as bits, for flooding it in a few operations per step
struct Bits
{
	std::array<uint64_t, 3> w{};

	void set(int h) { w[h >> 6] |= uint64_t{1} << (h & 63); }
	bool none() const { return !(w[0] | w[1] | w[2]); }
	Bits operator|(const Bits & o) const { return {{w[0] | o.w[0], w[1] | o.w[1], w[2] | o.w[2]}}; }
	Bits operator&(const Bits & o) const { return {{w[0] & o.w[0], w[1] & o.w[1], w[2] & o.w[2]}}; }
	Bits without(const Bits & o) const { return {{w[0] & ~o.w[0], w[1] & ~o.w[1], w[2] & ~o.w[2]}}; }
	/// every hex moves n numbers up or down (0 < n < 64)
	Bits up(int n) const { return {{w[0] << n, (w[1] << n) | (w[0] >> (64 - n)), (w[2] << n) | (w[1] >> (64 - n))}}; }
	Bits down(int n) const { return {{(w[0] >> n) | (w[1] << (64 - n)), (w[1] >> n) | (w[2] << (64 - n)), w[2] >> n}}; }
	template<typename F> void each(F && f) const
	{
		for(int k = 0; k < 3; ++k)
			for(uint64_t left = w[k]; left; left &= left - 1)
				f(k * 64 + std::countr_zero(left));
	}
};

/// The battlefield as numbers: neighbours, distances and the second hex of a wide unit, taken once from the engine's
/// own functions. Half the time of a play-out went into asking for them again and again.
struct HexTables
{
	std::array<std::array<int16_t, 6>, FIELD_SIZE> next{};
	std::array<uint8_t, FIELD_SIZE> nextCount{};
	std::array<std::array<int16_t, FIELD_SIZE>, 2> tail{}; ///< [attacker, defender]: the second hex of a unit two hexes wide
	std::array<bool, FIELD_SIZE> available{};
	std::array<std::array<uint8_t, FIELD_SIZE>, FIELD_SIZE> distance{};
	/// the hexes around a unit: narrow, wide attacker, wide defender
	std::array<std::array<std::bitset<FIELD_SIZE>, FIELD_SIZE>, 3> around;
	Bits availableBits;
	std::array<Bits, 2> rows; ///< even rows, odd rows (their neighbours above and below are numbered differently)
	bool plain = true;        ///< the numbering is the one the flooding by bits relies on

	/// the hexes next to any of these (hexes that are not available may be among them)
	Bits spread(const Bits & from) const
	{
		const Bits even = from & rows[0];
		const Bits odd = from & rows[1];
		return from.up(1) | from.down(1) | even.down(17) | even.down(16) | even.up(18) | even.up(17) | odd.down(18) | odd.down(17) | odd.up(17) | odd.up(16);
	}

	HexTables()
	{
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			const BattleHex hex(h);
			available[h] = hex.isAvailable();
			for(const auto & n : hex.getNeighbouringTiles())
				if(n.isValid())
					next[h][nextCount[h]++] = static_cast<int16_t>(n.toInt());
			for(int side = 0; side < 2; ++side)
			{
				tail[side][h] = -1;
				for(const auto & part : battle::Unit::getHexes(hex, true, side ? BattleSide::DEFENDER : BattleSide::ATTACKER))
					if(part.toInt() != h)
						tail[side][h] = static_cast<int16_t>(part.toInt());
			}
			for(int other = 0; other < FIELD_SIZE; ++other)
				distance[h][other] = BattleHex::getDistance(hex, BattleHex(other));
			for(int kind = 0; kind < 3; ++kind)
				for(const auto & n : battle::Unit::getSurroundingHexes(hex, kind > 0, kind == 2 ? BattleSide::DEFENDER : BattleSide::ATTACKER))
					if(n.isValid())
						around[kind][h].set(n.toInt());
		}
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			if(available[h])
				availableBits.set(h);
			rows[(h / GameConstants::BFIELD_WIDTH) % 2].set(h);
		}
		// (checked once against the engine's own lists)
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			if(!available[h])
				continue;
			Bits one;
			one.set(h);
			Bits listed;
			for(int k = 0; k < nextCount[h]; ++k)
				listed.set(next[h][k]);
			plain = plain && (spread(one) & availableBits).w == listed.w && tail[0][h] == h - 1 && tail[1][h] == h + 1;
		}
	}
};

const HexTables & hexes()
{
	static const HexTables tables;
	return tables;
}

/// Death stare, the game's rule: every creature of the stack kills one creature of the target with
/// that chance, but never more than the stack's size times the chance, rounded up. The expected
/// number of kills.
double stareKills(int count, double chance)
{
	if(count <= 0 || chance <= 0)
		return 0;
	const int cap = static_cast<int>(std::ceil(count * std::min(1.0, chance) - 1e-9));
	if(chance >= 1.0)
		return cap;
	if(count <= 40)
	{
		double expected = 0;
		double p = std::pow(1.0 - chance, count); // exactly no kill
		for(int k = 0; k <= count; ++k)
		{
			expected += std::min(k, cap) * p;
			p *= static_cast<double>(count - k) / (k + 1) * chance / (1.0 - chance);
		}
		return expected;
	}
	// large stacks: the bell curve, cut off at the cap
	const double mean = count * chance;
	const double sigma = std::sqrt(mean * (1.0 - chance));
	const double z = (cap - mean) / sigma;
	const double density = std::exp(-0.5 * z * z) / std::sqrt(2.0 * 3.14159265358979323846);
	const double tail = 0.5 * std::erfc(z / std::sqrt(2.0));
	return mean - sigma * (density - z * tail);
}

/// how much a point of attack or defence changes damage, between the game's 5 % (attack above
/// defence) and 2.5 % (below)
constexpr double SKILL_POINT = 0.035;
}

// ------------------------------------------------------------------ DamageTable

namespace
{
/// a kind of bonus that the game's files define (not one of the built-in ones), by its name
BonusType bonusNamed(const std::string & name)
{
	for(BonusType type : LIBRARY->bth->getAllObjets())
	{
		if(LIBRARY->bth->bonusToString(type) == name)
			return type;
	}
	return BonusType::NONE;
}

/// the lasting bonuses a spell gives, by the few kinds the simulator knows
std::string effectKind(BonusType type)
{
	switch(type)
	{
	case BonusType::NOT_ACTIVE: return "NOT_ACTIVE";
	case BonusType::HYPNOTIZED: return "HYPNOTIZED";
	case BonusType::ALWAYS_MINIMUM_DAMAGE: return "ALWAYS_MINIMUM_DAMAGE";
	case BonusType::POISON: return "POISON";
	case BonusType::STACK_HEALTH: return "STACK_HEALTH";
	case BonusType::PRIMARY_SKILL: return "PRIMARY_SKILL";
	default: return std::string();
	}
}

bool isMachine(const StackSpec & spec)
{
	return spec.type && spec.type->hasBonusOfType(BonusType::SIEGE_WEAPON);
}

/// attacks that reach beyond the target do not spare the attacker's own side
bool canHitOwn(const IBonusBearer & unit, bool multiHex)
{
	if(!multiHex)
		return false;
	return unit.hasBonusOfType(BonusType::TWO_HEX_ATTACK_BREATH) || unit.hasBonusOfType(BonusType::WIDE_BREATH)
		|| unit.hasBonusOfType(BonusType::PRISM_HEX_ATTACK_BREATH) || unit.hasBonusOfType(BonusType::MULTIHEX_UNIT_ATTACK)
		|| unit.hasBonusOfType(BonusType::SPELL_LIKE_ATTACK);
}
}

void DamageTable::build(const CBattleInfoCallback & cb, const std::vector<const battle::Unit *> & units, bool abilities)
{
	n = units.size();
	defending.clear();
	stanceRatios.clear();
	chargeDmg.clear();
	meleeDmg.assign(n * n, 0.0);
	rangedNear.assign(n * n, 0.0);
	rangedFar.assign(n * n, 0.0);
	meleeLowDmg.assign(n * n, 0.0);
	meleeHighDmg.assign(n * n, 0.0);
	ownSideDmg.clear();
	chargeLowDmg.clear();
	chargeHighDmg.clear();
	// does any unit strike several hexes at once? BattleAI then counts what such a blow does to the
	// striker's own side with the game's estimate
	bool anyReach = false;
	for(const battle::Unit * unit : units)
	{
		for(const auto type : {BonusType::ATTACKS_ALL_ADJACENT, BonusType::THREE_HEADED_ATTACK, BonusType::WIDE_BREATH, BonusType::TWO_HEX_ATTACK_BREATH,
			BonusType::PRISM_HEX_ATTACK_BREATH, BonusType::MULTIHEX_UNIT_ATTACK, BonusType::MULTIHEX_ENEMY_ATTACK})
			anyReach = anyReach || unit->hasBonusOfType(type);
	}
	if(anyReach)
		ownSideDmg.assign(n * n, 0.0);

	for(size_t a = 0; a < n; ++a)
	{
		const battle::Unit * attacker = units[a];
		const double count = std::max(1, attacker->getCount());
		const bool hitsOwn = canHitOwn(*attacker, switches.multiHex);
		// The same unit a hundred thousand strong: the game rounds the damage of a whole stack down, so
		// only a big stack tells the lowest and highest damage of one creature precisely
		auto many = attacker->acquireState();
		// (not for a unit whose damage depends on how many of the stack have fallen - the haspid's revenge)
		if(!attacker->hasBonusOfType(BonusType::REVENGE))
		{
			const int64_t wanted = std::max<int64_t>(100000, 1000 * static_cast<int64_t>(count));
			int64_t more = (wanted - many->getCount()) * static_cast<int64_t>(many->getMaxHealth());
			if(more > 0)
				many->heal(more, EHealLevel::OVERHEAL, EHealPower::PERMANENT);
		}
		const double manyCount = std::max(1, many->getCount());

		for(size_t d = 0; d < n; ++d)
		{
			const battle::Unit * defender = units[d];
			if(a == d)
				continue;
			if(attacker->unitSide() == defender->unitSide())
			{
				if(anyReach)
				{
					BattleAttackInfo ownInfo(attacker, defender, 0, false);
					ownSideDmg[a * n + d] = average(cb.battleEstimateDamage(ownInfo).damage) / count;
				}
				// breath and bursting shots do not tell friend from foe
				if(hitsOwn)
				{
					const CCreature * attackerType = attacker->creatureId().toCreature();
					const CCreature * defenderType = defender->creatureId().toCreature();
					meleeDmg[a * n + d] = formula(*attacker, attackerType, *defender, defenderType, false);
					if(attacker->isShooter())
						rangedNear[a * n + d] = rangedFar[a * n + d] = formula(*attacker, attackerType, *defender, defenderType, true);
				}
				continue;
			}

			BattleAttackInfo meleeInfo(attacker, defender, 0, false);
			meleeDmg[a * n + d] = average(cb.battleEstimateDamage(meleeInfo).damage) / count;
			{
				BattleAttackInfo manyInfo(many.get(), defender, 0, false);
				const auto span = cb.battleEstimateDamage(manyInfo).damage;
				meleeLowDmg[a * n + d] = span.min / manyCount;
				meleeHighDmg[a * n + d] = span.max / manyCount;
				if(abilities && attacker->hasBonusOfType(BonusType::JOUSTING))
				{
					if(chargeLowDmg.empty())
					{
						chargeLowDmg.assign(n * n, 0.0);
						chargeHighDmg.assign(n * n, 0.0);
					}
					BattleAttackInfo manyCharge(many.get(), defender, 1, false);
					const auto charged = cb.battleEstimateDamage(manyCharge).damage;
					chargeLowDmg[a * n + d] = std::max(0.0, charged.min / manyCount - meleeLowDmg[a * n + d]);
					chargeHighDmg[a * n + d] = std::max(0.0, charged.max / manyCount - meleeHighDmg[a * n + d]);
				}
			}
			if(abilities && attacker->hasBonusOfType(BonusType::JOUSTING))
			{
				if(chargeDmg.empty())
					chargeDmg.assign(n * n, 0.0);
				BattleAttackInfo chargeInfo(attacker, defender, 1, false);
				chargeDmg[a * n + d] = std::max(0.0, average(cb.battleEstimateDamage(chargeInfo).damage) / count - meleeDmg[a * n + d]);
			}

			if(attacker->isShooter())
			{
				BattleAttackInfo rangedInfo(attacker, defender, 0, true);
				double perCreature = average(cb.battleEstimateDamage(rangedInfo).damage) / count;
				bool penaltyNow = cb.battleHasDistancePenalty(attacker, attacker->getPosition(), defender->getPosition());
				double nearValue = penaltyNow ? perCreature * 2 : perCreature;
				rangedNear[a * n + d] = nearValue;
				rangedFar[a * n + d] = attacker->hasBonusOfType(BonusType::NO_DISTANCE_PENALTY) ? nearValue : nearValue / 2;
			}
		}
	}
}

double DamageTable::formula(const ACreature & attacker, const CCreature * attackerType, const ACreature & defender, const CCreature * defenderType, bool shooting, int chargeDistance, int attackBonus, int defenceBonus)
{
	// Mirrors lib/battle/DamageCalculator.cpp for everything that does not depend on dice, positions
	// or spells in effect. unit_lab.py checks it against the game for every pair it sees in a battle.
	const IBonusBearer & a = *attacker.getBonusBearer();
	const IBonusBearer & d = *defender.getBonusBearer();
	static const auto noLimit = Selector::effectRange()(BonusLimitEffect::NO_LIMIT);
	const auto inRange = noLimit.Or(Selector::effectRange()(shooting ? BonusLimitEffect::ONLY_DISTANCE_FIGHT : BonusLimitEffect::ONLY_MELEE_FIGHT));
	auto ranged = [&inRange](const IBonusBearer & bearer, BonusType type)
	{
		return bearer.getBonusesOfType(type)->valOfBonuses(inRange);
	};

	const double base = (attacker.getMinDamage(shooting) + attacker.getMaxDamage(shooting)) / 2.0;

	int attack = a.getBonuses(Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::ATTACK)))->valOfBonuses(inRange);
	int defence = d.getBonuses(Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::DEFENSE)))->valOfBonuses(inRange);
	attack = std::max(0, attack + attackBonus);
	defence = std::max(0, defence + defenceBonus);
	if(const int percent = ranged(d, BonusType::ENEMY_ATTACK_REDUCTION); percent > 0)
		attack -= std::min(attack, static_cast<int>(std::lround(attack * percent / 100.0)));
	if(const double share = ranged(a, BonusType::ENEMY_DEFENCE_REDUCTION) / 100.0; share > 0)
		defence -= std::min(defence, static_cast<int>(std::floor(share * defence)) + 1);

	const auto & settings = *LIBRARY->engineSettings();
	double attackFactor = 1.0;
	double defenceFactor = 1.0;
	if(attack > defence)
		attackFactor += std::min(settings.getDouble(EGameSettings::COMBAT_ATTACK_POINT_DAMAGE_FACTOR) * (attack - defence),
			settings.getDouble(EGameSettings::COMBAT_ATTACK_POINT_DAMAGE_FACTOR_CAP));
	else if(defence > attack)
		defenceFactor *= 1.0 - std::min(settings.getDouble(EGameSettings::COMBAT_DEFENSE_POINT_DAMAGE_FACTOR) * (defence - attack),
			settings.getDouble(EGameSettings::COMBAT_DEFENSE_POINT_DAMAGE_FACTOR_CAP));

	// offence / archery, bless-like bonuses, hate, charge
	attackFactor += a.valOfBonuses(Selector::typeSubtype(BonusType::PERCENTAGE_DAMAGE_BOOST, shooting ? BonusCustomSubtype::damageTypeRanged : BonusCustomSubtype::damageTypeMelee)) / 100.0;
	attackFactor += a.valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY) / 100.0;
	if(defenderType)
		attackFactor += a.getBonusesOfType(BonusType::HATE)->valOfBonuses(Selector::subtype()(BonusSubtypeID(defenderType->getId()))) / 100.0;
	for(const auto & hate : *a.getBonusesOfType(BonusType::HATES_TRAIT))
	{
		if(d.hasBonusOfType(hate->subtype.as<BonusTypeID>().toEnum()))
			attackFactor += hate->val / 100.0;
	}
	if(!shooting && chargeDistance > 0 && a.hasBonusOfType(BonusType::JOUSTING) && !d.hasBonusOfType(BonusType::CHARGE_IMMUNITY))
		attackFactor += chargeDistance * a.valOfBonuses(BonusType::JOUSTING) / 100.0;

	// armourer and shields
	auto reduce = [&defenceFactor](double share)
	{
		defenceFactor *= 1.0 - std::clamp(share, 0.0, 1.0);
	};
	reduce(d.valOfBonuses(Selector::typeSubtype(BonusType::GENERAL_DAMAGE_REDUCTION, BonusCustomSubtype::damageTypeAll)) / 100.0);
	reduce(d.valOfBonuses(Selector::typeSubtype(BonusType::GENERAL_DAMAGE_REDUCTION, shooting ? BonusCustomSubtype::damageTypeRanged : BonusCustomSubtype::damageTypeMelee)) / 100.0);
	reduce(ranged(a, BonusType::GENERAL_ATTACK_REDUCTION) / 100.0);
	// shooters fight badly hand to hand
	if(!shooting && a.valOfBonuses(BonusType::SHOTS) > 0 && !a.hasBonusOfType(BonusType::NO_MELEE_PENALTY))
		reduce(0.5);
	// the two elementals with their own rules
	if(attackerType && attackerType->getId() == CreatureID::MAGIC_ELEMENTAL && d.valOfBonuses(BonusType::LEVEL_SPELL_IMMUNITY) >= 5)
		reduce(0.5);
	if(attackerType && attackerType->getId() == CreatureID::PSYCHIC_ELEMENTAL && d.hasBonusOfType(BonusType::MIND_IMMUNITY))
		reduce(0.5);

	double damage = std::max(1.0, base * attackFactor * defenceFactor);
	if(const int cap = d.valOfBonuses(BonusType::DAMAGE_RECEIVED_CAP); cap > 0)
		damage = std::min(damage, defender.getMaxHealth() * cap / 100.0);
	return damage;
}

void DamageTable::shiftMelee(const std::vector<SimUnit> & units, BattleSide favored)
{
	// VCMI averages up to ten uniform damage rolls per hit. Stress only
	// the follow-up melee damage by about one standard deviation. Keep
	// the public ranges used for choosing targets and the opening hit.
	if(units.size() != n || meleeLowDmg.empty() || meleeHighDmg.empty())
		return;
	for(size_t a = 0; a < n; ++a)
	{
		const double direction = units[a].side == favored ? 1.0 : -1.0;
		const double scale = direction / std::sqrt(12.0 * std::clamp(units[a].count, 1, 10));
		for(size_t d = 0; d < n; ++d)
		{
			const size_t i = a * n + d;
			const double width = meleeHighDmg[i] - meleeLowDmg[i];
			if(width > 0 && units[a].side != units[d].side)
				meleeDmg[i] = std::clamp(meleeDmg[i] + scale * width, meleeLowDmg[i], meleeHighDmg[i]);
		}
	}
}

void DamageTable::buildDefence(const std::vector<const battle::Unit *> & units)
{
	// Live damage estimates include any *current* stance. Compute the ratio
	// to the opposite stance once per pair, so that both taking a stance
	// and losing an existing one are represented in the rollout.
	defending.assign(n, 0);
	stanceRatios.assign(n * n, {1.0, 1.0});
	for(size_t d = 0; d < n; ++d)
	{
		const auto * victim = units[d];
		defending[d] = victim->hasBonusOfType(BonusType::UNIT_DEFENDING);
		BonusList defence = *victim->getBonuses(Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::DEFENSE)));
		const int before = defence.totalValue();
		if(defending[d])
			defence.remove_if([](const Bonus * b) { return b->source == BonusSource::OTHER && (b->duration & BonusDuration::STACK_GETS_TURN) != 0; });
		else
		{
			// Match BattleActionProcessor::doDefendAction, including weak stacks.
			const auto skill = BonusSubtypeID(PrimarySkill::DEFENSE);
			defence.push_back(std::make_shared<Bonus>(BonusDuration::STACK_GETS_TURN, BonusType::PRIMARY_SKILL,
				BonusSource::OTHER, 20, BonusSourceID(), skill, BonusValueType::PERCENT_TO_ALL));
			defence.push_back(std::make_shared<Bonus>(BonusDuration::STACK_GETS_TURN, BonusType::PRIMARY_SKILL,
				BonusSource::OTHER, victim->valOfBonuses(BonusType::DEFENSIVE_STANCE), BonusSourceID(), skill, BonusValueType::ADDITIVE_VALUE));
		}
		const int change = defending[d] ? defence.totalValue() - before : std::max(1, defence.totalValue() - before);
		if(!change)
			continue;
		for(size_t a = 0; a < n; ++a)
		{
			if(a == d)
				continue;
			const auto * attacker = units[a];
			const auto * from = attacker->creatureId().toCreature();
			const auto * to = victim->creatureId().toCreature();
			for(int shot = 0; shot <= (attacker->isShooter() ? 1 : 0); ++shot)
			{
				const double live = formula(*attacker, from, *victim, to, shot != 0);
				if(live > 0)
					stanceRatios[a * n + d][shot] = formula(*attacker, from, *victim, to, shot != 0, 0, 0, change) / live;
			}
		}
	}
}

std::pair<int, double> artilleryEffect(int mastery)
{
	int shots = 0;
	double chance = 0;
	double power = 0;
	if(mastery > 0)
	{
		for(const auto & effect : SecondarySkill(SecondarySkill::ARTILLERY).toSkill()->at(std::min(mastery, 3)).effects)
		{
			if(effect->subtype != BonusSubtypeID(CreatureID(CreatureID::BALLISTA)))
				continue;
			if(effect->type == BonusType::HERO_GRANTS_ATTACKS)
				shots += effect->val;
			else if(effect->type == BonusType::BONUS_DAMAGE_CHANCE)
				chance = effect->val / 100.0;
			else if(effect->type == BonusType::BONUS_DAMAGE_PERCENTAGE)
				power = effect->val / 100.0;
		}
	}
	return {shots, 1.0 + std::clamp(chance, 0.0, 1.0) * power};
}

StackSpec ballistaSpec(BattleSide side, int attack, int defence, int artillery)
{
	const CCreature * type = CreatureID(CreatureID::BALLISTA).toCreature();
	const auto [shots, factor] = artilleryEffect(artillery);
	StackSpec spec{type, type, 1, side, attack, defence};
	spec.damageFactor = (attack + 1) * factor;
	spec.extraShots = shots;
	return spec;
}

void DamageTable::build(const std::vector<StackSpec> & stacks)
{
	n = stacks.size();
	defending.clear();
	stanceRatios.clear();
	chargeDmg.clear();
	meleeLowDmg.clear();
	meleeHighDmg.clear();
	ownSideDmg.clear();
	chargeLowDmg.clear();
	chargeHighDmg.clear();
	meleeDmg.assign(n * n, 0.0);
	rangedNear.assign(n * n, 0.0);
	rangedFar.assign(n * n, 0.0);
	for(size_t a = 0; a < n; ++a)
	{
		const StackSpec & attacker = stacks[a];
		const IBonusBearer & bearer = *attacker.bearer->getBonusBearer();
		const bool shooter = bearer.valOfBonuses(BonusType::SHOTS) > 0;
		const bool hitsOwn = canHitOwn(bearer, switches.multiHex);
		for(size_t d = 0; d < n; ++d)
		{
			const StackSpec & defender = stacks[d];
			if(a == d || (attacker.side == defender.side && !hitsOwn))
				continue;
			meleeDmg[a * n + d] = attacker.damageFactor * formula(*attacker.bearer, attacker.type, *defender.bearer, defender.type, false, 0, attacker.attackBonus, defender.defenceBonus);
			if(bearer.hasBonusOfType(BonusType::JOUSTING))
			{
				if(chargeDmg.empty())
					chargeDmg.assign(n * n, 0.0);
				chargeDmg[a * n + d] = std::max(0.0, formula(*attacker.bearer, attacker.type, *defender.bearer, defender.type, false, 1, attacker.attackBonus, defender.defenceBonus) - meleeDmg[a * n + d]);
			}
			if(shooter)
			{
				const double nearValue = attacker.damageFactor * formula(*attacker.bearer, attacker.type, *defender.bearer, defender.type, true, 0, attacker.attackBonus, defender.defenceBonus);
				rangedNear[a * n + d] = nearValue;
				rangedFar[a * n + d] = bearer.hasBonusOfType(BonusType::NO_DISTANCE_PENALTY) ? nearValue : nearValue / 2;
			}
		}
	}
}

// ------------------------------------------------------------------ SimState: setup

void SimState::init(const CBattleInfoCallback & cb, const std::vector<const battle::Unit *> & battleUnits, const DamageTable & table, bool abilities)
{
	damage = &table;
	switches = table.switches;
	units.clear();
	units.reserve(battleUnits.size());

	AccessibilityInfo access = cb.getAccessibility();
	for(int h = 0; h < FIELD_SIZE; ++h)
	{
		auto a = access[h];
		occupant[h] = (a == EAccessibility::ACCESSIBLE || a == EAccessibility::ALIVE_STACK) ? -1 : -2;
		gate[h] = switches.gateOpens && a == EAccessibility::GATE;
		if(gate[h])
			occupant[h] = -3;
	}
	// town walls (the engine's lineToWallHex): where they stand the besieger's shooters have the wall penalty
	wallHex.fill(-1);
	if(cb.battleGetDefendedTown() && cb.battleGetFortifications().wallsHealth > 0)
		wallHex = {12, 29, 45, 62, 78, 96, 112, 130, 147, 165, 182};
	// Tiles that end a walk - as far as our side sees them (the engine's own list for our seat: what the
	// enemy has hidden is not in it). Without them the simulator sent units behind our own fresh
	// Quicksand: a destination the engine has no way to (mirror test 24.11.2026).
	stoppers.reset();
	moat.reset();
	const BattleSide mine = cb.battleGetMySide();
	if(mine == BattleSide::ATTACKER || mine == BattleSide::DEFENDER)
	{
		const EGateState gate = cb.battleGetGateState();
		for(const auto & obstacle : cb.battleGetAllObstacles(mine))
		{
			for(const auto & hex : obstacle->getStoppingTile())
			{
				// (the engine's getStoppers: a lowered or broken drawbridge covers the moat under it)
				if(hex == BattleHex::GATE_BRIDGE && obstacle->obstacleType == CObstacleInstance::MOAT
					&& (gate == EGateState::OPENED || gate == EGateState::DESTROYED))
					continue;
				if(hex.isAvailable())
				{
					stoppers.set(hex.toInt());
					if(obstacle->obstacleType == CObstacleInstance::MOAT)
						moat.set(hex.toInt());
				}
			}
		}
	}

	for(const battle::Unit * u : battleUnits)
	{
		auto state = u->acquireState();
		SimUnit s;
		describe(s, *u, u->creatureId().toCreature(), switches);
		// what only a running battle knows
		s.id = u->unitId();
		s.side = u->unitSide();
		s.creature = u->creatureId();
		s.count = u->getCount();
		s.firstHP = u->getFirstHPleft();
		s.speed = static_cast<int>(u->getMovementRange(0));
		s.initiative = state->getInitiative(0);
		s.initiativeNext = state->getInitiative(1);
		s.shooter = u->isShooter();
		s.shots = s.shooter ? state->shots.available() : 0;
		s.doubleWide = u->doubleWide();
		// (a unit held by roots has no movement left but still strikes what stands next to it)
		s.canMove = !u->hasBonusOfType(BonusType::SIEGE_WEAPON);
		s.machine = u->hasBonusOfType(BonusType::SIEGE_WEAPON);
		if(switches.towerMen && u->creatureId() == CreatureID::CATAPULT)
		{
			s.shooter = false;
			s.shots = 0;
		}
		s.freeShooting = u->canShootBlocked();
		s.meleeAttacks = std::max(1, u->getTotalAttacks(false));
		s.rangedAttacks = std::max(1, u->getTotalAttacks(true));
		s.retaliationsPerRound = u->hasBonusOfType(BonusType::UNLIMITED_RETALIATIONS) ? 1000 : std::max(0, state->counterAttacks.total());
		s.retaliationsLeft = u->ableToRetaliate() ? (u->hasBonusOfType(BonusType::UNLIMITED_RETALIATIONS) ? 1000 : state->counterAttacks.available()) : 0;
		s.baseCount = std::max(s.count, static_cast<int>(u->unitBaseAmount()));
		if(!abilities)
		{
			s.lifeDrain = 0;
			s.regeneration = 0;
			s.fireShield = 0;
			s.returnsAfterStrike = false;
			s.meleeFactor = s.rangedFactor = s.turnFactor = 1.0;
		}
		if(switches.machines && u->creatureId() == CreatureID::BALLISTA)
		{
			const int sideIndex = u->unitSide() == BattleSide::ATTACKER ? 0 : 1;
			s.rangedAttacks += switches.ballistaShots[sideIndex];
			s.rangedFactor *= switches.ballistaDamage[sideIndex];
		}
		s.pos = u->getPosition();
		s.active = !u->hasBonusOfType(BonusType::NOT_ACTIVE);
		s.activeNext = u->canMove(1);
		// DEFEND sets defending, not movedThisRound. Using moved() alone gives a
		// defending stack another turn in every subsequent search this round.
		s.acted = !u->willMove() || (!s.canMove && !s.shooter);
		s.waited = u->waited();
		s.defendingNow = table.wasDefending(units.size());
		s.hadMorale = state->hadMorale;
		units.push_back(s);
	}

	for(int i = 0; i < static_cast<int>(units.size()); ++i)
		place(i, units[i].pos);
	if(abilities)
		applyFear();

	round = 0;
}

void SimState::describe(SimUnit & s, const ACreature & creature, const CCreature * type, const SimSwitches & switches)
{
	const IBonusBearer & u = *creature.getBonusBearer();
	static const auto noLimit = Selector::effectRange()(BonusLimitEffect::NO_LIMIT);
	static const auto meleeOnly = noLimit.Or(Selector::effectRange()(BonusLimitEffect::ONLY_MELEE_FIGHT));
	static const auto rangedOnly = noLimit.Or(Selector::effectRange()(BonusLimitEffect::ONLY_DISTANCE_FIGHT));

	s.creature = type ? type->getId() : CreatureID();
	s.maxHP = std::max(1, static_cast<int>(creature.getMaxHealth()));
	s.fullHP = s.maxHP;
	s.firstHP = s.maxHP;
	s.value = type ? std::max(1, type->getAIValue()) : 1;
	s.speed = static_cast<int>(creature.getMovementRange());
	s.initiative = creature.getInitiative();
	s.initiativeNext = s.initiative;
	s.spellResist = spellResistance(u);
	s.resistAura = std::clamp(u.valOfBonuses(BonusType::SPELL_RESISTANCE_AURA), 0, 100) / 100.0;
	s.shots = std::max(0, u.valOfBonuses(BonusType::SHOTS));
	s.shooter = s.shots > 0;
	s.flying = u.hasBonusOfType(BonusType::FLYING);
	s.doubleWide = type && type->isDoubleWide();
	s.canMove = !u.hasBonusOfType(BonusType::SIEGE_WEAPON) && s.speed > 0;
	s.noDistancePenalty = u.hasBonusOfType(BonusType::NO_DISTANCE_PENALTY);
	s.blocksRetaliation = u.hasBonusOfType(BonusType::BLOCKS_RETALIATION);
	s.attacksAllAdjacent = u.hasBonusOfType(BonusType::ATTACKS_ALL_ADJACENT);
	s.freeShooting = u.hasBonusOfType(BonusType::FREE_SHOOTING) || u.hasBonusOfType(BonusType::SIEGE_WEAPON);
	s.noWallPenalty = u.hasBonusOfType(BonusType::NO_WALL_PENALTY);
	s.minDamage = creature.getMinDamage(false);
	s.maxDamage = creature.getMaxDamage(false);
	s.minDamageRanged = creature.getMinDamage(true);
	s.meleeAttacks = std::max(1, 1 + u.getBonusesOfType(BonusType::ADDITIONAL_ATTACK)->valOfBonuses(meleeOnly));
	s.rangedAttacks = std::max(1, 1 + u.getBonusesOfType(BonusType::ADDITIONAL_ATTACK)->valOfBonuses(rangedOnly));
	if(u.hasBonusOfType(BonusType::NO_RETALIATION))
		s.retaliationsPerRound = 0;
	else if(u.hasBonusOfType(BonusType::UNLIMITED_RETALIATIONS))
		s.retaliationsPerRound = 1000;
	else
		s.retaliationsPerRound = std::max(0, 1 + u.valOfBonuses(BonusType::ADDITIONAL_RETALIATION));
	s.retaliationsLeft = s.retaliationsPerRound;

	// --- special abilities
	// The game's own rule (ACreature::isLiving): living is what is neither undead nor a construct,
	// machine, war machine or gargoyle. Life drain, death stare, ageing and poison work on the living
	// only. (Until 17.11.2026 gargoyles counted as living here: vampire lords "healed" on them.)
	s.living = u.hasBonusOfType(BonusType::LIVING);
	s.lifeDrain = u.valOfBonuses(BonusType::LIFE_DRAIN) / 100.0;
	s.regeneration = u.valOfBonuses(BonusType::HP_REGENERATION);
	s.fireShield = u.valOfBonuses(BonusType::FIRE_SHIELD) / 100.0;
	s.fireImmune = u.hasBonusOfType(BonusType::SPELL_SCHOOL_IMMUNITY, BonusSubtypeID(SpellSchool::FIRE));
	s.returnsAfterStrike = u.hasBonusOfType(BonusType::RETURN_AFTER_STRIKE);

	// attacks that reach further hexes (the game's own notation of the paths, see CBattleInfoCallback)
	s.extraCount = 0;
	s.extraFriendly = 0;
	auto addPath = [&s](int path, bool friendly)
	{
		if(path <= 0 || path > 30000 || s.extraCount >= s.extraPath.size())
			return;
		for(int i = 0; i < s.extraCount; ++i)
		{
			if(s.extraPath[i] == path)
			{
				if(friendly)
					s.extraFriendly |= static_cast<uint8_t>(1u << i);
				return;
			}
		}
		if(friendly)
			s.extraFriendly |= static_cast<uint8_t>(1u << s.extraCount);
		s.extraPath[s.extraCount++] = static_cast<int16_t>(path);
	};
	s.reachCount = 0;
	auto addReach = [&s](int path)
	{
		if(path <= 0 || path > 30000 || s.reachCount >= s.reachPath.size())
			return;
		for(int i = 0; i < s.reachCount; ++i)
			if(s.reachPath[i] == path)
				return;
		s.reachPath[s.reachCount++] = static_cast<int16_t>(path);
	};
	for(const auto type : {BonusType::MULTIHEX_UNIT_ATTACK, BonusType::MULTIHEX_ENEMY_ATTACK})
		for(const auto & bonus : *u.getBonusesOfType(type))
			if(bonus->parameters)
				for(int path : bonus->parameters->toVector())
					addReach(path);
	if(u.hasBonusOfType(BonusType::THREE_HEADED_ATTACK))
		for(int path : {2, 6})
			addReach(path);
	if(u.hasBonusOfType(BonusType::WIDE_BREATH))
		for(int path : {11, 111, 2, 12, 6, 16})
			addReach(path);
	if(u.hasBonusOfType(BonusType::TWO_HEX_ATTACK_BREATH))
		addReach(11);
	if(u.hasBonusOfType(BonusType::PRISM_HEX_ATTACK_BREATH))
		for(int path : {11, 12, 16})
			addReach(path);

	if(switches.multiHex)
	{
	for(const auto & bonus : *u.getBonusesOfType(BonusType::MULTIHEX_UNIT_ATTACK))
		if(bonus->parameters)
			for(int path : bonus->parameters->toVector())
				addPath(path, true);
	for(const auto & bonus : *u.getBonusesOfType(BonusType::MULTIHEX_ENEMY_ATTACK))
		if(bonus->parameters)
			for(int path : bonus->parameters->toVector())
				addPath(path, false);
	if(u.hasBonusOfType(BonusType::THREE_HEADED_ATTACK))
		for(int path : {2, 6})
			addPath(path, false);
	if(u.hasBonusOfType(BonusType::WIDE_BREATH))
		for(int path : {11, 111, 2, 12, 6, 16})
			addPath(path, true);
	if(u.hasBonusOfType(BonusType::TWO_HEX_ATTACK_BREATH))
		addPath(11, true);
	if(u.hasBonusOfType(BonusType::PRISM_HEX_ATTACK_BREATH))
		for(int path : {11, 12, 16})
			addPath(path, true);

	// shots that burst like a spell (the lich's death cloud, the magog's fireball)
	s.areaShot = false;
	s.areaLivingOnly = false;
	s.areaFire = false;
	if(const auto burst = u.getBonus(Selector::type()(BonusType::SPELL_LIKE_ATTACK)))
	{
		s.areaShot = true;
		const SpellID spell = burst->subtype.as<SpellID>();
		s.areaLivingOnly = spell == SpellID::DEATH_CLOUD;
		if(const auto * info = spell.hasValue() ? spell.toSpell() : nullptr)
			s.areaFire = info->hasSchool(SpellSchool::FIRE);
	}
	}
	s.magicImmune = u.valOfBonuses(BonusType::LEVEL_SPELL_IMMUNITY) >= 5;

	// --- what its attacks do beyond their damage. Nothing here names a creature: death stare and
	// acid are bonuses of their own, everything else is a spell the unit casts after an attack, read
	// by what that spell does to its target (so creatures of mods are covered as far as their spells
	// are built from the same parts).
	s.flesh = s.living;
	s.mindImmune = !s.living || u.hasBonusOfType(BonusType::MIND_IMMUNITY);
	s.lowDamage = 1.0;
	if(type && type->getBaseDamageMin() + type->getBaseDamageMax() > 0)
		s.lowDamage = 2.0 * type->getBaseDamageMin() / (type->getBaseDamageMin() + type->getBaseDamageMax());
	s.stare = {};
	s.stun = {};
	s.stunMind = {};
	s.bolt = {};
	s.ageing = {};
	s.ageDepth = 0;
	s.sapAttack = {};
	s.sapDefence = {};
	s.curse = {};
	s.acid = 0;
	if(switches.afterHit)
	{
		s.stare[0] = std::clamp(u.valOfBonuses(BonusType::DEATH_STARE, BonusCustomSubtype::deathStareGorgon) / 100.0, 0.0, 1.0);
		s.stare[1] = std::clamp(u.valOfBonuses(BonusType::DEATH_STARE, BonusCustomSubtype::deathStareNoRangePenalty) / 100.0, 0.0, 1.0);
		s.stare[2] = std::clamp(u.valOfBonuses(BonusType::DEATH_STARE, BonusCustomSubtype::deathStareRangePenalty) / 100.0, 0.0, 1.0);
		for(const auto & breath : *u.getBonusesOfType(BonusType::ACID_BREATH))
			s.acid += breath->val * (breath->parameters ? std::clamp(breath->parameters->toNumber() / 100.0, 0.0, 1.0) : 1.0);

		std::set<SpellID> seen;
		for(const auto & bonus : *u.getBonusesOfType(BonusType::SPELL_AFTER_ATTACK))
		{
			const SpellID id = bonus->subtype.as<SpellID>();
			const CSpell * spell = id.hasValue() ? id.toSpell() : nullptr;
			if(!spell || !seen.insert(id).second)
				continue;
			const double chance = std::clamp(u.valOfBonuses(Selector::typeSubtype(BonusType::SPELL_AFTER_ATTACK, BonusSubtypeID(id))) / 100.0, 0.0, 1.0);
			int level = 0;
			int mode = 0; // 0 every attack, 1 shots only, 2 melee only
			if(bonus->parameters)
			{
				const auto & numbers = bonus->parameters->toVector();
				if(!numbers.empty())
					level = numbers[0];
				if(numbers.size() > 1)
					mode = numbers[1];
			}
			bool disables = false;
			bool lowest = false;
			bool poison = false;
			double health = 0;
			double attack = 0;
			double defence = 0;
			auto note = [&](const std::string & what, bool onAttack, bool onDefence, double val)
			{
				if(what == "NOT_ACTIVE" || what == "HYPNOTIZED")
					disables = true;
				else if(what == "ALWAYS_MINIMUM_DAMAGE")
					lowest = true;
				else if(what == "POISON")
					poison = true;
				else if(what == "STACK_HEALTH")
					health += val;
				else if(what == "PRIMARY_SKILL" && onAttack)
					attack -= val;
				else if(what == "PRIMARY_SKILL" && onDefence)
					defence -= val;
			};
			const auto & info = spell->getLevelInfo(std::clamp(level, 0, 3));
			for(const auto & effect : info.effects)
			{
				const bool skill = effect->type == BonusType::PRIMARY_SKILL;
				note(effectKind(effect->type), skill && effect->subtype.as<PrimarySkill>() == PrimarySkill::ATTACK,
					skill && effect->subtype.as<PrimarySkill>() == PrimarySkill::DEFENSE, effect->val);
			}
			// spells built the newer way list their lasting bonuses as text
			for(const auto & [name, effect] : info.battleEffects.Struct())
			{
				if(effect["type"].String() != "core:timed")
					continue;
				for(const auto & [bonusName, node] : effect["bonus"].Struct())
				{
					const std::string & subtype = node["subtype"].String();
					note(node["type"].String(), subtype.find("attack") != std::string::npos, subtype.find("defence") != std::string::npos, node["val"].Float());
				}
			}
			const double power = spell->isDamage() ? u.valOfBonuses(BonusType::SPECIFIC_SPELL_POWER, BonusSubtypeID(id)) : 0.0;
			const std::string key = spell->getJsonKey();
			const bool mind = key.find("blind") != std::string::npos || key.find("hypno") != std::string::npos;
			for(int kind = 0; kind < 2; ++kind)
			{
				if((kind == 0 && mode == 1) || (kind == 1 && mode == 2))
					continue;
				if(disables)
					(mind ? s.stunMind : s.stun)[kind] = 1.0 - (1.0 - (mind ? s.stunMind : s.stun)[kind]) * (1.0 - chance);
				if(lowest)
					s.curse[kind] = 1.0 - (1.0 - s.curse[kind]) * (1.0 - chance);
				// ageing halves the health of every creature; poison takes a tenth more every round, half at most - about a quarter over a fight
				if(health < 0)
				{
					s.ageing[kind] = 1.0 - (1.0 - s.ageing[kind]) * (1.0 - chance);
					s.ageDepth = std::max(s.ageDepth, std::min(0.5, poison ? 0.25 : -health / 100.0));
				}
				s.sapAttack[kind] += chance * std::max(0.0, attack);
				s.sapDefence[kind] += chance * std::max(0.0, defence);
				s.bolt[kind] += chance * power;
			}
		}
	}

	// expected values instead of dice: luck doubles a hit, a death blow too; morale gives or takes turns
	const auto & settings = *LIBRARY->engineSettings();
	auto chance = [&settings](EGameSettings table, EGameSettings dice, int level)
	{
		const auto & steps = settings.getVector(table);
		const double size = std::max<int64_t>(1, settings.getInteger(dice));
		if(level <= 0 || steps.empty())
			return 0.0;
		return std::clamp(steps[std::min<size_t>(level, steps.size()) - 1] / size, 0.0, 1.0);
	};
	const int luck = creature.luckVal();
	const double lucky = luck > 0 ? chance(EGameSettings::COMBAT_GOOD_LUCK_CHANCE, EGameSettings::COMBAT_LUCK_DICE_SIZE, luck) : 0.0;
	const double unlucky = luck < 0 ? chance(EGameSettings::COMBAT_BAD_LUCK_CHANCE, EGameSettings::COMBAT_LUCK_DICE_SIZE, -luck) : 0.0;
	const double deathBlow = std::clamp(u.valOfBonuses(BonusType::DOUBLE_DAMAGE_CHANCE) / 100.0, 0.0, 1.0);
	s.meleeFactor = (1.0 + lucky - 0.5 * unlucky) * (1.0 + deathBlow);
	s.rangedFactor = 1.0 + lucky - 0.5 * unlucky;
	const int morale = creature.moraleVal();
	s.fearless = false;
	for(const auto & fear : *u.getBonusesOfType(BonusType::FEARFUL))
		s.fearless = s.fearless || fear->valType == BonusValueType::INDEPENDENT_MIN;
	s.spreadsFear = 0;
	if(type)
	{
		// what its own kind lays on the other side (azure dragons: every enemy may lose its turn)
		for(const auto & fear : type->getExportedBonusList())
		{
			if(fear && fear->type == BonusType::FEARFUL && fear->propagator && fear->val > 0)
				s.spreadsFear = std::max(s.spreadsFear, std::clamp(fear->val / 100.0, 0.0, 1.0));
		}
	}
	s.turnFactor = 1.0;
	if(morale > 0)
		s.turnFactor = 1.0 + chance(EGameSettings::COMBAT_GOOD_MORALE_CHANCE, EGameSettings::COMBAT_MORALE_DICE_SIZE, morale);
	else if(morale < 0)
		s.turnFactor = 1.0 - chance(EGameSettings::COMBAT_BAD_MORALE_CHANCE, EGameSettings::COMBAT_MORALE_DICE_SIZE, -morale);
}

void SimState::applyFear()
{
	// Fear: every unit facing azure dragons may lose its turn, unless it is fearless. As an expected
	// value on the turns it gets. (In a battle the game holds this as a bonus on the frightened; the
	// simulator reads it from the dragons, so forecasts without a battle know it too.)
	if(!switches.afterHit)
		return;
	std::array<double, 2> fear{};
	for(const auto & u : units)
	{
		if(u.alive() && (u.side == BattleSide::ATTACKER || u.side == BattleSide::DEFENDER))
			fear[u.side == BattleSide::ATTACKER ? 1 : 0] = std::max(fear[u.side == BattleSide::ATTACKER ? 1 : 0], u.spreadsFear);
	}
	for(auto & u : units)
	{
		const double chance = u.side == BattleSide::ATTACKER ? fear[0] : fear[1];
		if(chance > 0 && !u.fearless)
			u.turnFactor *= 1.0 - chance;
	}
}

void SimState::initForecast(const std::vector<StackSpec> & stacks, const DamageTable & table, const JsonNode & layout)
{
	damage = &table;
	switches = table.switches;
	units.clear();
	units.reserve(stacks.size());
	for(int h = 0; h < FIELD_SIZE; ++h)
		occupant[h] = BattleHex(h).isAvailable() ? -1 : -2;
	wallHex.fill(-1); // (a forecast from the armies alone knows no walls)

	std::array<int, 2> stackCount = {0, 0};
	for(const auto & spec : stacks)
		if(!isMachine(spec))
			stackCount[spec.side == BattleSide::ATTACKER ? 0 : 1]++;
	std::array<int, 2> placed = {0, 0};
	uint32_t nextId = 0;
	for(const auto & spec : stacks)
	{
		const int sideIndex = spec.side == BattleSide::ATTACKER ? 0 : 1;
		SimUnit s;
		describe(s, *spec.bearer, spec.type, switches);
		if(spec.speedFactor < 1.0)
		{
			// (slowForecast) slowed: it moves and acts later (the game's Slow takes a share of the speed)
			s.speed = std::max(1, static_cast<int>(s.speed * spec.speedFactor));
			s.initiative = std::max(1, static_cast<int>(s.initiative * spec.speedFactor));
			s.initiativeNext = s.initiative;
		}
		if(spec.speedBonus > 0)
		{
			// (castForecast) hasted or prayed for
			s.speed += spec.speedBonus;
			s.initiative += spec.speedBonus;
			s.initiativeNext = s.initiative;
		}
		if(spec.blinded)
		{
			// (castForecast) blinded: out of the fight until attacked
			s.active = false;
			s.activeNext = false;
		}
		s.id = nextId++;
		s.side = spec.side;
		s.count = spec.count;
		s.baseCount = spec.count;

		// the game's loose formation; a layout without formations (creature banks: we stand in the
		// middle, the guards around us) lists one hex per stack instead
		const JsonNode & rows = layout[sideIndex == 0 ? "attackerUnitsLoose" : "defenderUnitsLoose"];
		const int formation = std::clamp(stackCount[sideIndex], 1, 7) - 1;
		s.machine = isMachine(spec);
		s.rangedAttacks += spec.extraShots;
		const int serial = std::min(s.machine ? placed[sideIndex] : placed[sideIndex]++, 6);
		const JsonNode & listed = rows.isNull() ? layout[sideIndex == 0 ? "attackerUnits" : "defenderUnits"][serial] : rows[formation][std::min(serial, formation)];
		BattleHex pos = listed.isNull() ? BattleHex() : BattleHex(static_cast<int>(listed.Integer()));
		if(s.machine) // (a ballista: the only war machine a forecast knows)
			pos = BattleHex(static_cast<int>(layout[sideIndex == 0 ? "attackerWarMachines" : "defenderWarMachines"][0].Integer()));
		if(!pos.isValid())
			pos = BattleHex(sideIndex == 0 ? 1 : 15, 5);
		s.pos = pos;
		s.acted = !s.canMove && !s.shooter;
		units.push_back(s);
	}
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		// Like the game: a unit that cannot stand on its hex - a wide one at the edge of the field,
		// or the hex is taken - stands on the nearest hex where it can, towards the middle first.
		BattleHex pos = units[i].pos;
		if(!canStand(i, pos))
		{
			const int inwards = units[i].side == BattleSide::ATTACKER ? 1 : -1;
			for(int shift : {inwards, -inwards, 2 * inwards, -2 * inwards})
			{
				const int x = pos.getX() + shift;
				if(x < 1 || x > GameConstants::BFIELD_WIDTH - 2)
					continue;
				const BattleHex moved(x, pos.getY());
				if(canStand(i, moved))
				{
					pos = moved;
					break;
				}
			}
		}
		place(i, pos);
	}
	applyFear();
	round = 0;
	lastMoved = BattleSide::NONE;
}

int SimState::indexOf(uint32_t unitId) const
{
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
		if(units[i].id == unitId)
			return i;
	return -1;
}

bool SimState::battleOver() const
{
	bool attackerAlive = false;
	bool defenderAlive = false;
	for(const auto & u : units)
	{
		if(!u.alive() || (switches.machines && u.machine))
			continue;
		if(u.side == BattleSide::ATTACKER)
			attackerAlive = true;
		else
			defenderAlive = true;
	}
	return !attackerAlive || !defenderAlive;
}

double SimState::sideValue(BattleSide side) const
{
	double total = 0;
	if(switches.wholeCreatures && battleOver())
	{
		// the battle is over: what counts is who is still standing (a wound heals, but tells how near a loss was)
		const double WOUND_WEIGHT = 0.1;
		for(const auto & u : units)
			if(u.side == side && u.alive())
				total += u.worthScale * u.value * (u.count - WOUND_WEIGHT * (1.0 - static_cast<double>(u.firstHP) / u.maxHP));
		return total;
	}
	for(const auto & u : units)
		if(u.side == side)
			total += u.worthScale * u.remainingValue();
	return total;
}

double SimState::evaluate(BattleSide perspective) const
{
	BattleSide other = perspective == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
	return sideValue(perspective) - sideValue(other);
}

double SimState::exposure(BattleSide perspective) const
{
	double ours = 0;
	double theirs = 0;
	std::array<int8_t, FIELD_SIZE> dist;
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		const auto & u = units[i];
		if(!u.alive())
			continue;
		double best = 0;
		if(canShoot(i))
		{
			for(int e = 0; e < static_cast<int>(units.size()); ++e)
				if(units[e].alive() && units[e].side != u.side)
					best = std::max(best, shotValue(i, e));
		}
		else if(u.canMove)
		{
			reachable(i, dist);
			for(int e = 0; e < static_cast<int>(units.size()); ++e)
			{
				const auto & target = units[e];
				if(!target.alive() || target.side == u.side)
					continue;
				bool inReach = false;
				for(const auto & around : battle::Unit::getSurroundingHexes(target.pos, target.doubleWide, target.side))
				{
					if(around.isValid() && dist[around.toInt()] >= 0 && adjacent(i, around, e))
					{
						inReach = true;
						break;
					}
				}
				if(inReach)
					best = std::max(best, meleeTradeValue(i, e));
			}
		}
		if(u.side == perspective)
			ours += best;
		else
			theirs += best;
	}
	return ours - theirs;
}

// ------------------------------------------------------------------ turn order

int SimState::nextActiveUnit()
{
	for(int guard = 0; guard < 3; ++guard)
	{
		if(battleOver())
			return -1;

		// who goes first among equally fast units: the side that did not move last - at the very
		// start of a battle the attacker
		const BattleSide preferred = lastMoved == BattleSide::NONE ? BattleSide::ATTACKER
			: (lastMoved == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER);
		for(bool waitPhase : {false, true})
		{
			int best = -1;
			for(int i = 0; i < static_cast<int>(units.size()); ++i)
			{
				const auto & u = units[i];
				if(!u.alive() || u.acted || u.waited != waitPhase)
					continue;
				if(best < 0)
				{
					best = i;
					continue;
				}
				const auto & b = units[best];
				// VCMI queues WAIT_MORALE before WAIT, regardless of speed.
				if(waitPhase && u.hadMorale != b.hadMorale)
				{
					if(u.hadMorale)
						best = i;
				}
				else if(u.initiative != b.initiative)
				{
					// the fastest first - but among units that waited the slowest first (engine rule:
					// whoever waits with the fastest unit gets the last word of the round)
					if(waitPhase ? u.initiative < b.initiative : u.initiative > b.initiative)
						best = i;
				}
				else if(u.side != b.side && u.side == preferred)
				{
					best = i; // engine rule: on ties the side that did not move last goes first, its lowest slot
				}
			}
			if(best >= 0)
			{
				auto & chosen = units[best];
				chosen.defendingNow = false;
				if(!waitPhase && chosen.regeneration > 0)
					chosen.firstHP = std::min(chosen.maxHP, chosen.firstHP + chosen.regeneration);
				return best;
			}
		}

		// everyone acted: new round
		round++;
		for(auto & u : units)
		{
			if(u.alive() && !u.active && u.activeNext)
				u.active = true; // blindness or petrification has run out
			if(u.initiativeNext != u.initiative)
			{
				// haste or slow has run out
				if(u.speed == u.initiative)
					u.speed = u.initiativeNext;
				u.initiative = u.initiativeNext;
			}
			u.acted = !u.alive() || !u.active || (!u.canMove && !u.shooter);
			u.waited = false;
			u.hadMorale = false;
			u.retaliationsLeft = u.retaliationsPerRound;
		}
		if(switches.towerKeep > 0 || switches.towerSide[0] > 0 || switches.towerSide[1] > 0)
			towersShoot();
	}
	return -1;
}

void SimState::towersShoot()
{
	// Whom they shoot at is the engine's own rule (BattleFlowProcessor::tryMakeAutomaticActionOfRangedUnit): first who could
	// strike or shoot in the next turn, then who is inside the walls, then where a shot takes most - the health it
	// takes and the creatures it kills, both by their value.
	std::vector<int> foes;
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
		if(const auto & u = units[i]; u.alive() && u.side == BattleSide::ATTACKER && u.maxHP > 0 && u.pos.isValid())
			foes.push_back(i);
	if(switches.towerMen && std::any_of(foes.begin(), foes.end(), [this](int i) { return !units[i].machine; }))
		std::erase_if(foes, [this](int i) { return units[i].machine; });
	std::vector<int8_t> ready(units.size(), -1);
	for(const float shot : {switches.towerKeep, switches.towerSide[0], switches.towerSide[1]})
	{
		if(shot <= 0)
			continue;
		int target = -1;
		std::array<double, 3> best{};
		for(int i : foes)
		{
			const auto & u = units[i];
			if(!u.alive())
				continue;
			if(ready[i] < 0)
				ready[i] = hasAttack(i) ? 1 : 0;
			const int row = u.pos.getY();
			const double health = std::min<double>(shot, static_cast<double>(u.totalHP()));
			const double kills = std::min<double>(u.count, std::floor((shot + u.maxHP - u.firstHP) / u.maxHP));
			const std::array<double, 3> rank{static_cast<double>(ready[i]), wallHex[row] >= 0 && u.pos.toInt() > wallHex[row] ? 1.0 : 0.0,
				(health / u.maxHP + kills) * u.value};
			if(target < 0 || rank > best)
			{
				best = rank;
				target = i;
			}
		}
		if(target < 0)
			return;
		removeHealth(target, shot);
	}
}

bool SimState::standsInMoat(int unit) const
{
	if(switches.moatDamage <= 0 || moat.none())
		return false;
	const auto & u = units[unit];
	for(const auto & h : battle::Unit::getHexes(u.pos, u.doubleWide, u.side))
		if(h.isAvailable() && moat.test(h.toInt()))
			return true;
	return false;
}

bool SimState::wades(int unit, BattleHex at) const
{
	if(switches.moatDamage <= 0 || moat.none())
		return false;
	const auto & u = units[unit];
	const BattleHex tail = u.doubleWide ? battle::Unit::occupiedHex(u.pos, true, u.side) : BattleHex();
	for(const auto & h : battle::Unit::getHexes(at, u.doubleWide, u.side))
		if(h.isAvailable() && moat.test(h.toInt()) && h != u.pos && h != tail)
			return true;
	return false;
}

// ------------------------------------------------------------------ geometry

std::vector<BattleHex> SimState::unitHexes(int unit, BattleHex at) const
{
	const auto & u = units[unit];
	std::vector<BattleHex> result;
	for(const auto & h : battle::Unit::getHexes(at, u.doubleWide, u.side))
		result.push_back(h);
	return result;
}

bool SimState::canStand(int unit, BattleHex at) const
{
	const auto & field = hexes();
	const int h = at.toInt();
	if(h < 0 || h >= FIELD_SIZE || !field.available[h])
		return false;
	const auto free = [this, unit](int hex)
	{
		return isFree(hex, units[unit].side) || occupant[hex] == unit;
	};
	if(!free(h))
		return false;
	if(!units[unit].doubleWide)
		return true;
	const int second = field.tail[units[unit].side == BattleSide::DEFENDER ? 1 : 0][h];
	return second < 0 || (field.available[second] && free(second));
}

void SimState::reachable(int unit, std::array<int8_t, FIELD_SIZE> & dist) const
{
	reachableWithin(unit, units[unit].speed, dist);
}

bool SimState::stoppedAt(int unit, BattleHex at) const
{
	if(stoppers.none())
		return false;
	const auto & u = units[unit];
	const BattleHex tail = u.doubleWide ? battle::Unit::occupiedHex(u.pos, true, u.side) : BattleHex();
	for(const auto & h : battle::Unit::getHexes(at, u.doubleWide, u.side))
	{
		// (as in the engine: what the unit stands on at the start of its move does not hold it)
		if(h.isAvailable() && stoppers.test(h.toInt()) && h != u.pos && h != tail)
			return true;
	}
	return false;
}

void SimState::onFoot(int unit, int prey, std::array<int16_t, FIELD_SIZE> & away) const
{
	away.fill(-1);
	const auto & u = units[unit];
	const auto & field = hexes();
	const auto & second = field.tail[u.side == BattleSide::DEFENDER ? 1 : 0];
	const int16_t toll = static_cast<int16_t>(1 + u.speed / 2);
	const auto open = [&](int h)
	{
		if(!field.available[h] || !isGround(h, u.side))
			return false;
		return !u.doubleWide || second[h] < 0 || (field.available[second[h]] && isGround(second[h], u.side));
	};
	// buckets by distance: a step costs one, a step into a hex that ends the walk `toll` more
	static thread_local std::array<std::vector<int16_t>, 32> buckets;
	for(auto & bucket : buckets)
		bucket.clear();
	const auto push = [&](int h, int d)
	{
		if(away[h] >= 0 && away[h] <= d)
			return;
		away[h] = static_cast<int16_t>(d);
		buckets[d % buckets.size()].push_back(static_cast<int16_t>(h));
	};
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		const auto & e = units[i];
		if((prey >= 0 ? i != prey : !e.alive() || e.side == u.side) || !e.pos.isAvailable())
			continue;
		for(const auto & h : battle::Unit::getHexes(e.pos, e.doubleWide, e.side))
			if(h.isAvailable())
				push(h.toInt(), 0);
	}
	int idle = 0;
	for(int d = 0; idle < static_cast<int>(buckets.size()) && d < 1000; ++d)
	{
		auto & bucket = buckets[d % buckets.size()];
		idle = bucket.empty() ? idle + 1 : 0;
		for(size_t k = 0; k < bucket.size(); ++k)
		{
			const int cur = bucket[k];
			if(away[cur] != d)
				continue;
			// who comes from outside into `cur` pays for it when it ends the walk there
			const int step = 1 + (d > 0 && stoppers.test(cur) ? std::min<int>(toll, 30) : 0);
			for(int n = 0; n < field.nextCount[cur]; ++n)
				if(const int next = field.next[cur][n]; open(next))
					push(next, d + step);
		}
		bucket.clear();
	}
}

void SimState::reachableWithin(int unit, int range, std::array<int8_t, FIELD_SIZE> & dist) const
{
	dist.fill(-1);
	const auto & u = units[unit];
	dist[u.pos.toInt()] = 0;
	if(!u.canMove)
		return;

	const auto & field = hexes();
	const auto & second = field.tail[u.side == BattleSide::DEFENDER ? 1 : 0];
	const bool wide = u.doubleWide;
	// canStand(), without asking for the unit every time
	const auto stands = [&](int h)
	{
		if(!field.available[h] || (!isFree(h, u.side) && occupant[h] != unit))
			return false;
		if(!wide || second[h] < 0)
			return true;
		const int t = second[h];
		return field.available[t] && (isFree(t, u.side) || occupant[t] == unit);
	};
	if(field.plain && !u.flying && stoppers.none())
	{
		Bits open;
		for(int k = 0; k < 3; ++k)
		{
			uint64_t bits = 0;
			const int first = k * 64;
			const int count = std::min(64, FIELD_SIZE - first);
			for(int i = 0; i < count; ++i)
				bits |= static_cast<uint64_t>(isFree(first + i, u.side) || occupant[first + i] == unit) << i;
			open.w[k] = bits & field.availableBits.w[k];
		}
		if(wide)
			open = open & (u.side == BattleSide::DEFENDER ? open.down(1) : open.up(1));
		Bits seen;
		seen.set(u.pos.toInt());
		Bits front = seen;
		for(int d = 1; d <= range; ++d)
		{
			front = (field.spread(front) & open).without(seen);
			if(front.none())
				break;
			front.each([&dist, d](int h) { dist[h] = static_cast<int8_t>(d); });
			seen = seen | front;
		}
		return;
	}
	if(u.flying)
	{
		const auto & away = field.distance[u.pos.toInt()];
		for(int h = 0; h < FIELD_SIZE; ++h)
			if(away[h] <= range && stands(h))
				dist[h] = static_cast<int8_t>(away[h]);
		return;
	}

	const bool anyStoppers = stoppers.any();
	std::array<int16_t, FIELD_SIZE> queue;
	int head = 0;
	int tail = 0;
	queue[tail++] = u.pos.toInt();
	while(head < tail)
	{
		int cur = queue[head++];
		int d = dist[cur];
		if(d >= range)
			continue;
		// a walker gets onto a stopping tile and no further (engine: makeBFS)
		if(anyStoppers && stoppedAt(unit, BattleHex(cur)))
			continue;
		for(int k = 0; k < field.nextCount[cur]; ++k)
		{
			const int next = field.next[cur][k];
			if(dist[next] >= 0 || !stands(next))
				continue;
			dist[next] = static_cast<int8_t>(d + 1);
			queue[tail++] = static_cast<int16_t>(next);
		}
	}
}

bool SimState::kiteStriker(int unit) const
{
	const auto & u = units[unit];
	if(!u.alive() || !u.canMove)
		return false;
	if(u.blocksRetaliation)
		return true;
	// faster than everything the enemy has: it waits, strikes when the enemy has moved, and moves
	// first again in the next round (centaurs against gnolls - a blow that leaves nobody to answer)
	for(const auto & enemy : units)
	{
		if(enemy.alive() && enemy.side != u.side && enemy.speed >= u.speed)
			return false;
	}
	return true;
}

SimState::KiteStep SimState::kiteAction(int unit, SimAction & out) const
{
	const auto & u = units[unit];
	// (only while there is something to win by it: shots left, or troops nothing strikes back at -
	// running alone wins nothing)
	bool means = false;
	for(int i = 0; i < static_cast<int>(units.size()) && !means; ++i)
	{
		const auto & own = units[i];
		if(!own.alive() || own.side != u.side)
			continue;
		means = ((kiteWith & 1) && own.shooter && own.shots > 0) || ((kiteWith & 2) && kiteStriker(i));
	}
	if(!means)
		return KiteStep::OVER;

	// Who can strike this unit before it acts again, and where: an enemy that has its turn of this
	// round still before it, or that moves before us in the next round. (An enemy that shoots is no
	// reason to run: there is no getting out of its reach.)
	std::bitset<FIELD_SIZE> danger;
	std::vector<std::pair<int, int>> chasers; // unit, hexes it covers until then
	std::array<int8_t, FIELD_SIZE> dist;
	for(int e = 0; e < static_cast<int>(units.size()); ++e)
	{
		const auto & enemy = units[e];
		if(!enemy.alive() || enemy.side == u.side || canShoot(e))
			continue;
		const int moves = (enemy.active && !enemy.acted ? 1 : 0) + (enemy.activeNext && enemy.initiativeNext >= u.initiativeNext ? 1 : 0);
		if(moves == 0)
			continue;
		const int range = enemy.canMove ? std::min(100, moves * enemy.speed) : 0;
		chasers.emplace_back(e, range);
		reachableWithin(e, range, dist);
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			if(dist[h] < 0)
				continue;
			for(const auto & part : battle::Unit::getHexes(BattleHex(h), enemy.doubleWide, enemy.side))
			{
				for(const auto & next : part.getNeighbouringTiles())
					if(next.isValid())
						danger.set(next.toInt());
			}
		}
	}
	const auto threatened = [&](const BattleHex & at)
	{
		for(const auto & part : battle::Unit::getHexes(at, u.doubleWide, u.side))
			if(part.isValid() && danger.test(part.toInt()))
				return true;
		return false;
	};

	if(!threatened(u.pos))
	{
		if(canShoot(unit))
		{
			// every target still too far for a full shot, and the enemy yet to come closer: shoot after it has
			if(!u.waited && !u.noDistancePenalty)
			{
				bool near = false;
				bool coming = false;
				for(int e = 0; e < static_cast<int>(units.size()); ++e)
				{
					const auto & enemy = units[e];
					if(!enemy.alive() || enemy.side == u.side)
						continue;
					near = near || !shotIsFar(unit, e);
					coming = coming || (enemy.active && !enemy.acted && enemy.canMove && !canShoot(e));
				}
				if(!near && coming)
				{
					out = {SimActionType::WAIT, -1, BattleHex()};
					return KiteStep::ACT;
				}
			}
			return KiteStep::SHOOT;
		}
		// let the enemy move first: what has moved cannot strike back at once
		if(!u.waited)
		{
			for(const auto & enemy : units)
			{
				if(enemy.alive() && enemy.side != u.side && enemy.active && !enemy.acted)
				{
					out = {SimActionType::WAIT, -1, BattleHex()};
					return KiteStep::ACT;
				}
			}
		}
		// A blow that costs nothing, from a hex nothing reaches before our next turn: nothing answers
		// it, or the answer kills nobody (a wounded creature is whole again after the battle)
		int bestTarget = -1;
		BattleHex bestFrom;
		double bestValue = 0;
		int bestEscape = 0;
		// (troops nothing strikes back at) After the blow we stand next to the enemy, and move before
		// it in the next round: how much room is there to be had from this hex? Struck from the wrong
		// side, a flyer of speed 9 gets no further than 9 hexes from a walker in the middle of the
		// field - one short of waiting out its next move, and the flight never ends.
		const bool foresight = (kiteWith & 2) && kiteStriker(unit) && !u.returnsAfterStrike;
		const auto escapeFrom = [&](const BattleHex & from)
		{
			int most = std::numeric_limits<int>::min();
			for(int h = 0; h < FIELD_SIZE; ++h)
			{
				const BattleHex hex(h);
				if(static_cast<int>(BattleHex::getDistance(from, hex)) > u.speed || !canStand(unit, hex))
					continue;
				int room = 1000;
				for(const auto & enemy : units)
				{
					if(!enemy.alive() || enemy.side == u.side || (enemy.shooter && enemy.shots > 0))
						continue;
					room = std::min<int>(room, static_cast<int>(BattleHex::getDistance(enemy.pos, hex)) - (enemy.canMove ? enemy.speed : 0));
				}
				most = std::max(most, room);
			}
			return most;
		};
		if(u.canMove)
		{
			reachable(unit, dist);
			for(int e = 0; e < static_cast<int>(units.size()); ++e)
			{
				const auto & enemy = units[e];
				if(!enemy.alive() || enemy.side == u.side)
					continue;
				if(enemy.active && enemy.retaliationsLeft > 0 && !u.blocksRetaliation)
				{
					const double dealt = damage->melee(unit, e) * u.count * u.meleeAttacks;
					const double left = enemy.totalHP() - dealt;
					if(left > 0 && damage->meleeHigh(e, unit) * std::ceil(left / enemy.maxHP) >= u.firstHP)
						continue;
				}
				const double value = meleeTradeValue(unit, e);
				if(value <= 0 || value < bestValue || (value == bestValue && !foresight))
					continue;
				for(const auto & around : battle::Unit::getSurroundingHexes(enemy.pos, enemy.doubleWide, enemy.side))
				{
					std::array<BattleHex, 3> heads = {around, BattleHex(), BattleHex()};
					if(u.doubleWide)
					{
						if(around.getX() > 0)
							heads[1] = BattleHex(around.getX() - 1, around.getY());
						if(around.getX() < GameConstants::BFIELD_WIDTH - 1)
							heads[2] = BattleHex(around.getX() + 1, around.getY());
					}
					for(const auto & head : heads)
					{
						if(!head.isValid() || dist[head.toInt()] < 0 || !adjacent(unit, head, e))
							continue;
						if(threatened(u.returnsAfterStrike ? u.pos : head))
							continue;
						const int escape = foresight ? escapeFrom(head) : 0;
						if(value == bestValue && bestTarget >= 0 && escape <= bestEscape)
							continue;
						bestValue = value;
						bestTarget = e;
						bestFrom = head;
						bestEscape = escape;
					}
				}
			}
		}
		if(bestTarget >= 0)
		{
			out = {SimActionType::ATTACK, bestTarget, bestFrom};
			return KiteStep::ACT;
		}
		// Troops nothing strikes back at, with nothing in reach to strike: close in - to where the enemy
		// cannot reach them with its next move either. There they wait again in the next round, and
		// strike when it has moved. (Running further would keep the two apart for good.)
		if((kiteWith & 2) && kiteStriker(unit) && !canShoot(unit))
		{
			std::bitset<FIELD_SIZE> next;
			std::array<int8_t, FIELD_SIZE> theirs;
			for(int e = 0; e < static_cast<int>(units.size()); ++e)
			{
				const auto & enemy = units[e];
				if(!enemy.alive() || enemy.side == u.side || canShoot(e))
					continue;
				reachableWithin(e, enemy.canMove ? enemy.speed : 0, theirs);
				for(int h = 0; h < FIELD_SIZE; ++h)
				{
					if(theirs[h] < 0)
						continue;
					for(const auto & part : battle::Unit::getHexes(BattleHex(h), enemy.doubleWide, enemy.side))
					{
						for(const auto & beside : part.getNeighbouringTiles())
							if(beside.isValid())
								next.set(beside.toInt());
					}
				}
			}
			BattleHex near;
			int nearGap = std::numeric_limits<int>::max();
			int nearWay = 0;
			for(int h = 0; h < FIELD_SIZE; ++h)
			{
				const BattleHex hex(h);
				if(dist[h] < 0 || threatened(hex))
					continue;
				bool reached = false;
				for(const auto & part : battle::Unit::getHexes(hex, u.doubleWide, u.side))
					reached = reached || (part.isValid() && next.test(part.toInt()));
				if(reached)
					continue;
				int gap = std::numeric_limits<int>::max();
				for(const auto & enemy : units)
				{
					if(enemy.alive() && enemy.side != u.side)
						gap = std::min<int>(gap, BattleHex::getDistance(enemy.pos, hex));
				}
				if(gap < nearGap || (gap == nearGap && dist[h] < nearWay))
				{
					nearGap = gap;
					nearWay = dist[h];
					near = hex;
				}
			}
			if(near.isValid())
			{
				if(near == u.pos)
					out = {SimActionType::DEFEND, -1, BattleHex()};
				else
					out = {SimActionType::MOVE, -1, near};
				return KiteStep::ACT;
			}
		}
		// Nothing to strike: the turn is free for getting away from where the enemy comes next. (Late
		// in a round and early in the next we move twice while it moves once - that is how troops
		// little faster than their pursuers get around them.)
		const auto roomNext = [&](const BattleHex & at)
		{
			int room = 1000;
			for(const auto & enemy : units)
			{
				if(!enemy.alive() || enemy.side == u.side || (enemy.shooter && enemy.shots > 0))
					continue;
				room = std::min<int>(room, static_cast<int>(BattleHex::getDistance(enemy.pos, at)) - (enemy.canMove ? enemy.speed : 0));
			}
			return room;
		};
		BattleHex away;
		int awayRoom = roomNext(u.pos);
		int awayWay = 0;
		if(u.canMove)
		{
			for(int h = 0; h < FIELD_SIZE; ++h)
			{
				if(dist[h] <= 0 || threatened(BattleHex(h)))
					continue;
				const int room = roomNext(BattleHex(h));
				if(room > awayRoom || (away.isValid() && room == awayRoom && dist[h] < awayWay))
				{
					awayRoom = room;
					awayWay = dist[h];
					away = BattleHex(h);
				}
			}
		}
		if(away.isValid())
			out = {SimActionType::MOVE, -1, away};
		else
			out = {SimActionType::DEFEND, -1, BattleHex()};
		return KiteStep::ACT;
	}

	// out of reach: the hex with the most room to spare
	BattleHex best;
	int bestRoom = std::numeric_limits<int>::min();
	int bestWay = 0;
	if(u.canMove)
	{
		reachable(unit, dist);
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			const BattleHex hex(h);
			if(dist[h] <= 0 || threatened(hex))
				continue;
			int room = 1000;
			for(const auto & [e, range] : chasers)
				room = std::min<int>(room, static_cast<int>(BattleHex::getDistance(units[e].pos, hex)) - range);
			if(room > bestRoom || (room == bestRoom && dist[h] < bestWay))
			{
				bestRoom = room;
				bestWay = dist[h];
				best = hex;
			}
		}
	}
	// No hex leaves room enough to wait out the enemy's next move: then the flight is chosen two
	// moves ahead - wherever the pursuers go now, which hex lets us get away from them for good with
	// the move after? Pursuers that hold the middle of the field keep a flyer on the run for ever
	// otherwise, and a walker that takes the roomiest hex each time ends in a corner. (For troops
	// that strike and are gone, and for the decision itself with kiteDeep; the second move is taken
	// as the crow flies.)
	if((kiteDeep || ((kiteWith & 2) && kiteStriker(unit))) && best.isValid() && !chasers.empty())
	{
		int need = 0;
		for(const auto & [e, range] : chasers)
			need = std::max(need, (units[e].canMove ? units[e].speed : 0) + 2);
		if(bestRoom < need)
		{
			std::vector<int> standable;
			for(int h = 0; h < FIELD_SIZE; ++h)
				if(canStand(unit, BattleHex(h)))
					standable.push_back(h);
			std::vector<std::vector<int>> replies(chasers.size());
			std::array<int8_t, FIELD_SIZE> theirs;
			for(size_t c = 0; c < chasers.size(); ++c)
			{
				reachableWithin(chasers[c].first, chasers[c].second, theirs);
				for(int h = 0; h < FIELD_SIZE; ++h)
					if(theirs[h] >= 0)
						replies[c].push_back(h);
			}
			BattleHex deep;
			int deepValue = std::numeric_limits<int>::min();
			int deepRoom = std::numeric_limits<int>::min();
			for(int h = 0; h < FIELD_SIZE; ++h)
			{
				const BattleHex hex(h);
				if(dist[h] <= 0 || threatened(hex))
					continue;
				int room = 1000;
				for(const auto & [e, range] : chasers)
					room = std::min<int>(room, static_cast<int>(BattleHex::getDistance(units[e].pos, hex)) - range);
				int worst = std::numeric_limits<int>::max();
				for(size_t c = 0; c < chasers.size() && worst >= deepValue; ++c)
				{
					const auto & enemy = units[chasers[c].first];
					const int speed = enemy.canMove ? enemy.speed : 0;
					const int good = speed + 2;
					const int touch = speed + 1 + (enemy.doubleWide ? 1 : 0) + (u.doubleWide ? 1 : 0);
					for(int reply : replies[c])
					{
						const BattleHex there(reply);
						int value;
						if(static_cast<int>(BattleHex::getDistance(there, hex)) > touch)
							value = good + 1; // it cannot reach us from there: we wait in the next round
						else
						{
							value = std::numeric_limits<int>::min();
							for(int again : standable)
							{
								const BattleHex then(again);
								if(static_cast<int>(BattleHex::getDistance(hex, then)) > u.speed)
									continue;
								value = std::max<int>(value, static_cast<int>(BattleHex::getDistance(there, then)) - speed - (enemy.doubleWide ? 1 : 0) - (u.doubleWide ? 1 : 0));
								if(value >= good)
									break;
							}
							value = std::min(value, good);
						}
						worst = std::min(worst, value);
						if(worst < deepValue)
							break;
					}
				}
				if(worst > deepValue || (worst == deepValue && room > deepRoom))
				{
					deepValue = worst;
					deepRoom = room;
					deep = hex;
				}
			}
			if(deep.isValid())
				best = deep;
		}
	}
	if(best.isValid())
	{
		out = {SimActionType::MOVE, -1, best};
		return KiteStep::ACT;
	}
	return KiteStep::OVER; // cornered
}

bool SimState::adjacent(int a, BattleHex aPos, int b) const
{
	const auto & ub = units[b];
	if(aPos.isValid() && ub.pos.isValid())
	{
		const auto & field = hexes();
		const auto & near = field.around[!ub.doubleWide ? 0 : ub.side == BattleSide::DEFENDER ? 2 : 1][ub.pos.toInt()];
		const int h = aPos.toInt();
		if(near.test(h))
			return true;
		if(!units[a].doubleWide)
			return false;
		const int second = field.tail[units[a].side == BattleSide::DEFENDER ? 1 : 0][h];
		return second >= 0 && near.test(second);
	}
	const auto & around = battle::Unit::getSurroundingHexes(ub.pos, ub.doubleWide, ub.side);
	for(const auto & h : battle::Unit::getHexes(aPos, units[a].doubleWide, units[a].side))
		if(around.contains(h))
			return true;
	return false;
}

bool SimState::isBlocked(int unit) const
{
	const auto & u = units[unit];
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		const auto & e = units[i];
		if(e.alive() && e.side != u.side && adjacent(unit, u.pos, i))
			return true;
	}
	return false;
}

bool SimState::canShoot(int unit) const
{
	const auto & u = units[unit];
	return u.shooter && u.shots > 0 && (u.freeShooting || !isBlocked(unit));
}

bool SimState::shotIsFar(int attacker, int target) const
{
	// the engine's rule: no range penalty if any hex of the target is within range
	const auto & t = units[target];
	// a siege: the besieger's shot from outside the walls at a unit behind them counts half as well (one penalty
	// where the engine would lay both on a far shot)
	const auto & a = units[attacker];
	if(wallHex[0] >= 0 && a.side == BattleSide::ATTACKER && !a.noWallPenalty && a.pos.isValid() && t.pos.isValid()
		&& a.pos.toInt() < wallHex[a.pos.getY()] && t.pos.toInt() > wallHex[t.pos.getY()])
		return true;
	for(const auto & hex : battle::Unit::getHexes(t.pos, t.doubleWide, t.side))
		if(BattleHex::getDistance(units[attacker].pos, hex) <= GameConstants::BATTLE_SHOOTING_PENALTY_DISTANCE)
			return false;
	return true;
}

// ------------------------------------------------------------------ actions

void SimState::place(int unit, BattleHex at)
{
	units[unit].pos = at;
	if(!units[unit].alive())
		return;
	for(const auto & h : battle::Unit::getHexes(at, units[unit].doubleWide, units[unit].side))
		if(h.isValid())
			occupant[h.toInt()] = static_cast<int16_t>(unit);
}

void SimState::lift(int unit)
{
	for(const auto & h : battle::Unit::getHexes(units[unit].pos, units[unit].doubleWide, units[unit].side))
		if(h.isValid() && occupant[h.toInt()] == unit)
			occupant[h.toInt()] = gate[h.toInt()] ? -3 : -1;
}

int64_t SimState::dealDamage(int target, double amount)
{
	// a target that has lost defence (acid, disease) suffers more
	return removeHealth(target, amount * (1.0 + SKILL_POINT * units[target].defenceLost));
}

int64_t SimState::removeHealth(int target, double amount)
{
	auto & t = units[target];
	const int64_t before = t.totalHP();
	int64_t total = before - static_cast<int64_t>(std::llround(amount));
	if(total <= 0)
	{
		lift(target);
		t.count = 0;
		t.firstHP = 0;
		return before;
	}
	t.count = static_cast<int>((total + t.maxHP - 1) / t.maxHP);
	t.firstHP = static_cast<int>(total - static_cast<int64_t>(t.count - 1) * t.maxHP);
	return before - total;
}

void SimState::heal(int unit, double amount)
{
	auto & u = units[unit];
	if(!u.alive() || amount <= 0)
		return;
	const int64_t limit = static_cast<int64_t>(std::max(u.baseCount, u.count)) * u.maxHP;
	const int64_t total = std::min(limit, u.totalHP() + static_cast<int64_t>(std::llround(amount)));
	u.count = static_cast<int>((total + u.maxHP - 1) / u.maxHP);
	u.firstHP = static_cast<int>(total - static_cast<int64_t>(u.count - 1) * u.maxHP);
}

double SimState::damageRoll(const SimUnit & attacker, bool ranged)
{
	// The game rolls a number between the lowest and the highest damage for each creature of a stack of
	// up to ten; for a larger stack it rolls ten and scales the sum. The average of that many rolls,
	// as a factor on the damage the simulator counts (which is the middle of the span).
	const double lo = ranged ? attacker.minDamageRanged : attacker.minDamage;
	const double hi = std::max<double>(lo, attacker.maxDamage);
	if(hi <= lo || lo + hi <= 0)
		return 1.0;
	const int rolls = std::clamp(attacker.count, 1, 10);
	double sum = 0;
	for(int i = 0; i < rolls; ++i)
	{
		noiseState ^= noiseState >> 12;
		noiseState ^= noiseState << 25;
		noiseState ^= noiseState >> 27;
		sum += static_cast<double>((noiseState * 0x2545F4914F6CDD1DULL) >> 11) * (1.0 / 9007199254740992.0);
	}
	return (lo + (hi - lo) * sum / rolls) / (0.5 * (lo + hi));
}

void SimState::strike(int attacker, int target, bool ranged, int chargeHexes, bool ownTurn, int64_t firstHit)
{
	const SimUnit a = units[attacker]; // copy: fire shield may hurt the attacker while we still need its numbers
	units[target].active = true; // blindness, paralysis and petrification end when the unit is attacked
	units[target].stunned = 0;
	// what the attacker itself suffers: put out of action in part (it strikes less, also back), cursed, weakened
	const double able = 1.0 - std::min(1.0, a.stunned);
	const double sapped = std::max(0.3, 1.0 - SKILL_POINT * a.attackLost) * (1.0 - a.cursed * (1.0 - a.lowDamage));
	// (rollDamage) one roll per blow, for every unit it hits
	const double turns = (ownTurn ? a.turnFactor : 1.0) * able * sapped * (noiseState ? damageRoll(a, ranged) : 1.0);
	auto physical = [&](int victim, double amount)
	{
		// The estimate for the first physical hit already includes the
		// current stack count and defence. Roll no dice in the search.
		if(victim == target && firstHit >= 0)
			return removeHealth(victim, static_cast<double>(firstHit));
		return dealDamage(victim, amount * damage->stanceFactor(attacker, victim, ranged, units[victim].defendingNow));
	};
	if(ranged)
	{
		const bool far = shotIsFar(attacker, target);
		if(a.areaShot)
		{
			// the burst hits everything around the target as well - our own troops included
			std::array<int, 8> around{};
			int aroundCount = 0;
			burstVictims(attacker, target, around, aroundCount);
			for(int i = 0; i < aroundCount; ++i)
			{
				units[around[i]].active = true;
				physical(around[i], damage->ranged(attacker, around[i], far) * a.count * a.rangedFactor * turns);
			}
		}
		physical(target, damage->ranged(attacker, target, far) * a.count * a.rangedFactor * turns);
		afterHit(attacker, target, true, able, far);
		return;
	}

	const double factor = a.meleeFactor * turns;
	int64_t dealtToLiving = 0;
	double burn = 0;
	auto hit = [&](int victim, double amount)
	{
		const bool wasLiving = units[victim].living;
		const double shield = units[victim].fireShield;
		const int64_t dealt = physical(victim, amount);
		if(wasLiving)
			dealtToLiving += dealt;
		burn += shield * dealt;
	};
	if(a.attacksAllAdjacent)
	{
		for(int i = 0; i < static_cast<int>(units.size()); ++i)
		{
			if(i != target && units[i].alive() && units[i].side != a.side && adjacent(attacker, a.pos, i))
				hit(i, damage->melee(attacker, i) * a.count * factor);
		}
	}
	if(a.extraCount > 0)
	{
		// breath and further heads: whoever stands on the hexes they reach
		std::array<int, 8> further{};
		int furtherCount = 0;
		extraVictims(attacker, target, further, furtherCount);
		for(int i = 0; i < furtherCount; ++i)
		{
			units[further[i]].active = true;
			hit(further[i], damage->melee(attacker, further[i]) * a.count * factor);
		}
	}
	hit(target, (damage->melee(attacker, target) + damage->chargeStep(attacker, target) * chargeHexes) * a.count * factor);

	if(a.lifeDrain > 0 && dealtToLiving > 0)
		heal(attacker, a.lifeDrain * dealtToLiving);
	if(burn > 0 && !a.fireImmune && units[attacker].alive())
		removeHealth(attacker, burn);
	afterHit(attacker, target, false, able);
}

void SimState::afterHit(int attacker, int target, bool ranged, double share, bool far)
{
	const SimUnit a = units[attacker];
	if(!a.alive() || !units[target].alive() || share <= 0)
		return;
	const int kind = ranged ? 1 : 0;
	// death stare: whole creatures, whatever they are worth - the reason not to walk an archangel into gorgons
	const double stare = a.stare[ranged && far ? 2 : kind];
	// (the stare of the gorgons spares what is not of flesh; an accurate shot spares nothing)
	if(stare > 0 && (ranged || units[target].flesh))
		removeHealth(target, share * stareKills(a.count, stare) * units[target].maxHP);
	if(units[target].alive() && a.bolt[kind] > 0 && !units[target].magicImmune)
		removeHealth(target, share * a.bolt[kind] * a.count);
	if(units[target].alive() && !ranged && a.acid > 0)
		removeHealth(target, share * a.acid * a.count);
	auto & t = units[target];
	if(!t.alive())
		return;
	// what the target suffers from now on
	if(!t.magicImmune)
	{
		const double stun = 1.0 - (1.0 - a.stun[kind]) * (1.0 - (t.mindImmune ? 0.0 : a.stunMind[kind]));
		t.stunned = std::min(1.0, t.stunned + share * stun);
		t.cursed = t.living ? 1.0 - (1.0 - t.cursed) * (1.0 - share * a.curse[kind]) : t.cursed;
		t.attackLost = std::min(12.0, t.attackLost + share * a.sapAttack[kind]);
		if(t.flesh && a.ageing[kind] > 0)
		{
			// aged or poisoned: the creatures stay, each has less health - the stack dies sooner, its worth is unchanged
			t.afflicted = 1.0 - (1.0 - t.afflicted) * (1.0 - share * a.ageing[kind]);
			const int left = std::max(1, static_cast<int>(std::lround(t.fullHP * (1.0 - a.ageDepth * t.afflicted))));
			if(left < t.maxHP)
			{
				t.maxHP = left;
				t.firstHP = std::min(t.firstHP, left);
			}
		}
	}
	t.defenceLost = std::min(15.0, t.defenceLost + share * a.sapDefence[kind]);
}

void SimState::extraVictims(int attacker, int target, std::array<int, 8> & out, int & count) const
{
	// The same geometry as the game's (CBattleInfoCallback::getPotentiallyAttackableHexes).
	count = 0;
	const SimUnit & a = units[attacker];
	const SimUnit & d = units[target];
	if(a.extraCount == 0 || !a.pos.isValid() || !d.pos.isValid())
		return;
	BattleHex origin = a.pos;
	// a wide attacker whose head does not touch the enemy strikes from its other hex
	if(a.doubleWide && !battle::Unit::getSurroundingHexes(d.pos, d.doubleWide, d.side).contains(origin))
		origin = battle::Unit::occupiedHex(a.pos, true, a.side);
	if(!origin.isValid())
		return;
	auto direction = BattleHex::mutualPosition(origin, d.pos);
	if(d.doubleWide)
	{
		// a wide defender is hit on its far hex whenever that one is in reach
		const BattleHex tail = battle::Unit::occupiedHex(d.pos, true, d.side);
		if(tail.isValid() && BattleHex::mutualPosition(origin, tail) != BattleHex::NONE)
			direction = BattleHex::mutualPosition(origin, tail);
	}
	if(direction == BattleHex::NONE)
		return;
	const auto & own = battle::Unit::getHexes(a.pos, a.doubleWide, a.side);
	for(int i = 0; i < a.extraCount; ++i)
	{
		std::array<BattleHex::EDir, 5> path{};
		int steps = 0;
		for(int left = a.extraPath[i]; left != 0 && steps < 5; left /= 10)
			path[steps++] = static_cast<BattleHex::EDir>((direction + left % 10 - 1) % 6);
		if(steps == 0)
			continue;
		BattleHex hex = origin;
		try
		{
			if(a.doubleWide && own.contains(hex.cloneInDirection(path[0])))
				hex.moveInDirection(direction);
			for(int k = 0; k < steps; ++k)
				hex.moveInDirection(path[k]);
		}
		catch(const std::out_of_range &)
		{
			continue; // off the field
		}
		if(!hex.isValid() || own.contains(hex))
			continue;
		const int victim = occupant[hex.toInt()];
		if(victim < 0 || victim == target || victim == attacker || !units[victim].alive())
			continue;
		const bool friendly = (a.extraFriendly >> i) & 1u;
		if(!friendly && units[victim].side == a.side)
			continue;
		bool known = false;
		for(int k = 0; k < count; ++k)
			known = known || out[k] == victim;
		if(!known && count < static_cast<int>(out.size()))
			out[count++] = victim;
	}
}

void SimState::burstVictims(int attacker, int target, std::array<int, 8> & out, int & count) const
{
	count = 0;
	const SimUnit & a = units[attacker];
	const SimUnit & d = units[target];
	if(!a.areaShot || !d.pos.isValid())
		return;
	// the burst is centred on the hex of the target the shooter aims at: its position
	for(const auto & hex : d.pos.getNeighbouringTiles())
	{
		if(!hex.isValid())
			continue;
		const int victim = occupant[hex.toInt()];
		if(victim < 0 || victim == target || victim == attacker || !units[victim].alive())
			continue;
		const SimUnit & v = units[victim];
		if(v.magicImmune || (a.areaLivingOnly && !v.living) || (a.areaFire && v.fireImmune))
			continue;
		bool known = false;
		for(int k = 0; k < count; ++k)
			known = known || out[k] == victim;
		if(!known && count < static_cast<int>(out.size()))
			out[count++] = victim;
	}
}

void SimState::finishTurn(int unit, bool waited)
{
	auto & u = units[unit];
	if(waited && !u.waited)
		u.waited = true;
	else
	{
		u.acted = true;
		u.stunned = 0; // the action it lost (in part) is this one
	}
	lastMoved = u.side;
}

void SimState::apply(int unit, const SimAction & action, int64_t firstHit)
{
	lastAction = action;
	auto & u = units[unit];
	if(watchWait == unit)
	{
		if(u.waited)
			afterWait = action.type;
		watchWait = -1;
	}
	switch(action.type)
	{
	case SimActionType::MOVE:
		if(action.hex.isValid() && action.hex != u.pos)
		{
			const bool wet = wades(unit, action.hex);
			lift(unit);
			place(unit, action.hex);
			if(wet)
				removeHealth(unit, switches.moatDamage);
		}
		finishTurn(unit, false);
		break;

	case SimActionType::ATTACK:
	{
		const BattleHex origin = u.pos;
		int chargeHexes = 0;
		if(action.hex.isValid() && action.hex != u.pos && stoppedAt(unit, action.hex))
		{
			// the walk ends on Quicksand (or in a moat): the unit stands there and does not strike
			const bool wet = wades(unit, action.hex);
			lift(unit);
			place(unit, action.hex);
			if(wet)
				removeHealth(unit, switches.moatDamage);
			finishTurn(unit, false);
			break;
		}
		if(action.hex.isValid() && action.hex != u.pos)
		{
			if(damage->chargeStep(unit, action.target) > 0)
			{
				// jousting: the bonus grows with every hex walked
				std::array<int8_t, FIELD_SIZE> dist;
				reachable(unit, dist);
				chargeHexes = std::max<int>(0, dist[action.hex.toInt()]);
			}
			lift(unit);
			place(unit, action.hex);
		}
		int target = action.target;
		if(counterWatch && counterWatch->target == target && counterWatch->attacker < 0
			&& units[target].retaliationsLeft && !u.blocksRetaliation)
		{
			// Include a lethal first blow. Lower damage could leave a reply.
			counterWatch->attacker = unit;
			counterWatch->charge = chargeHexes;
			counterWatch->health = units[target].totalHP();
			counterWatch->attackerHealth = u.totalHP();
			counterWatch->from = u.pos;
		}
		for(int strikeNo = 0; strikeNo < units[unit].meleeAttacks; ++strikeNo)
		{
			if(!units[unit].alive() || !units[target].alive())
				break;
			strike(unit, target, false, strikeNo == 0 ? chargeHexes : 0, true, strikeNo == 0 ? firstHit : -1);
			auto & t = units[target];
			if(t.alive() && units[unit].alive() && t.retaliationsLeft > 0 && !units[unit].blocksRetaliation)
			{
				strike(target, unit, false);
				t.retaliationsLeft--;
			}
		}
		if(units[unit].alive() && units[unit].returnsAfterStrike && origin.isValid() && origin != units[unit].pos)
		{
			lift(unit);
			place(unit, origin);
		}
		finishTurn(unit, false);
		break;
	}

	case SimActionType::SHOOT:
		for(int shot = 0; shot < units[unit].rangedAttacks; ++shot)
			if(units[action.target].alive())
				strike(unit, action.target, true, 0, true, shot == 0 ? firstHit : -1);
		units[unit].shots = std::max(0, units[unit].shots - 1);
		finishTurn(unit, false);
		if(units[unit].alive() && standsInMoat(unit))
			removeHealth(unit, switches.moatDamage);
		break;

	case SimActionType::WAIT:
		finishTurn(unit, !u.waited);
		if(standsInMoat(unit)) // (the engine: who waits, defends or shoots in the moat is hurt again; a blow from there is free)
			removeHealth(unit, switches.moatDamage);
		break;

	case SimActionType::DEFEND:
		u.defendingNow = true;
		finishTurn(unit, false);
		if(standsInMoat(unit))
			removeHealth(unit, switches.moatDamage);
		break;
	}
}

void SimState::applyOutcome(int unit, const AttackOutcome & outcome)
{
	auto & u = units[unit];
	const int64_t hpBefore = u.totalHP();
	const int64_t targetBefore = outcome.target >= 0 ? units[outcome.target].totalHP() : 0;

	if(!outcome.shooting && !u.returnsAfterStrike && outcome.from.isValid() && outcome.from != u.pos)
	{
		lift(unit);
		place(unit, outcome.from);
	}

	for(const auto & [index, count, firstHP] : outcome.affected)
	{
		if(index < 0 || index == unit)
			continue;
		auto & t = units[index];
		if(count <= 0)
		{
			lift(index);
			t.count = 0;
			t.firstHP = 0;
		}
		else
		{
			t.count = count;
			t.firstHP = firstHP;
		}
	}

	u.count = outcome.attackerCount;
	u.firstHP = outcome.attackerFirstHP;
	if(u.count <= 0)
	{
		lift(unit);
		u.count = 0;
	}
	if(!outcome.shooting && outcome.target >= 0 && u.alive())
	{
		// abilities the engine-based evaluation leaves out
		const auto & t = units[outcome.target];
		const int64_t dealt = std::max<int64_t>(0, targetBefore - t.totalHP());
		if(u.lifeDrain > 0 && t.living)
			heal(unit, u.lifeDrain * dealt);
		if(t.fireShield > 0 && !u.fireImmune)
			removeHealth(unit, t.fireShield * dealt);
	}
	if(outcome.target >= 0 && u.alive() && units[outcome.target].alive())
	{
		// what the hit does beyond its damage - and what the blow struck back does to us
		const bool struckBack = !outcome.shooting && u.totalHP() < hpBefore;
		afterHit(unit, outcome.target, outcome.shooting, 1.0, outcome.shooting && shotIsFar(unit, outcome.target));
		if(struckBack && units[unit].alive() && units[outcome.target].alive())
			afterHit(outcome.target, unit, false, 1.0);
	}

	if(outcome.shooting)
		u.shots = std::max(0, u.shots - 1);
	else if(outcome.target >= 0 && units[outcome.target].alive() && u.totalHP() < hpBefore && units[outcome.target].retaliationsLeft > 0)
		units[outcome.target].retaliationsLeft--;

	finishTurn(unit, false);
}

// ------------------------------------------------------------------ default policy

double SimState::meleeTradeValue(int attacker, int target) const
{
	const auto & a = units[attacker];
	const auto & t = units[target];
	if(a.sequentialMelee && a.meleeAttacks > 1 && t.retaliationsLeft && !a.blocksRetaliation)
	{
		// Raiders take the retaliation after the first hit. Only the survivors
		// deliver the second, even when two full hits would kill the defender.
		double own = a.totalHP();
		double enemy = t.totalHP();
		for(int hit = 0; hit < a.meleeAttacks && own > 0 && enemy > 0; ++hit)
		{
			enemy = std::max(0.0, enemy - damage->melee(attacker, target) * std::ceil(own / a.maxHP));
			if(hit < t.retaliationsLeft && enemy > 0)
				own = std::max(0.0, own - damage->melee(target, attacker) * std::ceil(enemy / t.maxHP));
		}
		return (t.totalHP() - enemy) / t.maxHP * t.value - (a.totalHP() - own) / a.maxHP * a.value;
	}
	double dealt = std::min<double>(t.totalHP(), damage->melee(attacker, target) * a.count * a.meleeAttacks);
	double gain = dealt / t.maxHP * t.value;

	double remaining = t.totalHP() - dealt;
	double loss = 0;
	if(remaining > 0 && t.retaliationsLeft > 0 && !a.blocksRetaliation)
	{
		double targetCount = std::ceil(remaining / t.maxHP);
		double ret = std::min<double>(a.totalHP(), damage->melee(target, attacker) * targetCount);
		loss = ret / a.maxHP * a.value;
	}
	return gain - loss;
}

double SimState::shotValue(int attacker, int target) const
{
	const auto & a = units[attacker];
	const auto & t = units[target];
	const bool far = shotIsFar(attacker, target);
	double dealt = std::min<double>(t.totalHP(), damage->ranged(attacker, target, far) * a.count * a.rangedAttacks);
	double value = dealt / t.maxHP * t.value;
	if(a.areaShot)
	{
		// a bursting shot: what else it hits counts too - for us when it is theirs, against us when it is ours
		std::array<int, 8> around{};
		int aroundCount = 0;
		burstVictims(attacker, target, around, aroundCount);
		for(int i = 0; i < aroundCount; ++i)
		{
			const auto & v = units[around[i]];
			const double burst = std::min<double>(v.totalHP(), damage->ranged(attacker, around[i], far) * a.count * a.rangedAttacks) / v.maxHP * v.value;
			value += v.side == a.side ? -burst : burst;
		}
	}
	return value;
}

bool SimState::hasAttack(int unit) const
{
	const auto & u = units[unit];
	if(canShoot(unit))
		return true;
	if(!u.canMove && !u.alive())
		return false;
	std::array<int8_t, FIELD_SIZE> dist;
	reachable(unit, dist);
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		const auto & e = units[i];
		if(!e.alive() || e.side == u.side)
			continue;
		for(const auto & around : battle::Unit::getSurroundingHexes(e.pos, e.doubleWide, e.side))
		{
			std::array<BattleHex, 3> heads = {around, BattleHex(), BattleHex()};
			if(u.doubleWide)
			{
				if(around.getX() > 0)
					heads[1] = BattleHex(around.getX() - 1, around.getY());
				if(around.getX() < GameConstants::BFIELD_WIDTH - 1)
					heads[2] = BattleHex(around.getX() + 1, around.getY());
			}
			for(const auto & head : heads)
			{
				if(head.isValid() && dist[head.toInt()] >= 0 && adjacent(unit, head, i))
					return true;
			}
		}
	}
	return false;
}

double SimState::damageReduce(int attacker, int victim, double dealt) const
{
	const auto & v = units[victim];
	const int64_t maxHP = std::max(1, v.maxHP);
	const int64_t damageDealt = std::min<int64_t>(static_cast<int64_t>(dealt), v.totalHP());
	if(damageDealt <= 0)
		return 0;
	// the victim's damage against the attacker, per creature: by shot if it can shoot from where it stands
	const double perCreature = canShoot(victim) ? damage->ranged(victim, attacker, shotIsFar(victim, attacker)) * units[victim].rangedAttacks
		: damage->melee(victim, attacker);
	auto hpFunction = [maxHP](double start, double end)
	{
		const double ratioStart = start / maxHP;
		const double ratioEnd = end / maxHP;
		return (0.666666 * (4 - ratioStart - ratioEnd)) * (ratioStart - ratioEnd) / 2;
	};
	const int64_t killed = damageDealt / maxHP + (damageDealt % maxHP >= v.firstHP ? 1 : 0);
	const int64_t exceeding = damageDealt % maxHP;
	double hpValue = static_cast<double>(damageDealt / maxHP);
	if(v.firstHP >= exceeding)
		hpValue += hpFunction(v.firstHP, v.firstHP - exceeding);
	else
	{
		hpValue += hpFunction(v.firstHP, 0);
		hpValue += hpFunction(maxHP, maxHP + v.firstHP - exceeding);
	}
	return perCreature * (killed * 0.5 + hpValue * 0.5);
}

double SimState::guardShotValue(int attacker, int target) const
{
	const auto & a = units[attacker];
	const bool far = shotIsFar(attacker, target);
	return damageReduce(attacker, target, damage->ranged(attacker, target, far) * a.count * a.rangedAttacks);
}

double SimState::guardMeleeValue(int attacker, int target, BattleHex from) const
{
	const auto & a = units[attacker];
	const auto & t = units[target];
	const double dealt = std::min<double>(t.totalHP(), damage->melee(attacker, target) * a.count * a.meleeAttacks);
	double value = damageReduce(attacker, target, dealt);
	const double remaining = t.totalHP() - dealt;
	if(remaining > 0 && t.retaliationsLeft > 0 && !a.blocksRetaliation)
	{
		const double targetCount = std::ceil(remaining / t.maxHP);
		value -= damageReduce(target, attacker, damage->melee(target, attacker) * targetCount);
	}
	// what the enemy's shooters next to that hex lose when they cannot shoot any more
	if(from.isValid())
	{
		for(int i = 0; i < static_cast<int>(units.size()); ++i)
		{
			const auto & s = units[i];
			if(!s.alive() || s.side == a.side || !canShoot(i) || !adjacent(attacker, from, i))
				continue;
			const double shot = damage->ranged(i, attacker, false) * s.count * s.rangedAttacks;
			const double hit = damage->melee(i, attacker) * s.count;
			value += std::max(0.0, shot - hit + 1);
		}
	}
	return value;
}

int SimState::anchorOf(BattleSide side) const
{
	int best = -1;
	double bestValue = 0;
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		const auto & u = units[i];
		if(!u.alive() || u.side != side || !u.shooter || u.shots <= 0)
			continue;
		const double value = u.remainingValue();
		if(value > bestValue)
		{
			bestValue = value;
			best = i;
		}
	}
	return best;
}

BattleHex SimState::rallyHex(int unit) const
{
	const auto & u = units[unit];
	const int anchor = anchorOf(u.side);
	if(anchor < 0 || anchor == unit || !u.canMove)
		return BattleHex();
	const BattleHex centre = units[anchor].pos;
	if(BattleHex::getDistance(u.pos, centre) <= 1)
		return BattleHex(); // stands there already
	// where the enemy comes from: the middle of its troops
	double ex = 0;
	double ey = 0;
	int enemies = 0;
	for(const auto & e : units)
	{
		if(e.alive() && e.side != u.side)
		{
			ex += e.pos.getX();
			ey += e.pos.getY();
			++enemies;
		}
	}
	if(!enemies)
		return BattleHex();
	ex /= enemies;
	ey /= enemies;
	std::array<int8_t, FIELD_SIZE> dist;
	reachable(unit, dist);
	BattleHex best;
	double bestScore = 1e18;
	for(int h = 0; h < FIELD_SIZE; ++h)
	{
		if(dist[h] < 0)
			continue;
		const BattleHex hex(h);
		const int toAnchor = BattleHex::getDistance(hex, centre);
		if(toAnchor < 1)
			continue;
		// next to the anchor first; among those hexes the one nearest to the enemy
		const double score = 100.0 * toAnchor + std::abs(hex.getX() - ex) + 0.5 * std::abs(hex.getY() - ey);
		if(score < bestScore)
		{
			bestScore = score;
			best = hex;
		}
	}
	if(best.isValid() && BattleHex::getDistance(best, centre) >= BattleHex::getDistance(u.pos, centre))
		return BattleHex(); // no closer than where it stands
	return best;
}

bool SimState::huntAction(int unit, SimAction & out) const
{
	const auto & u = units[unit];
	if(!u.canMove)
		return false;
	const auto & field = hexes();
	const int n = static_cast<int>(units.size());
	std::array<int8_t, FIELD_SIZE> dist;
	reachable(unit, dist);
	const auto crowd = [&](const BattleHex & at, int but)
	{
		int near = 0;
		for(int k = 0; k < n; ++k)
			near += k != but && units[k].alive() && units[k].side != u.side && adjacent(unit, at, k);
		return near;
	};

	// whom: the one that shoots hardest; one that somebody of ours holds already counts half
	int prey = -1;
	double preyWorth = 0;
	int struck = -1;
	double struckWorth = 0;
	BattleHex struckFrom;
	for(int i = 0; i < n; ++i)
	{
		const auto & e = units[i];
		if(!e.alive() || e.side == u.side || !e.shooter || e.shots <= 0 || !e.pos.isAvailable())
			continue;
		const double worth = e.remainingValue() * (isBlocked(i) && !adjacent(unit, u.pos, i) ? 0.5 : 1.0);
		if(worth > preyWorth)
		{
			preyWorth = worth;
			prey = i;
		}
		if(worth <= struckWorth)
			continue;
		int bestRank = std::numeric_limits<int>::max();
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			if(dist[h] < 0 || !adjacent(unit, BattleHex(h), i) || (h != u.pos.toInt() && stoppedAt(unit, BattleHex(h))))
				continue;
			const int rank = crowd(BattleHex(h), i) * 64 + dist[h];
			if(rank < bestRank)
			{
				bestRank = rank;
				struck = i;
				struckWorth = worth;
				struckFrom = BattleHex(h);
			}
		}
	}
	if(struck >= 0)
	{
		out = {SimActionType::ATTACK, struck, struckFrom};
		return true;
	}
	if(prey < 0)
		return false;

	const auto turnsToKill = [&](int e)
	{
		const double blow = std::max(1.0, static_cast<double>(damage->melee(unit, e)) * u.count * u.meleeAttacks);
		return std::clamp(static_cast<int>(std::ceil(units[e].totalHP() / blow)), 1, 6);
	};
	const auto best = [&](const auto & left)
	{
		int to = u.pos.toInt();
		for(int h = 0; h < FIELD_SIZE; ++h)
			if(dist[h] >= 0 && left(h) < left(to))
				to = h;
		return to;
	};
	int to = -1;
	int blocker = -1;
	if(u.flying)
	{
		// a free place next to it, with as few of its friends around as possible; without any, whoever dies first makes room
		int place = -1;
		int bestRank = std::numeric_limits<int>::max();
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			if(!adjacent(unit, BattleHex(h), prey) || !canStand(unit, BattleHex(h)))
				continue;
			const int rank = 4 * crowd(BattleHex(h), prey) + field.distance[u.pos.toInt()][h];
			if(rank < bestRank)
			{
				bestRank = rank;
				place = h;
			}
		}
		if(place < 0)
		{
			for(int i = 0; i < n; ++i)
				if(units[i].alive() && units[i].side != u.side && i != prey && units[i].pos.isAvailable() && adjacent(prey, units[prey].pos, i)
					&& (blocker < 0 || turnsToKill(i) < turnsToKill(blocker)))
					blocker = i;
			if(blocker < 0)
				return false;
			place = units[blocker].pos.toInt();
		}
		to = best([&](int h) { return static_cast<int>(field.distance[h][place]); });
	}
	else
	{
		// on foot: a step costs one, a step onto one of ours two, onto an enemy the turns it takes to cut it down
		std::array<int16_t, FIELD_SIZE> cost;
		std::array<int16_t, FIELD_SIZE> away;
		const auto & second = field.tail[u.side == BattleSide::DEFENDER ? 1 : 0];
		const int turn = std::max(1, u.speed);
		std::array<int16_t, 64> toll;
		for(int i = 0; i < std::min<int>(n, toll.size()); ++i)
			toll[i] = static_cast<int16_t>(i == unit ? 1 : units[i].side == u.side ? 2 : std::min(30, turn * turnsToKill(i)));
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			const int who = occupant[h];
			cost[h] = static_cast<int16_t>(!field.available[h] || !isGround(h, u.side) || who >= static_cast<int>(toll.size()) ? -1 : who < 0 ? 1 : toll[who]);
			if(cost[h] > 0 && stoppers.test(h))
				cost[h] = static_cast<int16_t>(std::min(30, cost[h] + turn));
		}
		const auto step = [&](int h) { return !u.doubleWide || second[h] < 0 ? cost[h] : cost[h] < 0 || cost[second[h]] < 0 ? static_cast<int16_t>(-1) : std::max(cost[h], cost[second[h]]); };
		away.fill(std::numeric_limits<int16_t>::max());
		static thread_local std::array<std::vector<int16_t>, 32> buckets;
		for(auto & bucket : buckets)
			bucket.clear();
		for(const auto & h : battle::Unit::getHexes(units[prey].pos, units[prey].doubleWide, units[prey].side))
			if(h.isAvailable())
			{
				away[h.toInt()] = 0;
				buckets[0].push_back(static_cast<int16_t>(h.toInt()));
			}
		int idle = 0;
		for(int d = 0; idle < static_cast<int>(buckets.size()) && d < 1000; ++d)
		{
			auto & bucket = buckets[d % buckets.size()];
			idle = bucket.empty() ? idle + 1 : 0;
			for(size_t k = 0; k < bucket.size(); ++k)
			{
				const int cur = bucket[k];
				if(away[cur] != d)
					continue;
				const int into = d == 0 ? 1 : step(cur);
				if(into < 0)
					continue;
				for(int j = 0; j < field.nextCount[cur]; ++j)
				{
					const int next = field.next[cur][j];
					if(step(next) < 0 || away[next] <= d + into)
						continue;
					away[next] = static_cast<int16_t>(d + into);
					buckets[(d + into) % buckets.size()].push_back(static_cast<int16_t>(next));
				}
			}
			bucket.clear();
		}
		to = best([&](int h) { return static_cast<int>(away[h]); });
		if(away[to] == std::numeric_limits<int16_t>::max())
			return false;
		for(int j = 0; j < field.nextCount[to] && blocker < 0; ++j)
		{
			const int next = field.next[to][j];
			if(away[next] == std::numeric_limits<int16_t>::max() || away[next] == 0 || away[next] + step(next) != away[to])
				continue;
			for(const int h : {next, u.doubleWide ? static_cast<int>(second[next]) : -1})
				if(h >= 0 && occupant[h] >= 0 && units[occupant[h]].alive() && units[occupant[h]].side != u.side)
					blocker = occupant[h];
		}
	}
	if(blocker >= 0)
	{
		if(adjacent(unit, BattleHex(to), blocker))
		{
			out = {SimActionType::ATTACK, blocker, BattleHex(to)};
			return true;
		}
		int bestRank = std::numeric_limits<int>::max();
		int from = -1;
		for(int h = 0; h < FIELD_SIZE; ++h)
			if(dist[h] >= 0 && adjacent(unit, BattleHex(h), blocker))
				if(const int rank = crowd(BattleHex(h), blocker) * 64 + dist[h]; rank < bestRank)
				{
					bestRank = rank;
					from = h;
				}
		if(from >= 0)
		{
			out = {SimActionType::ATTACK, blocker, BattleHex(from)};
			return true;
		}
	}
	// whoever stands next to where the walk ends is struck in passing, when that pays
	int beside = -1;
	double gain = 0;
	for(int i = 0; i < n; ++i)
		if(units[i].alive() && units[i].side != u.side && adjacent(unit, BattleHex(to), i))
			if(const double value = meleeTradeValue(unit, i); value > gain)
			{
				gain = value;
				beside = i;
			}
	if(beside >= 0)
		out = {SimActionType::ATTACK, beside, BattleHex(to)};
	else if(to != u.pos.toInt())
		out = {SimActionType::MOVE, -1, BattleHex(to)};
	else
		out = {u.waited ? SimActionType::DEFEND : SimActionType::WAIT, -1, BattleHex()};
	return true;
}

void SimState::playDefault(int unit)
{
	const auto & u = units[unit];

	if(guardModel[static_cast<int>(u.side)] > 0 && round <= guardModelLastRound)
	{
		SimAction chosen;
		if(guardAction(*this, unit, guardModel[static_cast<int>(u.side)], chosen))
		{
			apply(unit, chosen);
			return;
		}
	}

	// the stance this unit follows: staying out of reach lasts while it works for everybody
	Stance own = rules ? static_cast<Stance>(rules[unit]) : stance[static_cast<int>(u.side)];
	if(own == Stance::LATE || own == Stance::LATE_ONCE)
	{
		if(!u.waited && (own == Stance::LATE || round <= rulesRound))
		{
			apply(unit, {SimActionType::WAIT, -1, BattleHex()});
			return;
		}
		own = Stance::CHARGE;
	}
	if(own == Stance::KITE)
	{
		auto & over = kiteOver[static_cast<int>(u.side)];
		if(!over)
		{
			SimAction chosen;
			const KiteStep step = kiteAction(unit, chosen);
			if(step == KiteStep::ACT)
			{
				apply(unit, chosen);
				return;
			}
			over = step == KiteStep::OVER;
			if(over && stopAtKiteEnd)
				return; // (the unit has not acted: the caller tries what comes after)
		}
		if(over)
			own = stanceAfterKite[static_cast<int>(u.side)];
	}
	// (drainPlan) the units that drain life go for the enemy, the others hold their ground
	if(own == Stance::DRAIN)
		own = u.lifeDrain > 0 ? Stance::CHARGE : Stance::HOLD;

	if(canShoot(unit))
	{
		int best = -1;
		double bestValue = -1;
		for(int i = 0; i < static_cast<int>(units.size()); ++i)
		{
			if(!units[i].alive() || units[i].side == u.side)
				continue;
			double v = guardValues[static_cast<int>(u.side)] ? guardShotValue(unit, i) : shotValue(unit, i);
			if(earlyBonus > 0 && !units[i].acted && units[i].active)
				v += earlyBonus * std::max(0.0, v);
			if(v > bestValue)
			{
				bestValue = v;
				best = i;
			}
		}
		if(best >= 0)
		{
			apply(unit, {SimActionType::SHOOT, best, BattleHex()});
			return;
		}
	}

	if(!u.canMove)
	{
		apply(unit, {SimActionType::DEFEND, -1, BattleHex()});
		return;
	}

	if(own == Stance::HUNT)
	{
		SimAction chosen;
		if(huntAction(unit, chosen))
		{
			apply(unit, chosen);
			return;
		}
		own = Stance::CHARGE;
	}

	std::array<int8_t, FIELD_SIZE> dist;
	reachable(unit, dist);

	int bestTarget = -1;
	BattleHex bestHex;
	double bestValue = -1e18;
	int bestDist = 1000;

	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		const auto & e = units[i];
		if(!e.alive() || e.side == u.side)
			continue;

		const bool asGuard = guardValues[static_cast<int>(u.side)];
		BattleHex attackFrom;
		int attackDist = 1000;
		double guardBest = -1e18;
		for(const auto & around : battle::Unit::getSurroundingHexes(e.pos, e.doubleWide, e.side))
		{
			// candidate head positions whose occupied hexes include `around`
			std::array<BattleHex, 3> heads = {around, BattleHex(), BattleHex()};
			if(u.doubleWide)
			{
				if(around.getX() > 0)
					heads[1] = BattleHex(around.getX() - 1, around.getY());
				if(around.getX() < GameConstants::BFIELD_WIDTH - 1)
					heads[2] = BattleHex(around.getX() + 1, around.getY());
			}
			for(const auto & head : heads)
			{
				if(!head.isValid() || dist[head.toInt()] < 0)
					continue;
				if(!adjacent(unit, head, i))
					continue;
				if(asGuard)
				{
					// a guard picks the hex as well: the one from which the attack counts most to it
					const double value = guardMeleeValue(unit, i, head);
					if(value > guardBest + 1e-9 || (std::abs(value - guardBest) <= 1e-9 && dist[head.toInt()] < attackDist))
					{
						guardBest = value;
						attackDist = dist[head.toInt()];
						attackFrom = head;
					}
				}
				else if(dist[head.toInt()] < attackDist)
				{
					attackDist = dist[head.toInt()];
					attackFrom = head;
				}
			}
		}
		if(!attackFrom.isValid())
			continue;

		double v = asGuard ? guardBest : meleeTradeValue(unit, i);
		if(earlyBonus > 0 && !asGuard && !e.acted && e.active)
			v += earlyBonus * std::min<double>(e.totalHP(), damage->melee(unit, i) * u.count * u.meleeAttacks) / e.maxHP * e.value;
		if(v > bestValue || (v == bestValue && attackDist < bestDist))
		{
			bestValue = v;
			bestTarget = i;
			bestHex = attackFrom;
			bestDist = attackDist;
		}
	}

	if(bestTarget >= 0 && ((own != Stance::HOLD && own != Stance::AMBUSH && own != Stance::GUARD) || bestValue > 0))
	{
		// In the counter-order probe the first unit in reach need not
		// attack. A fragile ally may leave the retaliation until after
		// our shooters and a harder first blow. This affects forecasts only.
		if(counterWatch && counterWatch->round == round && counterWatch->target == bestTarget
			&& counterWatch->attacker < 0 && counterWatch->exposedShare > 0 && !u.blocksRetaliation
			&& units[bestTarget].retaliationsLeft > 0 && bestValue < 0)
		{
			const auto & t = units[bestTarget];
			const double survivors = std::ceil((t.totalHP() - u.count * damage->melee(unit, bestTarget)) / t.maxHP);
			if(survivors > 0 && damage->melee(bestTarget, unit) * survivors >= u.totalHP() * counterWatch->exposedShare)
			{
				++counterWatch->passed;
				apply(unit, {SimActionType::DEFEND, -1, BattleHex()});
				return;
			}
		}
		apply(unit, {SimActionType::ATTACK, bestTarget, bestHex});
		return;
	}
	if(own == Stance::GUARD)
	{
		// close ranks around the shooter; once there, lie in wait
		const BattleHex rally = rallyHex(unit);
		if(rally.isValid())
			apply(unit, {SimActionType::MOVE, -1, rally});
		else
			apply(unit, {u.waited ? SimActionType::DEFEND : SimActionType::WAIT, -1, BattleHex()});
		return;
	}

	// nothing in reach: advance towards the closest enemy - unless this side holds its ground
	if(own == Stance::HOLD)
	{
		apply(unit, {SimActionType::DEFEND, -1, BattleHex()});
		return;
	}
	if(own == Stance::AMBUSH)
	{
		// ... or lies in wait: its turn comes again when the others have moved
		apply(unit, {u.waited ? SimActionType::DEFEND : SimActionType::WAIT, -1, BattleHex()});
		return;
	}
	if(own == Stance::STALK && !u.waited)
	{
		apply(unit, {SimActionType::WAIT, -1, BattleHex()});
		return;
	}

	// which enemy to walk towards: the closest, or (stalking) the one that promises the best trade soon
	int prey = -1;
	if(own == Stance::STALK)
	{
		double bestPrey = -1e18;
		for(int i = 0; i < static_cast<int>(units.size()); ++i)
		{
			const auto & e = units[i];
			if(!e.alive() || e.side == u.side)
				continue;
			const int turns = (BattleHex::getDistance(u.pos, e.pos) - 1) / std::max(1, u.speed) + 1;
			const double v = meleeTradeValue(unit, i) / turns;
			if(v > bestPrey)
			{
				bestPrey = v;
				prey = i;
			}
		}
	}

	if(switches.siegePath && wallHex[0] >= 0 && u.side == BattleSide::ATTACKER && !u.flying)
	{
		// (siegePath) round the walls: without a way in the unit stays where it is
		std::array<int16_t, FIELD_SIZE> away;
		onFoot(unit, prey, away);
		int to = u.pos.toInt();
		for(int h = 0; h < FIELD_SIZE; ++h)
			if(dist[h] >= 0 && away[h] >= 0 && (away[to] < 0 || away[h] < away[to]))
				to = h;
		if(to != u.pos.toInt())
			apply(unit, {SimActionType::MOVE, -1, BattleHex(to)});
		else
			apply(unit, {SimActionType::DEFEND, -1, BattleHex()});
		return;
	}

	BattleHex bestMove = u.pos;
	int bestRemaining = 1000;
	// (an enemy off the field - a tower - has no place in the table of distances)
	std::array<const std::array<uint8_t, FIELD_SIZE> *, 40> from;
	int enemies = 0;
	bool inTable = true;
	for(int i = 0; i < static_cast<int>(units.size()); ++i)
	{
		const auto & e = units[i];
		if(prey >= 0 ? i != prey : !e.alive() || e.side == u.side)
			continue;
		if(!e.pos.isValid() || enemies >= static_cast<int>(from.size()))
		{
			inTable = false;
			break;
		}
		from[enemies++] = &hexes().distance[e.pos.toInt()];
	}
	for(int h = 0; h < FIELD_SIZE; ++h)
	{
		if(dist[h] < 0)
			continue;
		int closest = 1000;
		if(inTable)
		{
			for(int i = 0; i < enemies; ++i)
				closest = std::min<int>(closest, (*from[i])[h]);
		}
		else if(prey >= 0)
			closest = BattleHex::getDistance(BattleHex(h), units[prey].pos);
		else
		{
			for(const auto & e : units)
				if(e.alive() && e.side != u.side)
					closest = std::min<int>(closest, BattleHex::getDistance(BattleHex(h), e.pos));
		}
		if(closest < bestRemaining)
		{
			bestRemaining = closest;
			bestMove = BattleHex(h);
		}
	}
	if(bestMove != u.pos)
		apply(unit, {SimActionType::MOVE, -1, bestMove});
	else
		apply(unit, {SimActionType::DEFEND, -1, BattleHex()});
}

void SimState::playout(int lastRound)
{
	for(int step = 0; step < MAX_SIM_STEPS; ++step)
	{
		int unit = nextActiveUnit();
		if(unit < 0 || round > lastRound)
			return;
		// a hero casts when the first unit of its side gets its turn; the spell may end the battle,
		// or kill the very unit whose turn it is (a chain, a blast on its own side)
		if(heroCast(units[unit].side) && (battleOver() || !units[unit].alive()))
			continue;
		// (casterForecast) a creature that casts by itself: the spell instead of its blow, when worth more
		if(casterSpells && units[unit].casts > 0 && creatureCast(unit))
			continue;
		if(oracle && units[unit].side == oracleSide && round <= oracleLastRound)
		{
			// BattleAI with nothing to attack in this turn waits - always, so nobody needs to be asked
			// (BattleEvaluator::selectStackAction: no possible attack and not waited yet)
			if(!units[unit].waited && units[unit].active && !hasAttack(unit))
			{
				apply(unit, {SimActionType::WAIT, -1, BattleHex()});
				continue;
			}
			SimAction told;
			++oracleCalls;
			if(oracle->choose(*this, unit, told))
			{
				apply(unit, told);
				continue;
			}
		}
		playDefault(unit);
		if(stopAtKiteEnd && (kiteOver[0] || kiteOver[1]))
			return;
	}
}

// ------------------------------------------------------------------ the heroes' spells

double SimState::spellHits(const SimSpell & spell, BattleSide caster, int aim, BattleHex hex, std::vector<std::pair<int, double>> & hits) const
{
	hits.clear();
	const int n = static_cast<int>(units.size());
	// the chance to resist: the unit's own, and what a neighbour of its side lends it
	auto getsThrough = [&](int unit) -> double
	{
		const auto & u = units[unit];
		double aura = 0;
		for(int i = 0; i < n; ++i)
		{
			if(i != unit && units[i].alive() && units[i].side == u.side && units[i].resistAura > aura && adjacent(i, units[i].pos, unit))
				aura = units[i].resistAura;
		}
		return (1.0 - u.spellResist) * (1.0 - aura);
	};
	auto strikes = [&](int unit, double share)
	{
		if(unit < 0 || unit >= n || !units[unit].alive() || unit >= static_cast<int>(spell.damage.size()))
			return;
		const double damage = spell.damage[unit] * share * getsThrough(unit);
		if(damage > 0)
			hits.emplace_back(unit, damage);
	};

	if(spell.everyUnit)
	{
		for(int i = 0; i < n; ++i)
		{
			if(!spell.sparesOwn || units[i].side != caster)
				strikes(i, 1.0);
		}
	}
	else if(spell.chain > 1)
	{
		// from unit to nearest unit, friend or foe, each time weaker; the immune are passed over
		std::vector<char> done(n, 0);
		int current = aim;
		double share = 1.0;
		for(int jump = 0; jump < spell.chain && current >= 0; ++jump)
		{
			done[current] = 1;
			strikes(current, share);
			share *= spell.chainFactor;
			int next = -1;
			int nearest = std::numeric_limits<int>::max();
			for(int i = 0; i < n; ++i)
			{
				if(done[i] || !units[i].alive() || i >= static_cast<int>(spell.damage.size()) || spell.damage[i] <= 0)
					continue;
				const int distance = BattleHex::getDistance(units[current].pos, units[i].pos);
				if(distance < nearest)
				{
					nearest = distance;
					next = i;
				}
			}
			current = next;
		}
	}
	else if(!spell.layer[1] && !spell.layer[2])
	{
		strikes(aim, 1.0);
	}
	else
	{
		// a blast: every unit with a hex at one of the distances the spell reaches
		for(int i = 0; i < n; ++i)
		{
			if(!units[i].alive() || (spell.sparesOwn && units[i].side == caster))
				continue;
			bool inside = false;
			for(const BattleHex & part : unitHexes(i, units[i].pos))
			{
				const int distance = BattleHex::getDistance(hex, part);
				inside = inside || (distance >= 0 && distance < static_cast<int>(spell.layer.size()) && spell.layer[distance]);
			}
			if(inside)
				strikes(i, 1.0);
		}
	}

	double gain = 0;
	for(const auto & [unit, damage] : hits)
	{
		const auto & u = units[unit];
		const double killed = u.value * std::min<double>(damage, static_cast<double>(u.totalHP())) / u.maxHP;
		gain += u.side == caster ? -killed : killed;
	}
	return gain;
}

double SimState::bestSpellAim(const SimSpell & spell, BattleSide side, std::vector<std::pair<int, double>> & best) const
{
	// (as heroCast aims: every unit for a bolt or a chain, every hex an enemy stands on and the hexes
	// around for a blast)
	const int n = static_cast<int>(units.size());
	double bestGain = 0;
	best.clear();
	std::vector<std::pair<int, double>> hits;
	auto consider = [&](int aim, BattleHex hex)
	{
		const double gain = spellHits(spell, side, aim, hex, hits);
		if(gain > bestGain + 1e-9)
		{
			bestGain = gain;
			best = hits;
		}
	};
	if(spell.everyUnit)
		consider(-1, BattleHex());
	else if(spell.chain > 1 || (!spell.layer[1] && !spell.layer[2]))
	{
		for(int i = 0; i < n; ++i)
		{
			if(units[i].alive() && units[i].side != side && i < static_cast<int>(spell.damage.size()) && spell.damage[i] > 0)
				consider(i, units[i].pos);
		}
	}
	else
	{
		std::array<bool, FIELD_SIZE> tried{};
		for(int i = 0; i < n; ++i)
		{
			if(!units[i].alive() || units[i].side == side)
				continue;
			for(const BattleHex & part : unitHexes(i, units[i].pos))
			{
				for(int direction = -1; direction < 6; ++direction)
				{
					const BattleHex hex = direction < 0 ? part : part.cloneInDirection(static_cast<BattleHex::EDir>(direction), false);
					if(!hex.isValid() || tried[hex.toInt()])
						continue;
					tried[hex.toInt()] = true;
					consider(-1, hex);
				}
			}
		}
	}
	return bestGain;
}

bool SimState::creatureCast(int unit)
{
	auto & u = units[unit];
	if(u.casts <= 0 || !casterSpells || unit >= static_cast<int>(casterSpells->size()) || !u.alive() || !u.active)
		return false;
	const auto & list = (*casterSpells)[unit];
	if(list.empty())
		return false;
	const int n = static_cast<int>(units.size());
	// The spells were described at the stack's full number; the power - and with it the damage - shrinks
	// with the stack (the formula is affine: a shrunk stack is counted a little low).
	const double scale = u.baseCount > 0 ? std::clamp(static_cast<double>(u.count) / u.baseCount, 0.0, 1.0) : 1.0;
	// what its own blow is worth: the best trade on the field (the reach not counted - faerie dragons fly)
	double blow = 0;
	for(int i = 0; i < n; ++i)
	{
		if(units[i].alive() && units[i].side != u.side)
			blow = std::max(blow, canShoot(unit) ? shotValue(unit, i) : meleeTradeValue(unit, i));
	}
	struct Option
	{
		double gain = 0;
		double weight = 0;
		std::vector<std::pair<int, double>> hits;
	};
	std::vector<Option> options;
	Option chosen; // the best of the spells it may choose freely
	double drawn = 0;
	for(const CasterSpell & entry : list)
	{
		SimSpell now = entry.spell;
		for(double & d : now.damage)
			d *= scale;
		Option option;
		option.weight = entry.weight;
		option.gain = bestSpellAim(now, u.side, option.hits);
		if(entry.weight > 0)
		{
			drawn += entry.weight;
			options.push_back(std::move(option));
		}
		else if(option.gain > chosen.gain)
			chosen = std::move(option);
	}
	// The game draws one spell by the weights each turn; the unit casts it (or a free one) when that is
	// worth more than its blow. As an expected value: cast when that is the likelier case, the damage the
	// mean of the spells it casts.
	std::map<int, double> damage;
	double castShare = 0;
	if(drawn > 0)
	{
		for(const Option & option : options)
		{
			const Option & used = option.gain >= chosen.gain ? option : chosen;
			if(used.gain <= blow || used.gain <= 0)
				continue;
			const double share = option.weight / drawn;
			castShare += share;
			for(const auto & [victim, health] : used.hits)
				damage[victim] += share * health;
		}
	}
	else if(chosen.gain > blow && chosen.gain > 0)
	{
		castShare = 1;
		for(const auto & [victim, health] : chosen.hits)
			damage[victim] += health;
	}
	if(castShare < 0.5)
		return false;
	for(const auto & [victim, health] : damage)
	{
		units[victim].stunned = 0; // what is hit wakes up
		removeHealth(victim, health / castShare);
	}
	units[unit].casts--;
	lastAction = {SimActionType::DEFEND, -1, BattleHex()};
	finishTurn(unit, false);
	return true;
}

bool SimState::heroCast(BattleSide side)
{
	SimHero & hero = heroes[side == BattleSide::ATTACKER ? 0 : 1];
	if(!hero.casts || !hero.spells || hero.castRound == round || hero.mana <= 0)
		return false;

	const int n = static_cast<int>(units.size());
	const SimSpell * best = nullptr;
	double bestGain = 0;
	std::vector<std::pair<int, double>> bestHits;
	std::vector<std::pair<int, double>> hits;
	auto consider = [&](const SimSpell & spell, int aim, BattleHex hex)
	{
		const double gain = spellHits(spell, side, aim, hex, hits);
		// of two spells that do the same the cheaper one
		if(gain > bestGain + 1e-9 || (best && gain > 0 && gain > bestGain - 1e-9 && spell.cost < best->cost))
		{
			bestGain = gain;
			best = &spell;
			bestHits = hits;
		}
	};
	for(const SimSpell & spell : *hero.spells)
	{
		if(spell.cost > hero.mana)
			continue;
		if(spell.everyUnit)
		{
			consider(spell, -1, BattleHex());
		}
		else if(spell.chain > 1 || (!spell.layer[1] && !spell.layer[2]))
		{
			for(int i = 0; i < n; ++i)
			{
				if(units[i].alive() && units[i].side != side && i < static_cast<int>(spell.damage.size()) && spell.damage[i] > 0)
					consider(spell, i, units[i].pos);
			}
		}
		else
		{
			// a blast is aimed at a hex: every hex an enemy stands on, and the hexes around those
			std::array<bool, FIELD_SIZE> tried{};
			for(int i = 0; i < n; ++i)
			{
				if(!units[i].alive() || units[i].side == side)
					continue;
				for(const BattleHex & part : unitHexes(i, units[i].pos))
				{
					for(int direction = -1; direction < 6; ++direction)
					{
						const BattleHex hex = direction < 0 ? part : part.cloneInDirection(static_cast<BattleHex::EDir>(direction), false);
						if(!hex.isValid() || tried[hex.toInt()])
							continue;
						tried[hex.toInt()] = true;
						consider(spell, -1, hex);
					}
				}
			}
		}
	}
	if(!best)
		return false;

	static const bool trace = std::getenv("FAI_SPELLTRACE") != nullptr;
	if(trace)
	{
		std::string text;
		for(const auto & [unit, damage] : bestHits)
			text += boost::str(boost::format(" %s x%d -%.0f") % (units[unit].creature.hasValue() ? units[unit].creature.toCreature()->getJsonKey() : std::string("?")) % units[unit].count % damage);
		logAi->info("FairAI spelltrace: round %d side %d casts %s for %d of %d (gain %.0f):%s", round, side == BattleSide::ATTACKER ? 0 : 1,
			SpellID(best->id).toSpell()->getJsonKey(), best->cost, hero.mana, bestGain, text);
	}
	for(const auto & [unit, damage] : bestHits)
	{
		units[unit].stunned = 0; // what is hit wakes up
		removeHealth(unit, damage);
	}
	hero.mana -= best->cost;
	hero.spent += best->cost;
	hero.castRound = round;
	return true;
}

// ------------------------------------------------------------------ forecast

int Forecast::bestPlan(double manaPrice) const
{
	int best = 0;
	for(int plan = 1; plan < plans; ++plan)
	{
		if(win(plan) != win(best))
		{
			if(win(plan))
				best = plan;
			continue;
		}
		const double mine = ownAfter[plan] - enemyAfter[plan] - manaPrice * manaSpent[plan];
		const double other = ownAfter[best] - enemyAfter[best] - manaPrice * manaSpent[best];
		if(mine > other)
			best = plan;
	}
	return best;
}

double Forecast::lossShare(int plan) const
{
	if(!win(plan) || ownBefore <= 0)
		return 1.0;
	return std::clamp(1.0 - ownAfter[plan] / ownBefore, 0.0, 1.0);
}

SimState playKite(const SimState & start, BattleSide ownSide, const std::vector<Stance> & plans, int turns, int lastRound, int * turnedAfter, int * lasted, std::string * report, SimState * turnedFrom)
{
	const int own = ownSide == BattleSide::ATTACKER ? 0 : 1;
	SimState sim = start;
	sim.stance[own] = Stance::KITE;
	sim.stopAtKiteEnd = true;
	SimState best = sim;
	double bestValue = -std::numeric_limits<double>::max();
	int bestTurn = -1;
	const auto foughtOut = [&](const SimState & from, int after)
	{
		for(Stance plan : plans)
		{
			SimState fought = from;
			fought.stopAtKiteEnd = false;
			fought.kiteOver[own] = true;
			fought.stanceAfterKite[own] = plan;
			fought.playout(lastRound);
			const double value = fought.evaluate(ownSide);
			if(report)
				*report += boost::str(boost::format(" [after round %d, plan %d: %.0f, own %.0f, round %d%s]") % after % static_cast<int>(plan) % value % fought.sideValue(ownSide) % fought.round % (fought.battleOver() ? ", over" : ""));
			if(value > bestValue)
			{
				bestValue = value;
				bestTurn = after;
				best = std::move(fought);
				if(turnedFrom)
				{
					*turnedFrom = from;
					turnedFrom->stopAtKiteEnd = false;
					turnedFrom->kiteOver[own] = true;
					turnedFrom->stanceAfterKite[own] = plan;
				}
			}
		}
	};
	for(int until = start.round; until < start.round + turns && !sim.kiteOver[own] && !sim.battleOver(); ++until)
	{
		sim.playout(until);
		if(sim.kiteOver[own] || sim.battleOver())
			break;
		foughtOut(sim, until);
	}
	if(!sim.kiteOver[own] && !sim.battleOver())
		sim.playout(lastRound);
	if(sim.kiteOver[own] && !sim.battleOver())
		foughtOut(sim, sim.round);
	else if(sim.evaluate(ownSide) > bestValue - 1e-6)
	{
		// (as good to the end as turning to fight: then to the end - what never comes into reach
		// needs no forecast to come true. Ten vampire lords that turned on thirteen dendroid guards
		// "without a loss" lost seven on average, 24.11.)
		bestTurn = sim.round;
		best = sim;
	}
	if(turnedAfter)
		*turnedAfter = bestTurn;
	if(lasted)
		*lasted = sim.round;
	return best;
}

Forecast forecastBattle(const std::vector<StackSpec> & stacks, BattleSide ownSide, const JsonNode & layout, int maxRounds, Stance enemyStance,
	const HeroSpec * ownHero, const HeroSpec * enemyHero, const ForecastOptions & options)
{
	DamageTable table;
	table.switches = options.switches;
	table.build(stacks);
	SimState base;
	base.initForecast(stacks, table, layout);
	const BattleSide other = ownSide == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
	const int ownIndex = ownSide == BattleSide::ATTACKER ? 0 : 1;

	// the heroes' spells: what each does to every stack of this battle
	std::vector<SimSpell> ownSpells;
	std::vector<SimSpell> enemySpells;
	if(ownHero)
	{
		ownSpells = describeSpells(*ownHero, ownSide, stacks, base.heroes[ownIndex].mana);
		base.heroes[ownIndex].spells = &ownSpells;
	}
	if(enemyHero)
	{
		enemySpells = describeSpells(*enemyHero, other, stacks, base.heroes[1 - ownIndex].mana);
		base.heroes[1 - ownIndex].spells = &enemySpells;
		base.heroes[1 - ownIndex].casts = !enemySpells.empty();
	}

	// (casterForecast) creatures that cast damage spells by themselves
	std::vector<std::vector<CasterSpell>> casterSpells;
	if(options.casters)
	{
		bool any = false;
		casterSpells.resize(stacks.size());
		for(int i = 0; i < static_cast<int>(stacks.size()); ++i)
		{
			casterSpells[i] = describeCreatureSpells(stacks, i);
			if(!casterSpells[i].empty() && i < static_cast<int>(base.units.size()))
			{
				base.units[i].casts = stacks[i].bearer->getBonusBearer()->valOfBonuses(BonusType::CASTS);
				any = true;
			}
		}
		if(any)
			base.casterSpells = &casterSpells;
	}

	Forecast result;
	result.ownBefore = base.sideValue(ownSide);
	result.enemyBefore = base.sideValue(other);
	std::vector<Stance> ownPlans = {Stance::HOLD, Stance::CHARGE, Stance::AMBUSH, Stance::GUARD};
	ownPlans.resize(std::clamp(options.ownStances, 2, 4));
	if(options.drain)
	{
		// (drainPlan) troops that drain life, and others that could hold back
		bool drainer = false;
		bool other = false;
		for(const auto & u : base.units)
		{
			if(u.side != ownSide || !u.alive())
				continue;
			(u.lifeDrain > 0 ? drainer : other) = true;
		}
		if(drainer && other)
			ownPlans.push_back(Stance::DRAIN);
	}
	const int stances = static_cast<int>(ownPlans.size());
	result.plans = ownSpells.empty() ? stances : 2 * stances;
	for(int plan = 0; plan < result.plans; ++plan)
	{
		SimState sim = base;
		sim.stance[ownIndex] = ownPlans[plan % stances];
		sim.stance[1 - ownIndex] = enemyStance;
		if(options.guardTurns > 0 && !enemyHero)
		{
			sim.guardModel[1 - ownIndex] = static_cast<uint8_t>(std::min(options.guardTurns, 10));
			sim.guardModelLastRound = options.guardRounds - 1;
			sim.stance[1 - ownIndex] = Stance::STALK; // (once the model has had its rounds)
		}
		sim.heroes[ownIndex].casts = plan >= stances;
		sim.playout(maxRounds);
		result.ownAfter[plan] = sim.sideValue(ownSide);
		result.enemyAfter[plan] = sim.sideValue(other);
		result.rounds[plan] = sim.round;
		result.manaSpent[plan] = sim.heroes[ownIndex].spent;
	}
	if(options.kiteTurns > 0 && options.guardTurns > 0 && !enemyHero && result.plans < static_cast<int>(result.ownAfter.size()))
	{
		// (without our hero's spells; the guards by the model throughout - their pursuit is the point)
		SimState sim = base;
		sim.stance[1 - ownIndex] = Stance::STALK;
		sim.guardModel[1 - ownIndex] = static_cast<uint8_t>(std::min(options.guardTurns, 10));
		const std::vector<Stance> after(ownPlans.begin(), ownPlans.begin() + stances);
		const SimState end = playKite(sim, ownSide, after, options.kiteTurns, base.round + std::max(maxRounds, 40));
		const int plan = result.plans++;
		result.kitePlan = plan;
		result.ownAfter[plan] = end.sideValue(ownSide);
		result.enemyAfter[plan] = end.sideValue(other);
		result.rounds[plan] = end.round;
		result.manaSpent[plan] = 0;
	}
	return result;
}

namespace
{
std::mutex urgencyMutex;
std::map<int, double> urgencyByHero;
}

void setManaUrgency(int hero, double urgency)
{
	std::lock_guard lock(urgencyMutex);
	urgencyByHero[hero] = urgency;
}

double manaUrgency(int hero)
{
	std::lock_guard lock(urgencyMutex);
	auto known = urgencyByHero.find(hero);
	return known != urgencyByHero.end() ? known->second : 1.0;
}

}
