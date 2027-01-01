/*
 * TownPlan.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "AdventureAI.h"

#include "../FairAI.h"
#include "../Perception/Perception.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/callback/CCallback.h"
#include "../../../lib/entities/ResourceTypeHandler.h"
#include "../../../lib/entities/building/CBuilding.h"
#include "../../../lib/entities/faction/CTown.h"
#include "../../../lib/entities/faction/CTownHandler.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapObjects/IMarket.h"
#include "../../../lib/entities/ResourceTypeHandler.h"

namespace CAI
{

/// (buildPlanner) What the planner of BuildPlan.h needs to know, taken from what we may see: our own towns, our own
/// stock, our own mines. Nothing here looks at another player.
void AdventureAI::updateBuildPlan()
{
	planToday.clear();
	planSold.clear();
	planHeld = ResourceSet();
	planHeldDay = -100;
	if(!params.buildPlanner || perception.ownTowns().empty())
		return;

	plan::Planner & planner = townPlanner;
	planner.factions.clear();
	for(int r = 0; r < plan::GOLD; ++r)
		if(const auto * type = GameResID(r).toResource())
			planner.price[r] = static_cast<float>(type->getPrice());
	// (warPlan) an enemy that is a match for us is near: what counts is the army of the coming days, and a day may pass
	// without a building while troops wait to be paid
	const bool war = params.warPlan > 0 && atWar();
	const bool small = smallMapNow();
	const bool smallWar = war && small && params.smallWar > 0;
	planner.days = smallWar ? params.smallAhead : war ? params.warAhead : small && params.smallDays > 0 ? params.smallDays : params.planDays;
	planner.ripeDay = war ? params.warRipe : small && params.smallRipe > 0 ? params.smallRipe : params.planRipe;
	planner.endWeight = smallWar ? params.smallEnd : war ? 2 : params.planEnd;
	planner.fade = 0;
	if(smallWar && params.smallLong > 0 && today >= params.smallLongFrom)
	{
		planner.days = params.smallLong;
		planner.endWeight = params.smallLongEnd;
	}
	if(war && !smallWar && params.warFade > 0)
	{
		// (warFade) the enemy may come tomorrow or stand off for weeks: the farther ahead a day lies, the less it counts; once
		// the war has lasted warLong days, those of the next four weeks count alike
		if(today - warSince < params.warLong)
		{
			planner.fade = params.warFade;
			planner.days = std::min(params.planDays, static_cast<int>(3 * params.warFade));
			planner.endWeight = planner.fade * std::exp(-planner.days / planner.fade);
		}
		else
		{
			planner.days = 28;
			planner.endWeight = params.planEnd;
		}
	}
	planner.firstWeight = small && today == 1 ? params.planLeave : 0;
	planner.mayWait = war || params.planWait > 0;
	planner.maySell = params.planSell >= 2 || (params.planSell > 0 && small);
	planner.keepNeed = params.planKeepNeed;
	planner.barter = params.planBarter;
	planner.cool = params.planCool > 0;
	planner.rests = params.planCool > 1;
	planner.least = params.planLeast;
	plan::State state;
	state.day = today;
	const ResourceSet have = spendable();
	for(int r = 0; r < plan::RESOURCES; ++r)
		state.have[r] = static_cast<float>(have[GameResID(r)]);
	if(params.planFindWeeks > 0 && today == 1 && static_cast<int>(perception.ownHeroes().size()) < 3)
	{
		// (planFindWeeks) the plan of the first day is made before the first heroes are hired: their price is as good as spent
		const auto ours = perception.ownTowns();
		if(std::any_of(ours.begin(), ours.end(), [](const auto * town) { return town->hasBuilt(BuildingID::TAVERN); }))
			state.have[plan::GOLD] = std::max(std::min(state.have[plan::GOLD], 5000.0f), state.have[plan::GOLD] - GameConstants::HERO_GOLD_COST * static_cast<float>(3 - perception.ownHeroes().size()));
	}

	// ---- our mines, and what lies about on the map: less from the fifth week on (the planner halves it)
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type != Obj::MINE || object.owner != me)
			continue;
		const int res = object.subtype.getNum();
		if(res < 0 || res >= plan::RESOURCES)
			continue;
		state.income[res] += res == GameResID::GOLD ? 1000.0f : (res == GameResID::WOOD || res == GameResID::ORE) ? 2.0f : 1.0f;
	}
	for(int r = 0; r < plan::RESOURCES; ++r)
		state.finds[r] = static_cast<float>(r == GameResID::GOLD ? params.planFindGold : (r == GameResID::WOOD || r == GameResID::ORE) ? params.planFindWood : params.planFindRare);
	if(params.planFindWeeks > 0)
	{
		// (planFindWeeks) what lies about near home is taken in the first week, after that the map gives little: both as measured
		// in logged games, by the size of the map, each corrected by what the days of its own time brought
		struct Gifts { float gold, wood, rare; };
		const bool again = params.planFindWeeks >= 2;
		const Gifts first = again ? (small ? Gifts{470, 3.7f, 0.8f} : Gifts{760, 3.9f, 0.8f}) : small ? Gifts{390, 2.7f, 0.38f} : Gifts{620, 4.5f, 0.3f};
		const Gifts later = again ? (small ? Gifts{200, 0.75f, 0.35f} : Gifts{550, 1.4f, 0.5f}) : small ? Gifts{140, 0.2f, 0.11f} : Gifts{580, 1.2f, 0.33f};
		auto fill = [](plan::Res & out, const Gifts & gifts)
		{
			for(int r = 0; r < plan::RESOURCES; ++r)
				out[r] = r == GameResID::GOLD ? gifts.gold : (r == GameResID::WOOD || r == GameResID::ORE) ? gifts.wood : gifts.rare;
		};
		fill(state.finds, today <= 7 ? first : later);
		plan::Res sum{};
		float days = 0;
		for(int day = std::max(today <= 7 ? 1 : 8, today - 14); day < today; ++day)
		{
			if(auto found = findsByDay.find(day); found != findsByDay.end())
				for(int r = 0; r < plan::RESOURCES; ++r)
					sum[r] += found->second[r];
			days += 1.0f;
		}
		for(int r = 0; r < plan::RESOURCES; ++r)
			state.finds[r] = (7.0f * state.finds[r] + sum[r]) / (7.0f + days);
		if(today <= 7)
		{
			fill(state.findsLater, later);
			state.findsDay = 8;
		}
		if(params.planFindWeeks >= 3)
		{
			// (planFindWeeks 3) the first week day by day, as counted in 320 logged games: half of its wood and ore comes on the
			// first day, and a rich start says nothing about the days after it
			static constexpr std::array<Gifts, 7> smallWeek{{{655, 12.3f, 0.6f}, {525, 4.1f, 1.4f}, {460, 2.3f, 1.3f}, {340, 1.8f, 0.5f}, {335, 1.3f, 0.6f}, {220, 0.9f, 0.5f}, {215, 0.9f, 0.4f}}};
			static constexpr std::array<Gifts, 7> largeWeek{{{1200, 7.3f, 0.5f}, {790, 3.7f, 0.4f}, {770, 3.5f, 0.5f}, {700, 3.2f, 0.5f}, {750, 2.3f, 0.5f}, {600, 2.2f, 0.6f}, {550, 1.6f, 0.6f}}};
			for(int day = today; day <= 7; ++day)
				fill(state.findsNext.emplace_back(), (small ? smallWeek : largeWeek)[day - 1]);
		}
		state.fadeDay = 1000;
	}
	else if(params.planLearn)
	{
		// (planLearn) ... corrected by what they did bring in the last two weeks: the settings count like seven days of it
		plan::Res sum{};
		float days = 0;
		for(int day = std::max(1, today - 14); day < today; ++day)
		{
			if(auto found = findsByDay.find(day); found != findsByDay.end())
				for(int r = 0; r < plan::RESOURCES; ++r)
					sum[r] += found->second[r];
			days += 1.0f;
		}
		for(int r = 0; r < plan::RESOURCES; ++r)
			state.finds[r] = (7.0f * state.finds[r] + sum[r]) / (7.0f + days);
		state.fadeDay = 1000;
	}

	// a sawmill and an ore pit are near every start: while we hold none the plan counts on one from the fourth day on
	state.laterDay = small && params.planFindWeeks >= 2 ? std::max(3, today + 1) : std::max(4, today + 3); // (planFindWeeks 2) on small maps four of five have it on day 3
	if(today <= 21)
		for(GameResID res : {GameResID(GameResID::WOOD), GameResID(GameResID::ORE)})
			if(state.income[res.getNum()] <= 0)
				state.later[res.getNum()] = 2.0f;

	std::map<FactionID, int> factionOf;
	std::vector<std::map<BuildingID, int>> slotOf;
	std::vector<ObjectInstanceID> towns;
	bool danger = false;
	for(const auto * town : perception.ownTowns())
	{
		if(static_cast<int>(towns.size()) >= 16)
			break;
		const CTown * info = town->getTown();
		if(!info)
			continue;
		const FactionID factionId = town->getFactionID();
		if(!factionOf.count(factionId))
		{
			// ---- the faction: what each building costs, needs and brings
			plan::Faction faction;
			std::map<BuildingID, int> slots;
			for(const auto & [id, building] : info->buildings)
			{
				if(id == BuildingID::GRAIL || id == BuildingID::SHIP || building->mode != CBuilding::BUILD_NORMAL || slots.size() >= 64)
					continue;
				const int slot = static_cast<int>(slots.size());
				slots[id] = slot;
			}
			faction.buildings.resize(slots.size());
			for(const auto & [id, slot] : slots)
			{
				const CBuilding * building = info->buildings.at(id).get();
				plan::Building & out = faction.buildings[slot];
				out.id = id.getNum();
				out.name = building->getNameTranslated();
				for(int r = 0; r < plan::RESOURCES; ++r)
				{
					out.cost[r] = static_cast<float>(building->resources[GameResID(r)]);
					out.income[r] = static_cast<float>(building->produce[GameResID(r)]);
				}
				auto need = [&](BuildingID other)
				{
					auto found = slots.find(other);
					if(found != slots.end())
						out.needs |= 1ull << found->second;
				};
				if(building->upgrade != BuildingID::NONE)
				{
					need(building->upgrade);
					if(auto base = info->buildings.find(building->upgrade); base != info->buildings.end())
						for(int r = 0; r < plan::RESOURCES; ++r)
							out.income[r] = std::max(0.0f, out.income[r] - static_cast<float>(base->second->produce[GameResID(r)]));
				}
				for(const BuildingID & other : building->requirements.getFulfillmentCandidates([](const BuildingID &) { return false; }))
					need(other);
				out.capitol = id == BuildingID::CAPITOL;
				out.market = id == BuildingID::MARKETPLACE;
				out.walls = id == BuildingID::CASTLE ? 3 : id == BuildingID::CITADEL ? 2 : id == BuildingID::FORT ? 1 : 0;
				if(id.isDwelling())
				{
					const int level = BuildingID::getLevelIndexFromDwelling(id);
					const int grade = BuildingID::getUpgradeNoFromDwelling(id);
					if(level >= 0 && level < plan::LEVELS && (grade == 0 || grade == 1))
					{
						out.level = level;
						out.grade = grade;
					}
				}
				if(id == BuildingID::HORDE_1 || id == BuildingID::HORDE_2)
				{
					auto horde = info->hordeLvl.find(id == BuildingID::HORDE_1 ? 0 : 1);
					if(horde != info->hordeLvl.end() && horde->second >= 0 && horde->second < static_cast<int>(info->creatures.size()) && !info->creatures[horde->second].empty())
					{
						out.hordeLevel = horde->second;
						out.horde = static_cast<float>(info->creatures[horde->second].front().toCreature()->getHorde());
					}
				}
			}
			// The game asks for what the needed buildings need as well, even if those stand: a neutral town may have its first
			// dwellings and no fort, and no other dwelling can be built there before the fort. (Until 26.12.2026 only the direct
			// needs were taken: in a logged game such a town was to build the same dwelling "today" from day 20 to day 57.)
			for(bool more = true; more;)
			{
				more = false;
				for(auto & building : faction.buildings)
					for(size_t b = 0; b < faction.buildings.size(); ++b)
						if((building.needs & (1ull << b)) && (faction.buildings[b].needs & ~building.needs))
						{
							building.needs |= faction.buildings[b].needs;
							more = true;
						}
			}
			for(size_t level = 0; level < info->creatures.size() && level < plan::LEVELS; ++level)
			{
				for(size_t grade = 0; grade < info->creatures[level].size() && grade < 2; ++grade)
				{
					const CCreature * creature = info->creatures[level][grade].toCreature();
					if(!creature)
						continue;
					plan::Kind & kind = faction.kinds[level][grade];
					kind.value = static_cast<float>(params.worthPlan ? battleWorth(creature) : creature->getAIValue());
					for(int r = 0; r < plan::RESOURCES; ++r)
						kind.cost[r] = static_cast<float>(creature->getRecruitCost(GameResID(r)));
					if(grade == 0)
						faction.growth[level] = static_cast<float>(creature->getGrowth());
				}
			}
			factionOf[factionId] = static_cast<int>(planner.factions.size());
			planner.factions.push_back(std::move(faction));
			slotOf.push_back(std::move(slots));
		}

		// ---- the town
		const int f = factionOf[factionId];
		plan::Town entry;
		entry.faction = f;
		if(params.planHall)
			for(const auto & [id, building] : info->buildings) // (planHall) what stands from the start is not in the list, but pays every day
				if(!slotOf[f].count(id) && town->hasBuilt(id))
					for(int r = 0; r < plan::RESOURCES; ++r)
						state.income[r] += static_cast<float>(building->produce[GameResID(r)]);
		int walls = 0;
		for(const auto & [id, slot] : slotOf[f])
		{
			const uint64_t bit = 1ull << slot;
			if(town->hasBuilt(id))
			{
				entry.built |= bit;
				walls = std::max(walls, planner.factions[f].buildings[slot].walls);
				continue;
			}
			const EBuildingState can = cb->canBuildStructure(town, id);
			auto refused = buildRefused.find({town->id.getNum(), id.getNum()});
			if(can == EBuildingState::FORBIDDEN || can == EBuildingState::NO_WATER || can == EBuildingState::BUILDING_ERROR
				|| (refused != buildRefused.end() && today - refused->second < 7))
				entry.closed |= bit;
			if(can == EBuildingState::CANT_BUILD_TODAY)
				entry.mayBuild = false;
		}
		// What adds neither growth nor income is no part of the plan, unless something that does needs it: wood and ore are
		// too short for it. (It comes when the plan has nothing left for this town - see buildByPlan.)
		{
			const auto & all = planner.factions[f].buildings;
			uint64_t wanted = 0;
			for(size_t b = 0; b < all.size(); ++b)
				if(all[b].counts() || all[b].id == BuildingID::MAGES_GUILD_1 || all[b].id == BuildingID::TAVERN)
					wanted |= 1ull << b;
			for(bool more = true; more;)
			{
				more = false;
				for(size_t b = 0; b < all.size(); ++b)
					if((wanted & (1ull << b)) && (all[b].needs & ~wanted))
					{
						wanted |= all[b].needs;
						more = true;
					}
			}
			entry.closed |= ~wanted;
		}
		const float factor = walls >= 3 ? 2.0f : walls == 2 ? 1.5f : 1.0f;
		for(size_t level = 0; level < town->creatures.size() && level < plan::LEVELS; ++level)
		{
			entry.pool[level] = static_cast<float>(town->creatures[level].first);
			if(town->creatures[level].second.empty() || !town->hasBuilt(BuildingID::getDwellingFromLevel(static_cast<int>(level), 0)))
				continue;
			float expected = planner.factions[f].growth[level] * factor;
			for(size_t b = 0; b < planner.factions[f].buildings.size(); ++b)
				if(planner.factions[f].buildings[b].hordeLevel == static_cast<int>(level) && (entry.built & (1ull << b)))
					expected += planner.factions[f].buildings[b].horde;
			entry.flat[level] = std::max(0.0f, static_cast<float>(town->creatureGrowth(static_cast<int>(level))) - expected);
		}
		state.towns.push_back(entry);
		towns.push_back(town->id);
		danger = danger || townInDanger(town);
	}

	// ---- what a building is worth besides growth and income (a guild for our leader, a smith): the old measure, in army value
	if(params.planForeign > 0 && params.planForeign < 1 && (small || params.foreignAll))
	{
		// (planForeign) the troops of another faction find no stack of their kind with the main hero: they fill places or stay at home
		const FactionID home = armyFaction();
		for(const auto & [factionId, f] : factionOf)
			if(home.hasValue() && factionId != home)
				for(size_t level = 0; level < plan::LEVELS; ++level)
					for(auto & kind : planner.factions[f].kinds[level])
						kind.value *= static_cast<float>(level < 4 ? params.planForeign : 0.5 * (1.0 + params.planForeign));
	}
	for(size_t t = 0; t < towns.size(); ++t)
	{
		const auto * town = ownTownById(towns[t]);
		plan::Faction & faction = planner.factions[state.towns[t].faction];
		for(auto & building : faction.buildings)
		{
			// (only what a leader without spells or a realm without a tavern would miss; everything else comes when nothing better can be built)
			if(!building.counts() && building.extra == 0 && town)
				building.extra = static_cast<float>(building.id == BuildingID::MAGES_GUILD_1 || building.id == BuildingID::TAVERN ? params.planExtra : 0.1 * params.planExtra);
			if(params.planHigh > 0 && building.level == 5 && building.grade == 0)
				building.extra = static_cast<float>(params.planHigh) * faction.growth[5] * faction.kinds[5][0].value;
			if(params.planCitadel > 0 && building.walls == 2 && today <= 7)
			{
				building.extra = static_cast<float>(params.planCitadel);
				building.extraBy = 7;
			}
		}
	}

	// ---- the troops we have: their worth, and how many of the plain kinds an upgraded dwelling would improve
	state.plain.assign(planner.factions.size(), {});
	auto count = [&](const CArmedInstance * army)
	{
		if(!army)
			return;
		state.army += params.worthPlan ? armyWorth(*army) : static_cast<double>(army->getArmyStrength());
		for(const auto & [slot, stack] : army->Slots())
		{
			if(!stack || !stack->getCreature())
				continue;
			for(const auto & [factionId, f] : factionOf)
			{
				const CTown * info = factionId.toFaction()->town.get();
				if(!info)
					continue;
				for(size_t level = 0; level < info->creatures.size() && level < plan::LEVELS; ++level)
					if(info->creatures[level].size() > 1 && info->creatures[level].front() == stack->getCreatureID())
						state.plain[f][level] += static_cast<float>(stack->getCount());
			}
		}
	};
	for(const auto * hero : perception.ownHeroes())
		count(hero);
	for(const auto * town : perception.ownTowns())
		if(!town->getGarrisonHero())
			count(town);
	planner.state = state;

	// ---- where the search starts: yesterday's order, income first, dwellings first, and income first in the town furthest on
	using Goals = std::vector<uint8_t>;
	auto goalsOf = [&](size_t t, bool income)
	{
		const plan::Faction & faction = planner.factions[state.towns[t].faction];
		const auto & slots = slotOf[state.towns[t].faction];
		Goals goals;
		auto add = [&](BuildingID id)
		{
			if(auto found = slots.find(id); found != slots.end())
				goals.push_back(static_cast<uint8_t>(found->second));
		};
		auto dwellings = [&](int from, int to, int grade)
		{
			for(int level = from; level <= to; ++level)
				for(size_t b = 0; b < faction.buildings.size(); ++b)
					if(faction.buildings[b].level == level && faction.buildings[b].grade == grade)
						goals.push_back(static_cast<uint8_t>(b));
		};
		if(income)
		{
			add(BuildingID::TOWN_HALL);
			add(BuildingID::CITY_HALL);
			add(BuildingID::CITADEL);
			dwellings(0, 1, 0);
			add(BuildingID::CASTLE);
			add(BuildingID::CAPITOL);
			dwellings(2, 7, 0);
		}
		else
		{
			dwellings(0, 2, 0);
			add(BuildingID::CITADEL);
			dwellings(3, 4, 0);
			add(BuildingID::TOWN_HALL);
			add(BuildingID::CASTLE);
			dwellings(5, 7, 0);
			add(BuildingID::CITY_HALL);
		}
		dwellings(0, 7, 1);
		return goals;
	};
	auto orderOf = [&](const std::function<bool(size_t)> & incomeFirst)
	{
		plan::Order order;
		for(size_t t = 0; t < towns.size(); ++t)
		{
			order.items.push_back(planner.withNeeds(t, goalsOf(t, incomeFirst(t))));
			uint64_t hold = 0;
			for(size_t i = 0; i < order.items.back().size() && i < 10; ++i)
				hold |= 1ull << order.items.back()[i];
			order.hold.push_back(hold);
			order.buy.push_back(0);
			order.towns.push_back(static_cast<uint8_t>(t));
		}
		return order;
	};
	size_t first = 0;
	int most = -1;
	for(size_t t = 0; t < towns.size(); ++t)
	{
		const int standing = static_cast<int>(std::bitset<64>(state.towns[t].built).count());
		if(standing > most)
		{
			most = standing;
			first = t;
		}
	}
	std::vector<plan::Order> starts;
	bool fresh = planItems.empty();
	if(!planItems.empty())
	{
		plan::Order order = orderOf([&](size_t t) { return t == first; });
		order.wait.assign(towns.size(), 0);
		for(size_t t = 0; t < towns.size(); ++t)
		{
			if(auto rests = planRests.find(towns[t]); planner.rests && planner.mayWait && rests != planRests.end() && today - planKeepDay < 28)
				order.wait[t] = rests->second >> (today - planKeepDay);
			auto known = planItems.find(towns[t]);
			if(known == planItems.end())
			{
				fresh = true; // a town that joined us
				continue;
			}
			const auto & slots = slotOf[state.towns[t].faction];
			order.items[t].clear();
			order.hold[t] = 0;
			order.buy[t] = 0;
			for(const auto & [building, flags] : known->second)
				if(auto found = slots.find(BuildingID(building)); found != slots.end())
				{
					order.items[t].push_back(static_cast<uint8_t>(found->second));
					if(flags & 1)
						order.hold[t] |= 1ull << found->second;
					if(flags & 2)
						order.buy[t] |= 1ull << found->second;
				}
		}
		std::vector<uint8_t> sequence;
		for(const auto & id : planTowns)
			for(size_t t = 0; t < towns.size(); ++t)
				if(towns[t] == id)
					sequence.push_back(static_cast<uint8_t>(t));
		for(size_t t = 0; t < towns.size(); ++t)
			if(std::find(sequence.begin(), sequence.end(), static_cast<uint8_t>(t)) == sequence.end())
				sequence.push_back(static_cast<uint8_t>(t));
		order.towns = sequence;
		if(planner.maySell && planKeepDay > 0 && today - planKeepDay <= 2)
			order.keep = planKeep;
		starts.push_back(order);
	}
	starts.push_back(orderOf([&](size_t t) { return t == first; }));
	starts.push_back(orderOf([](size_t) { return true; }));
	starts.push_back(orderOf([](size_t) { return false; }));
	if(planner.mayWait)
		for(const uint8_t days : {uint8_t(2), uint8_t(6)})
		{
			starts.push_back(orderOf([](size_t) { return false; }));
			starts.back().wait.assign(towns.size(), (1ull << days) - 1);
		}

	if(planner.maySell)
	{
		// (planSell) the same orders with the marketplace among the first buildings of the town furthest on, and with what lies
		// about for sale: the search does not find both steps by itself
		const plan::Faction & faction = planner.factions[state.towns[first].faction];
		size_t market = faction.buildings.size();
		bool stands = false;
		for(size_t b = 0; b < faction.buildings.size(); ++b)
			if(faction.buildings[b].market)
				market = b;
		for(const auto & town : state.towns)
			for(size_t b = 0; b < planner.factions[town.faction].buildings.size(); ++b)
				stands = stands || (planner.factions[town.faction].buildings[b].market && (town.built & (1ull << b)));
		const size_t plain = starts.size();
		for(size_t i = planItems.empty() ? 0 : 1; i < plain; ++i)
			starts[i].keep = {{20, 3, 15, 3, 3, 3}};
		if(!stands && market < faction.buildings.size() && !(state.towns[first].closed & (1ull << market)))
			for(size_t i = 0; i < plain; ++i)
				for(const size_t at : {size_t(0), size_t(2)})
				{
					plan::Order order = starts[i];
					auto & items = order.items[first];
					items.erase(std::remove(items.begin(), items.end(), static_cast<uint8_t>(market)), items.end());
					items.insert(items.begin() + std::min(at, items.size()), static_cast<uint8_t>(market));
					order.hold[first] |= 1ull << market;
					order.keep = {{static_cast<uint8_t>(at ? 20 : 10), 0, static_cast<uint8_t>(at ? 15 : 5), 0, 0, 0}};
					order.wait.assign(towns.size(), 0);
					starts.push_back(order);
				}
	}

	// (thorough when a town has joined us and on the first day of a week - once a day)
	const bool thorough = (fresh || today % 7 == 1) && planThoroughDay != today;
	if(thorough)
		planThoroughDay = today;
	const int tries = thorough ? std::max(params.planTries, params.planFirst) : params.planTries;
	const plan::Order best = planner.search(starts, tries, static_cast<uint32_t>(today * 7919 + me.getNum()));
	const bool wanted = logAi->isDebugEnabled() && planLogDay != today;
	const plan::Outcome outcome = planner.run(best, wanted);
	planArmy.assign(outcome.army.begin(), outcome.army.begin() + std::min(planner.days, plan::MAX_DAYS));
	planArmyDay = today;
	if(const size_t first = 7 - (today - 1) % 7; today % 7 != 1 && first < planArmy.size())
		weekGrowth = std::max(0.0, static_cast<double>(planArmy[first] - planArmy[first - 1]));

	// ---- what it says for today, and what we go on from tomorrow
	planItems.clear();
	planTowns.clear();
	planRests.clear();
	for(uint8_t t : best.towns)
		planTowns.push_back(towns[t]);
	for(size_t t = 0; t < towns.size(); ++t)
	{
		const plan::Faction & faction = planner.factions[state.towns[t].faction];
		for(uint8_t b : best.items[t])
			planItems[towns[t]].emplace_back(faction.buildings[b].id, static_cast<int>(((best.hold[t] >> b) & 1) | (((best.buy[t] >> b) & 1) << 1) | (faction.buildings[b].counts() ? 4 : 0)));
		planRests[towns[t]] = best.wait[t];
		const int now = outcome.today.build[t];
		planToday[towns[t]] = now >= 0 ? BuildingID(faction.buildings[now].id) : BuildingID(BuildingID::NONE);
	}
	if(!danger || war)
	{
		for(int r = 0; r < plan::RESOURCES; ++r)
			planHeld[GameResID(r)] = static_cast<int>(std::ceil(outcome.today.held[r]));
		planHeldDay = today;
	}
	// ---- (planSell) wood, ore and the like that nothing in the plan needs, for the gold the troops and buildings lack today
	planKeep = best.keep;
	planKeepDay = today;
	for(int r = 0; r < plan::GOLD; ++r)
		if(const int amount = static_cast<int>(std::floor(outcome.today.sold[r] + 0.01f)); amount > 0)
			planSold[GameResID(r)] = amount;
	// ---- wood, ore and the like that today's buildings lack and the plan pays for in gold - or with other resources
	planDeals = outcome.today.deals;
	planBought.clear();
	for(int r = 0; r < plan::GOLD; ++r)
		if(const int amount = static_cast<int>(std::ceil(outcome.today.bought[r])); amount > 0)
			planBought[GameResID(r)] = amount;
	if(wanted)
	{
		planLogDay = today;
		for(size_t t = 0; t < towns.size(); ++t)
		{
			std::string line;
			int shown = 0;
			for(const auto & [d, b] : outcome.log[t])
				if(shown++ < 8)
					line += boost::str(boost::format(" +%d %s") % d % planner.factions[state.towns[t].faction].buildings[b].name);
			logAi->debug("FairAI %s day %d: build plan for %s:%s", me.toString(), today, ownTownById(towns[t])->getNameTranslated(), line);
		}
		if(!state.guards.empty())
			logAi->debug("FairAI %s day %d: build plan: the guards around our towns ask for %.0f to %.0f (half of them for %.0f), so we get at %.0f %% of the finds today", me.toString(), today,
				state.guards.front(), state.guards.back(), state.guards[state.guards.size() / 2], 100.0f * planner.openShare(state.army));
		logAi->debug("FairAI %s day %d: build plan: army %.0f, expected %.0f in a week, %.0f in two, %.0f in three; kept back: gold %d, wood %d, ore %d; mines wood %.0f ore %.0f gold %.0f; the map gives wood %.1f ore %.1f rare %.1f gold %.0f a day", me.toString(), today,
			state.army, outcome.army[7], outcome.army[14], outcome.army[21], planHeld[GameResID::GOLD], planHeld[GameResID::WOOD], planHeld[GameResID::ORE],
			state.income[GameResID::WOOD], state.income[GameResID::ORE], state.income[GameResID::GOLD],
			state.finds[GameResID::WOOD], state.finds[GameResID::ORE], state.finds[GameResID::CRYSTAL], state.finds[GameResID::GOLD]);
	}
}

/// the faction most of the main hero's army comes from, by army value (without a main hero: that of most of our towns)
FactionID AdventureAI::armyFaction() const
{
	const CGHeroInstance * leader = ownHero(mainHero);
	std::map<FactionID, double> worth;
	if(leader)
		for(const auto & [slot, stack] : leader->Slots())
			if(stack && stack->getCreature())
				worth[stack->getCreature()->getFactionID()] += static_cast<double>(stack->getCount()) * stack->getCreature()->getAIValue();
	FactionID best = FactionID::NONE;
	double most = 0;
	for(const auto & [faction, value] : worth)
		if(value > most)
		{
			// (only a faction we have a town of: the plan is about our towns)
			const auto towns = perception.ownTowns();
			if(std::any_of(towns.begin(), towns.end(), [f = faction](const auto * town) { return town->getFactionID() == f; }))
			{
				most = value;
				best = faction;
			}
		}
	return best.hasValue() ? best : ownFaction(leader);
}

/// (planSell) sells what the plan of today sells: the resources that none of its buildings needs
void AdventureAI::sellByPlan()
{
	if(planSold.empty())
		return;
	const IMarket * market = resourceMarket();
	if(!market)
		return; // (the marketplace is not up yet: tomorrow's plan)
	for(const auto & [res, amount] : planSold)
	{
		int give = 0;
		int get = 0;
		if(!market->getOffer(res, GameResID::GOLD, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0)
			continue;
		const int lots = std::min<int>(amount, spendable()[res]) / give;
		if(lots <= 0)
			continue;
		logAi->info("FairAI %s day %d: selling %d %s for %d gold (the plan needs none of it)", me.toString(), today, lots * give, res.toResource()->getJsonKey(), lots * get);
		cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, res, GameResID(GameResID::GOLD), lots * give);
		gateway.waitTillFree();
		if(statsFile)
			stats[phaseOf(today)]["soldByPlan"] += static_cast<double>(lots * get);
	}
	planSold.clear();
}

/// (buildPlanner) builds what the plan says for this town today; false: the plan has nothing to say, the old rules decide
bool AdventureAI::buildByPlan(const CGTownInstance * town)
{
	if(!params.buildPlanner || !town || town->id == grailTown)
		return false;
	auto entry = planToday.find(town->id);
	if(entry == planToday.end())
		return false;
	const CTown * info = town->getTown();
	// nothing left that adds to growth or income: the old rules see to guilds and the like
	if(auto items = planItems.find(town->id); items == planItems.end() || items->second.empty())
		return false;
	// what the next buildings of the plan lack: heroes value those resources more
	if(auto items = planItems.find(town->id); items != planItems.end())
	{
		const ResourceSet have = cb->getResourceAmount();
		int looked = 0;
		for(const auto & [building, flags] : items->second)
		{
			const BuildingID id(building);
			if(!(flags & 4) || id == entry->second || town->hasBuilt(id) || cb->canBuildStructure(town, id) != EBuildingState::NO_RESOURCES)
				continue;
			if(looked++ >= 3)
				break;
			const ResourceSet & cost = info->buildings.at(id)->resources;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				if(res != GameResID::GOLD && cost[res] > have[res])
					resourceNeed[res.getNum()] = std::max(resourceNeed[res.getNum()], static_cast<int>(cost[res] - have[res]));
		}
	}
	const BuildingID id = entry->second;
	if(id == BuildingID::NONE)
		return true;
	entry->second = BuildingID::NONE;
	barterByPlan();
	if(!planBought.empty())
	{
		if(const IMarket * market = resourceMarket())
			for(const auto & [res, amount] : planBought)
			{
				int give = 0;
				int get = 0;
				if(!market->getOffer(GameResID::GOLD, res, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0)
					continue;
				const int lots = (amount + get - 1) / get;
				if(static_cast<int64_t>(cb->getResourceAmount()[GameResID::GOLD]) < static_cast<int64_t>(lots) * give)
					continue;
				logAi->info("FairAI %s day %d: buying %d %s for %d gold (the plan builds with it today)", me.toString(), today, lots * get, res.toResource()->getJsonKey(), lots * give);
				cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, GameResID(GameResID::GOLD), res, lots * give);
				gateway.waitTillFree();
			}
		planBought.clear();
	}
	const EBuildingState can = cb->canBuildStructure(town, id);
	if(can == EBuildingState::PREREQUIRES)
	{
		// the plan is wrong about what this building needs: the old rules build today, the plan leaves it out for a week
		logAi->warn("FairAI %s day %d: the plan wants %s in %s, but the game asks for another building first", me.toString(), today,
			info->buildings.at(id)->getNameTranslated(), town->getNameTranslated());
		buildRefused[{town->id.getNum(), id.getNum()}] = today;
		return false;
	}
	if(can != EBuildingState::ALLOWED || !cb->getResourceAmount().canAfford(info->buildings.at(id)->resources))
		return true;
	logAi->info("FairAI %s day %d: building %s in %s (by the plan)", me.toString(), today, info->buildings.at(id)->getNameTranslated(), town->getNameTranslated());
	cb->buildBuilding(town, id);
	if(!town->hasBuilt(id))
	{
		buildRefused[{town->id.getNum(), id.getNum()}] = today;
		logAi->warn("FairAI %s: building %s was rejected (not asked again for a week)", me.toString(), info->buildings.at(id)->getNameTranslated());
	}
	return true;
}

/// (planBarter) today's exchanges of the plan: what is left over of one resource for what its buildings lack of another
void AdventureAI::barterByPlan()
{
	const IMarket * market = planDeals.empty() ? nullptr : resourceMarket();
	if(!market)
		return;
	for(const auto & [from, to, units] : std::exchange(planDeals, {}))
	{
		const GameResID given(from);
		const GameResID taken(to);
		int give = 0;
		int get = 0;
		if(!market->getOffer(given, taken, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0)
			continue;
		const int lots = std::min((units + get - 1) / get, static_cast<int>(cb->getResourceAmount()[given]) / give);
		if(lots <= 0)
			continue;
		logAi->info("FairAI %s day %d: trading %d %s for %d %s (the plan builds with it today)", me.toString(), today, lots * give, given.toResource()->getJsonKey(),
			lots * get, taken.toResource()->getJsonKey());
		cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, given, taken, lots * give);
		gateway.waitTillFree();
	}
}

}
