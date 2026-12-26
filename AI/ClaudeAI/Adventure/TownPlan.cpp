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

namespace CAI
{

/// (buildPlanner) What the planner of BuildPlan.h needs to know, taken from what we may see: our own towns, our own
/// stock, our own mines. Nothing here looks at another player.
void AdventureAI::updateBuildPlan()
{
	planToday.clear();
	planHeld = ResourceSet();
	planHeldDay = -100;
	if(!params.buildPlanner || perception.ownTowns().empty())
		return;

	plan::Planner & planner = townPlanner;
	planner.factions.clear();
	planner.days = params.planDays;
	planner.ripeDay = params.planRipe;
	planner.least = params.planLeast;
	plan::State state;
	state.day = today;
	const ResourceSet have = spendable();
	for(int r = 0; r < plan::RESOURCES; ++r)
		state.have[r] = static_cast<float>(have[GameResID(r)]);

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
		state.finds[r] = static_cast<float>(r == GameResID::GOLD ? params.planFindGold : (r == GameResID::WOOD || r == GameResID::ORE) ? params.planFindWood : 0.5 * params.planFindWood * 0.6);

	// a sawmill and an ore pit are near every start: while we hold none the plan counts on one from the fourth day on
	state.laterDay = std::max(4, today + 3);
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
			for(size_t level = 0; level < info->creatures.size() && level < plan::LEVELS; ++level)
			{
				for(size_t grade = 0; grade < info->creatures[level].size() && grade < 2; ++grade)
				{
					const CCreature * creature = info->creatures[level][grade].toCreature();
					if(!creature)
						continue;
					plan::Kind & kind = faction.kinds[level][grade];
					kind.value = static_cast<float>(creature->getAIValue());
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
	for(size_t t = 0; t < towns.size(); ++t)
	{
		const auto * town = ownTownById(towns[t]);
		plan::Faction & faction = planner.factions[state.towns[t].faction];
		for(auto & building : faction.buildings)
		{
			const bool counted = building.level >= 0 || building.walls >= 2 || building.hordeLevel >= 0
				|| std::any_of(building.income.begin(), building.income.end(), [](float x) { return x > 0; });
			if(!counted && building.extra == 0 && town)
				building.extra = static_cast<float>(std::min(0.5 * buildingValue(town, BuildingID(building.id)) / std::max(0.1, params.goldPerArmyValue), params.planExtra));
		}
	}

	// ---- the troops we have: their worth, and how many of the plain kinds an upgraded dwelling would improve
	state.plain.assign(planner.factions.size(), {});
	auto count = [&](const CArmedInstance * army)
	{
		if(!army)
			return;
		state.army += static_cast<double>(army->getArmyStrength());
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
		for(size_t t = 0; t < towns.size(); ++t)
		{
			auto known = planItems.find(towns[t]);
			if(known == planItems.end())
			{
				fresh = true; // a town that joined us
				continue;
			}
			const auto & slots = slotOf[state.towns[t].faction];
			order.items[t].clear();
			order.hold[t] = 0;
			for(const auto & [building, held] : known->second)
				if(auto found = slots.find(BuildingID(building)); found != slots.end())
				{
					order.items[t].push_back(static_cast<uint8_t>(found->second));
					if(held)
						order.hold[t] |= 1ull << found->second;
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
		starts.push_back(order);
	}
	starts.push_back(orderOf([&](size_t t) { return t == first; }));
	starts.push_back(orderOf([](size_t) { return true; }));
	starts.push_back(orderOf([](size_t) { return false; }));

	// (thorough when a town has joined us and on the first day of a week - once a day)
	const bool thorough = (fresh || today % 7 == 1) && planThoroughDay != today;
	if(thorough)
		planThoroughDay = today;
	const int tries = thorough ? std::max(params.planTries, params.planFirst) : params.planTries;
	const plan::Order best = planner.search(starts, tries, static_cast<uint32_t>(today * 7919 + me.getNum()));
	const bool wanted = logAi->isDebugEnabled() && planLogDay != today;
	const plan::Outcome outcome = planner.run(best, wanted);

	// ---- what it says for today, and what we go on from tomorrow
	planItems.clear();
	planTowns.clear();
	for(uint8_t t : best.towns)
		planTowns.push_back(towns[t]);
	for(size_t t = 0; t < towns.size(); ++t)
	{
		const plan::Faction & faction = planner.factions[state.towns[t].faction];
		for(uint8_t b : best.items[t])
			planItems[towns[t]].emplace_back(faction.buildings[b].id, (best.hold[t] >> b) & 1);
		const int now = outcome.today.build[t];
		planToday[towns[t]] = now >= 0 ? BuildingID(faction.buildings[now].id) : BuildingID(BuildingID::NONE);
	}
	if(!danger)
	{
		for(int r = 0; r < plan::RESOURCES; ++r)
			planHeld[GameResID(r)] = static_cast<int>(std::ceil(outcome.today.held[r]));
		planHeldDay = today;
	}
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
		logAi->debug("FairAI %s day %d: build plan: army %.0f, expected %.0f in a week, %.0f in two, %.0f in three; kept back: gold %d, wood %d, ore %d; mines wood %.0f ore %.0f gold %.0f", me.toString(), today,
			state.army, outcome.army[7], outcome.army[14], outcome.army[21], planHeld[GameResID::GOLD], planHeld[GameResID::WOOD], planHeld[GameResID::ORE],
			state.income[GameResID::WOOD], state.income[GameResID::ORE], state.income[GameResID::GOLD]);
	}
}

/// (buildPlanner) builds what the plan says for this town today; false: the plan has nothing to say, the old rules decide
bool AdventureAI::buildByPlan(const CGTownInstance * town)
{
	if(!params.buildPlanner || !town)
		return false;
	auto entry = planToday.find(town->id);
	if(entry == planToday.end())
		return false;
	const CTown * info = town->getTown();
	// what the next buildings of the plan lack: heroes value those resources more, and gold to spare may buy them
	if(auto items = planItems.find(town->id); items != planItems.end())
	{
		const ResourceSet have = cb->getResourceAmount();
		int looked = 0;
		for(const auto & [building, held] : items->second)
		{
			const BuildingID id(building);
			if(id == entry->second || town->hasBuilt(id) || cb->canBuildStructure(town, id) != EBuildingState::NO_RESOURCES)
				continue;
			if(looked++ >= 3)
				break;
			const ResourceSet & cost = info->buildings.at(id)->resources;
			blockedBuildings[{town->id.getNum(), building}] = 3.0 - looked;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				if(res != GameResID::GOLD && cost[res] > have[res])
					resourceNeed[res.getNum()] = std::max(resourceNeed[res.getNum()], static_cast<int>(cost[res] - have[res]));
		}
	}
	const BuildingID id = entry->second;
	if(id == BuildingID::NONE)
		return true;
	entry->second = BuildingID::NONE;
	if(cb->canBuildStructure(town, id) != EBuildingState::ALLOWED || !cb->getResourceAmount().canAfford(info->buildings.at(id)->resources))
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

}
