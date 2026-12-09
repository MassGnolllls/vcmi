/*
 * AdventureAI.cpp, part of VCMI engine - FairAI
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "AdventureAI.h"
#include <cstdio>
#include <fstream>
#include "../Combat/CombatSim.h"
#include "../Combat/SpellSim.h"

#include "../FairAI.h"
#include "../Perception/Perception.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/CSkillHandler.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusCustomTypes.h"
#include <vcmi/Faction.h>
#include "../../../lib/CConfigHandler.h"
#include "../../../lib/StartInfo.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/callback/CCallback.h"
#include "../../../lib/entities/ResourceTypeHandler.h"
#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/entities/artifact/ArtBearer.h"
#include "../../../lib/networkPacks/ArtifactLocation.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/entities/artifact/ArtifactUtils.h"
#include "../../../lib/entities/building/CBuilding.h"
#include "../../../lib/entities/faction/CTown.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/hero/CHeroClass.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/spells/Problem.h"
#include "../../../lib/mapObjects/CGDwelling.h"
#include "../../../lib/mapObjects/CGMarket.h"
#include "../../../lib/mapObjects/CQuest.h"
#include "../../../lib/mapObjects/FlaggableMapObject.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapObjects/TownBuildingInstance.h"
#include "../../../lib/mapObjects/IMarket.h"
#include "../../../lib/mapObjects/IOwnableObject.h"
#include "../../../lib/mapObjects/MiscObjects.h"
#include "../../../lib/mapObjects/ObjectTemplate.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/adventure/TownPortalEffect.h"
#include "../../../lib/ResourceSet.h"
#include "../../../lib/gameState/UpgradeInfo.h"
#include "../../../lib/gameState/QuestInfo.h"
#include "../../../lib/mapObjects/army/CStackInstance.h"
#include "../../../lib/mapObjects/army/CStackBasicDescriptor.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/rewardable/Limiter.h"
#include "../../../lib/bonuses/Limiters.h"
#include "../../../lib/rewardable/Reward.h"
#include "../../../lib/networkPacks/Component.h"
#include "../../../lib/pathfinder/CGPathNode.h"
#include "../../../lib/pathfinder/PathfinderOptions.h"
#include "../../../lib/pathfinder/PathfindingRules.h"
#include "../../../lib/mapping/TerrainTile.h"
#include "../../../lib/TerrainHandler.h"
#include "../../../lib/RoadHandler.h"

#include <queue>
#include <regex>

namespace FAI
{

namespace
{
constexpr int MAX_STEPS_PER_HERO = 300;
constexpr int MAX_FAILURES_PER_HERO = 8;
constexpr double TURN_TIME_BUDGET_SEC = 30.0;

/// Secondary skill preference, indexed by the standard HoMM3 skill order
/// (pathfinding, archery, logistics, scouting, diplomacy, navigation, leadership, wisdom,
///  mysticism, luck, ballistics, eagle eye, necromancy, estates, fire, air, water, earth,
///  scholar, tactics, artillery, learning, offence, armorer, intelligence, sorcery,
///  resistance, first aid)
constexpr std::array<double, 28> SKILL_PRIORITY = {
	3, 6, 10, 2, 4, 0, 6, 6,
	2, 4, 3, 0, 9, 4, 5, 7, 5, 8,
	1, 5, 3, 2, 8, 8, 3, 3,
	5, 1
};
constexpr int FIRST_MAGIC_SCHOOL = 14;
constexpr int LAST_MAGIC_SCHOOL = 17;

double stackValue(const CStackInstance * stack)
{
	if(!stack || !stack->getCreature())
		return 0;
	return static_cast<double>(stack->getCreature()->getAIValue()) * stack->getCount();
}

/// Weighted count of unexplored tiles a hero would reveal standing on a tile
/// (same circle as CGameInfoCallback::getTilesInRange: floor(distance) <= radius)
class RevealGrid
{
public:
	RevealGrid(const CCallback & cb, const std::set<int3> & stale, double staleWeight)
	{
		size = cb.getMapSize();
		weights.assign(static_cast<size_t>(size.x) * size.y * size.z, 0.0f);
		for(int z = 0; z < size.z; ++z)
			for(int y = 0; y < size.y; ++y)
				for(int x = 0; x < size.x; ++x)
				{
					int3 tile(x, y, z);
					if(!cb.isVisible(tile))
						weights[index(x, y, z)] = stale.count(tile) ? static_cast<float>(staleWeight) : 1.0f;
				}
	}

	double count(const int3 & c, int r)
	{
		if(r != cachedRadius)
		{
			offsets.clear();
			for(int dx = -r; dx <= r; ++dx)
				for(int dy = -r; dy <= r; ++dy)
					if(dx * dx + dy * dy < (r + 1) * (r + 1))
						offsets.emplace_back(dx, dy);
			cachedRadius = r;
		}
		double total = 0;
		for(const auto & [dx, dy] : offsets)
		{
			int x = c.x + dx;
			int y = c.y + dy;
			if(x >= 0 && y >= 0 && x < size.x && y < size.y)
				total += weights[index(x, y, c.z)];
		}
		return total;
	}

	/// unexplored tiles (weighted) in the square of side 2r+1 around a tile: is there a whole region out there?
	double countBox(const int3 & c, int r)
	{
		if(sums.empty())
		{
			// summed-area table per level, with a border of zeros
			const size_t w = size.x + 1;
			sums.assign(w * (size.y + 1) * size.z, 0.0);
			for(int z = 0; z < size.z; ++z)
				for(int y = 0; y < size.y; ++y)
					for(int x = 0; x < size.x; ++x)
						sumAt(x + 1, y + 1, z) = weights[index(x, y, z)] + sumAt(x, y + 1, z) + sumAt(x + 1, y, z) - sumAt(x, y, z);
		}
		const int x0 = std::max(0, c.x - r);
		const int y0 = std::max(0, c.y - r);
		const int x1 = std::min(size.x, c.x + r + 1);
		const int y1 = std::min(size.y, c.y + r + 1);
		return sumAt(x1, y1, c.z) - sumAt(x0, y1, c.z) - sumAt(x1, y0, c.z) + sumAt(x0, y0, c.z);
	}

	/// share of unexplored tiles in that square (the part of it that lies on the map)
	double boxShare(const int3 & c, int r)
	{
		const int x0 = std::max(0, c.x - r);
		const int y0 = std::max(0, c.y - r);
		const int x1 = std::min(size.x, c.x + r + 1);
		const int y1 = std::min(size.y, c.y + r + 1);
		return countBox(c, r) / std::max(1, (x1 - x0) * (y1 - y0));
	}

	/// does the land we know end here - is a tile next to this one unexplored?
	bool edge(const int3 & c) const
	{
		for(int dx = -1; dx <= 1; ++dx)
			for(int dy = -1; dy <= 1; ++dy)
			{
				const int x = c.x + dx;
				const int y = c.y + dy;
				if((dx || dy) && x >= 0 && y >= 0 && x < size.x && y < size.y && weights[index(x, y, c.z)] > 0)
					return true;
			}
		return false;
	}

private:
	int3 size;
	std::vector<float> weights;
	std::vector<double> sums;
	std::vector<std::pair<int, int>> offsets;
	int cachedRadius = -1;
	size_t index(int x, int y, int z) const { return (static_cast<size_t>(z) * size.y + y) * size.x + x; }
	double & sumAt(int x, int y, int z) { return sums[(static_cast<size_t>(z) * (size.y + 1) + y) * (size.x + 1) + x]; }
};

}

// ======================================================================= params

void Params::loadOverrides(int playerIndex)
{
	// 1. arena settings, per player; 2. FAI_PARAMS environment variable (JSON object, all FairAI players)
	JsonNode values;
	const JsonNode & list = settings["session"]["arena"]["fairaiParams"];
	if(list.isVector() && playerIndex >= 0 && playerIndex < static_cast<int>(list.Vector().size()))
		values = list.Vector()[playerIndex];
	if(!values.isStruct())
	{
		const char * env = std::getenv("FAI_PARAMS");
		if(!env || !*env)
			return;
		try
		{
			values = JsonNode(reinterpret_cast<const std::byte *>(env), std::strlen(env), "FAI_PARAMS");
		}
		catch(const std::exception & e)
		{
			logAi->error("FairAI: cannot parse FAI_PARAMS: %s", e.what());
			return;
		}
	}
	if(!values.isStruct())
		return;
	logAi->info("FairAI: parameter overrides %s", values.toCompactString());

	auto read = [&values](const char * name, auto & field)
	{
		const JsonNode & v = values[name];
		if(v.isNumber())
			field = static_cast<std::remove_reference_t<decltype(field)>>(v.Float());
	};
	read("goldPerArmyValue", goldPerArmyValue);
	read("resourceValueFactor", resourceValueFactor);
	read("safetyRatio", safetyRatio);
	read("dangerUpperWeight", dangerUpperWeight);
	read("safetyRatioHero", safetyRatioHero);
	read("safetyRatioSecondary", safetyRatioSecondary);
	read("lossFactor", lossFactor);
	read("lossAversion", lossAversion);
	read("expValueMain", expValueMain);
	read("expValueOther", expValueOther);
	read("unlockFactor", unlockFactor);
	read("travelOffset", travelOffset);
	read("stickiness", stickiness);
	read("explorationTileValue", explorationTileValue);
	read("staleTileWeight", staleTileWeight);
	read("maxTravelTurns", maxTravelTurns);
	read("incomeHorizonDays", incomeHorizonDays);
	read("dwellingHorizonWeeks", dwellingHorizonWeeks);
	read("primarySkillValueMain", primarySkillValueMain);
	read("primarySkillValueOther", primarySkillValueOther);
	read("ferryFactor", ferryFactor);
	read("reinforceFactor", reinforceFactor);
	read("heroGoldReserve", heroGoldReserve);
	read("threatRadius", threatRadius);
	read("threatReach", threatReach);
	read("enemyHeroFactor", enemyHeroFactor);
	read("threatTolerance", threatTolerance);
	read("threatToleranceSecondary", threatToleranceSecondary);
	read("defenceWallsFort", defenceWallsFort);
	read("defenceWallsCitadel", defenceWallsCitadel);
	read("fleeGain", fleeGain);
	read("standFast", standFast);
	read("antiOscillation", antiOscillation);
	read("boats", boats);
	read("townDefenceValue", townDefenceValue);
	read("retreatValue", retreatValue);
	read("collectorRadius", collectorRadius);
	read("wallsFactor", wallsFactor);
	read("maxHeroes", maxHeroes);
	read("keepGarrison", keepGarrison);
	read("collectorsRoam", collectorsRoam);
	read("tavernArmies", tavernArmies);
	read("garrisonShare", garrisonShare);
	read("mageGuildValue", mageGuildValue);
	read("buyWarMachines", buyWarMachines);
	read("pathThreats", pathThreats);
	read("townGuard", townGuard);
	read("siegeCost", siegeCost);
	read("baitStacks", baitStacks);
	read("scouts", scouts);
	read("moveSpells", moveSpells);
	read("concentrate", concentrate);
	read("threatGrowth", threatGrowth);
	read("neutralTownValue", neutralTownValue);
	read("enemyTownValue", enemyTownValue);
	read("spellSearch", spellSearch);
	read("simAbilities", simAbilities);
	read("simMultiHex", simMultiHex);
	read("simAfterHit", simAfterHit);
	read("manaShare", manaShare);
	read("spellForecast", spellForecast);
	read("magicWorth", magicWorth);
	read("safeParts", safeParts);
	read("townWorth", townWorth);
	read("secondArmy", secondArmy);
	read("townHeroes", townHeroes);
	read("spareStock", spareStock);
	read("townKeep", townKeep);
	read("lastTowns", lastTowns);
	read("heroLossPause", heroLossPause);
	read("evacuateRatio", evacuateRatio);
	read("secondArmyEdge", secondArmyEdge);
	read("freshHeroes", freshHeroes);
	read("trappedHome", trappedHome);
	read("townHop", townHop);
	read("heavyPartValue", heavyPartValue);
	read("heavyPartShare", heavyPartShare);
	read("battlePlan", battlePlan);
	read("guardOracle", guardOracle);
	read("guardOracleUntil", guardOracleUntil);
	read("guardModel", guardModel);
	read("ownCasters", ownCasters);
	read("planVsPlayers", planVsPlayers);
	read("modelSearch", modelSearch);
	read("detour", detour);
	read("kitePlan", kitePlan);
	read("freeKite", freeKite);
	read("latePlan", latePlan);
	read("tour", tour);
	read("wholeCreatures", wholeCreatures);
	read("forecastPlans", forecastPlans);
	read("fightForecast", fightForecast);
	read("maxLossShare", maxLossShare);
	read("maxLossShareIdle", maxLossShareIdle);
	read("maxLossShareSecondary", maxLossShareSecondary);
	read("forecastCalib", forecastCalib);
	read("forecastCalibWeight", forecastCalibWeight);
	read("forecastCalibMemory", forecastCalibMemory);
	read("shooterDwellings", shooterDwellings);
	read("shooterDwellingDays", shooterDwellingDays);
	read("forecastSafeShare", forecastSafeShare);
	read("guardKillValue", guardKillValue);
	read("couriers", couriers);
	read("earlyGoldDays", earlyGoldDays);
	read("heroesWeek1", heroesWeek1);
	read("heroesWeek3", heroesWeek3);
	read("heroesLater", heroesLater);
	read("sellSurplus", sellSurplus);
	read("skillChoice", skillChoice);
	read("resourcePlan", resourcePlan);
	read("artifactCare", artifactCare);
	read("tables", tables);
	read("sites", sites);
	read("armyFit", armyFit);
	read("fastKeeper", fastKeeper);
	read("passage", passage);
	read("breakout", breakout);
	read("breakoutSlack", breakoutSlack);
	read("breakoutSlackDays", breakoutSlackDays);
	read("breakoutReady", breakoutReady);
	read("worstCaseRatio", worstCaseRatio);
	read("boatGuards", boatGuards);
	read("breakoutLoss", breakoutLoss);
	read("idleBuild", idleBuild);
	read("saveFor", saveFor);
	read("saveDays", saveDays);
	read("saveMinScore", saveMinScore);
	read("towerGuard", towerGuard);
	read("threatSpend", threatSpend);
	read("threatSpendHold", threatSpendHold);
	read("idleGold", idleGold);
	read("idleRho", idleRho);
	read("idleReserve", idleReserve);
	read("manaValueMain", manaValueMain);
	read("moveValueMain", moveValueMain);
	read("patienceStep", patienceStep);
	read("resourceNeedFactor", resourceNeedFactor);
	read("guardFogFactor", guardFogFactor);
	read("unlockDirect", unlockDirect);
	read("heroModel", heroModel);
	read("heroEdge", heroEdge);
	read("heroTolerance", heroTolerance);
	read("leaderFocus", leaderFocus);
	read("campaignEdge", campaignEdge);
	read("noChase", noChase);
	read("fetchByShare", fetchByShare);
	read("fetchShare", fetchShare);
	read("heroForecast", heroForecast);
	read("surrender", surrender);
	read("surrenderMinArmy", surrenderMinArmy);
	read("nightWatch", nightWatch);
	read("boldBehind", boldBehind);
	read("gather", gather);
	read("gatherDays", gatherDays);
	read("primaryByArmy", primaryByArmy);
	read("statPlaces", statPlaces);
	read("statHorizonArmy", statHorizonArmy);
	read("statPlaceOther", statPlaceOther);
	read("statDetourFree", statDetourFree);
	read("race", race);
	read("raceHorizon", raceHorizon);
	read("raceMemory", raceMemory);
	read("raceMainShare", raceMainShare);
	read("interceptEdge", interceptEdge);
	read("raceFree", raceFree);
	read("raceLastTown", raceLastTown);
	read("townPortal", townPortal);
	read("townGuards", townGuards);
	read("lastChance", lastChance);
	read("scoutAll", scoutAll);
	read("scoutHorizon", scoutHorizon);
	read("raceTrack", raceTrack);
	read("homeRing", homeRing);
	read("homeRingDays", homeRingDays);
	read("homeRingLoss", homeRingLoss);
	read("raceBind", raceBind);
	read("areaAim", areaAim);
	read("heroMerge", heroMerge);
	read("collectorRing", collectorRing);
	read("dwellingRounds", dwellingRounds);
	read("seaAccess", seaAccess);
	read("seaScouts", seaScouts);
	read("payEval", payEval);
	read("expPlaces", expPlaces);
	read("heroesByWork", heroesByWork);
	read("heroWorkValue", heroWorkValue);
	read("artCarry", artCarry);
	read("artCarryMin", artCarryMin);
	read("pathPickup", pathPickup);
	read("pathPickupFree", pathPickupFree);
	read("slowForecast", slowForecast);
	read("castForecast", castForecast);
	read("homeFirst", homeFirst);
	read("approachGuards", approachGuards);
	read("closeIn", closeIn);
	read("shooterStay", shooterStay);
	read("obeliskValue", obeliskValue);
	read("firstShooter", firstShooter);
	read("battleSettle", battleSettle);
	read("rehireLeader", rehireLeader);
	read("mustPick", mustPick);
	read("heroDuel", heroDuel);
	read("upgradeRun", upgradeRun);
	read("courierCare", courierCare);
	read("raiseHold", raiseHold);
	read("skillOrder", skillOrder);
	read("riskCheck", riskCheck);
	read("riskSafeShare", riskSafeShare);
	read("casterForecast", casterForecast);
	read("islandRule", islandRule);
	read("islandExplored", islandExplored);
	read("islandTowns", islandTowns);
	read("richGateValue", richGateValue);
	read("richGateLoss", richGateLoss);
	read("tradeRule", tradeRule);
	read("tradeWoodOre", tradeWoodOre);
	read("tradeRare", tradeRare);
	read("tradeGoldWeeks", tradeGoldWeeks);
	read("skillArtifacts", skillArtifacts);
	read("teleportCare", teleportCare);
	read("nightStops", nightStops);
	read("portalRule", portalRule);
	read("capitalRule", capitalRule);
	read("guildRule", guildRule);
	read("mineWeek", mineWeek);
	read("townReach", townReach);
	read("sideHeroes", sideHeroes);
	read("boatSpells", boatSpells);
	read("artSwap", artSwap);
	read("enemyMobility", enemyMobility);
	read("raiseDead", raiseDead);
	read("raiseNeutral", raiseNeutral);
	read("blowFirst", blowFirst);
	read("leaderChoice", leaderChoice);
	read("leaderMargin", leaderMargin);
	read("scrollValue", scrollValue);
	read("smallMap", smallMap);
	read("calibLeaders", calibLeaders);
	read("fleeAll", fleeAll);
	read("courierFund", courierFund);
	read("drainPlan", drainPlan);
	read("skeletonCare", skeletonCare);
	read("manaCare", manaCare);
	read("safeExits", safeExits);
	read("spellCharge", spellCharge);
	read("seerAsk", seerAsk);
	if(artCarry)
		artifactCare = 1; // (artCarry) heroes wear the best and hand artifacts on when they meet
	read("fillSlots", fillSlots);
	read("cheapClear", cheapClear);
	read("garrisonBehind", garrisonBehind);
	read("coverDark", coverDark);
	read("dwellingTownGrowth", dwellingTownGrowth);
	read("dwellingEarly", dwellingEarly);
	read("earlyDetour", earlyDetour);
	read("supplyWeek", supplyWeek);
	read("formation", formation);
	read("useTactics", useTactics);
	read("townLearning", townLearning);
	read("townSpellValue", townSpellValue);
	read("ownerPlan", ownerPlan);
	read("ownerLoss", ownerLoss);
	read("heroShare", heroShare);
	read("nearDays", nearDays);
	read("nearDaysSecondary", nearDaysSecondary);
	read("lessonDetour", lessonDetour);
	read("cheapClearShare", cheapClearShare);
	read("raceBindDays", raceBindDays);
	read("raceBindRest", raceBindRest);
	read("trade", trade);
	read("tradeMargin", tradeMargin);
	read("tradeBoost", tradeBoost);
	read("scoutSearchShare", scoutSearchShare);
	read("boldEdge", boldEdge);
	read("veterans", veterans);
	read("earlyGoldContact", earlyGoldContact);
	read("regionValue", regionValue);
	read("mainHorizon", mainHorizon);
	read("refillShare", refillShare);
	read("passOwn", passOwn);
	read("muster", muster);
	read("musterShare", musterShare);
	read("musterBoost", musterBoost);
	read("supplyRuns", supplyRuns);
	read("relayChain", relayChain);
	read("wardens", wardens);
	read("wardenShare", wardenShare);
	read("wardenMinValue", wardenMinValue);
	read("wardenFromDay", wardenFromDay);
	read("chainSpacing", chainSpacing);
	read("chainShare", chainShare);
	read("chainLeash", chainLeash);
	read("chainMaxLinks", chainMaxLinks);
	read("armyFirst", armyFirst);
	read("townAmbush", townAmbush);
	read("campaignPrior", campaignPrior);
	read("garrisonRoom", garrisonRoom);
	read("magicFocus", magicFocus);
	read("heroChoice", heroChoice);
	read("fortress", fortress);
	read("lastStand", lastStand);
	read("fortressRatio", fortressRatio);
	read("fortressDays", fortressDays);
	read("fortressRadius", fortressRadius);
	read("roomFactor", roomFactor);
	read("exploreRegion", exploreRegion);
	read("fetchRoundTrip", fetchRoundTrip);
	read("supplyShare", supplyShare);
	read("supplyDays", supplyDays);
	read("seekTowns", seekTowns);
	read("minSafetyRatio", minSafetyRatio);
	read("exploreMaxTurns", exploreMaxTurns);
	read("huntFactor", huntFactor);
	read("collectorsTakeGarrison", collectorsTakeGarrison);
}

// ======================================================================= setup

AdventureAI::AdventureAI(FairAIGateway & gateway, std::shared_ptr<CCallback> cb, Perception & perception, PlayerColor me)
	: gateway(gateway)
	, cb(std::move(cb))
	, perception(perception)
	, me(me)
{
	params.loadOverrides(me.getNum());
	gateway.setBattleSettle(params.battleSettle);
	statsFile = std::getenv("FAI_STATS"); // the test bench asks for statistics of this game
	if(statsFile && !*statsFile)
		statsFile = nullptr;
	Combat::setMultiHex(params.simMultiHex != 0); // the forecasts of the adventure AI use the same simulator
	Combat::setAfterHit(params.simAfterHit != 0);
	Combat::setWholeCreatures(params.wholeCreatures != 0);
}

AdventureAI::~AdventureAI() = default;

ResourceSet AdventureAI::spendable() const
{
	ResourceSet stock = cb->getResourceAmount();
	if(today - earmarkDay <= 3)
	{
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			stock[res] = std::max<TResource>(0, stock[res] - earmark[res]);
	}
	if(params.saveFor && today - savingsDay <= 1)
	{
		// (saveFor) what a town saves for its best building is not there for anything else
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			stock[res] = std::max<TResource>(0, stock[res] - savings[res]);
	}
	if(params.rehireLeader && leaderWaitsInTavern())
		stock[EGameResID::GOLD] = std::max<TResource>(0, stock[EGameResID::GOLD] - GameConstants::HERO_GOLD_COST); // (rehireLeader) its price first
	if(params.courierFund && today - courierFundDay <= 2)
		stock[EGameResID::GOLD] = std::max<TResource>(0, stock[EGameResID::GOLD] - GameConstants::HERO_GOLD_COST); // (courierFund) a courier's price for the troops that wait
	if(params.firstShooter)
	{
		// (firstShooter) the gold for upgrading the main hero's first shooters is there when it comes to town
		const ResourceSet reserve = firstShooterReserve();
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			stock[res] = std::max<TResource>(0, stock[res] - reserve[res]);
	}
	return stock;
}

ResourceSet AdventureAI::firstShooterReserve() const
{
	if(shooterReserveDay == today)
		return shooterReserve;
	shooterReserveDay = today;
	shooterReserve = ResourceSet();
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader)
		return shooterReserve;
	for(const auto * town : perception.ownTowns())
	{
		const int level = firstShooterLevel(town);
		if(level < 0)
			continue;
		const auto & kinds = town->getTown()->creatures[level];
		const BuildingID goal = firstShooterGoal(town);
		if(kinds.size() < 2 || goal == BuildingID::NONE || !town->hasBuilt(goal))
			continue;
		for(const auto & [slot, stack] : leader->Slots())
		{
			if(!stack || stack->getCreatureID() != kinds.front())
				continue;
			// an upgrade costs what the two creatures cost apart
			const ResourceSet difference = kinds[1].toCreature()->getFullRecruitCost() - kinds.front().toCreature()->getFullRecruitCost();
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				shooterReserve[res] += std::max<TResource>(0, difference[res]) * stack->getCount();
		}
	}
	return shooterReserve;
}

bool AdventureAI::isEnemy(PlayerColor owner) const
{
	return owner.isValidPlayer() && owner != me && cb->getPlayerRelations(me, owner) == PlayerRelations::ENEMIES;
}

bool AdventureAI::isAlly(PlayerColor owner) const
{
	return owner.isValidPlayer() && owner != me && cb->getPlayerRelations(me, owner) != PlayerRelations::ENEMIES;
}

const CGHeroInstance * AdventureAI::ownHero(ObjectInstanceID id) const
{
	if(!id.hasValue())
		return nullptr;
	const CGHeroInstance * hero = cb->getHero(id);
	if(!hero || hero->tempOwner != me)
		return nullptr;
	return hero;
}

void AdventureAI::chooseMainHero()
{
	// (rehireLeader) our main hero that retreated waits in the tavern until the week ends: as long as it
	// can be hired back, nobody else is made the main hero (owner's word of 4.12.2026)
	if(params.rehireLeader && leaderWaitsInTavern())
	{
		if(mainHero.hasValue() && !ownHero(mainHero))
			logAi->info("FairAI %s day %d: the main hero waits in the tavern - no new main hero until it is back", me.toString(), today);
		mainHero = ObjectInstanceID();
		return;
	}
	const CGHeroInstance * current = ownHero(mainHero);
	const CGHeroInstance * strongest = nullptr;
	std::vector<const CGHeroInstance *> candidates;
	for(const auto * hero : perception.ownHeroes())
	{
		if(hero->isGarrisoned() && hero->getVisitedTown() == nullptr)
			continue;
		if(supply && supply->courier == hero->id && current)
			continue; // carries the leader's troops: no candidate for the lead
		if(params.relayChain && current && hero->id != mainHero && chainLinkOf(hero->id))
			continue; // (relayChain) a link with its load is no leader: the load is on its way to one
		candidates.push_back(hero);
		if(!strongest || hero->getTotalStrength() > strongest->getTotalStrength())
			strongest = hero;
	}
	if(!strongest)
	{
		mainHero = ObjectInstanceID();
		return;
	}
	if(params.leaderChoice)
	{
		// (leaderChoice) owner's word of 8.12.2026 12:37: the lead goes to the best hero, not to whoever holds the most
		// troops - a level 1 necromancer stepped into the garrison of our town on day 18, so took its troops, and led a
		// Cove army for the rest of the game (and learned Scholar with it). A new leader is the best of the heroes with
		// a fair share of the troops; a worse hero does not take the lead from a better one by its army alone.
		if(!current)
		{
			const CGHeroInstance * best = nullptr;
			for(const auto * hero : candidates)
				if(hero->getTotalStrength() >= 0.25 * strongest->getTotalStrength() && (!best || heroQuality(hero) > heroQuality(best)))
					best = hero;
			if(best && best != strongest)
				logAi->info("FairAI %s day %d: %s leads (quality %.1f) rather than %s with the most troops (quality %.1f)", me.toString(), today,
					best->getNameTranslated(), heroQuality(best), strongest->getNameTranslated(), heroQuality(strongest));
			if(best)
				strongest = best;
		}
		else if(strongest != current && heroQuality(strongest) + params.leaderMargin < heroQuality(current))
		{
			if(strongest->getTotalStrength() > 1.5 * current->getTotalStrength() && leaderKeptLog != today)
			{
				logAi->info("FairAI %s day %d: %s keeps the lead (quality %.1f) - %s holds more troops but is the worse leader (quality %.1f)",
					me.toString(), today, current->getNameTranslated(), heroQuality(current), strongest->getNameTranslated(), heroQuality(strongest));
				leaderKeptLog = today;
			}
			strongest = current;
		}
	}
	// The army leader keeps its role (and its experience): couriers bring it the troops. Only an army
	// far bigger than what is left of the leader's takes over (couriers; else at 1.5 times).
	// - as far as the leader is the more experienced hero: between beginners the bigger army leads.
	if(current && current->id == veteranMain && today < veteranUntil)
		return; // (veterans 2) the leader that came back: the troops are on their way to it
	double takeover = 1.5;
	if(params.couriers && current)
		takeover = std::clamp(1.5 + 0.25 * (static_cast<double>(current->level) - static_cast<double>(strongest->level)), 1.5, 3.0);
	if(!current || strongest->getTotalStrength() > takeover * current->getTotalStrength())
		mainHero = strongest->id;
	// The leader fell while a courier was on its way: if the courier leads now, its run is over.
	// (It used to go on "delivering" to itself - and asking the server to merge a stack with itself
	// kills the game: the engine does not check for that.)
	if(supply && supply->courier == mainHero)
	{
		logAi->debug("FairAI %s day %d: supply run ended (the courier leads now)", me.toString(), today);
		supply.reset();
	}
}

bool AdventureAI::isMain(const CGHeroInstance * hero) const
{
	return hero && hero->id == mainHero;
}

bool AdventureAI::leads(const CGHeroInstance * hero) const
{
	// (wardens) a warden that beats the strongest enemy hero we have seen lately is a leader too: it
	// goes for the enemy's heroes and towns. A weaker one keeps to our towns (see heavy).
	return hero && (hero->id == mainHero || secondLeaders.count(hero->id) > 0 || (isWarden(hero) && wardenHunting.count(hero->id) > 0));
}

bool AdventureAI::heavy(const CGHeroInstance * hero) const
{
	if(!hero || leads(hero))
		return false;
	if(isWarden(hero))
		return true; // (wardens) one that does not hunt is a town's hero, whatever its army weighs
	const CGHeroInstance * leader = ownHero(mainHero);
	return static_cast<double>(hero->getArmyStrength()) >= std::max(params.heavyPartValue, params.heavyPartShare * (leader ? static_cast<double>(leader->getArmyStrength()) : 0.0));
}

bool AdventureAI::contested(const CGTownInstance * town) const
{
	if(!town)
		return false;
	auto gained = townGainedDay.find(town->id);
	if(gained != townGainedDay.end() && today - gained->second <= 14)
		return true;
	return enemySeenNear(town->visitablePos(), 7, 24);
}

bool AdventureAI::exploringStalled() const
{
	// (breakout) Two weeks that uncovered less than a fiftieth of the map, with a tenth of it or more
	// still unseen: whatever there is left to explore without a fight is not worth the way.
	if(mapTiles <= 0)
		return false;
	auto now = seenTilesOn.find(today);
	if(now == seenTilesOn.end() || now->second >= 0.9 * mapTiles)
		return false;
	// tiles uncovered since the last count taken so many days ago or earlier (-1: no such count)
	auto uncoveredIn = [&](int days) -> double
	{
		auto before = seenTilesOn.upper_bound(today - days);
		if(before == seenTilesOn.begin())
			return -1;
		--before;
		return now->second - before->second;
	};
	bool stalled = false;
	if(today >= 21)
	{
		const double twoWeeks = uncoveredIn(14);
		stalled = twoWeeks >= 0 && twoWeeks < 0.02 * mapTiles;
	}
	if(!stalled && params.breakout == 3 && today >= 14 && mainSlackDays >= params.breakoutSlackDays)
	{
		// (breakout 3) Nothing left to do here: the main hero has spent its last days on things not
		// worth its army (and, by the rule of level 2 below, the last three days showed next to no
		// new land). Waiting for two full weeks of standstill is waiting while the enemy takes the
		// towns between us.
		stalled = true;
	}
	if(!stalled)
		return false;
	if(params.breakout >= 2)
	{
		// (breakout 2) A way out that has just been opened is walked through first: for three days
		// after a guard on the way out fell, and for as long as new land keeps showing (half a per
		// cent of the map in three days), nobody is shut in. Version 1 went from one way out to the
		// next - eight guards in sixteen days in a probe game, across the whole map, before the
		// hero walked through any of the gaps.
		if(today < breakoutPauseUntil)
			return false;
		const double lately = uncoveredIn(3);
		if(lately >= 0.005 * mapTiles)
			return false;
	}
	return true;
}

double AdventureAI::secondArmyBar() const
{
	// What a second army must be able to beat on its own: the strongest enemy hero seen in the last
	// three weeks, in the measure of the hero model. Only while we know the enemies' best heroes -
	// an army that beats the scouts we happened to see is no match for the one we did not.
	if(!params.secondArmy || !params.heroModel || !oppositionKnown || oppositionHeroes <= 0)
		return -1;
	return std::max(params.secondArmyEdge * oppositionHeroes, params.heavyPartValue);
}

void AdventureAI::updateSecondLeaders()
{
	const double bar = secondArmyBar();
	std::set<ObjectInstanceID> now;
	if(bar > 0)
	{
		for(const auto * hero : perception.ownHeroes())
		{
			if(hero->id == mainHero || (supply && supply->courier == hero->id))
				continue;
			const double strength = fieldStrength(hero);
			// (a leader keeps its role down to three quarters of the bar: no change of rules after every fight)
			if(strength >= bar || (secondLeaders.count(hero->id) && strength >= 0.75 * bar))
				now.insert(hero->id);
		}
	}
	for(const auto & id : now)
	{
		if(!secondLeaders.count(id))
			if(const auto * hero = ownHero(id))
				logAi->info("FairAI %s day %d: %s leads a second army (in the field %.0f; needed %.0f, the strongest enemy hero seen lately %.0f)", me.toString(), today,
					hero->getNameTranslated(), fieldStrength(hero), bar, oppositionHeroes);
	}
	for(const auto & id : secondLeaders)
	{
		if(!now.count(id))
			if(const auto * hero = ownHero(id); hero && hero->id != mainHero)
				logAi->info("FairAI %s day %d: %s no longer leads a second army (in the field %.0f; needed %.0f)", me.toString(), today,
					hero->getNameTranslated(), fieldStrength(hero), bar);
	}
	secondLeaders = now;
}

namespace
{
/// (passOwn) A hero of ours on the road is not the end of the road: it moves on, or steps aside when
/// another hero of ours has to pass (AdventureAI::makeWay). The game's rule ends every way at a hero,
/// whoever it belongs to. Left as it is: a hero in a town gate (the gate is the end of a way anyway),
/// one on a tile a monster guards, and one that cannot move any more today on a tile reached today.
class OwnHeroesGiveWay : public MovementAfterDestinationRule
{
	PlayerColor owner;
	const std::set<int3> & wedged; ///< heroes that could not step aside today

public:
	OwnHeroesGiveWay(PlayerColor owner, const std::set<int3> & wedged)
		: owner(owner), wedged(wedged)
	{
	}

protected:
	BlockingReason getBlockingReason(const PathNodeInfo & source, const CDestinationNodeInfo & destination, const PathfinderConfig * config,
		const CPathfinderHelper * helper) const override
	{
		if(destination.action == EPathNodeAction::BLOCKING_VISIT && destination.nodeHero && destination.nodeObject == destination.nodeHero
			&& destination.nodeHero->tempOwner == owner && destination.node->layer == EPathfindingLayer::LAND && !destination.guarded
			&& ((destination.nodeHero->movementPointsRemaining() > 0 && !wedged.count(destination.node->coord)) || destination.turn > 0))
		{
			return BlockingReason::NONE;
		}
		return MovementAfterDestinationRule::getBlockingReason(source, destination, config, helper);
	}
};
}

std::shared_ptr<CPathsInfo> AdventureAI::computePaths(const CGHeroInstance * hero, bool ignoreGuards, int horizon) const
{
	auto result = std::make_shared<CPathsInfo>(cb->getMapSize(), hero);
	auto config = std::make_shared<SingleHeroPathfinderConfig>(*result, *cb, hero);
	config->options.ignoreGuards = ignoreGuards;
	// boats we can see and board; monoliths and gates whose exits we know
	config->options.useEmbarkAndDisembark = params.boats != 0;
	config->options.useTeleportTwoWay = true;
	// (teleportCare) the main hero takes one-way monoliths once scouts found the way back, whirlpools only when no other way is left
	config->options.useTeleportOneWay = !params.teleportCare || hero->id != mainHero || oneWayOpen();
	config->options.useTeleportOneWayRandom = false;
	config->options.useTeleportWhirlpool = params.teleportCare && hero->id == mainHero && mainWhirlpools();
	config->options.canUseCast = params.moveSpells != 0;
	if(params.passOwn && !config->rules.empty())
		config->rules.back() = std::make_shared<OwnHeroesGiveWay>(me, wedgedToday); // in place of the game's rule for moving on from a tile
	// (horizon: days of march the caller asks about, where that is more than the hero looks ahead by itself)
	// (muster) the main hero's ways reach the town whose troops it is to fetch; other targets count as far as before (collectTargets)
	if(musterTown.hasValue() && hero->id == mainHero)
		horizon = std::max(horizon, 30);
	config->options.turnLimit = static_cast<uint8_t>(std::clamp(std::max(travelHorizon(hero), horizon) + 1, 1, 250));
	cb->calculatePaths(config);
	return result;
}

std::string AdventureAI::stuckAt(const CPathsInfo & paths, const int3 & to, const CPathsInfo * freeWay) const
{
	const int3 size = cb->getMapSize();
	int3 best(-1, -1, -1);
	int bestDistance = std::numeric_limits<int>::max();
	// with a way that leaves the guards aside: the first tile of it that the ways of `paths` do not reach
	if(freeWay)
	{
		const CGPathNode * first = nullptr;
		const CGPathNode * before = nullptr;
		for(const CGPathNode * n = freeWay->getPathInfo(to); n; n = n->theNodeBefore)
		{
			const CGPathNode * mine = paths.getPathInfo(n->coord);
			if(mine && mine->reachable())
			{
				before = n;
				break;
			}
			first = n;
		}
		if(first)
		{
			std::string around;
			for(const auto & [id, object] : perception.knownObjects())
			{
				const int3 & at = object.visitablePos;
				if(at.z != first->coord.z || std::abs(at.x - first->coord.x) > 1 || std::abs(at.y - first->coord.y) > 1)
					continue;
				around += boost::str(boost::format(" [object %d%s at %s%s]") % object.type.getNum()
					% (object.owner == me ? " own" : object.owner.isValidPlayer() ? " foreign" : "") % at.toString() % (object.visibleNow ? "" : ", not in sight"));
			}
			const CGPathNode * mine = paths.getPathInfo(first->coord);
			return boost::str(boost::format("the way without guards leaves what is within reach at %s (day %d of it) for %s (there: accessible %d, on the free way action %d); next to that tile:%s")
				% (before ? before->coord.toString() : std::string("?")) % (before ? static_cast<int>(before->turns) : -1) % first->coord.toString()
				% (mine ? static_cast<int>(mine->accessible) : -1) % static_cast<int>(first->action) % (around.empty() ? std::string(" nothing known") : around));
		}
	}
	for(int x = 0; x < size.x; ++x)
	{
		for(int y = 0; y < size.y; ++y)
		{
			const int3 tile(x, y, to.z);
			const CGPathNode * node = paths.getPathInfo(tile);
			if(!node || !node->reachable())
				continue;
			const int distance = std::max(std::abs(x - to.x), std::abs(y - to.y));
			if(distance < bestDistance)
			{
				bestDistance = distance;
				best = tile;
			}
		}
	}
	if(best.x < 0)
		return "no tile on that level within reach";
	std::string around;
	int unseen = 0;
	for(int dx = -2; dx <= 2; ++dx)
	{
		for(int dy = -2; dy <= 2; ++dy)
		{
			const int3 tile(best.x + dx, best.y + dy, best.z);
			if(!cb->isInTheMap(tile))
				continue;
			if(!cb->isVisible(tile))
				++unseen;
		}
	}
	for(const auto & [id, object] : perception.knownObjects())
	{
		const int3 & at = object.visitablePos;
		if(at.z != best.z || std::abs(at.x - best.x) > 2 || std::abs(at.y - best.y) > 2)
			continue;
		around += boost::str(boost::format(" [object %d%s at %s%s]") % object.type.getNum()
			% (object.owner == me ? " own" : object.owner.isValidPlayer() ? " foreign" : "") % at.toString() % (object.visibleNow ? "" : ", not in sight"));
	}
	return boost::str(boost::format("nearest tile within reach %s, %d from the goal; within two tiles of it:%s; unseen tiles there %d") % best.toString() % bestDistance
		% (around.empty() ? std::string(" nothing known") : around) % unseen);
}

int AdventureAI::travelHorizon(const CGHeroInstance * hero) const
{
	// on campaign the main hero may march on a far town; couriers may follow it for a week to hand over troops
	if(campaign(hero))
		return std::max(params.maxTravelTurns, 30);
	// the main hero looks further than a few days (mainHorizon): a guard that bars the way out of our
	// corner of the map may stand a week's march from where the hero happens to be
	// (townWorth) the main hero goes for foreign towns on any day: as on campaign they may lie weeks
	// away (everything else counts only as far as before - see collectTargets)
	if(isMain(hero) && params.townWorth)
		return std::max(params.maxTravelTurns, 30);
	// (race, lastChance) The way to a town of ours - and, without a town, to any town - is known
	// however far it is: with four days of sight a main hero five days from home had "no way" to
	// either of its towns, did not come back when they fell, and without a town went exploring for
	// the seven days it had left (job 044, game 17; job 038d, game 16). Everything else counts only
	// as far as before (collectTargets).
	if(isMain(hero) && (params.race || (params.lastChance && perception.ownTowns().empty())))
		return std::max(params.maxTravelTurns, 30);
	if(isMain(hero) && params.mainHorizon > params.maxTravelTurns)
		return params.mainHorizon;
	if(isWarden(hero))
		return std::max(params.maxTravelTurns, 6); // (wardens) the town to hold next may lie a week behind the front
	if(supply && supply->courier == hero->id)
		return std::max(params.maxTravelTurns, params.supplyDays + 1);
	// (scoutAll) a scout goes as far as there is land to see
	if(params.scoutAll && scoutsToday.count(hero->id))
		return std::max(params.maxTravelTurns, params.scoutHorizon);
	return params.couriers && !isMain(hero) ? std::max(params.maxTravelTurns, 8) : params.maxTravelTurns;
}

bool AdventureAI::campaign(const CGHeroInstance * hero) const
{
	return campaignMode && !refillMode && hero && isMain(hero);
}

// ======================================================================= turn

void AdventureAI::playTurn()
{
	weeklyReport();
	const auto turnStart = std::chrono::steady_clock::now();
	today = cb->getDate(Date::DAY);
	if(params.scouts < 0)
	{
		// (scouts by the kind of game) how many players the game has is on the scenario screen
		int players = 0;
		for(int c = 0; c < PlayerColor::PLAYER_LIMIT_I; ++c)
			if(cb->getPlayerStatus(PlayerColor(c), false) == EPlayerStatus::INGAME)
				++players;
		// (-2: one scout at least - owner's word of 27.11.2026 14:42: at least one secondary hero looks
		// at the land we do not know, and picks up what lies unguarded on its way)
		params.scouts = players == 2 ? 2 : (params.scouts <= -2 ? 1 : 0);
		logAi->info("FairAI %s: %d players in the game, %d scouts", me.toString(), players, params.scouts);
	}
	townsPeak = std::max(townsPeak, static_cast<int>(perception.ownTowns().size())); // (lastStand: have we held more towns than now?)
	// (test) FAI_TEST_LASTSTAND: the one town we hold counts as the last of several from the first day
	if(static const bool staged = std::getenv("FAI_TEST_LASTSTAND") != nullptr; staged)
		townsPeak = std::max(townsPeak, 2);
	failedToday.clear();
	wedgedToday.clear();
	fledToday.clear();
	reservedBy.clear();
	pocketExits.clear();
	trail.clear();
	abandonedToday.clear();
	if(params.homeRing || params.collectorRing)
		planHomeRing();
	if(params.race)
	{
		updateThreats();
		planRace();
		guardTowns();
	}
	roundTrip.clear();
	// (kept from day to day: the key holds the hero, its army and the guards; with fightForecast a turn
	// asked the same 700 questions again every day - 3 s a turn from the second month on)
	if(forecastCache.size() > 60000)
		forecastCache.clear();
	perception.refresh();
	updateQuests();
	// sanctuaries we know: a hero standing in one cannot be attacked
	sanctuaries.clear();
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type == Obj::SANCTUARY)
			sanctuaries.insert(object.visitablePos);
	}
	{
		// heroes killed during the enemy's turn
		std::set<ObjectInstanceID> current;
		for(const auto * hero : perception.ownHeroes())
			current.insert(hero->id);
		for(auto id : heroesLastTurn)
		{
			if(!current.count(id))
			{
				lastHeroLossDay = today;
				logAi->info("FairAI %s: a hero was killed during the enemy turn before day %d", me.toString(), today);
			}
		}
		heroesLastTurn = current;
	}
	{
		// (townHeroes) since when each town is ours: one taken lately is one the enemy comes back for
		std::map<ObjectInstanceID, int> now;
		for(const auto * town : perception.ownTowns())
		{
			auto known = townGainedDay.find(town->id);
			now[town->id] = known != townGainedDay.end() ? known->second : (today <= 1 ? -1000 : today);
		}
		// (wardens) ... and which towns the enemy took from us, and when
		for(const auto & [id, day] : townGainedDay)
			if(!now.count(id))
				townLostDay[id] = today;
		for(const auto & [id, day] : now)
			townLostDay.erase(id);
		townGainedDay = std::move(now);
	}
	restoreNightWatch();
	for(const auto * hero : perception.ownHeroes())
		ownFactorSeen[hero->id.getNum()] = commanderFactor(hero);
	if(params.breakout || statsFile || params.islandRule)
	{
		// (breakout, islandRule) how much of the map we have uncovered, day by day
		const int3 size = cb->getMapSize();
		int seen = 0;
		for(int z = 0; z < size.z; ++z)
			for(int x = 0; x < size.x; ++x)
				for(int y = 0; y < size.y; ++y)
					seen += cb->isVisible(int3(x, y, z)) ? 1 : 0;
		seenTilesOn[today] = seen;
		mapTiles = size.x * size.y * size.z;
	}
	chooseMainHero();
	if(params.islandRule)
	{
		const IslandView & view = homeIsland();
		const bool voyage = expedition();
		logAi->info("FairAI %s day %d: home island %s at %s: %d tiles seen, %d unseen at its edge, coast %d - %.0f %% explored%s; map %.0f %% unseen, scouts %d",
			me.toString(), today, view.island ? "(an island)" : "(no island)", view.anchor.toString(), view.land, view.unseen, view.coast, 100 * view.explored,
			voyage ? ", on an expedition" : "", mapTiles > 0 && seenTilesOn.count(today) ? 100.0 * (1.0 - static_cast<double>(seenTilesOn[today]) / mapTiles) : -1.0,
			std::max(params.scouts, expeditionScouts()));
	}
	if(std::getenv("FAI_CHECK_REACH"))
		if(const auto * main = ownHero(mainHero))
			checkReachAgainstEngine(main);
	updateEconomy();
	updateResourcePlan();
	logAi->info("FairAI %s day %d economy: income %.0f/week, growth costs %.0f/week, rho %.2f", me.toString(), today,
		economy.weeklyIncome, economy.weeklyRecruitCost, economy.rho);

	resourceNeedLast = resourceNeed; // (tradeRule) what to trade for before today's buildings are looked at
	resourceNeed.clear();
	if(params.teleportCare)
	{
		// (teleportCare) a scout that came through a one-way monolith: is there a way back - to a town of ours, or to
		// where the monolith stands? Then the main hero may take it too.
		const auto known = perception.knownObjects();
		for(auto trip = oneWayTrips.begin(); trip != oneWayTrips.end();)
		{
			const CGHeroInstance * scout = ownHero(trip->second);
			const auto channel = teleportChannels.find(trip->first);
			if(!scout || channel == teleportChannels.end())
			{
				trip = oneWayTrips.erase(trip); // (the scout is gone: nothing learned)
				continue;
			}
			auto back = computePaths(scout, true, 30);
			bool found = false;
			for(const auto * town : perception.ownTowns())
			{
				const CGPathNode * node = back->getPathInfo(town->visitablePos());
				found = found || (node && node->reachable());
			}
			if(const auto entrance = known.find(trip->first); !found && entrance != known.end())
			{
				const CGPathNode * node = back->getPathInfo(entrance->second.visitablePos);
				found = node && node->reachable();
			}
			if(found)
			{
				oneWaySafe.insert(channel->second);
				logAi->info("FairAI %s day %d: %s found the way back from where the one-way monolith led - it is open to the main hero", me.toString(), today,
					scout->getNameTranslated());
				trip = oneWayTrips.erase(trip);
			}
			else
				++trip;
		}
	}
	if(logAi->isDebugEnabled() && (today % 7 == 1 || today % 7 == 4))
	{
		// twice a week (as the week starts, and in the middle of it): where our troops stand, and what
		// of it waits for the main hero (diagnostics, with or without the chain)
		if(const auto * leader = ownHero(mainHero))
		{
			double useful = 0;
			double garrisons = 0;
			double others = 0;
			double field = 0;
			for(const auto * town : perception.ownTowns())
			{
				// (what the main hero could take of the troops that stand there - not what is for sale)
				const auto * guard = town->getGarrisonHero();
				useful += guard && guard != leader && guard->tempOwner == me ? transferGain(leader, guard) : transferGain(leader, town);
				if(const auto * visitor = town->getVisitingHero(); visitor && visitor != leader && visitor->tempOwner == me)
					useful += transferGain(leader, visitor);
				garrisons += static_cast<double>(town->getArmyStrength());
			}
			for(const auto * hero : perception.ownHeroes())
			{
				if(hero == leader)
					continue;
				(hero->getVisitedTown() ? others : field) += static_cast<double>(hero->getArmyStrength());
			}
			double wardenArmy = 0;
			for(const ObjectInstanceID & id : wardenHeroes)
				if(const auto * hero = ownHero(id))
					wardenArmy += static_cast<double>(hero->getArmyStrength());
			logAi->debug("FairAI %s day %d: troops: main army %llu, in our towns %.0f for the main hero to take, garrisons %.0f, heroes in towns %.0f, other heroes in the field %.0f, wardens %d with %.0f", me.toString(), today,
				static_cast<unsigned long long>(leader->getArmyStrength()), useful, garrisons, others, field, static_cast<int>(wardenHeroes.size()), wardenArmy);
		}
	}
	// (relayChain) before anything is built and before the main hero moves: what waits in our towns
	// is bought and handed along the chain
	planChain(true);
	if(chainActive)
	{
		runRelay();
		perception.refresh();
	}
	if(params.fillSlots)
	{
		// (fillSlots) the singles of the night go back into their stacks: the towns may have troops for us
		for(const auto * hero : perception.ownHeroes())
			mergeSingles(hero);
	}
	// (sideHeroes) a secondary hero for a secondary town comes before the troops bought there
	if(params.sideHeroes && static_cast<int>(perception.ownHeroes().size()) < 1 + std::min(4, std::max(0, static_cast<int>(perception.ownTowns().size()) - 1)))
		hireHeroes();
	manageTowns(false);
	hireHeroes();
	chooseMainHero();
	updateSecondLeaders();
	for(const auto * hero : perception.ownHeroes())
	{
		if(const auto * town = hero->getVisitedTown())
			manageTownVisit(hero, town);
	}
	updateSecondLeaders();
	formWardens(); // (wardens) after the chain and the main hero have taken what is theirs

	auto timeLeft = [&turnStart]()
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - turnStart).count() < TURN_TIME_BUDGET_SEC;
	};

	if(const auto * main = ownHero(mainHero))
	{
		const int3 start = main->visitablePos();
		const ObjectInstanceID id = mainHero;
		mainProductive = false;
		mainBestValueToday = 0;
		const double armyGold = static_cast<double>(main->getArmyStrength()) * params.goldPerArmyValue;
		playHero(mainHero);
		const auto * after = ownHero(id);
		// (breakout 3) a slack day: nothing the hero went for was worth a tenth of its army
		if(mainBestValueToday < std::clamp(params.breakoutSlack * armyGold, 3000.0, 8000.0))
			++mainSlackDays;
		else
			mainSlackDays = 0;
		// walking about without visiting, fighting or exploring is idle too (patience lowers the safety ratio)
		if(after && (params.concentrate ? !mainProductive : after->visitablePos().dist2d(start) < 3))
			++idleDays;
		else
			idleDays = 0;
	}

	hireHeroes();
	chooseMainHero();
	updateSecondLeaders();

	scoutsToday.clear();
	std::vector<ObjectInstanceID> others;
	for(const auto * hero : perception.ownHeroes())
	{
		if(hero->id != mainHero)
			others.push_back(hero->id);
	}
	// strongest collectors first
	std::sort(others.begin(), others.end(), [this](ObjectInstanceID a, ObjectInstanceID b)
	{
		const auto * ha = ownHero(a);
		const auto * hb = ownHero(b);
		return (ha ? ha->getTotalStrength() : 0) > (hb ? hb->getTotalStrength() : 0);
	});
	planSupplyRun();
	planChain(false); // (relayChain) the posts follow where the main hero stands now
	// (the links collect around their posts: whoever is left scouts)
	int roaming = chainActive && !chainLinks.empty() ? params.collectorsRoam : 0;
	for(auto id : others)
	{
		if(!timeLeft())
		{
			logAi->warn("FairAI: turn time budget exhausted on day %d", today);
			break;
		}
		if(supply && supply->courier == id)
		{
			playHero(id);
			continue;
		}
		// (secondArmy) a second leader is no collector, scout or town guard: it takes none of their places
		if(leads(ownHero(id)))
		{
			playHero(id);
			// (wardens) in a town of ours a warden spends the night behind the walls, and the gate stays free
			if(const auto * now = ownHero(id); now && isWarden(now))
			{
				const auto * town = now->getVisitedTown();
				if(town && town->tempOwner == me && !now->isGarrisoned() && !town->getGarrisonHero() && now->canBeMergedWith(*town))
				{
					swapGarrison(town);
					gateway.waitTillFree();
				}
			}
			continue;
		}
		// (relayChain) a link of the chain works around its post and ends the day on it; in a town it
		// spends the night behind the walls, and the gate stays free
		if(chainActive && chainLinkOf(id))
		{
			playHero(id);
			if(const auto * now = ownHero(id))
			{
				const auto * town = now->getVisitedTown();
				if(town && town->tempOwner == me && !now->isGarrisoned() && !town->getGarrisonHero() && now->canBeMergedWith(*town))
				{
					swapGarrison(town);
					gateway.waitTillFree();
				}
			}
			continue;
		}
		// (townGuards) a town's guard against a raider: sorties that end back in the town, the night in the garrison
		if(params.townGuards && townGuards.count(id))
		{
			if(const auto * inside = ownHero(id); inside->isGarrisoned() && inside->getVisitedTown() && inside->getVisitedTown()->getVisitingHero())
				continue;
			playHero(id);
			if(const auto * now = ownHero(id))
			{
				const auto * town = now->getVisitedTown();
				if(town && town->tempOwner == me && !now->isGarrisoned() && !town->getGarrisonHero() && now->canBeMergedWith(*town))
				{
					swapGarrison(town);
					gateway.waitTillFree();
				}
			}
			continue;
		}
		// (townHeroes) A hero that holds a town's troops is that town's hero. It takes no collector's
		// or scout's place, makes its sorties on the leash, and spends the night in the garrison: the
		// gate stays free for the main hero, which takes what it needs from it there.
		if((params.townHeroes && heavy(ownHero(id))) || isWarden(ownHero(id)))
		{
			// (in the garrison with another hero of ours in the gate - the main hero as a rule: it stays inside)
			if(const auto * inside = ownHero(id); inside->isGarrisoned() && inside->getVisitedTown() && inside->getVisitedTown()->getVisitingHero())
				continue;
			playHero(id);
			if(const auto * now = ownHero(id))
			{
				const auto * town = now->getVisitedTown();
				if(town && town->tempOwner == me && !now->isGarrisoned() && !town->getGarrisonHero() && now->canBeMergedWith(*town))
				{
					swapGarrison(town);
					gateway.waitTillFree();
				}
			}
			continue;
		}
		const int role = roaming++;
		// (collectorRing 2) nobody sits in a garrison: the scouts look at the land we do not know, the
		// collector nearest home keeps near it for the supply runs, the others work the land we have
		// seen (owner's word of 27.11.2026: keeping heroes in the castle is pointless)
		const bool allRoam = params.collectorRing >= 2;
		if(role >= params.collectorsRoam && role < params.collectorsRoam + std::max(params.scouts, expeditionScouts()))
			scoutsToday.insert(id); // weakest roamers scout: they explore beyond our territory (islandRule: the other islands)
		else if(!allRoam && role >= params.collectorsRoam)
		{
			// secondary heroes guard towns from the garrison instead of roaming
			const auto * hero = ownHero(id);
			const auto * town = hero ? hero->getVisitedTown() : nullptr;
			const auto * leader = ownHero(mainHero);
			const bool courier = params.couriers && hero && leader
				&& transferGain(leader, hero) >= std::max(800.0, 0.1 * static_cast<double>(leader->getArmyStrength()));
			if(town && !courier && !hero->isGarrisoned() && !town->getGarrisonHero() && hero->canBeMergedWith(*town))
			{
				swapGarrison(town);
				gateway.waitTillFree();
			}
			// A second hero in the gate guards nothing (it would fight outside the walls) and locks
			// everybody else out of the town: it goes out and collects instead.
			const bool gateOnly = town && !hero->isGarrisoned() && town->getGarrisonHero() && town->getGarrisonHero() != hero;
			if(town && !courier && !gateOnly)
				continue;
		}
		playHero(id);
	}

	hireHeroes();
	manageTowns(true);
	buyTavernArmies();
	defendTowns();
	arrangeTowns();
	if(params.artSwap)
		for(const auto * hero : perception.ownHeroes())
			wearForNight(hero);
	if(params.fillSlots)
	{
		// (fillSlots) a hero may be attacked in the enemy's turn: it waits with every slot taken
		for(const auto * hero : perception.ownHeroes())
			if(threatAt(hero->visitablePos()) > 0) // (only where an enemy can come tonight)
				fillSingles(hero, ObjectInstanceID());
	}
	if(params.formation)
	{
		for(const auto * hero : perception.ownHeroes())
			arrangeFormation(hero);
		for(const auto * town : perception.ownTowns())
			arrangeGarrisonFormation(town);
	}

	heroesLastTurn.clear();
	for(const auto * hero : perception.ownHeroes())
		heroesLastTurn.insert(hero->id);
	for(const auto * hero : perception.ownHeroes())
		ownFactorSeen[hero->id.getNum()] = commanderFactor(hero); // (calibration) as the enemy will find it tonight
	{
		// (calibration) how far away the reach model has every enemy hero we know of from each of our
		// heroes as the turn ends - against which the attacks of the coming night are measured
		threatDistanceSeen.clear();
		const auto knownNow = perception.knownObjects();
		for(const auto & t : threats)
		{
			auto object = knownNow.find(t.hero);
			if(object == knownNow.end() || object->second.type != Obj::HERO)
				continue;
			const int type = object->second.subtype.getNum();
			for(const auto * hero : perception.ownHeroes())
			{
				const double distance = enemyDistance(t.hero, t.pos, t.strength, hero->visitablePos(), 60.0);
				const int tenths = std::isfinite(distance) ? static_cast<int>(std::lround(distance * 10)) : 9999;
				auto & slot = threatDistanceSeen[hero->id.getNum()];
				auto had = slot.find(type);
				if(had == slot.end() || tenths < had->second.first)
					slot[type] = {tenths, t.age};
			}
		}
	}

	if(const char * dump = std::getenv("FAI_DUMP_MAP"))
	{
		// FAI_DUMP_MAP=1: days 7, 14 and 28; FAI_DUMP_MAP=40,80: those days
		const std::string days = std::string(",") + dump + ",";
		if(days.find("," + std::to_string(today) + ",") != std::string::npos || (days == ",1," && (today == 7 || today == 14 || today == 28)))
			dumpKnowledge();
	}

	const auto * main = ownHero(mainHero);
	int mines = 0;
	for(const auto * object : cb->getMyObjects())
		mines += object->ID == Obj::MINE ? 1 : 0;
	if(logAi->isDebugEnabled())
	{
		// what we know of the map's towns, and how we stand against the opposition we have seen
		std::string towns;
		for(const auto & [id, object] : perception.knownObjects())
		{
			if(object.type == Obj::TOWN && object.owner != me)
				towns += boost::str(boost::format(" %s%s%s") % (object.owner.isValidPlayer() ? object.owner.toString() : std::string("neutral"))
					% object.visitablePos.toString() % (object.visibleNow ? "" : boost::str(boost::format("(seen day %d)") % object.lastSeenDay)));
		}
		// what the strongest enemy hero is made of: the army as shown, the factor we give its hero, the days since
		std::string strongest;
		if(auto seen = enemySightings.find(oppositionHero); seen != enemySightings.end())
		{
			const HeroTypeID type(oppositionHero);
			strongest = boost::str(boost::format(" (%s, seen %d days ago: army %.0f x hero %.2f x %.2f for the days since)") % (type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?"))
				% (today - seen->second.day) % seen->second.army % seen->second.factor % (1.0 + 0.03 * (today - seen->second.day)));
		}
		logAi->debug("FairAI %s day %d: foreign towns known:%s; towns unfound %s; opposition heroes %.0f%s, guards %.0f; main hero strength %.0f (army %.0f, in the field %.0f), campaign %s",
			me.toString(), today, towns.empty() ? " none" : towns, huntWanted ? "yes" : "no", oppositionHeroes, strongest, oppositionGuards,
			main ? static_cast<double>(main->getTotalStrength()) : 0.0, main ? static_cast<double>(main->getArmyStrength()) : 0.0, main ? fieldStrength(main) : 0.0, campaignMode ? "on" : "off");
	}
	if(main && logAi->isDebugEnabled() && today % 7 == 0)
	{
		// once a week: what the main hero knows of magic (diagnostics)
		std::array<int, 6> perLevel{};
		std::string travel;
		for(const SpellID & spell : main->getSpellsInSpellbook())
		{
			const auto * known = spell.toSpell();
			if(!known)
				continue;
			perLevel[std::clamp(known->getLevel(), 0, 5)]++;
			if(spell == SpellID::TOWN_PORTAL || spell == SpellID::DIMENSION_DOOR || spell == SpellID::FLY || spell == SpellID::WATER_WALK
				|| spell == SpellID::VIEW_AIR || spell == SpellID::VIEW_EARTH || spell == SpellID::SUMMON_BOAT)
				travel += " " + known->getJsonKey();
		}
		logAi->debug("FairAI %s day %d: main hero %s level %d, spells by level %d/%d/%d/%d/%d, wisdom %d, mana %d of %d, travel spells:%s", me.toString(), today,
			main->getNameTranslated(), main->level, perLevel[1], perLevel[2], perLevel[3], perLevel[4], perLevel[5],
			static_cast<int>(main->getSecSkillLevel(SecondarySkill::WISDOM)), main->mana, main->manaLimit(), travel.empty() ? " none" : travel);
	}
	logAi->info("FairAI %s day %d end: gold %d, heroes %d, towns %d, main hero %s army %d, mines %d, wood %d, ore %d", me.toString(), today,
		cb->getResourceAmount(GameResID::GOLD), static_cast<int>(perception.ownHeroes().size()), static_cast<int>(perception.ownTowns().size()),
		main ? main->getNameTranslated() : "-", main ? static_cast<int>(main->getArmyStrength()) : 0, mines,
		cb->getResourceAmount(GameResID::WOOD), cb->getResourceAmount(GameResID::ORE));
	if(statsFile)
		closeStatsDay();
}

int AdventureAI::phaseOf(int day)
{
	// four-week phases: 0 = days 1 to 28, 1 = 29 to 56, ...; everything from day 197 on is phase 7
	return std::clamp((day - 1) / 28, 0, 7);
}

void AdventureAI::noteStep(const Target & best)
{
	// what the main hero is walking to, in a few kinds (statistics for the test bench only)
	const std::string & d = best.description;
	std::string kind = "object";
	if(d == "explore" || d == "approach")
		kind = "explore";
	else if(d == "monster")
		kind = "monster";
	else if(d.rfind("bank", 0) == 0)
		kind = "bank";
	else if(d == "retreat" || d == "flee" || d == "home" || d == "aside" || d == "way out" || d == "fortress" || d == "evacuate" || d == "relocate")
		kind = "safety";
	else if(best.object.hasValue())
	{
		const auto known = perception.knownObjects();
		auto it = known.find(best.object);
		if(it != known.end() && it->second.type == Obj::TOWN)
			kind = it->second.owner == me ? "ownTown" : "foreignTown";
		else if(it != known.end() && it->second.type == Obj::HERO)
			kind = it->second.owner == me ? "ownHero" : "enemyHero";
	}
	++mainStepsToday[kind];
}

void AdventureAI::closeStatsDay()
{
	// One more day of the game, booked by phase: what the main hero spent it on (the kind most of
	// its steps went to), whether exploring has stalled, how many heroes lead or hold a town's
	// troops, what lies idle. Written out after every turn - the test bench reads the last state.
	auto & phase = stats[phaseOf(today)];
	phase["days"] += 1;
	std::string most = "none";
	int steps = 0;
	for(const auto & [kind, count] : mainStepsToday)
	{
		if(count > steps)
		{
			steps = count;
			most = kind;
		}
	}
	phase["main." + most] += 1;
	mainStepsToday.clear();
	if(nearMissToday == 2)
		phase["edge10"] += 1;
	else if(nearMissToday == 1)
		phase["edge08"] += 1;
	nearMissToday = 0;
	phase["townDeficit"] += townDeficit;
	const CGHeroInstance * main = ownHero(mainHero);
	if(main && main->getVisitedTown() && main->getVisitedTown()->tempOwner == me)
		phase["mainEndsInOwnTown"] += 1;
	if(exploringStalled())
		phase["stalled"] += 1;
	if(mainSlackDays > 0)
		phase["slack"] += 1;
	int heavyHeroes = 0;
	for(const auto * hero : perception.ownHeroes())
		heavyHeroes += heavy(hero) ? 1 : 0;
	phase["leaders"] += static_cast<double>(secondLeaders.size());
	phase["heavy"] += heavyHeroes;
	phase["campaign"] += campaignMode ? 1 : 0;
	phase["gold"] += cb->getResourceAmount(GameResID::GOLD);
	{
		// how we stand against the strongest enemy hero seen lately, and what we know to strike at
		int enemyTowns = 0;
		for(const auto & [id, object] : perception.knownObjects())
			enemyTowns += object.type == Obj::TOWN && isEnemy(object.owner) ? 1 : 0;
		phase["enemyTowns"] += enemyTowns;
		if(oppositionHeroes <= 0)
			phase["noOpposition"] += 1;
		else if(main)
		{
			const double ratio = fieldStrength(main) / oppositionHeroes;
			if(ratio >= 2.0)
				phase["twice"] += 1;       // the main hero counts twice the strongest enemy hero seen in three weeks
			else if(ratio >= 1.3)
				phase["ahead"] += 1;       // ... or at least the edge it asks for
			else if(ratio < 0.8)
				phase["behind"] += 1;
		}
	}

	std::string text = "{";
	bool firstPhase = true;
	for(const auto & [index, figures] : stats)
	{
		text += std::string(firstPhase ? "" : ",") + "\"" + std::to_string(index) + "\":{";
		firstPhase = false;
		bool first = true;
		for(const auto & [name, value] : figures)
		{
			text += std::string(first ? "" : ",") + "\"" + name + "\":" + boost::str(boost::format("%.0f") % value);
			first = false;
		}
		text += "}";
	}
	// (calibration) the battles against enemy heroes as the model saw them
	text += std::string(firstPhase ? "" : ",") + "\"fights\":[";
	for(size_t i = 0; i < fightNotes.size(); ++i)
	{
		text += i ? ",[" : "[";
		for(size_t k = 0; k < fightNotes[i].size(); ++k)
			text += (k ? "," : "") + std::to_string(fightNotes[i][k]);
		text += "]";
	}
	text += "]";
	// (owner's question of 2.12.2026) the weekly reports: week; taken by the main hero resources, chests,
	// artifacts, boxes; the same by the others; lessons main / others / open; still lying by kind; unseen %
	text += ",\"weeks\":[";
	for(size_t i = 0; i < weekNotes.size(); ++i)
	{
		text += i ? ",[" : "[";
		for(size_t k = 0; k < weekNotes[i].size(); ++k)
			text += (k ? "," : "") + std::to_string(weekNotes[i][k]);
		text += "]";
	}
	text += "]";
	text += "}";
	const std::string path = std::string(statsFile) + "-" + me.toString() + ".json";
	const std::string tmp = path + ".tmp";
	{
		std::ofstream out(tmp, std::ios::trunc);
		if(!out)
			return;
		out << text;
	}
	std::rename(tmp.c_str(), path.c_str()); // the game may end at any moment: never a half-written file
}

void AdventureAI::playHero(ObjectInstanceID heroId)
{
	int failures = 0;
	int boatAttempts = 0;
	if(params.artifactCare)
		arrangeArtifacts(ownHero(heroId));
	battleWear.erase(heroId); // (artSwap) what was put on for a battle is gone again: put on anew before the next one
	if(params.heroMerge && !params.baitStacks)
		mergeDuplicates(ownHero(heroId)); // (heroMerge) two stacks of one kind become one
	shedMisfits(ownHero(heroId)); // (armyFit)
	struct EndOfDayLog
	{
		AdventureAI & ai;
		ObjectInstanceID id;
		~EndOfDayLog()
		{
			const auto * hero = ai.ownHero(id);
			if(hero)
				logAi->info("FairAI %s: %s%s ends at %s, strength %d, known threat %.0f (cautious %.0f), defence %.0f, mp %d%s; level %d, A%d D%d P%d K%d, mana %d/%d", ai.me.toString(), hero->getNameTranslated(),
					ai.isMain(hero) ? " (main)" : "", hero->visitablePos().toString(), static_cast<int>(hero->getTotalStrength()),
					ai.threatAt(hero->visitablePos()), ai.threatAt(hero->visitablePos(), ObjectInstanceID(), true),
					ai.defenceAt(hero, hero->visitablePos()), hero->movementPointsRemaining(), hero->getVisitedTown() ? ", in town" : "",
					hero->level, hero->getPrimSkillLevel(PrimarySkill::ATTACK), hero->getPrimSkillLevel(PrimarySkill::DEFENSE),
					hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER), hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE),
					hero->mana, hero->manaLimit());
		}
	} endOfDayLog{*this, heroId};
	if(params.artSwap)
	{
		// (artSwap) a main hero that has not learned Fly but carries what casts it puts it on: its ways may fly
		if(const auto * hero = ownHero(heroId); hero && isMain(hero) && hero->hasSpellbook() && !hero->canCastThisSpell(SpellID(SpellID::FLY).toSpell())
			&& backpackGrants(hero, SpellID::FLY))
			wearSpellSource(hero, SpellID::FLY);
	}
	for(int step = 0; step < MAX_STEPS_PER_HERO; ++step)
	{
		gateway.checkInterruption();
		const CGHeroInstance * hero = ownHero(heroId);
		if(!hero || hero->movementPointsRemaining() <= 0)
			return;
		if(auto worn = battleWear.find(heroId); worn != battleWear.end()
			&& (!perception.visibleObject(worn->second) || perception.visibleObject(worn->second)->tempOwner == me))
		{
			// (artSwap) after the attack on an enemy hero (it is gone): back to what is worth most
			battleWear.erase(worn);
			if(params.artifactCare)
			{
				arrangeArtifacts(hero);
				hero = ownHero(heroId);
				if(!hero)
					return;
			}
		}
		// (manaCare) the main hero came to sleep in a town with a mage guild: it stays for the night
		if(params.manaCare && refillNight == today && isMain(hero) && hero->getVisitedTown() && hero->getVisitedTown()->hasBuilt(BuildingID::MAGES_GUILD_1))
		{
			logAi->info("FairAI %s day %d: %s sleeps in %s - spell points %d of %d, full tomorrow", me.toString(), today, hero->getNameTranslated(),
				hero->getVisitedTown()->getNameTranslated(), hero->mana, hero->manaLimit());
			return;
		}
		// (supplyWeek) The hero that keeps near home and stands in a town of ours on the last day of the week
		// stays there: the week's new troops are bought in the morning. Before, "be in a town tonight" counted
		// only outside one - in the town another target won, one step out it was "supply home" again, and back
		// in: one tile out, one tile in, every seventh day until the movement points were gone (owner's game
		// of 5.12.2026, days 21, 28, 70, 84 ... 294)
		if(params.supplyWeek && params.collectorRing >= 2 && today % 7 == 0 && !leads(hero) && !(supply && supply->courier == heroId)
			&& hero->id == homeKeeper() && hero->getVisitedTown() && hero->getVisitedTown()->tempOwner == me)
		{
			if(supplyStayLog != today)
				logAi->info("FairAI %s day %d: %s stays in %s for the new week's troops", me.toString(), today, hero->getNameTranslated(),
					hero->getVisitedTown()->getNameTranslated());
			supplyStayLog = today;
			return;
		}
		if(params.fillSlots)
		{
			mergeSingles(hero); // (fillSlots) after a fight everything goes back into one stack
			hero = ownHero(heroId);
			if(!hero)
				return;
		}
		if(hero->isGarrisoned())
		{
			const CGTownInstance * town = hero->getVisitedTown();
			if(!town)
				return;
			const CGHeroInstance * visitor = town->getVisitingHero();
			if(visitor && visitor->tempOwner != me)
				return; // the gate is taken
			// our own hero in the gate simply swaps places with us
			swapGarrison(town);
			gateway.waitTillFree();
			hero = ownHero(heroId);
			if(!hero || hero->isGarrisoned())
				return;
			// (relayChain) A link that slept behind the walls leaves the town's troops where they are:
			// one creature goes with it. (When its post moved, a link walked out with the whole garrison
			// - 131,000 in the open with a hero of the first level.)
			if(params.relayChain && chainActive && chainLinkOf(heroId) && town->tempOwner == me && town->stacksCount() == 0 && hero->stacksCount() > 0)
			{
				leaveTroops(heroId, town);
				hero = ownHero(heroId);
				if(!hero)
					return;
			}
			// (secondArmy) A second leader that walks out of the garrison takes all of it along: its
			// weakest stack stays behind as a token guard - raiders take empty towns for free.
			if(params.secondArmy && params.keepGarrison && leads(hero) && !isMain(hero) && town->stacksCount() == 0 && hero->stacksCount() > 1)
			{
				SlotID weakest;
				double weakestValue = std::numeric_limits<double>::max();
				for(const auto & [slot, stack] : hero->Slots())
				{
					const double v = stackValue(stack.get());
					if(v < weakestValue)
					{
						weakestValue = v;
						weakest = slot;
					}
				}
				const CStackInstance * stack = weakest.validSlot() ? hero->getStackPtr(weakest) : nullptr;
				const SlotID target = stack ? town->getSlotFor(stack->getCreatureID()) : SlotID();
				if(stack && target.validSlot())
				{
					cb->mergeOrSwapStacks(hero, town, weakest, target);
					gateway.waitTillFree();
					hero = ownHero(heroId);
					if(!hero)
						return;
				}
			}
		}

		if(isMain(hero) && !hero->getVisitedTown())
		{
			arrangeBaits(hero);
			hero = ownHero(heroId);
			if(!hero)
				return;
		}

		perception.refresh();
		updateThreats();
		if(params.race && isMain(hero))
		{
			planRace();
			// (townPortal) a town the main hero must stand in tonight and cannot walk to: the spell takes it there
			if(params.townPortal && step == 0)
			{
				for(const TownRace & race : races)
				{
					if((race.plan != 2 && race.plan != 3) || raceAllowed(race) > 1.0)
						continue;
					const auto * town = ownTownById(race.town);
					if(!town || town->tempOwner != me || hero->visitablePos() == town->visitablePos())
						continue;
					auto way = computePaths(hero, false);
					const CGPathNode * node = way ? way->getPathInfo(town->visitablePos()) : nullptr;
					if(node && node->reachable() && node->turns == 0)
						continue; // on foot today
					if(castPortal(hero, town, "the enemy can be there tonight"))
					{
						hero = ownHero(heroId);
						if(!hero)
							return;
						break;
					}
				}
			}
		}
		{
			// What a spell point is worth to this hero where it stands (for the battle AI): next to a
			// town of ours with a mage guild the next ones cost a visit, on the way to the enemy's
			// towns the big fight is still to come.
			double urgency = 1.0;
			for(const auto * town : perception.ownTowns())
			{
				if(town->hasBuilt(BuildingID::MAGES_GUILD_1) && town->visitablePos().z == hero->visitablePos().z
					&& town->visitablePos().dist2d(hero->visitablePos()) <= 14)
					urgency = 0.3;
			}
			if(campaign(hero))
				urgency *= 2.0;
			else if(threatAt(hero->visitablePos(), ObjectInstanceID(), true) > 0)
				urgency *= 1.5;
			Combat::setManaUrgency(hero->id.getNum(), urgency);
		}
		// (islandRule) owner's rule of 5.12.2026: on an expedition Town Portal takes the main hero where it is
		// needed - a town to defend, an enemy hero to beat, troops at home, back over the water
		if(params.islandRule && isMain(hero) && hero->inBoat())
			reservedBoat = int3(-1, -1, -1); // (aboard: no boat to keep for it any more)
		if(params.islandRule && (isMain(hero) || scoutsToday.count(hero->id)))
			islandView.day = -100; // (what this hero saw on its last step belongs to the island now)
		if(params.islandRule && isMain(hero) && expeditionPortal(hero))
			continue;
		if(params.boatSpells)
		{
			scuttleEnemyBoats(hero);
			hero = ownHero(heroId);
			if(!hero)
				return;
		}
		auto paths = computePaths(hero, false);
		auto freePaths = computePaths(hero, true);
		if(params.teleportCare && isMain(hero) && !whirlpoolOpen)
		{
			// (teleportCare) no known enemy town or hero within the main hero's ways: the whirlpools may be the way
			bool known = false;
			bool reach = false;
			for(const auto & [id, object] : perception.knownObjects())
			{
				if((object.type != Obj::TOWN && object.type != Obj::HERO) || !isEnemy(object.owner))
					continue;
				known = true;
				const CGPathNode * node = freePaths->getPathInfo(object.visitablePos);
				reach = reach || (node && node->reachable());
			}
			// (whirlpools lie in the sea: only a hero aboard sees every other way there is - a boat it lacks is no reason)
			enemyOutOfReach = known && !reach && hero->inBoat();
		}
		auto targets = supply && supply->courier == heroId ? supplyTargets(hero, *paths) : collectTargets(hero, *paths, *freePaths);
		applyOwnerPlan(hero, targets, *paths);
		applyHeroShare(hero, targets);
		// (islandRule) the home island explored: the main hero leaves it alone but for what calls it back
		const bool voyage = params.islandRule && isMain(hero) && expeditionFilter(hero, *paths, targets);
		if(params.islandRule && isMain(hero) && islandReached && !expedition() && !expeditionBlockers.empty())
			islandGateTargets(hero, *paths, targets);
		if(params.islandRule && !isMain(hero) && !hero->inBoat() && reservedBoat.isValid() && today - reservedBoatDay <= 4)
		{
			// (islandRule) the boat bought for the main hero is not ours to take
			const int3 boat = reservedBoat;
			vstd::erase_if(targets, [&paths, &boat](const Target & t)
			{
				for(const CGPathNode * n = paths->getPathInfo(t.tile); n; n = n->theNodeBefore)
					if(n->coord == boat)
						return true;
				return false;
			});
		}
		// (firstShooter 2) owner's rule 1 of 4.12.2026, first week only: as soon as the upgraded first
		// shooters stand ready, the main hero goes home himself - takes all new troops, has his own shooters
		// upgraded and put together into one stack at the edge
		// (a trip home begun on the last day of the week is finished the next morning)
		if(params.firstShooter >= 2 && (today <= 7 || (today == 8 && fetchLog == 7)) && isMain(hero))
		{
			if(auto fetch = shooterFetchTarget(hero, *paths))
			{
				const bool danger = std::any_of(targets.begin(), targets.end(), [](const Target & t)
				{
					return t.description == "retreat" || t.description == "flee" || t.description == "evacuate";
				});
				if(!danger)
				{
					targets.clear();
					targets.push_back(*fetch);
				}
			}
		}
		// (mustPick) owner's rules 2 and 3 of 4.12.2026: what lies unguarded within reach is taken first -
		// checked again after every step (a safe way out of danger still comes before it)
		if(auto forced = mustPickTarget(hero, *paths))
		{
			const bool danger = std::any_of(targets.begin(), targets.end(), [](const Target & t)
			{
				return t.description == "retreat" || t.description == "flee" || t.description == "evacuate";
			});
			if(!danger)
			{
				targets.clear();
				targets.push_back(*forced);
			}
		}
		// (heroDuel) owner's rule 1 of 5.12.2026: an enemy hero the main hero meets is attacked below 95 %
		// of its army; one too strong sends it home behind the walls, where it buys troops
		bool stayHome = false;
		if(params.heroDuel && isMain(hero))
		{
			if(auto duel = duelTarget(hero, *paths, stayHome))
			{
				targets.clear();
				targets.push_back(*duel);
			}
		}
		// (upgradeRun) owner's rule 2 of 5.12.2026: plain shooters of the main hero to have upgraded and bring back
		if(params.upgradeRun && !isMain(hero))
		{
			if(auto errand = errandTarget(hero, *paths))
			{
				const bool danger = std::any_of(targets.begin(), targets.end(), [](const Target & t)
				{
					return t.description == "retreat" || t.description == "flee" || t.description == "evacuate";
				});
				if(!danger)
				{
					targets.clear();
					targets.push_back(*errand);
				}
			}
			hero = ownHero(heroId);
			if(!hero)
				return;
		}
		// (courierCare) owner's rule 3 of 5.12.2026: the troops on their way keep out of a stronger enemy's reach
		if(params.courierCare && !isMain(hero))
			courierCareFor(hero, *paths, targets, stayHome);
		if(stayHome)
		{
			// behind the walls - in the gate's garrison, where the town's troops fight along
			const CGTownInstance * town = hero->getVisitedTown();
			if(town && town->tempOwner == me && !hero->isGarrisoned() && !town->getGarrisonHero() && isMain(hero))
			{
				swapGarrison(town);
				gateway.waitTillFree();
			}
			return;
		}
		// (muster) More waits in the town than the main hero leads: while that town is among its
		// targets, nothing else is worth more than half a day - a town next door that changed hands
		// every other day kept a leader of 130,000 from the 380,000 waiting four days away.
		// Retreat and flight as ever.
		if(musterUrgent && musterTown.hasValue() && heroId == mainHero)
		{
			const bool onTheList = std::any_of(targets.begin(), targets.end(), [this](const Target & t) { return t.object == musterTown; });
			if(onTheList)
			{
				vstd::erase_if(targets, [this](const Target & t)
				{
					const std::string & d = t.description;
					const bool safety = d == "retreat" || d == "flee" || d == "home" || d == "aside" || d == "way out" || d == "fortress" || d == "evacuate" || d == "relocate";
					return t.object != musterTown && t.travel > 0.5 && !safety;
				});
			}
		}
		if(supply && supply->courier == heroId && targets.empty())
			return;
		{
			// nothing worth doing on this landmass: the sea is the way on
			bool somethingToDo = false;
			for(const auto & t : targets)
				somethingToDo = somethingToDo || (t.description != "retreat" && t.description != "flee");
			// (seaAccess) The enemy's towns are not on this land and what is left here uncovers little:
			// the main hero's way to them leads over the water, even while treasures lie about (owner's
			// game of 27.11.2026: 160 days on one island, no enemy town found, the scorpicores before
			// the shipyard "not worth it" with the way to sea counted at 0 to 301)
			bool enemyOverSea = false;
			auto seaKnown = [this]()
			{
				// a shipyard or boat we know of, or a town of ours on the water
				for(const auto * town : perception.ownTowns())
					if(town->shipyardStatus() != IBoatGenerator::NO_WATER)
						return true;
				for(const auto & [id, object] : perception.knownObjects())
					if(object.type == Obj::SHIPYARD || object.type == Obj::BOAT)
						return true;
				return false;
			};
			if(somethingToDo && params.seaAccess && isMain(hero) && !hero->inBoat() && huntWanted && today >= 14 && exploringStalled() && seaKnown()
				&& std::none_of(targets.begin(), targets.end(), [this](const Target & t)
					{
						const auto known = perception.knownObjects();
						const auto it = t.object.hasValue() ? known.find(t.object) : known.end();
						return it != known.end() && it->second.type == Obj::TOWN && isEnemy(it->second.owner);
					}))
			{
				enemyOverSea = true;
				if(seaLog != today)
					logAi->info("FairAI %s day %d: %s - no enemy town found, exploring has stalled and the sea is in reach: the way on is the sea", me.toString(), today, hero->getNameTranslated());
				seaLog = today;
			}
			// (seaScouts) A scout whose land holds nothing left to explore goes to sea, although things lie about
			// here: the other islands are its work (owner's word of 27.11.2026 16:30). A way to the unknown over
			// a boat we can see is an "explore" target already - then there is nothing to buy.
			bool scoutSea = false;
			// (seaWayKnown: a shipyard or boat we know of, or a town of ours that has or can have a Shipyard - not
			// every faction has one, not every town stands at the water; the town screen shows it)
			// (islandTowns: one scout may go before the main hero - owner's word of 6.12.2026 01:51)
			if((params.seaScouts || (params.islandRule && (expedition() || (params.islandTowns && homeIsland().island)))) && !enemyOverSea && !hero->inBoat()
				&& scoutsToday.count(hero->id) && seaWayKnown()
				&& std::none_of(targets.begin(), targets.end(), [](const Target & t)
					{
						const std::string & d = t.description;
						return d == "explore" || d == "retreat" || d == "flee" || d == "evacuate" || d == "relocate" || d == "way out";
					}))
			{
				scoutSea = true;
				if(scoutSeaLog[heroId] != today)
					logAi->info("FairAI %s day %d: %s (scout) has explored its land - the sea is the way on", me.toString(), today, hero->getNameTranslated());
				scoutSeaLog[heroId] = today;
			}
			if(params.seaScouts >= 2 && isMain(hero) && !hero->inBoat())
			{
				// (seaScouts 2) the guard that keeps a scout from the shipyard is the main hero's to beat
				const auto known = perception.knownObjects();
				for(const auto & [guardId, day] : seaGuardWanted)
				{
					const auto it = known.find(guardId);
					if(today - day > 1 || it == known.end() || it->second.type != Obj::MONSTER || failedToday.count({hero->id.getNum(), it->second.visitablePos}))
						continue;
					const CGPathNode * node = paths->getPathInfo(it->second.visitablePos);
					if(!node || !node->reachable() || node->turns > params.maxTravelTurns)
						continue;
					const double loss = monsterLoss(hero, it->second, true);
					if(loss < 0)
						continue;
					Target t;
					t.tile = it->second.visitablePos;
					t.object = guardId;
					t.value = std::max(3000.0, 2.0 * loss);
					t.loss = loss;
					t.travel = node->cost;
					t.score = (t.value - t.loss) / (t.travel + params.travelOffset);
					t.description = "monster";
					targets.push_back(t);
					if(seaGuardLog != today)
						logAi->info("FairAI %s day %d: %s - the guard at %s keeps a scout from the shipyard (forecast loss %.0f, %.1f days)", me.toString(), today,
							hero->getNameTranslated(), t.tile.toString(), loss, t.travel);
					seaGuardLog = today;
				}
			}
			if(voyage && !enemyOverSea)
			{
				enemyOverSea = true; // (islandRule) the way on is the sea: a boat, the shipyard, or the guard before it
				if(seaLog != today)
					logAi->info("FairAI %s day %d: %s - the home island is explored: the way on is the sea", me.toString(), today, hero->getNameTranslated());
				seaLog = today;
			}
			// (not after a flight today: the way to the shipyard led back to the threat - flee, shipyard, flee ...)
			if((!somethingToDo || enemyOverSea || scoutSea) && boatAttempts < 2 && !fledToday.count(heroId)
				&& seekBoat(hero, *paths, targets, freePaths.get(), enemyOverSea || scoutSea))
			{
				++boatAttempts;
				continue; // a boat is waiting: plan again
			}
		}
		if(targets.empty() && !hero->getVisitedTown() && !(supply && supply->courier == heroId))
		{
			// In a pocket: a tile whose only way out leads over a place one visits (a dwelling, a
			// mine...). A path never runs across such a place, so from here nothing else is in reach
			// - the hero has to step onto it first. (A main hero stood nine days behind a dwelling.)
			const int3 size = cb->getMapSize();
			const int3 here = hero->visitablePos();
			int open = 0;
			int3 exit(-1);
			float exitCost = std::numeric_limits<float>::max();
			for(int x = std::max(0, here.x - 6); x < std::min(size.x, here.x + 7); ++x)
			{
				for(int y = std::max(0, here.y - 6); y < std::min(size.y, here.y + 7); ++y)
				{
					const int3 tile(x, y, here.z);
					const CGPathNode * node = tile == here ? nullptr : paths->getPathInfo(tile);
					if(!node || !node->reachable())
						continue;
					if(node->action == EPathNodeAction::NORMAL)
						++open;
					else if(node->action == EPathNodeAction::VISIT && node->turns == 0 && node->cost < exitCost
						&& !failedToday.count({heroId.getNum(), tile}) && !pocketExits.count({heroId.getNum(), tile})
						&& !(params.safeExits && fightsAtVisit(tile)))
					{
						exit = tile;
						exitCost = node->cost;
					}
				}
			}
			if(open < 6 && exit.isValid())
			{
				pocketExits.insert({heroId.getNum(), exit}); // once a day: no stepping to and fro
				logAi->debug("FairAI %s: %s is in a pocket (%d tiles), the way out leads over %s", me.toString(), hero->getNameTranslated(), open, exit.toString());
				Target t;
				t.tile = exit;
				t.value = 1;
				t.travel = exitCost;
				t.score = 1;
				t.description = "way out";
				targets.push_back(t);
			}
		}
		if(targets.empty() && isMain(hero) && !hero->getVisitedTown() && !fledToday.count(heroId))
		{
			// (a hero that fled today stays where the flight ended: turning round for home with what
			// movement is left ends in the open, nearer to the threat - a main hero of 350,000 was
			// beaten that way two tiles from the gate it had fled from in the morning)
			// nothing to do: wait in the nearest own town, where garrison and walls help
			// (trappedHome) Threatened where it stands, with nothing safe in reach and nowhere to flee
			// to: standing still helps nothing - the nights on the way home are no worse than this one,
			// and at home wait the walls and the troops that have grown there. However far it is.
			const int3 here = hero->visitablePos();
			const bool trapped = params.trappedHome && threatAt(here) > tolerance(hero) * defenceAt(hero, here);
			const CGTownInstance * home = nullptr;
			double homeCost = 1e9;
			const CGTownInstance * strongest = nullptr;
			double strongestMargin = -1e18;
			double strongestCost = 1e9;
			// (islandRule) over the water on an expedition, a town on the home island is no place to wait
			const bool away = params.islandRule && expedition() && !homeTile(hero->visitablePos()) && !homeCallFor(hero).threat;
			for(const auto * town : perception.ownTowns())
			{
				const CGPathNode * node = paths->getPathInfo(town->visitablePos());
				if(!node || !node->reachable() || failedToday.count({heroId.getNum(), town->visitablePos()}))
					continue;
				if(away && !trapped && homeTile(town->visitablePos()))
					continue;
				const double margin = tolerance(hero) * defenceAt(hero, town->visitablePos()) - threatAt(town->visitablePos());
				if(margin >= 0 && node->cost < homeCost)
				{
					home = town;
					homeCost = node->cost;
				}
				if(margin > strongestMargin)
				{
					strongest = town;
					strongestMargin = margin;
					strongestCost = node->cost;
				}
			}
			if(trapped && !home && strongest)
			{
				// no town of ours holds against that army either: the one where we stand strongest
				home = strongest;
				homeCost = strongestCost;
			}
			if(trapped && home && homeCost >= 2.0 && trappedLog != today)
			{
				trappedLog = today;
				logAi->info("FairAI %s day %d: %s is threatened where it stands (%.0f against %.0f) and nothing in reach is safe - marching home to %s, %.1f days away",
					me.toString(), today, hero->getNameTranslated(), threatAt(here), defenceAt(hero, here), home->getNameTranslated(), homeCost);
			}
			if(home && (homeCost < 2.0 || trapped))
			{
				Target t;
				t.tile = home->visitablePos();
				t.object = home->id;
				t.value = 1;
				t.travel = homeCost;
				t.score = 1;
				t.description = "home";
				targets.push_back(t);
			}
		}
		if(targets.empty() && !isMain(hero) && !hero->getVisitedTown() && !(chainActive && chainLinkOf(heroId))
			&& !sanctuaries.count(hero->visitablePos()) // (sheltering in a Sanctuary it stays: else out, threatened, back in - all day)
			&& !fledToday.count(heroId)) // (nor does it walk back from where its retreat ended today: retreat, home, retreat ...)
		{
			// An idle hero does not stay out in the open: a hero cannot walk through another, so one
			// standing in a pass locks our own heroes in (a whole game was lost with the main hero
			// shut in its corner by a scout parked in the only way out). It goes to the nearest own
			// town with a free gate; failing that it at least leaves the pass.
			const CGTownInstance * home = nullptr;
			double homeCost = 1e9;
			for(const auto * town : perception.ownTowns())
			{
				if(town->getVisitingHero())
					continue;
				const CGPathNode * node = paths->getPathInfo(town->visitablePos());
				const bool safe = threatAt(town->visitablePos(), ObjectInstanceID(), true) <= tolerance(hero) * defenceAt(hero, town->visitablePos());
				if(safe && node && node->reachable() && node->cost < homeCost && !failedToday.count({heroId.getNum(), town->visitablePos()}))
				{
					home = town;
					homeCost = node->cost;
				}
			}
			Target t;
			t.value = 1;
			t.score = 1;
			if(home)
			{
				t.tile = home->visitablePos();
				t.object = home->id;
				t.travel = homeCost;
				t.description = "home";
				targets.push_back(t);
			}
			else if(inPass(hero->visitablePos(), *paths))
			{
				const int3 size = cb->getMapSize();
				const int3 here = hero->visitablePos();
				float bestCost = std::numeric_limits<float>::max();
				for(int x = std::max(0, here.x - 12); x < std::min(size.x, here.x + 13); ++x)
				{
					for(int y = std::max(0, here.y - 12); y < std::min(size.y, here.y + 13); ++y)
					{
						const int3 tile(x, y, here.z);
						const CGPathNode * node = paths->getPathInfo(tile);
						if(!node || !node->reachable() || node->turns > 0 || node->action != EPathNodeAction::NORMAL
							|| node->accessible != EPathAccessibility::ACCESSIBLE || node->cost >= bestCost
							|| tile == here || failedToday.count({heroId.getNum(), tile}) || inPass(tile, *paths, &here))
							continue;
						bestCost = node->cost;
						t.tile = tile;
					}
				}
				if(bestCost < std::numeric_limits<float>::max())
				{
					t.travel = bestCost;
					t.description = "aside";
					targets.push_back(t);
				}
			}
		}
		if(targets.empty())
			return;

		std::sort(targets.begin(), targets.end(), [](const Target & a, const Target & b) { return a.score > b.score; });
		// (detour) What lies on the way is taken on the way. Judged by itself, a small target beside the
		// road loses against a big one days away at every step - and when the hero comes back from the
		// big one, the small one is days away and loses again. (In a logged game four packs of 20 to 49
		// pixies with mines and resource piles behind them stood untouched on day 26 beside the road a
		// main hero of 5,000 to 50,000 had walked three times between its town and its work.) Going
		// there first costs only the detour: it pays when it brings more per day of detour than the
		// big target brings per day of its way.
		const Target * pick = &targets.front();
		// (statPlaces) Without the detour rule the same holds for the places that raise a hero's
		// attack, defence, spell power or knowledge - and those within statDetourFree days of detour
		// are taken whatever the big target brings: the point is for the rest of the game. Not on the
		// way to safety, to an emergency, or after an enemy hero that will not wait.
		bool detourNow = params.detour && targets.size() > 1 && targets.front().travel >= 0.5 && targets.front().score > 0;
		bool statDetour = false;
		// (pathPickup) a pile, chest or artifact beside the way is taken when the detour is at most a tile
		// (owner's game of 3.12.2026: the main hero walked around piles it could have picked up)
		const double sideFree = params.pathPickup ? params.pathPickupFree : 0.0;
		if(!detourNow && (params.statPlaces || params.pathPickup) && targets.size() > 1 && targets.front().travel >= (params.statPlaces ? 0.3 : 0.15)
			&& targets.front().score > 0 && targets.front().score < 100000)
		{
			const std::string & d = targets.front().description;
			const bool safety = d == "retreat" || d == "flee" || d == "home" || d == "aside" || d == "way out" || d == "fortress" || d == "evacuate"
				|| d == "relocate" || d == "defend" || d == "hold" || d == "post" || d == "race";
			bool chase = false;
			if(targets.front().object.hasValue())
			{
				const auto knownNow = perception.knownObjects();
				const auto it = knownNow.find(targets.front().object);
				chase = it != knownNow.end() && it->second.type == Obj::HERO && isEnemy(it->second.owner);
			}
			statDetour = !safety && !chase;
		}
		if(detourNow || statDetour)
		{
			const Target & far = targets.front();
			const int3 here = hero->visitablePos();
			const auto tiles = [](const int3 & a, const int3 & b) { return static_cast<double>(std::max(std::abs(a.x - b.x), std::abs(a.y - b.y))); };
			const double direct = tiles(here, far.tile);
			const auto known = perception.knownObjects();
			double bestRate = far.score;
			for(size_t i = 1; i < targets.size() && direct > 0 && here.z == far.tile.z; ++i)
			{
				const Target & near = targets[i];
				if(near.travel >= far.travel || near.value <= near.loss || near.tile.z != here.z || !near.object.hasValue())
					continue;
				// (things to pick up or beat only: a town, a hero, a way to flee is a plan of its own)
				const auto it = known.find(near.object);
				if(it == known.end() || it->second.type == Obj::TOWN || it->second.type == Obj::HERO)
					continue;
				if(near.description.rfind("monster", 0) != 0 && near.description.rfind("object", 0) != 0 && near.description.rfind("bank", 0) != 0)
					continue;
				const bool stat = params.statPlaces && near.description.rfind("object", 0) == 0 && statPlace(hero, it->second);
				const MapObjectID kind = it->second.type;
				const bool pickup = sideFree > 0 && near.description.rfind("object", 0) == 0
					&& (kind == Obj::RESOURCE || kind == Obj::TREASURE_CHEST || kind == Obj::CAMPFIRE || kind == Obj::ARTIFACT
						|| kind == Obj::SPELL_SCROLL || kind == Obj::FLOTSAM || kind == Obj::SEA_CHEST || kind == Obj::SHIPWRECK_SURVIVOR
						|| kind == Obj::WAGON || kind == Obj::LEAN_TO);
				if(!detourNow && !stat && !pickup)
					continue;
				// the way on from there, taken at the pace of the way to the big target
				const double onward = far.travel * tiles(near.tile, far.tile) / direct;
				const double extra = std::max(0.1, near.travel + onward - far.travel);
				double rate = (near.value - near.loss) / (extra + params.travelOffset);
				if(stat && near.travel + onward - far.travel <= params.statDetourFree)
					rate = std::max(rate, 1.001 * far.score); // beside the way
				if(pickup && near.travel + onward - far.travel <= sideFree)
					rate = std::max(rate, 1.001 * far.score); // (pathPickup) on the way
				if(rate > bestRate)
				{
					bestRate = rate;
					pick = &near;
				}
			}
			if(pick != &targets.front() && step == 0)
				logAi->debug("FairAI %s: %s takes %s %s on the way to %s %s (%.0f a day of detour against %.0f a day of the way)", me.toString(), hero->getNameTranslated(),
					pick->description, pick->tile.toString(), far.description, far.tile.toString(), bestRate, far.score);
		}
		// (tour) A way is judged with its next stop: the first target together with the best thing to go
		// on to from there, by what both bring a day. One target at a time, the small things never win -
		// each loses against something bigger or nearer on every single day.
		if(params.tour && targets.size() > 1 && pick->score > 0 && pick->score < 100000 && (params.tour >= 2 || leads(hero)))
		{
			const int3 here = hero->visitablePos();
			const auto tiles = [](const int3 & a, const int3 & b) { return static_cast<double>(std::max(std::abs(a.x - b.x), std::abs(a.y - b.y))); };
			const auto known = perception.knownObjects();
			// things to pick up or to beat (a town, a hero, a way to flee is a plan of its own)
			const auto plain = [&](const Target & t)
			{
				if(t.value <= t.loss || !t.object.hasValue() || t.tile.z != here.z || t.score >= 100000)
					return false;
				const auto it = known.find(t.object);
				if(it == known.end() || it->second.type == Obj::TOWN || it->second.type == Obj::HERO)
					return false;
				return t.description.rfind("monster", 0) == 0 || t.description.rfind("object", 0) == 0 || t.description.rfind("bank", 0) == 0;
			};
			// the pace of today's ways: days a tile, over everything in reach
			double days = 0;
			double way = 0;
			for(const Target & t : targets)
			{
				if(t.travel > 0 && t.tile.z == here.z)
				{
					days += t.travel;
					way += tiles(here, t.tile);
				}
			}
			const double pace = way > 0 ? days / way : 0;
			double bestRate = pick->score;
			const Target * first = pick;
			const Target * next = nullptr;
			const size_t firsts = std::min<size_t>(targets.size(), 24);
			for(size_t i = 0; i < firsts && pace > 0; ++i)
			{
				const Target & a = targets[i];
				if(!plain(a))
					continue;
				for(const Target & b : targets)
				{
					if(&b == &a || b.object == a.object || !plain(b))
						continue;
					const double onward = pace * tiles(a.tile, b.tile);
					const double rate = ((a.value - a.loss) + (b.value - b.loss)) / (a.travel + onward + 2 * params.travelOffset);
					if(rate > bestRate)
					{
						bestRate = rate;
						first = &a;
						next = &b;
					}
				}
			}
			if(first != pick && next)
			{
				if(step == 0)
					logAi->debug("FairAI %s: %s goes by %s %s and on to %s %s (%.0f a day for both against %.0f)", me.toString(), hero->getNameTranslated(),
						first->description, first->tile.toString(), next->description, next->tile.toString(), bestRate, pick->score);
				pick = first;
			}
		}
		const Target & best = *pick;
		if(targets.size() > 1 && step == 0)
			logAi->debug("FairAI %s: %s alternatives: %s %.0f, %s %.0f", me.toString(), hero->getNameTranslated(),
				targets[1].description, targets[1].score, targets.size() > 2 ? targets[2].description : "-", targets.size() > 2 ? targets[2].score : 0.0);
		if(best.score <= 0)
			return;

		logAi->debug("FairAI %s: %s -> %s %s value %.0f loss %.0f travel %.2f score %.0f", me.toString(), hero->getNameTranslated(),
			best.description, best.tile.toString(), best.value, best.loss, best.travel, best.score);
		// (portalRule) a goal within the spell's range a day or more away on foot: Dimension Door beside it
		if(params.portalRule && doorJump(hero, best))
			continue;
		// (lastChance) without a town: the town the main hero has set out for is the one it keeps going for
		if(params.lastChance && isMain(hero) && perception.ownTowns().empty() && best.object.hasValue() && best.description.rfind("object 98", 0) == 0)
			lastChanceTown = best.object;
		else if(params.lastChance && isMain(hero) && !perception.ownTowns().empty())
			lastChanceTown = ObjectInstanceID();
		if(statsFile && isMain(hero))
			noteStep(best);
		// (breakout 3) what the main hero found worth doing today; a way out it is forcing does not
		// count - or the day it sets out for one would end the standstill that sent it
		if(isMain(hero) && !(best.object.hasValue() && breakoutExits.count(best.object)))
		{
			// ... and neither does fetching troops from our own towns and heroes: an army that only
			// grows is not being used (a main hero went from 64,000 to 300,000 in four weeks of
			// walking between its town and the troops brought after it, next to the weakly guarded
			// monolith that was the way out)
			bool fetching = false;
			if(best.object.hasValue())
			{
				const auto & all = perception.knownObjects();
				auto it = all.find(best.object);
				fetching = it != all.end() && it->second.owner == me && (it->second.type == Obj::TOWN || it->second.type == Obj::HERO);
			}
			if(!fetching)
				mainBestValueToday = std::max(mainBestValueToday, best.value);
		}

		if(best.description == "flee" || best.description == "retreat")
			fledToday.insert(heroId); // (where the flight ended it stays: no idle walk back towards the threat)
		if(best.description == "refill")
			refillNight = today; // (manaCare) the main hero sleeps there
		const bool safetyMove = best.description == "retreat" || best.description == "flee" || best.description == "home" || best.description == "aside" || best.description == "way out"
			|| best.description == "fortress";
		if(params.antiOscillation)
		{
			// giving up an unreached goal: do not come back to it today (A-B-A wastes the day's movement)
			auto previous = currentGoal.find(heroId);
			if(previous != currentGoal.end() && previous->second != best.tile && previous->second != hero->visitablePos())
				abandonedToday[heroId].insert(previous->second);
			// a short trip out of a town that needs its defender: the town calls the hero back only once the trip's goal is reached
			auto trip = roundTrip.find(heroId);
			if(trip != roundTrip.end() && trip->second.goal != best.tile)
				roundTrip.erase(trip);
			if(isMain(hero) && !safetyMove && params.townGuard)
			{
				if(const auto * home = hero->getVisitedTown(); home && home->visitablePos() == hero->visitablePos() && best.object != home->id
					&& townNeed(home, hero) > 0.2)
					roundTrip[heroId] = RoundTrip{home->id, best.tile};
			}
		}
		currentGoal[heroId] = best.tile;
		workValue[heroId] = {today, best.score >= 100000 ? 1e9 : best.value}; // (heroesByWork) errands of their own count as work
		reservedBy.erase(heroId);
		if(best.object.hasValue())
			reservedBy[heroId] = best.object;

		if(params.townGuard && isMain(hero) && best.object.hasValue())
		{
			for(const auto * town : perception.ownTowns())
			{
				if(town->id == best.object)
				{
					clearGate(town, hero);
					break;
				}
			}
			hero = ownHero(heroId);
			if(!hero)
				return;
		}

		const int3 posBefore = hero->visitablePos();
		const int mpBefore = hero->movementPointsRemaining();
		const auto objectBefore = perception.knownObjects();
		const bool meetingOwnHero = best.object.hasValue() && ownHero(best.object) != nullptr;
		if(meetingOwnHero)
		{
			// A meeting with our hero in a town (in the gate, or in its garrison) is tried twice a day at most: a
			// hero that could not get at the main hero in the garrison walked into the town and out again all day
			// (a test game on the owner's map, day 15)
			if(const auto * other = ownHero(best.object); other && other->getVisitedTown())
			{
				auto & tries = townMeetTries[{heroId.getNum(), best.object.getNum()}];
				tries = tries.first == today ? std::make_pair(today, tries.second + 1) : std::make_pair(today, 1);
			}
		}
		const int exchangesBefore = exchanges.load();
		const uint64_t ownArmyBefore = hero->getArmyStrength();
		// heading for a guarded building: at its door the game shows the guards and asks (confirmVisit)
		const bool towardsBank = best.description.rfind("bank ", 0) == 0 && best.object.hasValue();
		guardAnswer = -1;
		guardedTarget = towardsBank ? best.object.getNum() : -1;
		{
			const auto target = best.object.hasValue() ? objectBefore.find(best.object) : objectBefore.end();
			monsterTarget = target != objectBefore.end() && target->second.type == Obj::MONSTER ? best.object.getNum() : -1;
		}
		if(params.fillSlots)
		{
			// (fillSlots) a fight ahead: every free slot takes a single creature of the weakest kind
			const auto target = best.object.hasValue() ? objectBefore.find(best.object) : objectBefore.end();
			const bool foreign = target != objectBefore.end() && target->second.owner != me && !isAlly(target->second.owner)
				&& (target->second.type == Obj::HERO || target->second.type == Obj::TOWN || target->second.type == Obj::GARRISON || target->second.type == Obj::GARRISON2);
			// owner's word of 27.11.2026 16:30: only where losses cannot be avoided - the singles are no
			// sacrifice for nothing: a fight the forecast expects to cost troops, or an enemy army
			const bool fight = best.loss > 0.002 * std::max(1.0, static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue) || foreign;
			if(fight)
			{
				fillSingles(hero, best.object);
				arrangeFormation(ownHero(heroId));
				hero = ownHero(heroId);
				if(!hero)
					return;
			}
		}
		else if(params.formation)
		{
			const auto target = best.object.hasValue() ? objectBefore.find(best.object) : objectBefore.end();
			if(best.loss > 0 || best.description.rfind("monster", 0) == 0 || (target != objectBefore.end() && target->second.type == Obj::HERO && isEnemy(target->second.owner)))
			{
				arrangeFormation(hero);
				hero = ownHero(heroId);
				if(!hero)
					return;
			}
		}
		if(params.artSwap)
		{
			// (artSwap) the step that attacks an enemy hero: Shackles of War, and a warrior's spell blockers, go on first
			const auto target = best.object.hasValue() ? objectBefore.find(best.object) : objectBefore.end();
			const bool heroFight = best.description == "duel" || (target != objectBefore.end() && target->second.type == Obj::HERO && isEnemy(target->second.owner));
			const CGPathNode * node = heroFight ? paths->getPathInfo(best.tile) : nullptr;
			const auto worn = battleWear.find(heroId);
			if(node && node->reachable() && node->turns == 0 && !(worn != battleWear.end() && worn->second == best.object))
			{
				wearForHeroBattle(hero);
				battleWear[heroId] = best.object;
				hero = ownHero(heroId);
				if(!hero)
					return;
			}
		}
		activeHero = heroId.getNum();
		const CGObjectInstance * aimed = best.object.hasValue() ? perception.visibleObject(best.object) : nullptr;
		const MapObjectID aimedType = aimed ? aimed->ID : MapObjectID();
		bool sent = stepTowards(hero, best.tile, *paths);
		if(sent)
			gateway.waitTillFree();
		activeHero = -1;
		// (weekly report) what the step picked up - counted here as well: for the seat of /gosolo the game's
		// notice of the removal did not count (3.12.2026: "taken: nothing" four weeks long)
		if(sent && aimed && !perception.visibleObject(best.object) && cb->isVisible(best.tile))
			noteTaken(best.object, aimedType, heroId == mainHero);
		guardedTarget = -1;
		monsterTarget = -1;
		if(params.ownerPlan && sent && best.object.hasValue() && leads(hero))
		{
			// (ownerPlan) once is enough: what the main hero has been at is no target of its own again - but
			// only when the visit really happened: the object is gone (picked up) or counts us as visitors, or
			// the hero stands on it. (A step towards it ended beside the wood and the Learning Stone, and both
			// were struck off: owner's test of 27.11.2026 22:27.)
			const CGObjectInstance * after = perception.visibleObject(best.object);
			const auto * now = ownHero(heroId);
			const bool gone = !after && now && cb->isVisible(best.tile);
			if(gone || (after && now && (after->wasVisited(now) || after->wasVisited(me))) || (now && now->visitablePos() == best.tile))
				ownerVisited.insert(best.object);
		}
		if(params.coverDark && sent && best.object.hasValue())
		{
			const auto target = objectBefore.find(best.object);
			if(target != objectBefore.end() && target->second.type == Obj::COVER_OF_DARKNESS)
				if(const auto * now = ownHero(heroId); now && now->visitablePos().z == best.tile.z && now->visitablePos().dist2d(best.tile) < 1.5)
					coverDay[target->second.visitablePos] = today; // (the hero visits it from the tile beside it)
		}
		if(towardsBank && guardAnswer.load() == 1)
		{
			// how the fight went against what the simulator expected (to keep the forecast honest)
			const CGHeroInstance * after = ownHero(heroId);
			const double left = after ? static_cast<double>(after->getArmyStrength()) : 0.0;
			logAi->info("FairAI %s: fight at the guarded building %s: army %llu -> %.0f, forecast loss %.1f%% of the army%s", me.toString(), best.tile.toString(),
				static_cast<unsigned long long>(ownArmyBefore), left, guardForecast.load() / 10.0, after ? "" : " - the hero is lost");
		}

		hero = ownHero(heroId);
		if(hero)
			trail[heroId].insert(hero->visitablePos());
		if(!hero)
		{
			logAi->info("FairAI %s: lost a hero on day %d", me.toString(), today);
			lastHeroLossDay = today;
			currentGoal.erase(heroId);
			reservedBy.erase(heroId);
			chooseMainHero();
			return;
		}

		// Progress: the hero moved, or (below) the target changed, or troops changed hands. Movement
		// points spent without any of these are no progress: a hero outside a gate that our other hero
		// blocks would otherwise "meet" that hero again and again until the day is over.
		bool progress = sent && (hero->visitablePos() != posBefore || hero->getArmyStrength() != ownArmyBefore);
		if(sent && madeWay)
			progress = true; // (passOwn) a hero of ours stepped off the way: the next step is the hero's own
		if(sent && !progress && hero->movementPointsRemaining() != mpBefore && !best.object.hasValue())
			progress = true; // no object to check: trust the movement
		if(sent && hero->visitablePos().dist2d(posBefore) > 2.5)
		{
			// teleported: both ends of the channel are explored now
			if(statsFile && best.object.hasValue() && breakoutExits.count(best.object) && !usedTeleporters.count(best.object))
				stats[phaseOf(today)]["door"] += 1; // (breakout 3) a door taken as the way out
			if(params.breakout >= 4 && best.object.hasValue() && breakoutExits.count(best.object) && !usedTeleporters.count(best.object))
				breakoutPauseUntil = today + 3; // (breakout 4) through a door: look at what lies behind it
			if(best.object.hasValue())
				usedTeleporters.insert(best.object);
			for(const auto * obj : cb->getVisitableObjs(hero->visitablePos(), false))
				usedTeleporters.insert(obj->id);
			for(const auto * obj : cb->getVisitableObjs(posBefore, false))
			{
				usedTeleporters.insert(obj->id);
				// (teleportCare) a scout came through a one-way monolith: whether a way leads back is looked at from here on
				if(params.teleportCare && obj->ID == Obj::MONOLITH_ONE_WAY_ENTRANCE && !isMain(hero))
				{
					oneWayTrips[obj->id] = hero->id;
					logAi->info("FairAI %s day %d: %s went through the one-way monolith at %s to %s - looking for the way back", me.toString(), today,
						hero->getNameTranslated(), posBefore.toString(), hero->visitablePos().toString());
				}
			}
		}
		if(!progress && sent && best.object.hasValue())
		{
			// visiting an adjacent object does not always move the hero: check the object instead
			perception.refresh();
			auto now = perception.knownObjects();
			auto before = objectBefore.find(best.object);
			auto after = now.find(best.object);
			if(after == now.end() || (before != objectBefore.end() && before->second.owner != after->second.owner))
				progress = true;
		}

		if(!progress)
		{
			if(logAi->isDebugEnabled())
			{
				CGPath path;
				std::string next = "no path";
				if(paths->getPath(path, best.tile) && path.nodes.size() >= 2)
				{
					const CGPathNode & n = path.nodes[path.nodes.size() - 2];
					next = boost::str(boost::format("next %s action %d turns %d cost %.2f") % n.coord.toString() % static_cast<int>(n.action) % static_cast<int>(n.turns) % n.cost);
				}
				logAi->debug("FairAI %s: %s made no progress towards %s %s (at %s, mp %d, %s, order %s)", me.toString(), hero->getNameTranslated(),
					best.description, best.tile.toString(), hero->visitablePos().toString(), hero->movementPointsRemaining(), next, sent ? "sent" : "not sent");
			}
			failedToday.insert({heroId.getNum(), best.tile});
			// Met our other hero and nothing changed hands: once is enough - for as long as neither
			// army changes. (Only when the two really met. Judged by the distance alone, every
			// approach ended one tile short, written off as fruitless, and troops were never handed
			// over unless the heroes started side by side.)
			if(meetingOwnHero && exchanges.load() != exchangesBefore)
			{
				if(const auto * other = ownHero(best.object))
					fruitlessMeetings[{std::min(heroId.getNum(), best.object.getNum()), std::max(heroId.getNum(), best.object.getNum())}]
						= {hero->getArmyStrength(), other->getArmyStrength()};
			}
			if(++failures >= MAX_FAILURES_PER_HERO)
				return;
			continue;
		}
		failures = 0;
		// arrived at a building with rules of its own: do what there is to do there (a building one
		// cannot enter is visited from the tile next to it: the hero stays where it was and the visit costs movement)
		const bool atSite = hero->visitablePos() == best.tile
			|| (sent && hero->visitablePos() == posBefore && hero->movementPointsRemaining() != mpBefore && posBefore.z == best.tile.z && posBefore.dist2d(best.tile) < 1.6);
		if(best.description == "must pick" && best.object.hasValue())
		{
			// (mustPick) been there: not forced again today, whatever it gave
			const bool gone = !perception.visibleObject(best.object) && cb->isVisible(best.tile);
			if(atSite || gone)
				mustPickTried.insert({heroId.getNum(), best.object.getNum()});
		}
		if(params.sites && best.object.hasValue() && !meetingOwnHero && atSite && !hero->getVisitedTown())
		{
			const bool asked = quests.count(best.object) > 0;
			updateQuests();
			// a seer that has nothing to say to us (its wish was granted by somebody else, or its time is over)
			if(!asked && !quests.count(best.object) && dynamic_cast<const CGSeerHut *>(perception.visibleObject(best.object)))
				sitesDone.insert(best.object);
			useSite(hero, best.object);
			hero = ownHero(heroId);
			if(!hero)
				return;
		}
		if(best.object.hasValue() && !meetingOwnHero && hero->visitablePos() == best.tile)
		{
			// Visited, and the object offers the same as before (an emptied lean-to, a hut that teaches
			// what the hero cannot learn, a school we cannot pay): nothing to come back for this week.
			perception.refresh();
			auto now = perception.knownObjects();
			auto after = now.find(best.object);
			auto before = objectBefore.find(best.object);
			if(after != now.end() && before != objectBefore.end() && after->second.owner == before->second.owner
				&& after->second.type != Obj::TOWN && after->second.type != Obj::HERO
				&& objectValue(hero, after->second, perception.visibleObject(best.object)) > 0)
			{
				fruitless[{heroId.getNum(), best.object}] = today;
				logAi->debug("FairAI %s: %s gained nothing at object %d %s", me.toString(), hero->getNameTranslated(),
					after->second.type.getNum(), best.tile.toString());
			}
		}
		if(isMain(hero) && (best.object.hasValue() || best.description == "explore") && best.description != "home")
			mainProductive = true;
		if(auto trip = roundTrip.find(heroId); trip != roundTrip.end())
		{
			bool reached = hero->visitablePos() == trip->second.goal;
			if(!reached && best.object.hasValue())
			{
				// visiting an adjacent object or winning a fight does not always move the hero onto the tile
				auto now = perception.knownObjects();
				auto after = now.find(best.object);
				auto before = objectBefore.find(best.object);
				reached = after == now.end() || (before != objectBefore.end() && before->second.owner != after->second.owner);
			}
			if(reached)
				roundTrip.erase(trip);
		}

		if(const auto * town = hero->getVisitedTown())
			manageTownVisit(hero, town);
	}
}

bool AdventureAI::doorJump(const CGHeroInstance * hero, const Target & best)
{
	// (portalRule) owner's word of 7.12.2026: sometimes Dimension Door is the better way to get on or to reach a town.
	// The main hero's goal lies within the spell's range (9 tiles across, 8 up or down) and a day or more away on foot:
	// it lands on a free tile beside it that it can see and no guard watches (mountains, water and long ways round).
	if(!hero || !isMain(hero) || hero->inBoat() || !hero->hasSpellbook() || best.travel < 1.0 || doorDay == today)
		return false;
	const SpellID id = SpellID::DIMENSION_DOOR;
	const CSpell * spell = id.toSpell();
	if(!spell || !(hero->canCastThisSpell(spell) || backpackGrants(hero, id)) || hero->mana < hero->getSpellCost(spell) || hero->movementPointsRemaining() <= 400)
		return false;
	const int3 from = hero->visitablePos();
	const int3 goal = best.tile;
	if(goal.z != from.z || std::abs(goal.x - from.x) > 9 || std::abs(goal.y - from.y) > 8)
		return false;
	std::vector<int3> landing;
	for(int dx = -1; dx <= 1; ++dx)
		for(int dy = -1; dy <= 1; ++dy)
		{
			const int3 tile = goal + int3(dx, dy, 0);
			if(tile == from || !cb->isInTheMap(tile) || !cb->isVisible(tile) || std::abs(tile.x - from.x) > 9 || std::abs(tile.y - from.y) > 8)
				continue;
			const TerrainTile * t = cb->getTile(tile, false);
			if(!t || t->blocked() || t->visitable() || t->isWater() || !cb->getGuardingCreatures(tile).empty())
				continue;
			landing.push_back(tile);
		}
	// the tile beside the goal nearest to us: the spell's range runs to the corner
	std::sort(landing.begin(), landing.end(), [&from](const int3 & a, const int3 & b) { return a.dist2dSQ(from) < b.dist2dSQ(from); });
	const ObjectInstanceID heroId = hero->id;
	for(const int3 & tile : landing)
	{
		spells::detail::ProblemImpl problem;
		if(hero->canCastThisSpell(spell) && !spell->getAdventureMechanics().canBeCastAt(problem, cb.get(), hero, tile))
			continue;
		if(!hero->canCastThisSpell(spell))
		{
			if(!wearSpellSource(hero, id) || !(hero = ownHero(heroId)))
				return false;
			spells::detail::ProblemImpl again;
			if(!spell->getAdventureMechanics().canBeCastAt(again, cb.get(), hero, tile))
				continue;
		}
		doorDay = today;
		logAi->info("FairAI %s day %d: %s casts Dimension Door to %s - beside %s %s, %.1f days away on foot", me.toString(), today,
			hero->getNameTranslated(), tile.toString(), best.description, goal.toString(), best.travel);
		cb->castSpell(hero, id, tile);
		gateway.waitTillFree();
		perception.refresh();
		const auto * after = ownHero(heroId);
		return after && after->visitablePos() != from;
	}
	return false;
}

bool AdventureAI::castSummonBoat(const CGHeroInstance * hero)
{
	// (boatSpells) the game's own test (the hero ashore, a free water tile beside it) - then the nearest boat nobody
	// sits in comes over (from Advanced Water Magic on a new one is made). Owner's word of 7.12.2026 15:14: a try that
	// fails (not skilled enough) costs its spell points and is made again - until a boat comes or the spell points
	// run out; only "There are no boats to summon" ends it for the day (the game takes no spell points for that one).
	if(!hero || hero->inBoat() || !hero->hasSpellbook())
		return false;
	const SpellID id = SpellID::SUMMON_BOAT;
	const CSpell * spell = id.toSpell();
	if(!spell || !(hero->canCastThisSpell(spell) || backpackGrants(hero, id)) || hero->mana < hero->getSpellCost(spell))
		return false;
	if(noBoatDay == today)
		return false;
	{
		spells::detail::ProblemImpl problem;
		if(!spell->getAdventureMechanics().canBeCast(problem, cb.get(), hero))
			return false;
	}
	const int3 quay = hero->bestLocation();
	if(!quay.isValid() || !cb->isInTheMap(quay) || summonedFor.count({hero->id.getNum(), today}))
		return false;
	// a boat nobody sits in lies beside the hero already: no spell needed
	for(int dx = -1; dx <= 1; ++dx)
		for(int dy = -1; dy <= 1; ++dy)
		{
			const int3 near = hero->visitablePos() + int3(dx, dy, 0);
			if(cb->isInTheMap(near) && cb->isVisible(near))
				for(const auto * object : cb->getVisitableObjs(near, false))
					if(object->ID == Obj::BOAT)
						return false;
		}
	const ObjectInstanceID heroId = hero->id;
	if(!hero->canCastThisSpell(spell))
	{
		if(!wearSpellSource(hero, id) || !(hero = ownHero(heroId)))
			return false;
	}
	for(int attempt = 0; attempt < 30; ++attempt)
	{
		hero = ownHero(heroId);
		if(!hero || !hero->canCastThisSpell(spell) || hero->mana < hero->getSpellCost(spell))
			break;
		spells::detail::ProblemImpl problem;
		if(!spell->getAdventureMechanics().canBeCast(problem, cb.get(), hero))
			break;
		const int manaBefore = hero->mana;
		logAi->info("FairAI %s day %d: %s casts Summon Boat at %s%s", me.toString(), today, hero->getNameTranslated(),
			hero->visitablePos().toString(), attempt ? " (again)" : "");
		cb->castSpell(hero, id);
		gateway.waitTillFree();
		perception.refresh();
		for(const auto * object : cb->getVisitableObjs(quay, false))
			if(object->ID == Obj::BOAT)
			{
				summonedFor.insert({heroId.getNum(), today});
				return true;
			}
		const auto * now = ownHero(heroId);
		if(!now)
			return false;
		if(now->mana >= manaBefore)
		{
			// no spell points taken: the game did not cast it - no empty boat anywhere on the map
			noBoatDay = today;
			logAi->info("FairAI %s day %d: there are no boats to summon - not again today", me.toString(), today);
			return false;
		}
		logAi->info("FairAI %s day %d: the spell failed (mana %d left)", me.toString(), today, now->mana);
	}
	logAi->info("FairAI %s day %d: no spell points left for another Summon Boat", me.toString(), today);
	return false;
}

void AdventureAI::scuttleEnemyBoats(const CGHeroInstance * hero)
{
	// (boatSpells) a boat nobody sits in, lying beside an enemy hero ashore (one that just landed on our side, or one
	// about to sail): Scuttle Boat takes away its way off - or its way over. Not a boat one of our heroes stands at,
	// nor the boat kept for our main hero.
	if(!params.boatSpells || !hero || !hero->hasSpellbook())
		return;
	const SpellID id = SpellID::SCUTTLE_BOAT;
	const CSpell * spell = id.toSpell();
	if(!spell || !hero->spellbookContainsSpell(id) || !hero->canCastThisSpell(spell) || hero->mana < hero->getSpellCost(spell))
		return;
	const auto known = perception.knownObjects();
	for(const auto & [boatId, boat] : known)
	{
		if(boat.type != Obj::BOAT || !cb->isVisible(boat.visitablePos) || boat.visitablePos == reservedBoat || scuttled.count(boatId))
			continue;
		bool enemyBeside = false;
		bool oursBeside = false;
		for(const auto & [heroId, other] : known)
		{
			if(other.type != Obj::HERO || other.visitablePos.z != boat.visitablePos.z || other.visitablePos.dist2d(boat.visitablePos) > 3)
				continue;
			if(other.owner == me)
				oursBeside = true;
			else if(isEnemy(other.owner) && today - other.lastSeenDay <= 1)
				enemyBeside = true;
		}
		if(!enemyBeside || oursBeside)
			continue;
		spells::detail::ProblemImpl problem;
		if(!spell->getAdventureMechanics().canBeCastAt(problem, cb.get(), hero, boat.visitablePos))
			continue;
		scuttled.insert(boatId);
		logAi->info("FairAI %s day %d: %s casts Scuttle Boat on the boat at %s - an enemy hero stands beside it", me.toString(), today,
			hero->getNameTranslated(), boat.visitablePos.toString());
		cb->castSpell(hero, id, boat.visitablePos);
		gateway.waitTillFree();
		perception.refresh();
		return; // (one a step)
	}
}

bool AdventureAI::seekBoat(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets, const CPathsInfo * freePaths, bool enemyOverSea)
{
	if(!params.boats || hero->inBoat())
		return false;
	// the hero that carries the game (and scouts) goes to sea; collectors stay with their towns
	if(!isMain(hero) && !scoutsToday.count(hero->id))
		return false;
	{
		// only while a good part of the map is still unknown
		const int3 size = cb->getMapSize();
		int hidden = 0;
		for(int z = 0; z < size.z; ++z)
			for(int x = 0; x < size.x; ++x)
				for(int y = 0; y < size.y; ++y)
					hidden += cb->isVisible(int3(x, y, z)) ? 0 : 1;
		if(hidden * 20 < size.x * size.y * size.z)
			return false;
	}
	seaWanted = true;
	// (boatSpells) owner's rule of 7.12.2026: Summon Boat where the hero stands at the shore - spell points instead of
	// gold; only where the way on is the sea (a test game: boats called for a main hero the island still held)
	if(params.boatSpells && enemyOverSea && castSummonBoat(hero))
		return true;
	// (seaAccess) the way to an enemy we have not found: worth what finding a town is worth to a leader
	const double seaWorth = std::max(1500.0, 0.5 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0));
	auto affordable = [this](const IShipyard * yard)
	{
		ResourceSet cost;
		yard->getBoatCost(cost);
		if(cb->getResourceAmount().canAfford(cost))
			return true;
		// put the price aside from now on (towns stop spending it) and trade for missing wood
		earmark = cost;
		earmarkDay = today;
		return buyResourcesFor(nullptr, cost, true) && cb->getResourceAmount().canAfford(cost);
	};
	auto buy = [&](const IShipyard * yard, const std::string & where)
	{
		logAi->info("FairAI %s day %d: %s has run out of land, buying a boat at %s", me.toString(), today, hero->getNameTranslated(), where);
		cb->buildBoat(yard);
		boatsToday = boatDay == today ? boatsToday + 1 : 1;
		boatDay = today;
		// (the boat must be on the map before the way is planned again: else no way over the water was found,
		// the hero turned for home, stepped back to the shipyard, and so on until its movement was gone)
		gateway.waitTillFree();
		perception.refresh();
		lastBoatDay = today;
		earmarkDay = -100;
		if(params.islandRule && isMain(hero))
		{
			// (islandRule) the main hero's boat: no scout sails off in it (a scout took the boat bought for the
			// main hero the evening before it could board)
			reservedBoat = yard->bestLocation();
			reservedBoatDay = today;
		}
		return true;
	};
	// (islandRule) on an expedition the main hero buys again when the boat it bought is gone (a scout or a
	// courier sailed off in it) - the shipyard sells only while no boat lies at its quay
	const bool again = params.islandRule && isMain(hero) && expedition() && (boatDay != today || boatsToday < 2);
	if(today - lastBoatDay >= 2 || again)
	{
		// a town's shipyard sells from the town screen, wherever our heroes are; the boat must be in this hero's reach
		for(const auto * town : perception.ownTowns())
		{
			if(!town->hasBuilt(BuildingID::SHIPYARD) || town->shipyardStatus() != IBoatGenerator::GOOD || !affordable(town))
				continue;
			const CGPathNode * node = paths.getPathInfo(town->visitablePos());
			if(hero->getVisitedTown() == town || (node && node->reachable() && node->turns <= params.maxTravelTurns))
				return buy(town, town->getNameTranslated());
		}
		// a shipyard on the map sells to the hero standing at it
		for(const auto * object : cb->getVisitableObjs(hero->visitablePos(), false))
		{
			const auto * yard = object->ID == Obj::SHIPYARD ? dynamic_cast<const IShipyard *>(object) : nullptr;
			if(yard && yard->shipyardStatus() == IBoatGenerator::GOOD && affordable(yard))
				return buy(yard, "the shipyard at " + hero->visitablePos().toString());
		}
	}
	// A shipyard it stands at and cannot buy from now (a boat lies at the quay, the gold is short, or one was
	// bought yesterday) is out of the question for today: else it walked towards the next shipyard, was nearer to
	// this one again after a step, and back - all day long (a scout between two shipyards in a test game)
	if(yardDay != today)
	{
		yardTried.clear();
		yardDay = today;
	}
	for(const auto * object : cb->getVisitableObjs(hero->visitablePos(), false))
		if(object->ID == Obj::SHIPYARD)
			yardTried.insert({hero->id.getNum(), object->visitablePos()});
	// otherwise walk to the nearest shipyard we know
	const CGPathNode * bestNode = nullptr;
	ObjectInstanceID bestId;
	int3 bestTile;
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type != Obj::SHIPYARD || object.visitablePos == hero->visitablePos() || failedToday.count({hero->id.getNum(), object.visitablePos})
			|| yardTried.count({hero->id.getNum(), object.visitablePos}))
			continue;
		const CGPathNode * node = paths.getPathInfo(object.visitablePos);
		if(!node || !node->reachable() || node->turns > params.maxTravelTurns)
			continue;
		if(!bestNode || node->cost < bestNode->cost)
		{
			bestNode = node;
			bestId = id;
			bestTile = object.visitablePos;
		}
	}
	if(bestNode)
	{
		Target t;
		t.tile = bestTile;
		t.object = bestId;
		t.value = enemyOverSea ? seaWorth : 1500;
		t.travel = bestNode->cost;
		t.score = t.value / (t.travel + params.travelOffset);
		t.description = "shipyard";
		targets.push_back(t);
		if(const auto * yard = dynamic_cast<const IShipyard *>(perception.visibleObject(bestId)))
		{
			yard->getBoatCost(earmark);
			earmarkDay = today;
		}
	}
	else if(freePaths && (params.boatGuards || enemyOverSea))
	{
		// (boatGuards) No shipyard we can walk to - but one behind a guard: that guard stands between us and the
		// sea, and beating it is the way on. (On an island of 123 tiles the main hero stood in its
		// town from day 6 to day 14 with nothing to do: 50 to 99 troglodytes watched the shipyard,
		// "opened" nothing and were "not worth it" until the fight cost less than its experience
		// gave. The enemy held four towns by day 28.) Judged by the simulated battle.
		const auto known = perception.knownObjects();
		Target fight;
		fight.travel = 1e9;
		for(const auto & [id, object] : known)
		{
			if(object.type != Obj::SHIPYARD)
				continue;
			const CGPathNode * free = freePaths->getPathInfo(object.visitablePos);
			if(!free || !free->reachable() || free->turns > params.maxTravelTurns)
				continue;
			// the guard nearest to us on that way
			const CGObjectInstance * first = nullptr;
			for(const CGPathNode * n = free; n; n = n->theNodeBefore)
			{
				if(!cb->isVisible(n->coord))
					continue;
				for(const CGObjectInstance * guard : cb->getGuardingCreatures(n->coord))
					first = guard;
			}
			auto it = first ? known.find(first->id) : known.end();
			if(it == known.end() || it->second.type != Obj::MONSTER)
				continue;
			const CGPathNode * node = paths.getPathInfo(it->second.visitablePos);
			if(!node || !node->reachable() || node->turns > params.maxTravelTurns || node->cost >= fight.travel
				|| failedToday.count({hero->id.getNum(), it->second.visitablePos}))
				continue;
			const double loss = monsterLoss(hero, it->second, true);
			if(loss < 0 && params.seaScouts >= 2 && scoutsToday.count(hero->id))
				seaGuardWanted[it->first] = today; // (seaScouts 2) too strong for the scout: the main hero's to beat
			if(loss < 0)
				continue;
			fight.tile = it->second.visitablePos;
			fight.object = it->first;
			fight.value = std::max(enemyOverSea ? seaWorth : 3000.0, 2.0 * loss);
			fight.loss = loss;
			fight.travel = node->cost;
			fight.score = (fight.value - fight.loss) / (fight.travel + params.travelOffset);
			fight.description = "monster";
		}
		if(fight.object.hasValue())
		{
			if(boatGuardLog != today)
				logAi->info("FairAI %s day %d: %s has run out of land - the guard at %s stands between it and the shipyard (forecast loss %.0f)", me.toString(), today,
					hero->getNameTranslated(), fight.tile.toString(), fight.loss);
			boatGuardLog = today;
			targets.push_back(fight);
		}
	}
	return false;
}

bool AdventureAI::makeWay(const CGHeroInstance * blocker, const CGHeroInstance * mover, const CGPath & way)
{
	const ObjectInstanceID blockerId = blocker->id;
	const int3 here = blocker->visitablePos();
	const int3 moverPos = mover->visitablePos();
	std::set<int3> onWay;
	for(const auto & node : way.nodes)
		onWay.insert(node.coord);
	// the nearest tile off that way which the blocker reaches today without passing the hero it makes
	// way for - open ground rather than another narrow place
	auto paths = computePaths(blocker, false);
	const int3 size = cb->getMapSize();
	int3 best(-1, -1, -1);
	float bestCost = std::numeric_limits<float>::max();
	bool bestOpen = false;
	for(int x = std::max(0, here.x - 9); x < std::min(size.x, here.x + 10); ++x)
	{
		for(int y = std::max(0, here.y - 9); y < std::min(size.y, here.y + 10); ++y)
		{
			const int3 tile(x, y, here.z);
			if(tile == here || onWay.count(tile))
				continue;
			const CGPathNode * node = paths->getPathInfo(tile);
			if(!node || !node->reachable() || node->turns > 0 || node->action != EPathNodeAction::NORMAL || node->accessible != EPathAccessibility::ACCESSIBLE)
				continue;
			const bool open = !inPass(tile, *paths, &here);
			if(!(open && !bestOpen) && !(open == bestOpen && node->cost < bestCost))
				continue;
			bool pastMover = false;
			bool plain = true;
			for(const CGPathNode * n = node->theNodeBefore; n && n->theNodeBefore; n = n->theNodeBefore)
			{
				pastMover = pastMover || n->coord == moverPos;
				plain = plain && n->action == EPathNodeAction::NORMAL;
			}
			if(pastMover || !plain)
				continue;
			best = tile;
			bestCost = node->cost;
			bestOpen = open;
		}
	}
	if(best.x < 0)
	{
		logAi->debug("FairAI %s: %s at %s stands in the way of %s and has nowhere to step aside today (mp %d)", me.toString(), blocker->getNameTranslated(),
			here.toString(), mover->getNameTranslated(), blocker->movementPointsRemaining());
		wedgedToday.insert(here);
		return false;
	}
	logAi->debug("FairAI %s: %s at %s makes way for %s: to %s", me.toString(), blocker->getNameTranslated(), here.toString(), mover->getNameTranslated(), best.toString());
	if(statsFile)
		stats[phaseOf(today)]["madeWay"] += 1;
	makingWay = true;
	const int activeBefore = activeHero.load();
	for(int i = 0; i < 24; ++i)
	{
		const CGHeroInstance * now = ownHero(blockerId);
		if(!now || now->visitablePos() == best)
			break;
		const int3 before = now->visitablePos();
		auto stepPaths = computePaths(now, false);
		activeHero = blockerId.getNum();
		const bool sent = stepTowards(now, best, *stepPaths);
		if(sent)
			gateway.waitTillFree();
		activeHero = activeBefore;
		perception.refresh();
		now = ownHero(blockerId);
		if(!sent || !now || now->visitablePos() == before)
			break;
	}
	makingWay = false;
	const CGHeroInstance * after = ownHero(blockerId);
	if(after && after->visitablePos() == here)
		wedgedToday.insert(here);
	return after && after->visitablePos() != here;
}

bool AdventureAI::stepTowards(const CGHeroInstance * hero, const int3 & tile, const CPathsInfo & paths)
{
	CGPath path;
	if(!paths.getPath(path, tile) || path.nodes.size() < 2)
		return false;

	// nodes[0] is the destination, nodes.back() the hero's own tile
	const CGPathNode & next = path.nodes[path.nodes.size() - 2];
	if(next.turns > 0)
		return false;

	// (passOwn) a hero of ours stands on the next tile and the way leads on past it: it makes way first
	madeWay = false;
	if(params.passOwn && !makingWay && path.nodes.size() > 2)
	{
		for(const auto * other : perception.ownHeroes())
		{
			if(other->id == hero->id || other->isGarrisoned() || other->getVisitedTown() || other->visitablePos() != next.coord)
				continue;
			madeWay = makeWay(other, hero, path);
			return madeWay;
		}
	}

	if(next.action == EPathNodeAction::TELEPORT_NORMAL || next.action == EPathNodeAction::TELEPORT_BLOCKING_VISIT
		|| next.action == EPathNodeAction::TELEPORT_BATTLE)
	{
		// standing on a teleporter: visiting it again sends us through
		cb->moveHero(hero, hero->pos, false);
		return true;
	}
	// the path may rely on Fly or Water Walk the hero has not cast yet today
	auto castMoveSpell = [&](BonusType needed)
	{
		if(hero->hasBonusOfType(needed))
			return;
		for(const auto & spell : LIBRARY->spellh->objects)
		{
			if(!spell || !spell->isAdventure() || !spell->getAdventureMechanics().givesBonus(hero, needed))
				continue;
			if(!hero->canCastThisSpell(spell.get()) || hero->mana < hero->getSpellCost(spell.get()))
				continue;
			logAi->info("FairAI %s: %s casts %s to go on", me.toString(), hero->getNameTranslated(), spell->getNameTranslated());
			cb->castSpell(hero, spell->id);
			gateway.waitTillFree();
			return;
		}
	};
	if(next.layer == EPathfindingLayer::AIR)
		castMoveSpell(BonusType::FLYING_MOVEMENT);
	else if(next.layer == EPathfindingLayer::WATER)
		castMoveSpell(BonusType::WATER_WALKING);

	const bool transit = next.layer == EPathfindingLayer::AIR;
	cb->moveHero(hero, hero->convertFromVisitablePos(next.coord), transit);
	return true;
}

// ======================================================================= targets

double AdventureAI::resourceValue(GameResID resource) const
{
	if(resource == GameResID::GOLD)
		return 1.0;
	return resource.toResource()->getPrice() * params.resourceValueFactor;
}

double AdventureAI::expValue(const CGHeroInstance * hero) const
{
	return leads(hero) ? params.expValueMain : params.expValueOther;
}

double AdventureAI::observedDanger(const ObservedObject & object) const
{
	if(!object.army)
		return 0;
	// ranges are wide ("pack" = 10-19): lean towards the upper end
	const double w = params.dangerUpperWeight;
	return (1 - w) * object.army->expectedStrength() + w * object.army->maxStrength();
}

double AdventureAI::guardDanger(const int3 & tile) const
{
	if(!cb->isVisible(tile))
		return 0;
	double danger = 0;
	auto known = perception.knownObjects();
	for(const CGObjectInstance * guard : cb->getGuardingCreatures(tile))
	{
		auto it = known.find(guard->id);
		if(it != known.end())
			danger += observedDanger(it->second);
		else if(const auto * armed = dynamic_cast<const CArmedInstance *>(guard))
		{
			ObservedArmy army = perception.observeArmy(armed);
			danger += (1 - params.dangerUpperWeight) * army.expectedStrength() + params.dangerUpperWeight * army.maxStrength();
		}
	}
	return danger;
}

double AdventureAI::primaryPointValue(const CGHeroInstance * hero, int which, bool leader) const
{
	// (primaryByArmy) A point of attack or defence is worth what it adds to the army the hero leads:
	// field strength goes with sqrt((1 + 0.05 attack)(1 + 0.05 defence)), so one point adds about
	// 1.7 per cent at ten points - 3,400 army value to an army of 200,000, for every battle to come.
	// The flat 700 gold was a fair price for a hero with 30,000; the enemy's main hero counts 1.9
	// times its army, ours 1.5 times.
	const double flat = leader ? params.primarySkillValueMain : params.primarySkillValueOther;
	if(params.statPlaces && hero)
	{
		// (statPlaces) A point is for good: it counts for every battle to the end of the game, so it is
		// worth what it adds to the army the hero will lead - not to the handful it leads on the day it
		// passes the place. A leader's attack and defence by that army (at least statHorizonArmy: the
		// armies that met in the deciding battles were 600,000 to 1,200,000 strong), the lower of the
		// two counting more (field strength goes with the root of their product). Spell power and
		// knowledge count less the bigger the armies get, and next to nothing without a spell book.
		// A hero that leads nothing: a fixed sum, more for spell power - small armies win by spells.
		const double army = static_cast<double>(hero->getArmyStrength());
		const auto step = [](int now) { return std::sqrt((1.0 + 0.05 * (now + 1)) / (1.0 + 0.05 * std::max(0, now))) - 1.0; };
		const int attack = hero->getPrimSkillLevel(PrimarySkill::ATTACK);
		const int defence = hero->getPrimSkillLevel(PrimarySkill::DEFENSE);
		const bool book = hero->hasSpellbook();
		if(leader)
		{
			const double basis = std::max(params.statHorizonArmy, 2.0 * army) * params.goldPerArmyValue;
			if(which == 0)
				return step(attack) * basis;
			if(which == 1)
				return step(defence) * basis;
			const double both = 0.5 * (step(attack) + step(defence)) * basis;
			return (which == 2 ? (book ? 0.7 : 0.25) : (book ? 0.5 : 0.2)) * both;
		}
		if(which <= 1)
			return std::max(params.statPlaceOther, step(which == 0 ? attack : defence) * 2.0 * army * params.goldPerArmyValue);
		return (which == 2 ? (book ? 1.25 : 0.5) : (book ? 1.0 : 0.4)) * params.statPlaceOther;
	}
	if(!params.primaryByArmy || !leader || !hero || which > 1)
		return flat;
	const int now = hero->getPrimSkillLevel(which == 0 ? PrimarySkill::ATTACK : PrimarySkill::DEFENSE);
	const double step = std::sqrt((1.0 + 0.05 * (now + 1)) / (1.0 + 0.05 * std::max(0, now))) - 1.0;
	// the army it leads now and in the weeks to come (a leader's army doubles within a month)
	const double army = std::max(60000.0, 2.0 * static_cast<double>(hero->getArmyStrength()));
	return std::max(flat, step * army * params.goldPerArmyValue);
}

void AdventureAI::refreshUnseen() const
{
	const int3 size = cb->getMapSize();
	const size_t w = static_cast<size_t>(size.x) + 1;
	const size_t h = static_cast<size_t>(size.y) + 1;
	unseenSums.assign(w * h * size.z, 0.f);
	auto at = [&](int x, int y, int z) -> float & { return unseenSums[(static_cast<size_t>(z) * h + y) * w + x]; };
	for(int z = 0; z < size.z; ++z)
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
				at(x + 1, y + 1, z) = (cb->isVisible(int3(x, y, z)) ? 0.f : 1.f) + at(x, y + 1, z) + at(x + 1, y, z) - at(x, y, z);
}

double AdventureAI::unseenBox(const int3 & c, int r, double * share) const
{
	const int3 size = cb->getMapSize();
	if(unseenSums.empty())
		refreshUnseen();
	const size_t w = static_cast<size_t>(size.x) + 1;
	const size_t h = static_cast<size_t>(size.y) + 1;
	auto at = [&](int x, int y) { return static_cast<double>(unseenSums[(static_cast<size_t>(c.z) * h + y) * w + x]); };
	const int x0 = std::clamp(c.x - r, 0, size.x);
	const int y0 = std::clamp(c.y - r, 0, size.y);
	const int x1 = std::clamp(c.x + r + 1, 0, size.x);
	const int y1 = std::clamp(c.y + r + 1, 0, size.y);
	if(c.z < 0 || c.z >= size.z || x1 <= x0 || y1 <= y0)
	{
		if(share)
			*share = 0;
		return 0;
	}
	const double count = at(x1, y1) - at(x0, y1) - at(x1, y0) + at(x0, y0);
	if(share)
		*share = count / std::max(1, (x1 - x0) * (y1 - y0));
	return count;
}

double AdventureAI::teleporterWorth(const CGHeroInstance * hero, const ObservedObject & object, double * shareOut) const
{
	// (scoutAll) What lies behind a gate or monolith: the land around the exits we have seen, or -
	// where we have seen none - for a subterranean gate the other level around the same place (a
	// gate leads there; that much the rules tell everybody), for a monolith the map as a whole.
	// (On the four-town maps one pair of gates joins the two levels, 14 to 32 tiles from the
	// nearest town, and the enemy's towns are always on the other level. In 18 of 144 games no
	// hero of ours ever went through; none of them was won.)
	const int3 size = cb->getMapSize();
	constexpr int radius = 16;
	double tiles = 0;
	double share = 0;
	bool exitSeen = false;
	if(auto channel = teleportChannels.find(object.id); channel != teleportChannels.end())
	{
		for(ObjectInstanceID exitId : cb->getTeleportChannelExits(channel->second, me))
		{
			if(exitId == object.id)
				continue;
			const CGObjectInstance * exit = perception.visibleObject(exitId);
			if(!exit)
				continue;
			exitSeen = true;
			double s = 0;
			const double t = unseenBox(exit->visitablePos(), radius, &s);
			if(t > tiles)
			{
				tiles = t;
				share = s;
			}
		}
	}
	if(!exitSeen)
	{
		if(object.type == Obj::SUBTERRANEAN_GATE)
		{
			for(int z = 0; z < size.z; ++z)
			{
				if(z == object.visitablePos.z)
					continue;
				double s = 0;
				const double t = unseenBox(int3(object.visitablePos.x, object.visitablePos.y, z), radius, &s);
				if(t > tiles)
				{
					tiles = t;
					share = s;
				}
			}
		}
		else
		{
			double all = 0;
			for(int z = 0; z < size.z; ++z)
				all += unseenBox(int3(size.x / 2, size.y / 2, z), std::max(size.x, size.y));
			share = all / std::max(1, size.x * size.y * size.z);
			tiles = share * (2 * radius + 1) * (2 * radius + 1);
		}
	}
	if(shareOut)
		*shareOut = share;
	if(share < 0.1 || tiles < 30)
		return 0; // nothing new behind it
	const bool scout = scoutsToday.count(hero->id) > 0;
	// a quarter of the unseen land around the far side, at the value of a tile we have never seen
	double worth = 0.25 * tiles * params.explorationTileValue * std::max(0.6, 1.0 - today / 56.0);
	// ... and while an enemy still has towns we have not found, finding them
	if(huntWanted && (scout || campaign(hero)))
		worth += (scout ? params.scoutSearchShare : 1.0) * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0) * share;
	return worth;
}

bool AdventureAI::doorToUnseen(const ObservedObject & object) const
{
	if(object.type != Obj::SUBTERRANEAN_GATE && object.type != Obj::MONOLITH_TWO_WAY && object.type != Obj::MONOLITH_ONE_WAY_ENTRANCE)
		return false;
	if(usedTeleporters.count(object.id))
		return false;
	const CGHeroInstance * leader = ownHero(mainHero);
	return leader && teleporterWorth(leader, object) > 0;
}

bool AdventureAI::statPlace(const CGHeroInstance * hero, const ObservedObject & object) const
{
	// a place whose visit raises attack, defence, spell power or knowledge for good
	switch(object.type.toEnum())
	{
	case Obj::MARLETTO_TOWER:
	case Obj::MERCENARY_CAMP:
	case Obj::GARDEN_OF_REVELATION:
	case Obj::STAR_AXIS:
	case Obj::ARENA:
	case Obj::SCHOOL_OF_MAGIC:
	case Obj::SCHOOL_OF_WAR:
	case Obj::LIBRARY_OF_ENLIGHTENMENT:
		return true;
	case Obj::LEARNING_STONE:
	case Obj::TREE_OF_KNOWLEDGE:
		return params.expPlaces != 0; // (expPlaces) levels: taken on the way like points
	default:
		break;
	}
	// any other building by the public table of its kind (Colosseum of the Magi and the like):
	// most of what it can hold gives this hero a point
	if(!object.table || object.table->guarded || object.table->total <= 0)
		return false;
	int giving = 0;
	for(const RewardSample & sample : object.table->samples)
	{
		bool gives = false;
		for(const auto & visit : sample.visits)
		{
			if(hero && !visit.limiter.heroAllowed(hero))
				continue;
			for(const int points : visit.reward.primary)
				gives = gives || points > 0;
		}
		giving += gives ? sample.weight : 0;
	}
	return 2 * giving > object.table->total;
}

double AdventureAI::heroEdgeNow() const
{
	// (boldBehind) Time works for whoever holds more towns. Level with the enemy or ahead, the main
	// hero fights an enemy hero only when the battle is as good as won (heroEdge: every logged
	// battle from 1.3 on was won, at 1.0 it was a coin flip). Behind, waiting loses: in the games we
	// lost our main army was the bigger one until day 84 and never used it, and the enemy attacked
	// us with armies no bigger than ours and won nine times out of ten. So for every town the enemy
	// holds more than we do the edge we ask for drops by a tenth, down to boldEdge.
	if(!params.boldBehind || townDeficit <= 0)
		return params.heroEdge;
	return std::max(params.boldEdge, params.heroEdge - 0.1 * townDeficit);
}

double AdventureAI::expectedLoss(const CGHeroInstance * hero, double danger, bool desperate, bool versusHero) const
{
	if(danger <= 0)
		return 0;
	// Against heroes (heroModel): both sides count as army times what attack and defence add - the
	// measure that told winner from loser in the logged battles; `danger` is given in the same measure.
	const bool model = params.heroModel && versusHero;
	const double strength = model ? fieldStrength(hero) : static_cast<double>(hero->getTotalStrength());
	double ratio = leads(hero) ? (versusHero ? (model ? (isMain(hero) ? heroEdgeNow() : params.heroEdge) : params.safetyRatioHero) : params.safetyRatio) : params.safetyRatioSecondary;
	// (townGuards) a town's guard goes out against the raider as soon as it is the stronger
	if(params.townGuards && versusHero && townGuards.count(hero->id))
		ratio = model ? params.heroEdge : params.safetyRatioHero;
	// a main hero that has been stuck for days accepts riskier fights against guards
	if(isMain(hero) && !versusHero)
		ratio = std::max(params.minSafetyRatio, ratio - params.patienceStep * idleDays);
	if(desperate)
		ratio = 1.0; // no town left: a coin flip is better than certain defeat
	if(strength < danger * ratio)
		return -1;
	// Lanchester square law: survivors = sqrt(S^2 - D^2)
	const double loss = strength - std::sqrt(std::max(0.0, strength * strength - danger * danger));
	if(model)
	{
		// in this measure the square law needs no correction (losses in 144 won battles: 0.45 / ratio^2); back to army value
		const double army = static_cast<double>(hero->getArmyStrength());
		return loss / std::max(1.0, strength) * army * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
	}
	return loss * params.lossFactor * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
}

double AdventureAI::fieldStrength(const CGHeroInstance * hero) const
{
	if(!hero)
		return 0;
	if(!params.heroModel)
		return static_cast<double>(hero->getTotalStrength());
	// spell power and knowledge are left out on both sides (see heroFactor); offence and armourer
	// count as they do for the enemy's hero
	const double melee = hero->valOfBonuses(Selector::typeSubtype(BonusType::PERCENTAGE_DAMAGE_BOOST, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee))) / 100.0;
	const double armour = std::clamp(hero->valOfBonuses(BonusType::GENERAL_DAMAGE_REDUCTION) / 100.0, 0.0, 0.7);
	return static_cast<double>(hero->getArmyStrength()) * hero->getFightingStrength() * std::sqrt((1.0 + std::max(0.0, melee)) / (1.0 - armour))
		* (params.magicWorth >= 2 ? ownMagicWorth(hero) : 1.0);
}

double AdventureAI::ownMagicWorth(const CGHeroInstance * hero) const
{
	// (magicWorth 2) The enemy hero's magic counts in its strength; ours counted for nothing - with
	// equal armies and equal spells the enemy was "stronger". The same measured values, for the
	// spells our hero has and the spell points it holds: spells on a whole army 1.05 (Slow, Haste,
	// Prayer from advanced mastery on), raising the dead 1.15, Blind 1.2, damage by what five rounds
	// of the best spell take off an army as big as ours (measured: 1.11 at power 5, 1.61 at 12).
	if(!hero || !hero->hasSpellbook() || hero->mana < 6)
		return 1.0;
	double worth = 1.0;
	double damage = 0;
	const int power = std::max(1, hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER));
	for(const SpellID & id : hero->getSpellsInSpellbook())
	{
		const CSpell * spell = id.toSpell();
		if(!spell || !spell->isCombat() || !hero->canCastThisSpell(spell))
			continue;
		const int cost = std::max(1, static_cast<int>(hero->getSpellCost(spell)));
		if(cost > hero->mana)
			continue;
		const int mastery = std::clamp(static_cast<int>(hero->getSpellSchoolLevel(spell)), 0, 3);
		if((id == SpellID::SLOW || id == SpellID::HASTE || id == SpellID::PRAYER) && mastery >= 2)
			worth = std::max(worth, 1.05);
		else if(id == SpellID::RESURRECTION || id == SpellID::ANIMATE_DEAD)
			worth = std::max(worth, 1.15);
		else if(id == SpellID::BLIND)
			worth = std::max(worth, 1.2);
		else if(spell->isDamage())
		{
			const auto & info = spell->getLevelInfo(mastery);
			double perCast = static_cast<double>(spell->calculateRawEffectValue(mastery, power, 1));
			for(const auto & [name, node] : info.battleEffects.Struct())
			{
				if(node["chainLength"].Integer() > 1)
					perCast *= 1.9;
			}
			if(info.range.empty() || info.range.size() > 1)
				perCast *= 1.5;
			damage = std::max(damage, perCast * std::min(5.0, std::floor(static_cast<double>(hero->mana) / cost)));
		}
	}
	if(damage > 0)
	{
		double health = 0;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(stack && stack->getCreature())
				health += static_cast<double>(stack->getCount()) * stack->getCreature()->getMaxHealth();
		}
		if(health > 0)
			worth = std::max(worth, 1.0 + 0.7 * std::min(1.0, damage / health));
	}
	return worth;
}

const Combat::HeroSpec * AdventureAI::ownSpells(const CGHeroInstance * hero, Combat::HeroSpec & spec) const
{
	if(!params.spellForecast || !hero || !hero->hasSpellbook() || hero->mana <= 0)
		return nullptr;
	spec.hero = hero;
	return &spec;
}

double AdventureAI::manaPointShare(const CGHeroInstance * hero) const
{
	// the battle AI asks the same price when it weighs a spell (FairBattleAI::trySpellByOutcome)
	return params.manaShare * Combat::manaUrgency(hero->id.getNum()) / std::max(30, hero->manaLimit());
}

uint64_t AdventureAI::fightSignature(const CGHeroInstance * hero) const
{
	uint64_t signature = 1469598103934665603ULL;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		signature = (signature ^ static_cast<uint64_t>(stack->getCreatureID().getNum() * 100003 + slot.getNum())) * 1099511628211ULL;
		signature = (signature ^ static_cast<uint64_t>(stack->getCount())) * 1099511628211ULL;
	}
	if(params.spellForecast && hero->hasSpellbook())
	{
		// a battle that cost spell points and no troops leaves another hero behind
		signature = (signature ^ static_cast<uint64_t>(hero->mana + 1)) * 1099511628211ULL;
		signature = (signature ^ static_cast<uint64_t>(hero->getSpellsInSpellbook().size())) * 1099511628211ULL;
	}
	// The hero itself: forecasts are kept from day to day (a guard and an army that have not changed
	// give the same battle), so everything of the hero that goes into a battle belongs to the question -
	// primary skills, level, secondary skills, what it wears, morale and luck, and what a spell point
	// is worth to it where it stands.
	auto mix = [&signature](int64_t value)
	{
		signature = (signature ^ static_cast<uint64_t>(value + 7919)) * 1099511628211ULL;
	};
	for(const auto & skill : PrimarySkill::ALL_SKILLS())
		mix(hero->getPrimSkillLevel(skill));
	mix(hero->level);
	for(const auto & [skill, mastery] : hero->secSkills)
		mix(skill.getNum() * 8 + mastery);
	for(const auto & [slot, worn] : hero->artifactsWorn)
		mix(slot.getNum() * 4096 + worn.getID().getNum());
	mix(hero->moraleVal() + 16);
	mix(hero->luckVal() + 16);
	mix(hero->manaLimit());
	mix(std::lround(1e6 * manaPointShare(hero)));
	return signature;
}

AdventureAI::FightForecast AdventureAI::forecastMonsterFight(const CGHeroInstance * hero, CreatureID creature, int count) const
{
	FightForecast result;
	const CCreature * type = creature.toCreature();
	if(!hero || !type || count <= 0 || hero->stacksCount() == 0)
		return result;

	// same question, same answer: the hero's army and the guards do not change between planning steps
	const uint64_t signature = fightSignature(hero);
	const auto key = std::make_tuple(hero->id.getNum(), signature, creature.getNum(), count);
	if(auto cached = forecastCache.find(key); cached != forecastCache.end())
		return cached->second;
	result = simulateMonsterFight(hero, creature, count);
	forecastCache[key] = result;
	return result;
}

AdventureAI::FightForecast AdventureAI::simulateMonsterFight(const CGHeroInstance * hero, CreatureID creature, int count) const
{
	FightForecast result;
	const CCreature * type = creature.toCreature();
	if(!hero || !type || count <= 0 || hero->stacksCount() == 0)
		return result;

	std::vector<Combat::StackSpec> stacks;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(stack && stack->getCreature() && stack->getCount() > 0)
			stacks.push_back({stack.get(), stack->getCreature(), stack->getCount(), BattleSide::ATTACKER});
	}
	// The game splits guards by how strong the visitor is (public rule; the last step depends on the
	// guards' position, which we do not use). One of the stacks may be upgraded: assume it is.
	const double ratio = static_cast<double>(hero->getArmyStrength()) / std::max<double>(1.0, static_cast<double>(count) * type->getAIValue());
	int split = ratio < 0.5 ? 7 : (ratio < 0.67 ? 6 : (ratio < 1.0 ? 5 : (ratio < 1.5 ? 4 : (ratio < 2.0 ? 3 : 2))));
	split = std::clamp(split, 1, std::min(7, count));
	const int each = count / split;
	const int larger = count - each * split; // this many stacks get one creature more
	const CCreature * upgraded = type;
	if(split > 1 && !type->upgrades.empty())
		upgraded = type->upgrades.begin()->toCreature();
	for(int i = 0; i < split; ++i)
	{
		const CCreature * stackType = i == split / 2 && upgraded ? upgraded : type;
		stacks.push_back({stackType, stackType, each + (i < larger ? 1 : 0), BattleSide::DEFENDER});
	}

	try
	{
		const JsonNode & layout = cb->getSettings().getValue(EGameSettings::COMBAT_LAYOUTS)["default"];
		Combat::HeroSpec spec;
		const Combat::Forecast forecast = Combat::forecastBattle(stacks, BattleSide::ATTACKER, layout, 30, Combat::Stance::CHARGE, ownSpells(hero, spec), nullptr, guardForecastOptions());
		const double pointShare = manaPointShare(hero);
		const int plan = forecast.bestPlan(pointShare * forecast.ownBefore);
		result.win = forecast.win(plan);
		result.lossShare = forecast.lossShare(plan);
		result.lossValue = result.lossShare * forecast.ownBefore;
		result.mana = forecast.manaSpent[plan];
		result.manaShare = pointShare * result.mana;
		// (slowForecast) Our hero casts Slow first, as the battle AI does when it pays: on every enemy
		// stack with expert Earth Magic, else on the biggest (owner's game of 3.12.2026: Bellwether
		// Armadillos left alone for two weeks that the hero beat with Slow without a loss).
		// (castForecast) Or Haste, Prayer, Blind - whichever opening costs least (owner's word of 3.12.2026).
		if((params.slowForecast || params.castForecast) && hero->hasSpellbook())
		{
			std::vector<SpellID> openings{SpellID(SpellID::SLOW)};
			if(params.castForecast)
				openings.insert(openings.end(), {SpellID(SpellID::HASTE), SpellID(SpellID::PRAYER), SpellID(SpellID::BLIND)});
			const int baseMana = static_cast<int>(result.mana);
			for(const SpellID id : openings)
			{
				const CSpell * spell = id.toSpell();
				if(!spell || !hero->spellbookContainsSpell(id))
					continue;
				const int cost = hero->getSpellCost(spell);
				if(cost <= 0 || hero->mana < cost + baseMana)
					continue;
				const int mastery = hero->getSpellSchoolLevel(spell);
				const bool hostile = id == SpellID::SLOW || id == SpellID::BLIND;
				const bool mass = mastery >= 3 && id != SpellID::BLIND;
				const BattleSide side = hostile ? BattleSide::DEFENDER : BattleSide::ATTACKER;
				auto apply = [&](Combat::StackSpec & stack)
				{
					if(id == SpellID::SLOW)
						stack.speedFactor = mastery >= 2 ? 0.5 : 0.75;
					else if(id == SpellID::HASTE)
						stack.speedBonus += mastery >= 2 ? 5 : 3;
					else if(id == SpellID::PRAYER)
					{
						const int bonus = mastery >= 2 ? 4 : 2;
						stack.attackBonus += bonus;
						stack.defenceBonus += bonus;
						stack.speedBonus += bonus;
					}
					else
						stack.blinded = true;
				};
				std::vector<Combat::StackSpec> cast = stacks;
				size_t pick = cast.size();
				for(size_t i = 0; i < cast.size(); ++i)
				{
					if(cast[i].side != side || !Combat::spellWorksOn(*spell, *cast[i].bearer->getBonusBearer(), cast[i].type->getId()))
						continue;
					if(mass)
						apply(cast[i]);
					else if(pick == cast.size() || cast[i].count * cast[i].type->getAIValue() > cast[pick].count * cast[pick].type->getAIValue())
						pick = i;
				}
				if(!mass && pick < cast.size())
					apply(cast[pick]);
				else if(!mass)
					continue;
				Combat::HeroSpec spec2;
				const Combat::Forecast opened = Combat::forecastBattle(cast, BattleSide::ATTACKER, layout, 30, Combat::Stance::CHARGE, ownSpells(hero, spec2), nullptr, guardForecastOptions());
				const int plan2 = opened.bestPlan(pointShare * opened.ownBefore);
				const double mana2 = opened.manaSpent[plan2] + cost;
				if(opened.win(plan2) && opened.lossShare(plan2) + pointShare * mana2 < result.lossShare + result.manaShare)
				{
					result.win = true;
					result.lossShare = opened.lossShare(plan2);
					result.lossValue = result.lossShare * opened.ownBefore;
					result.mana = mana2;
					result.manaShare = pointShare * mana2;
				}
			}
		}
		// (raiseNeutral) owner's word of 7.12.2026 19:10: what the hero brings back after the battle plan - the
		// spell points left for Animate Dead (undead troops) or Resurrection (living ones, Earth Magic advanced or
		// expert); the battle AI holds the last blow until they are spent (raiseHold)
		if(params.raiseNeutral && result.win && result.lossValue > 0 && hero->hasSpellbook())
		{
			const double ownBefore = forecast.ownBefore;
			double bestBack = 0;
			int bestMana = 0;
			for(SpellID id : {SpellID(SpellID::ANIMATE_DEAD), SpellID(SpellID::RESURRECTION)})
			{
				const CSpell * spell = id.toSpell();
				if(!spell || !hero->canCastThisSpell(spell) || (id == SpellID::RESURRECTION && hero->getSpellSchoolLevel(spell) < 2))
					continue;
				const int cost = hero->getSpellCost(spell);
				const int left = hero->mana - result.mana;
				if(cost <= 0 || left < cost)
					continue;
				const double power = static_cast<double>(spell->calculateRawEffectValue(hero->getEffectLevel(spell), hero->getEffectPower(spell), 1));
				// our troops it works on: their share of the army, and what a point of their health is worth
				double raisable = 0;
				double raisableHealth = 0;
				double all = 0;
				for(const auto & [slot, stack] : hero->Slots())
				{
					if(!stack || !stack->getCreature())
						continue;
					const CCreature * c = stack->getCreature();
					const double v = static_cast<double>(stack->getCount()) * c->getAIValue();
					all += v;
					const bool undead = c->hasBonusOfType(BonusType::UNDEAD);
					const bool works = id == SpellID::ANIMATE_DEAD ? undead
						: !undead && !c->hasBonusOfType(BonusType::NON_LIVING) && !c->hasBonusOfType(BonusType::MECHANICAL);
					if(works && power >= c->getMaxHealth())
					{
						raisable += v;
						raisableHealth += static_cast<double>(stack->getCount()) * c->getMaxHealth();
					}
				}
				if(raisable <= 0 || all <= 0 || raisableHealth <= 0)
					continue;
				const double lostThere = result.lossValue * raisable / all;
				const double perCast = power * raisable / raisableHealth;
				const int casts = std::min(left / cost, static_cast<int>(std::ceil(lostThere / std::max(1.0, perCast))));
				const double back = std::min(lostThere, casts * perCast);
				if(back > bestBack)
				{
					bestBack = back;
					bestMana = casts * cost;
				}
			}
			if(bestBack > 0)
			{
				result.lossValue -= bestBack;
				result.lossShare = ownBefore > 0 ? result.lossValue / ownBefore : result.lossShare;
				result.mana += bestMana;
				result.manaShare += 0.25 * pointShare * bestMana; // (spell points for raising count at a quarter, as in battle)
			}
		}
	}
	catch(const std::exception & e)
	{
		logAi->warn("FairAI %s: battle forecast failed (%s)", me.toString(), e.what());
	}
	return result;
}

double AdventureAI::forecastCalibration(const CGHeroInstance * hero) const
{
	// The simulator plays our side by one plan from the first move to the last; in the game the combat
	// AI searches every move, and our hero casts. In the first week of a game the forecast is about
	// right all the same (real loss 0.95 to 1.16 of it), from the third week on real fights cost 0.5
	// to 0.7 of it (three sets of 13 logged games, 689 fights). What it is for this player and this
	// hero right now shows as the game goes: real loss over forecast loss of the last fights (the
	// forecast for the number that really stood there), starting from forecastCalib. A hero's own
	// record counts on top of the record of all our heroes.
	std::lock_guard<std::mutex> lock(calibMutex);
	const double weight = std::max(0.01, params.forecastCalibWeight);
	double scale = (params.forecastCalib * weight + calibAll.real) / (weight + calibAll.forecast);
	if(hero)
	{
		if(auto own = calibHero.find(hero->id.getNum()); own != calibHero.end())
			scale = (scale * weight + own->second.real) / (weight + own->second.forecast);
	}
	return std::clamp(scale, 0.4, 1.3);
}

void AdventureAI::noteGuardFightStart(const CGHeroInstance * hero, CreatureID creature, int count, const CArmedInstance * guards)
{
	if(static const bool test = std::getenv("FAI_FCTEST") != nullptr; test && hero && creature.hasValue() && count > 0)
	{
		// (test) FAI_FCTEST: the forecast for these guards with and without the creatures' own spells
		const int before = params.casterForecast;
		params.casterForecast = 0;
		const FightForecast plain = simulateMonsterFight(hero, creature, count);
		params.casterForecast = 1;
		const FightForecast casting = simulateMonsterFight(hero, creature, count);
		params.casterForecast = before;
		logAi->info("FairAI %s fctest: %s (%d) against %d %s: without their spells %s %.3f, with %s %.3f", me.toString(), hero->getNameTranslated(),
			static_cast<int>(hero->getArmyStrength()), count, creature.toCreature()->getJsonKey(), plain.win ? "win" : "LOST", plain.lossShare,
			casting.win ? "win" : "LOST", casting.lossShare);
	}
	PendingFight pending;
	const bool diagnostics = logAi->isDebugEnabled();
	if((params.fightForecast >= 2 || diagnostics) && hero && creature.hasValue() && count > 0)
	{
		const FightForecast forecast = simulateMonsterFight(hero, creature, count);
		pending.hero = hero->id.getNum();
		pending.leads = leads(hero);
		pending.forecast = forecast.lossShare;
		pending.win = forecast.win;
		pending.set = true;
		pending.count = params.fightForecast >= 2;
		if(diagnostics && guards)
		{
			// what either rule made of this stack when only the range on the map was known (for the
			// battle the game has split the stack: what we saw of it before is in what we remember)
			ObservedObject seen;
			const auto known = perception.knownObjects();
			if(auto remembered = known.find(guards->id); remembered != known.end())
				seen = remembered->second;
			const double army = static_cast<double>(hero->getArmyStrength());
			const double price = army * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
			if(seen.army && seen.army->units.size() == 1 && seen.army->units.front().creature.hasValue() && price > 0)
			{
				const bool below = params.worstCaseRatio > 0 && army < params.worstCaseRatio * static_cast<double>(seen.army->maxStrength());
				const double old = below ? -1 : expectedLoss(hero, observedDanger(seen));
				pending.old = old < 0 ? -1 : old / price;
				const MonsterJudgement judged = judgeMonster(hero, seen.army->units.front(), below, false);
				pending.judged = judged.cost < 0 ? -1 : judged.share;
			}
		}
	}
	std::lock_guard<std::mutex> lock(calibMutex);
	pendingFight = pending;
}

void AdventureAI::noteGuardFightEnd(bool won, double lostShare)
{
	std::lock_guard<std::mutex> lock(calibMutex);
	if(!pendingFight.set)
		return;
	const PendingFight fight = pendingFight;
	pendingFight = PendingFight();
	const double real = won ? std::clamp(lostShare, 0.0, 1.0) : 1.0;
	// a fight the simulator gave up for lost has no forecast loss to scale: logged, not counted
	if(fight.win && fight.count)
	{
		const double keep = std::clamp(params.forecastCalibMemory, 0.0, 1.0);
		// (calibLeaders) a scout's fight counts for its own record only
		if(!params.calibLeaders || fight.leads)
		{
			calibAll.forecast = calibAll.forecast * keep + fight.forecast;
			calibAll.real = calibAll.real * keep + real;
			++calibAll.fights;
		}
		ForecastRecord & own = calibHero[fight.hero];
		own.forecast = own.forecast * keep + fight.forecast;
		own.real = own.real * keep + real;
		++own.fights;
	}
	const double weight = std::max(0.01, params.forecastCalibWeight);
	const double scale = std::clamp((params.forecastCalib * weight + calibAll.real) / (weight + calibAll.forecast), 0.4, 1.3);
	std::string before;
	if(fight.judged > -2)
		before = boost::str(boost::format(" (from the range on the map: forecast rule %.3f, old rule %.3f)") % fight.judged % fight.old);
	if(fight.count)
		logAi->info("FairAI %s forecast check: %s %.3f of the army, real %s%.3f%s; after %d fights the forecast is scaled by %.2f", me.toString(),
			fight.win ? "forecast" : "forecast LOST,", fight.forecast, won ? "" : "LOST, ", real, before, calibAll.fights, scale);
	else
		logAi->debug("FairAI %s forecast check: %s %.3f of the army, real %s%.3f%s", me.toString(),
			fight.win ? "forecast" : "forecast LOST,", fight.forecast, won ? "" : "LOST, ", real, before);
}

AdventureAI::MonsterJudgement AdventureAI::judgeMonster(const CGHeroInstance * hero, const ObservedStack & seen, bool belowWorstCase, bool useCache) const
{
	// (fightForecast 2) The map shows a range ("a pack": 20 to 49). In 554 logged fights the real number
	// lay evenly over it (mean position 0.45). The expected loss over an even spread is taken from two
	// simulated fights, at 21 % and at 79 % of the range (Gauss' rule with two points: exact for every
	// cost that bends no more than a cubic) - and the fight at 79 % has to be won.
	MonsterJudgement result;
	// (the battle callbacks ask from another thread: no cache there)
	const auto fight = [&](int count) { return useCache ? forecastMonsterFight(hero, seen.creature, count) : simulateMonsterFight(hero, seen.creature, count); };
	const int least = std::max(1, seen.minCount);
	const int most = std::max(least, seen.maxCount);
	const double middle = 0.5 * (least + most);
	const double reach = 0.5 * (most - least) / std::sqrt(3.0);
	result.lowCount = std::clamp(static_cast<int>(std::lround(middle - reach)), least, most);
	result.highCount = std::clamp(static_cast<int>(std::lround(middle + reach)), least, most);
	result.calibration = forecastCalibration(hero);
	result.high = fight(result.highCount);
	if(!result.high.win)
	{
		result.verdict = "lost in the upper part of the range";
		return result;
	}
	result.low = result.lowCount < result.highCount ? fight(result.lowCount) : result.high;
	if(!result.low.win)
	{
		result.verdict = "lost in the lower part of the range";
		return result;
	}
	if(belowWorstCase)
	{
		// The army is worth less than worstCaseRatio times the largest stack the range allows. Judged
		// by army values such fights were lost outright too often; the simulator may overrule that -
		// when the fight against the largest number is a clear win as simulated (not scaled down).
		const FightForecast top = most > result.highCount ? fight(most) : result.high;
		// (riskCheck) such a fight must keep 70 % of the army, not half: the battle is close, and close
		// battles go either way (the same one 42 times: 31 % lost on average, twice the whole army)
		if(!top.win || top.lossShare > (params.riskCheck ? params.riskSafeShare : params.forecastSafeShare))
		{
			result.verdict = "may be as strong as we are";
			return result;
		}
	}
	// (riskCheck) what our cheaper fights cost below their forecast says nothing about a close one
	const double scale = params.riskCheck && belowWorstCase ? std::max(1.0, result.calibration) : result.calibration;
	result.share = 0.5 * (std::min(1.0, scale * result.low.lossShare) + std::min(1.0, scale * result.high.lossShare));
	const double mana = 0.5 * (result.low.manaShare + result.high.manaShare); // the spell points the fight takes, priced like troops
	const double limit = isMain(hero) ? std::min(0.6, params.maxLossShare + params.maxLossShareIdle * idleDays) : (leads(hero) ? params.maxLossShare : params.maxLossShareSecondary);
	if(result.share > limit)
	{
		result.verdict = "costs too much";
		return result;
	}
	result.cost = (result.share + mana) * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
	result.verdict = "taken";
	return result;
}

Combat::ForecastOptions AdventureAI::guardForecastOptions() const
{
	Combat::ForecastOptions options;
	options.drain = params.drainPlan != 0;
	options.casters = params.casterForecast != 0;
	if(!params.forecastPlans)
		return options;
	options.ownStances = 4;
	// guards are played by the game's neutral battle AI - VCMI's BattleAI unless the game is set up otherwise
	if(settings["ai"]["combatNeutralAI"].String() == "BattleAI")
	{
		options.guardTurns = cb->getStartInfo()->difficulty < 4 ? 2 : 10;
		options.kiteTurns = params.kitePlan ? 6 : 0; // (as the combat AI: FairBattleAI::KITE_TURNS)
	}
	return options;
}

double AdventureAI::monsterLoss(const CGHeroInstance * hero, const ObservedObject & monster, bool simulate) const
{
	if(!monster.army)
		return 0;
	// Never against a stack that may be as strong as we are. The map shows a range ("20 to 49"), the
	// rules below judge by its middle - and the top of the range is what may stand there (in 5,204
	// logged fights a tenth of the stacks were a third stronger than assumed, the strongest 1.8
	// times). With an army worth less than 1.1 times the largest stack the range allows we lost 8 of
	// 367 fights outright and a quarter of the army on average; above that, 2 of 4,837.
	const bool belowWorstCase = params.worstCaseRatio > 0 && static_cast<double>(hero->getArmyStrength()) < params.worstCaseRatio * static_cast<double>(monster.army->maxStrength());
	// (fightForecast 2) the simulator decides, scaled by what our fights have really cost
	if(params.fightForecast >= 2 && monster.army->units.size() == 1 && monster.army->units.front().creature.hasValue())
		return judgeMonster(hero, monster.army->units.front(), belowWorstCase).cost;
	if(belowWorstCase)
		return -1;
	if((!params.fightForecast && !simulate) || monster.army->units.size() != 1 || !monster.army->units.front().creature.hasValue())
		return expectedLoss(hero, observedDanger(monster));

	// the map shows a range ("a pack": 10-19): judge the likely size, and survive the largest
	const ObservedStack & seen = monster.army->units.front();
	const double middle = 0.5 * (seen.minCount + seen.maxCount);
	const int likelyCount = std::max(1, static_cast<int>(std::lround((1 - params.dangerUpperWeight) * middle + params.dangerUpperWeight * seen.maxCount)));
	const FightForecast likely = forecastMonsterFight(hero, seen.creature, likelyCount);
	if(!likely.win)
		return -1;
	double share = likely.lossShare;
	double mana = likely.manaShare; // the spell points the fight takes, priced like troops
	if(seen.maxCount > likelyCount)
	{
		const FightForecast worst = forecastMonsterFight(hero, seen.creature, seen.maxCount);
		if(!worst.win)
			return -1;
		share = 0.7 * likely.lossShare + 0.3 * worst.lossShare;
		mana = 0.7 * likely.manaShare + 0.3 * worst.manaShare;
	}
	const double limit = isMain(hero) ? std::min(0.6, params.maxLossShare + params.maxLossShareIdle * idleDays) : (leads(hero) ? params.maxLossShare : params.maxLossShareSecondary);
	if(share > limit)
		return -1;
	return (share + mana) * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
}

double AdventureAI::guardLoss(const CGHeroInstance * hero, const int3 & tile) const
{
	if(!cb->isVisible(tile))
		return 0;
	double total = 0;
	auto known = perception.knownObjects();
	for(const CGObjectInstance * guard : cb->getGuardingCreatures(tile))
	{
		double loss = 0;
		auto it = known.find(guard->id);
		if(it != known.end())
			loss = monsterLoss(hero, it->second);
		else if(const auto * armed = dynamic_cast<const CArmedInstance *>(guard))
		{
			ObservedObject seen;
			seen.id = guard->id;
			seen.type = guard->ID;
			seen.army = perception.observeArmy(armed);
			loss = monsterLoss(hero, seen);
		}
		if(loss < 0)
			return -1;
		total += loss;
	}
	return total;
}

// ======================================================================= buildings with rules of their own

double AdventureAI::idleGold() const
{
	if(economy.rho < params.idleRho)
		return 0;
	return std::max(0.0, static_cast<double>(spendable()[GameResID::GOLD]) - std::max(params.idleReserve, 2.0 * economy.weeklyRecruitCost));
}

double AdventureAI::artifactGain(const CGHeroInstance * hero, ArtifactID art) const
{
	if(!hero || !art.hasValue())
		return 0;
	const CArtifact * type = art.toArtifact();
	const double worth = artifactValue(hero, type, true);
	if(worth <= 0)
		return 0;
	const auto & possible = type->getPossibleSlots();
	const auto slots = possible.find(ArtBearer::HERO);
	if(slots == possible.end())
		return 0;
	double replaced = std::numeric_limits<double>::max();
	for(const ArtifactPosition & slot : slots->second)
	{
		if(!type->canBePutAt(hero, slot, true))
			continue;
		const CArtifactInstance * worn = hero->getArt(slot);
		if(!worn)
			return worth; // a free place
		replaced = std::min(replaced, artifactValue(hero, worn->getType(), true));
	}
	// only a hero that sorts its artifacts (artifactCare) puts the better one on
	return params.artifactCare && replaced < worth ? worth - replaced : 0.0;
}

int AdventureAI::buyArtifacts(const IMarket * market, const CGHeroInstance * visitor)
{
	if(!params.sites || !market || !visitor || visitor->tempOwner != me || !isMain(visitor) || !market->allowsTrade(EMarketMode::RESOURCE_ARTIFACT))
		return 0;
	int bought = 0;
	for(int round = 0; round < 4; ++round)
	{
		gateway.checkInterruption();
		const CGHeroInstance * hero = ownHero(visitor->id);
		const double idle = idleGold();
		if(!hero || idle <= 0)
			break;
		// The more gold lies about, the less an artifact has to give for its price: gold nothing
		// waits for wins no battle, attack and defence on the main hero do.
		const double wanted = idle > 50000 ? 0.04 : (idle > 20000 ? 0.12 : 0.3);
		ArtifactID best;
		double bestRatio = wanted;
		int bestPrice = 0;
		double bestGain = 0;
		for(const auto & item : market->availableItemsIds(EMarketMode::RESOURCE_ARTIFACT))
		{
			const ArtifactID art = item.as<ArtifactID>();
			if(!art.hasValue())
				continue;
			int give = 0;
			int get = 0;
			if(!market->getOffer(GameResID(GameResID::GOLD).getNum(), art.getNum(), give, get, EMarketMode::RESOURCE_ARTIFACT) || give <= 0 || give > idle)
				continue;
			const double gain = artifactGain(hero, art);
			if(gain / give > bestRatio)
			{
				bestRatio = gain / give;
				best = art;
				bestPrice = give;
				bestGain = gain;
			}
		}
		if(!best.hasValue())
			break;
		logAi->info("FairAI %s: %s buys %s for %d gold (worth %.0f on this hero; %.0f gold lay idle)", me.toString(), hero->getNameTranslated(),
			best.toArtifact()->getJsonKey(), bestPrice, bestGain, idle);
		const int64_t goldBefore = spendable()[GameResID::GOLD];
		cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_ARTIFACT, GameResID(GameResID::GOLD), best, 1, hero);
		if(spendable()[GameResID::GOLD] >= goldBefore)
			break; // refused: do not ask again
		++bought;
		arrangeArtifacts(ownHero(visitor->id));
	}
	return bought;
}

void AdventureAI::onMarket(const IMarket * market, const CGHeroInstance * visitor)
{
	sellUselessArtifacts(market, visitor); // (skillArtifacts)
	if(!params.sites || !market || !visitor || visitor->tempOwner != me || !market->allowsTrade(EMarketMode::RESOURCE_ARTIFACT))
		return;
	buyArtifacts(market, visitor);
	// what is on the counter now: what we know of this market from here on
	std::vector<ArtifactID> offer;
	for(const auto & item : market->availableItemsIds(EMarketMode::RESOURCE_ARTIFACT))
	{
		if(item.as<ArtifactID>().hasValue())
			offer.push_back(item.as<ArtifactID>());
	}
	std::unique_lock lock(intelMutex);
	marketOffers[market->getObjInstanceID()] = offer;
}

double AdventureAI::universitySkillValue(const CGHeroInstance * hero, SecondarySkill skill) const
{
	if(!hero->canLearnSkill(skill))
		return 0; // it knows the skill, cannot have it, or has no room
	if(params.skillChoice)
		return skillValue(hero, skill, 1);
	// only what we would pick first on a level-up is worth a slot
	const int index = skill.getNum();
	const double priority = index >= 0 && index < static_cast<int>(SKILL_PRIORITY.size()) ? SKILL_PRIORITY[index] : 3.0;
	return priority >= 6 ? 300.0 * priority : 0.0;
}

void AdventureAI::updateQuests()
{
	quests.clear();
	questArtifacts.clear();
	if(!params.sites)
		return;
	// The quest log: every seer and quest guard one of our heroes has spoken to, with its wish.
	for(const QuestInfo & entry : cb->getMyQuests())
	{
		const CGObjectInstance * object = entry.getObject(cb.get());
		const auto * asker = dynamic_cast<const IQuestObject *>(object);
		if(!object || !asker || !dynamic_cast<const CGSeerHut *>(object))
			continue;
		const CQuest & quest = asker->getQuest();
		if(quest.isCompleted || (quest.lastDay >= 0 && today - 1 > quest.lastDay))
		{
			sitesDone.insert(object->id);
			continue;
		}
		KnownQuest known;
		known.artifacts = quest.mission.artifacts;
		for(const ArtifactID & art : quest.mission.artifacts)
		{
			double worth = 1000;
			if(art.hasValue())
			{
				switch(art.toArtifact()->aClass)
				{
				case EArtifactClass::ART_TREASURE: worth = 1200; break;
				case EArtifactClass::ART_MINOR: worth = 2500; break;
				case EArtifactClass::ART_MAJOR: worth = 5000; break;
				case EArtifactClass::ART_RELIC: worth = 9000; break;
				default: break;
				}
			}
			known.cost += worth;
		}
		for(const auto & res : LIBRARY->resourceTypeHandler->getAllObjects())
			known.cost += quest.mission.resources[res] * resourceValue(res);
		for(const auto & wanted : quest.mission.creatures)
		{
			if(wanted.getCreature())
				known.cost += static_cast<double>(wanted.getCount()) * wanted.getCreature()->getAIValue() * params.goldPerArmyValue;
		}
		quests[object->id] = known;
		for(const ArtifactID & art : quest.mission.artifacts)
			questArtifacts[art] = object->id;
	}
}

double AdventureAI::siteValue(const CGHeroInstance * hero, const ObservedObject & object, const CGObjectInstance * instance) const
{
	if(!instance)
		return 0; // judged by what we see of the building now
	const bool main = isMain(hero);
	const double goldFactor = 0.4 + 0.6 * economy.goldWeight;
	const double armyFactor = std::sqrt(economy.armyPremium);
	const int64_t reserve = economy.rho > 1.5 ? 0 : 2000; // while gold is the bottleneck the towns come first
	const int64_t gold = spendable()[GameResID::GOLD] - reserve;

	// Hill Fort and its relatives: upgrades for the army the main hero carries - as far as we can
	// pay them and the troops gained are worth the price
	if(const auto * fort = dynamic_cast<const HillFort *>(instance))
	{
		if(!main)
			return 0;
		const ICreatureUpgrader * upgrader = fort;
		ResourceSet have = spendable();
		have[GameResID::GOLD] -= reserve;
		double value = 0;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || !stack->getCreature())
				continue;
			UpgradeInfo info(stack->getCreatureID());
			upgrader->fillUpgradeInfo(info, *stack);
			if(!info.canUpgrade())
				continue;
			const ResourceSet cost = info.getUpgradeCosts() * stack->getCount();
			if(!have.canAfford(cost))
				continue;
			double price = 0;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				price += cost[res] * resourceValue(res) * (res == GameResID::GOLD ? goldFactor : 1.0);
			const double gain = static_cast<double>(info.getUpgrade().toCreature()->getAIValue() - stack->getCreature()->getAIValue()) * stack->getCount()
				* params.goldPerArmyValue * armyFactor;
			if(gain > price)
			{
				value += gain - price;
				have -= cost;
			}
		}
		return value;
	}

	// Seer huts and quest guards. The wish is in our quest log once a hero has asked; what the seer
	// gives shows only when the wish is granted - on random maps experience, gold or creatures
	// worth several thousand gold; the guard opens its passage.
	if(const auto * seer = dynamic_cast<const CGSeerHut *>(instance))
	{
		if(sitesDone.count(object.id))
			return 0;
		const auto known = quests.find(object.id);
		if(known == quests.end())
			return params.seerAsk; // not asked yet: worth the question
		if(known->second.cost > 4000 || !seer->checkQuest(hero))
			return 0;
		return (dynamic_cast<const CGQuestGuard *>(instance) ? 3000.0 : 6000.0) - known->second.cost;
	}

	// Black market (any market on the map that sells artifacts): for gold that lies idle. What it
	// sells shows at the counter; once we have stood there we know.
	if(const auto * market = dynamic_cast<const CGMarket *>(instance); market && market->allowsTrade(EMarketMode::RESOURCE_ARTIFACT))
	{
		const double idle = idleGold();
		if(!main || idle < 15000)
			return 0;
		std::vector<ArtifactID> offer;
		{
			std::unique_lock lock(intelMutex);
			const auto seen = marketOffers.find(object.id);
			if(seen == marketOffers.end())
				return 1500;
			offer = seen->second;
		}
		double best = 0;
		for(const ArtifactID & art : offer)
		{
			int give = 0;
			int get = 0;
			if(market->getOffer(GameResID(GameResID::GOLD).getNum(), art.getNum(), give, get, EMarketMode::RESOURCE_ARTIFACT) && give > 0 && give <= idle)
				best = std::max(best, artifactGain(hero, art) - 0.05 * give);
		}
		return best > 300 ? best : 0.0;
	}

	// University: a skill for the main hero, for gold
	if(dynamic_cast<const CGUniversity *>(instance))
	{
		if(!main)
			return 0;
		const double price = cb->getSettings().getInteger(EGameSettings::MARKETS_UNIVERSITY_GOLD_COST);
		if(gold < price)
			return 0;
		if(object.shownSkills.empty())
			return hero->canLearnSkill() ? 600 : 0; // we do not know yet what it teaches: worth a look
		double best = 0;
		for(const SecondarySkill & skill : object.shownSkills)
			best = std::max(best, universitySkillValue(hero, skill));
		return std::max(0.0, best - price * goldFactor);
	}

	switch(object.type.toEnum())
	{
	case Obj::REFUGEE_CAMP:
	{
		// new guests every week, which ones shows only at the door
		auto used = siteWeek.find(object.id);
		if(gold < 3000 || (used != siteWeek.end() && used->second == (today - 1) / 7))
			return 0;
		return (main ? 900.0 : 400.0) * armyFactor;
	}
	case Obj::WAR_MACHINE_FACTORY:
	{
		// war machines for the main hero, once gold lies idle
		if(!main || economy.rho < 1.5 || gold < 6000)
			return 0;
		auto used = siteWeek.find(object.id);
		if(used != siteWeek.end() && used->second == (today - 1) / 7)
			return 0;
		// the tent only for a hero with First Aid (owner's word of 27.11.2026: without the skill it is
		// gold thrown away - with it, it heals every round: his main hero had First Aid and a War
		// Machine Factory beside its castle, and never bought the tent); Artillery aims the ballista
		double value = 0;
		if(!hero->hasArt(ArtifactID::BALLISTA))
			value += 250.0 + 1500.0 * hero->getSecSkillLevel(SecondarySkill::ARTILLERY);
		if(!hero->hasArt(ArtifactID::AMMO_CART))
			value += 250.0;
		if(!hero->hasArt(ArtifactID::FIRST_AID_TENT))
			value += 1500.0 * hero->getSecSkillLevel(SecondarySkill::FIRST_AID);
		return value;
	}
	case Obj::OBELISK:
		// a piece of the puzzle that shows where the grail lies ((expPlaces) owner's game of 3.12.2026: an
		// obelisk next to idle secondary heroes stayed unvisited - 200 lost against every crumb)
		return instance->wasVisited(me) ? 0 : (params.obeliskValue > 0 ? params.obeliskValue : params.expPlaces ? 600 : 200);
	case Obj::KEYMASTER:
		// the password opens every border guard and gate of this colour
		return instance->wasVisited(me) ? 0 : 2000;
	case Obj::BORDERGUARD:
	{
		// with the password the guard steps aside for good: the way behind it is open
		const auto * guard = dynamic_cast<const CGKeys *>(instance);
		return guard && guard->wasMyColorVisited(me) ? 2500 : 0;
	}
	case Obj::HUT_OF_MAGI:
		// shows the land around every eye of the magi
		return sitesDone.count(object.id) ? 0 : 400;
	case Obj::GARRISON:
	case Obj::GARRISON2:
	{
		// somebody else's gate in a passage: beyond it lies land we cannot reach otherwise
		if(object.owner == me)
			return 0;
		double value = isEnemy(object.owner) ? 1500 : 800;
		if(object.army)
		{
			for(const auto & unit : object.army->units)
			{
				if(unit.creature.hasValue())
					value += unit.creature.toCreature()->getMaxHealth() * 0.5 * (unit.minCount + unit.maxCount) * expValue(hero);
			}
		}
		if(params.garrisonBehind && instance)
		{
			// (garrisonBehind) what its far side holds, as for a guard
			auto behind = garrisonUnlock.find(instance->id);
			if(behind != garrisonUnlock.end())
				return value + params.unlockFactor * behind->second;
		}
		Rewardable::RewardRevealTiles around{};
		around.radius = 9;
		around.scoreSurface = around.scoreSubterra = around.scoreWater = around.scoreRock = 1;
		around.hide = false;
		return value + 0.3 * params.explorationTileValue * unexploredAround(object.visitablePos, around);
	}
	case Obj::ABANDONED_MINE:
	{
		// behind the troglodytes: a mine - which resource shows when it is ours (never wood)
		if(object.owner == me)
			return 0;
		double perDay = 1000 * goldFactor + 2 * resourceValue(GameResID::ORE);
		for(GameResID res : {GameResID::MERCURY, GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS})
			perDay += resourceValue(res);
		return perDay / 6.0 * params.incomeHorizonDays;
	}
	default:
		break;
	}

	// lighthouses and other buildings one flags for a standing bonus
	if(dynamic_cast<const FlaggableMapObject *>(instance))
		return object.owner == me ? 0 : (isEnemy(object.owner) ? 600 : 300);
	return 0;
}

double AdventureAI::siteLoss(const CGHeroInstance * hero, const ObservedObject & object) const
{
	if(object.owner == me || isAlly(object.owner))
		return 0;
	if(object.type == Obj::GARRISON || object.type == Obj::GARRISON2)
		return object.army && !object.army->units.empty() ? monsterLoss(hero, object) : 0.0;
	if(object.type == Obj::ABANDONED_MINE)
	{
		// the rule every player knows: 100 to 199 troglodytes live in an abandoned mine
		ObservedObject dwellers;
		dwellers.id = object.id;
		dwellers.type = Obj::MONSTER;
		ObservedArmy army;
		army.known = true;
		ObservedStack stack;
		stack.creature = CreatureID(CreatureID::TROGLODYTES);
		stack.minCount = 100;
		stack.maxCount = 199;
		army.units.push_back(stack);
		dwellers.army = army;
		return monsterLoss(hero, dwellers);
	}
	return 0;
}

std::vector<std::pair<CreatureID, int>> AdventureAI::dwellingGuards(const ObservedObject & object, const CGObjectInstance * instance) const
{
	// The rule of the game every player knows: a dwelling that breeds creatures of level 5 or higher
	// is guarded by three weeks' growth of each kind it breeds - renewed every week, whoever owns it;
	// the Elemental Conflux by twelve earth elementals, the Golem Factory by nine gold and six
	// diamond golems. The game asks at the door ("... is guarded by a pack of ...; do you wish to
	// fight?"), and FairAI answered yes whatever stood there: in 284 logged games 132 heroes walked
	// into such guards and died - a courier with 250 into six efreet, the next hero into the same
	// six a day later.
	std::vector<std::pair<CreatureID, int>> guards;
	if(object.type != Obj::CREATURE_GENERATOR1 && object.type != Obj::CREATURE_GENERATOR4)
		return guards;
	if(object.owner == me || isAlly(object.owner))
		return guards;
	// what it breeds: the first kind of every row - shown on the map; out of sight, as we saw it
	std::vector<const CCreature *> kinds;
	if(const auto * dwelling = dynamic_cast<const CGDwelling *>(instance))
	{
		for(const auto & level : dwelling->creatures)
			if(!level.second.empty())
				kinds.push_back(level.second.front().toCreature());
	}
	else if(auto seen = dwellingKinds.find(object.id); seen != dwellingKinds.end())
	{
		for(const CreatureID & kind : seen->second)
			kinds.push_back(kind.toCreature());
	}
	const CCreature * earth = nullptr;
	const CCreature * air = nullptr;
	const CCreature * gold = nullptr;
	const CCreature * diamond = nullptr;
	bool high = false;
	for(const CCreature * kind : kinds)
	{
		if(!kind)
			continue;
		const std::string & key = kind->getJsonKey();
		if(key == "core:earthElemental")
			earth = kind;
		else if(key == "core:airElemental")
			air = kind;
		else if(key == "core:goldGolem")
			gold = kind;
		else if(key == "core:diamondGolem")
			diamond = kind;
		high = high || kind->getLevel() >= 5;
	}
	if(object.type == Obj::CREATURE_GENERATOR4 && earth && air)
		guards.emplace_back(earth->getId(), 12);
	else if(object.type == Obj::CREATURE_GENERATOR4 && gold && diamond)
	{
		guards.emplace_back(gold->getId(), 9);
		guards.emplace_back(diamond->getId(), 6);
	}
	else if(high)
	{
		std::set<CreatureID> seen;
		for(const CCreature * kind : kinds)
		{
			if(kind && kind->getGrowth() > 0 && seen.insert(kind->getId()).second)
				guards.emplace_back(kind->getId(), 3 * kind->getGrowth());
		}
	}
	return guards;
}

double AdventureAI::dwellingLoss(const CGHeroInstance * hero, const std::vector<std::pair<CreatureID, int>> & guards) const
{
	if(guards.empty())
		return 0;
	double strength = 0;
	for(const auto & [creature, count] : guards)
		strength += static_cast<double>(creature.toCreature()->getAIValue()) * count;
	const double army = static_cast<double>(hero->getArmyStrength());
	// (an army worth a third of the guards has no chance: no need to play the battle through)
	if(army < 0.33 * strength)
		return -1;
	const FightForecast forecast = forecastGuards(hero, guards, "default", true);
	const double limit = isMain(hero) ? std::min(0.6, params.maxLossShare + params.maxLossShareIdle * idleDays) : (leads(hero) ? params.maxLossShare : params.maxLossShareSecondary);
	if(!forecast.win || forecast.lossShare > limit)
		return -1;
	return (forecast.lossShare + forecast.manaShare) * army * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
}

void AdventureAI::useSite(const CGHeroInstance * hero, ObjectInstanceID site)
{
	const CGObjectInstance * instance = perception.visibleObject(site);
	if(!instance || !hero || !params.sites)
		return;
	if(dynamic_cast<const HillFort *>(instance))
	{
		const uint64_t before = hero->getArmyStrength();
		upgradeArmy(hero);
		if(const CGHeroInstance * now = ownHero(hero->id); now && now->getArmyStrength() != before)
			logAi->info("FairAI %s: %s upgrades its army at a hill fort (army %llu -> %llu)", me.toString(), now->getNameTranslated(),
				static_cast<unsigned long long>(before), static_cast<unsigned long long>(now->getArmyStrength()));
	}
	if(instance->ID == Obj::REFUGEE_CAMP || instance->ID == Obj::WAR_MACHINE_FACTORY)
		siteWeek[site] = (today - 1) / 7;
	if(instance->ID == Obj::HUT_OF_MAGI)
		sitesDone.insert(site);
}


void AdventureAI::onUniversity(const IMarket * market, const CGHeroInstance * visitor)
{
	if(!params.sites || !market || !visitor || visitor->tempOwner != me || !isMain(visitor))
		return;
	// what it teaches is on the board now: the best skill, if it is worth the fee - and the next one
	const double price = cb->getSettings().getInteger(EGameSettings::MARKETS_UNIVERSITY_GOLD_COST);
	const double goldFactor = 0.4 + 0.6 * economy.goldWeight;
	for(int round = 0; round < 4; ++round)
	{
		const CGHeroInstance * hero = ownHero(visitor->id);
		if(!hero)
			return;
		const int64_t gold = spendable()[GameResID::GOLD] - (economy.rho > 1.5 ? 0 : 2000);
		if(gold < price)
			return;
		SecondarySkill best(SecondarySkill::NONE);
		double bestValue = price * goldFactor;
		int bestPlace = 1000;
		for(const auto & item : market->availableItemsIds(EMarketMode::RESOURCE_SKILL))
		{
			const SecondarySkill skill = item.as<SecondarySkill>();
			const double value = universitySkillValue(hero, skill);
			// (skillOrder) of the skills worth their price, the higher place in the owner's list
			const int place = params.skillOrder ? skillPlace(hero, skill) : 0;
			if(value > price * goldFactor && (place < bestPlace || (place == bestPlace && value > bestValue)))
			{
				bestValue = value;
				bestPlace = place;
				best = skill;
			}
		}
		if(best == SecondarySkill::NONE)
			return;
		logAi->info("FairAI %s: %s learns %s at a university", me.toString(), hero->getNameTranslated(), best.toEntity(LIBRARY)->getJsonKey());
		cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_SKILL, GameResID(GameResID::GOLD), best, 1, hero);
	}
}

// ======================================================================= buildings by their public table

bool AdventureAI::guardedTable(const ObservedObject & object) const
{
	return params.tables >= 2 && object.table && object.table->guarded;
}

double AdventureAI::artifactPickupValue(const CGHeroInstance * hero, ArtifactID art) const
{
	if(art == ArtifactID::SPELL_SCROLL)
		return hero->hasSpellbook() ? 800 : 300;
	if(!art.hasValue())
		return 1000;
	const bool main = isMain(hero);
	if(params.artifactCare)
	{
		// what it would do for the hero leading our army; the others fetch it for that hero
		const CGHeroInstance * leader = ownHero(mainHero);
		const double forLeader = artifactValue(leader ? leader : hero, art.toArtifact(), true);
		const double forMe = main ? forLeader : std::max(artifactValue(hero, art.toArtifact(), false), 0.8 * forLeader);
		return std::clamp(std::max(forMe, 0.1 * art.toArtifact()->getPrice()), 300.0, 20000.0);
	}
	double value = 1000;
	switch(art.toArtifact()->aClass)
	{
	case EArtifactClass::ART_TREASURE: value = 1200; break;
	case EArtifactClass::ART_MINOR: value = 2500; break;
	case EArtifactClass::ART_MAJOR: value = 5000; break;
	case EArtifactClass::ART_RELIC: value = 9000; break;
	default: break;
	}
	return main ? value : 0.8 * value;
}

// ======================================================================= armies as they fight

double AdventureAI::turnShare(int morale) const
{
	if(!turnTableReady)
	{
		// the game's dice: good morale gives a second action, bad morale takes the action away
		const auto & rules = cb->getSettings();
		const double dice = std::max<int64_t>(1, rules.getInteger(EGameSettings::COMBAT_MORALE_DICE_SIZE));
		const std::vector<int> good = rules.getVector(EGameSettings::COMBAT_GOOD_MORALE_CHANCE);
		const std::vector<int> bad = rules.getVector(EGameSettings::COMBAT_BAD_MORALE_CHANCE);
		for(int m = -6; m <= 6; ++m)
		{
			double share = 1.0;
			if(m > 0 && !good.empty())
				share += good[std::min<size_t>(m, good.size()) - 1] / dice;
			if(m < 0 && !bad.empty())
				share -= bad[std::min<size_t>(-m, bad.size()) - 1] / dice;
			turnTable[m + 6] = share;
		}
		turnTableReady = true;
	}
	return turnTable[std::clamp(morale, -6, 6) + 6];
}

int AdventureAI::sharedMorale(const CGHeroInstance * hero) const
{
	if(!hero)
		return 0;
	// leadership, artifacts, places visited: everything but what the mix of the army adds or takes
	const int all = hero->valOfBonuses(Selector::type()(BonusType::MORALE));
	const int mix = hero->valOfBonuses(Selector::type()(BonusType::MORALE).And(Selector::sourceType()(BonusSource::ARMY)));
	return all - mix;
}

double AdventureAI::armyWorth(int shared, const std::vector<std::pair<CreatureID, double>> & kinds) const
{
	std::set<FactionID> factions;
	bool undead = false;
	for(const auto & [kind, value] : kinds)
	{
		const CCreature * type = kind.toCreature();
		if(!type || value <= 0)
			continue;
		factions.insert(type->getFactionID());
		undead = undead || type->hasBonusOfType(BonusType::UNDEAD);
	}
	if(factions.empty())
		return 0;
	const int mix = (factions.size() == 1 ? 1 : 2 - static_cast<int>(factions.size())) - (undead ? 1 : 0);
	double worth = 0;
	for(const auto & [kind, value] : kinds)
	{
		const CCreature * type = kind.toCreature();
		if(!type || value <= 0)
			continue;
		// the undead, constructs and machines know no morale
		const bool unmoved = type->hasBonusOfType(BonusType::UNDEAD) || type->hasBonusOfType(BonusType::NON_LIVING) || type->hasBonusOfType(BonusType::MECHANICAL)
			|| type->hasBonusOfType(BonusType::SIEGE_WEAPON) || type->hasBonusOfType(BonusType::NO_MORALE);
		worth += value * (unmoved ? 1.0 : turnShare(shared + mix + type->valOfBonuses(BonusType::MORALE)));
	}
	return worth;
}

double AdventureAI::fitShare(const CGHeroInstance * hero, CreatureID kind, double value) const
{
	if(!params.armyFit || !hero || value <= 0 || !kind.hasValue())
		return 1.0;
	std::map<CreatureID, double> army;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(stack && stack->getCreature())
			army[stack->getCreatureID()] += stackValue(stack.get());
	}
	if(army.empty())
		return 1.0;
	const int shared = sharedMorale(hero);
	const double before = armyWorth(shared, {army.begin(), army.end()});
	army[kind] += value;
	return (armyWorth(shared, {army.begin(), army.end()}) - before) / value;
}

bool AdventureAI::fitMove(int shared, const std::vector<FitStack> & have, const std::vector<FitStack> & offer, bool full, FitMove & move) const
{
	// worth of the army with one of its stacks left out and one of the offered ones added
	auto worth = [&](int without, const FitStack * with)
	{
		std::map<CreatureID, double> kinds;
		for(int i = 0; i < static_cast<int>(have.size()); ++i)
		{
			if(i != without)
				kinds[have[i].kind] += have[i].value;
		}
		if(with)
			kinds[with->kind] += with->value;
		return armyWorth(shared, {kinds.begin(), kinds.end()});
	};
	const double now = worth(-1, nullptr);
	move = FitMove{};
	for(int i = 0; i < static_cast<int>(offer.size()); ++i)
	{
		if(offer[i].value <= 0)
			continue;
		if(!full)
		{
			const double gain = worth(-1, &offer[i]) - now;
			if(gain > 0.02 * offer[i].value && gain > move.gain)
				move = FitMove{i, -1, gain};
			continue;
		}
		for(int j = 0; j < static_cast<int>(have.size()); ++j)
		{
			// clearly better than what leaves for it
			const double gain = worth(j, &offer[i]) - now;
			if(gain > 0.1 * have[j].value && gain > move.gain)
				move = FitMove{i, j, gain};
		}
	}
	return move.take >= 0;
}

double AdventureAI::armyGain(const CGHeroInstance * hero, const std::vector<CStackBasicDescriptor> & creatures) const
{
	// the kinds in the army (single creatures split off as bait count with their kind: the game merges them)
	std::map<CreatureID, double> army;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(stack && stack->getCreature())
			army[stack->getCreatureID()] += stackValue(stack.get());
	}
	// (armyFit) the army as it fights: newcomers of another faction, or undead among the living, cost morale
	const bool fit = params.armyFit;
	const int shared = fit ? sharedMorale(hero) : 0;
	auto fights = [&](const std::map<CreatureID, double> & kinds) { return armyWorth(shared, {kinds.begin(), kinds.end()}); };
	const double before = fit ? fights(army) : 0.0;
	double gain = 0;
	for(const auto & offered : creatures)
	{
		if(!offered.getCreature() || offered.getCount() <= 0)
			continue;
		const double worth = static_cast<double>(offered.getCreature()->getAIValue()) * offered.getCount();
		if(auto same = army.find(offered.getId()); same != army.end())
		{
			same->second += worth;
			gain += worth;
		}
		else if(army.size() < GameConstants::ARMY_SIZE)
		{
			if(fit)
			{
				// troops that would cost the army more than they add are sent away again
				auto with = army;
				with[offered.getId()] = worth;
				if(fights(with) <= fights(army))
					continue;
			}
			army[offered.getId()] = worth;
			gain += worth;
		}
		else if(fit)
		{
			// no room: they take the place of the kind whose leaving helps the army most
			double best = fights(army);
			std::map<CreatureID, double> chosen;
			for(const auto & [kind, value] : army)
			{
				auto with = army;
				with.erase(kind);
				with[offered.getId()] = worth;
				const double total = fights(with);
				if(total > best + 0.1 * value)
				{
					best = total;
					chosen = with;
				}
			}
			if(!chosen.empty())
				army = chosen;
		}
		else
		{
			// no room: they take the place of our weakest stack if they are clearly better
			auto weakest = std::min_element(army.begin(), army.end(), [](const auto & a, const auto & b) { return a.second < b.second; });
			if(worth > 1.1 * weakest->second)
			{
				gain += worth - weakest->second;
				army.erase(weakest);
				army[offered.getId()] = worth;
			}
		}
	}
	return fit ? std::max(0.0, fights(army) - before) : gain;
}

double AdventureAI::unexploredAround(const int3 & where, const Rewardable::RewardRevealTiles & reveal) const
{
	// Which terrain an unseen tile has we cannot know; the level is all we go by.
	const int3 size = cb->getMapSize();
	const bool everywhere = reveal.radius <= 0;
	const int stride = everywhere ? 3 : 1;
	double count = 0;
	for(int z = 0; z < size.z; ++z)
	{
		const bool wanted = z == 0 ? (reveal.scoreSurface > 0 || reveal.scoreWater > 0 || reveal.scoreRock > 0) : (reveal.scoreSubterra > 0 || reveal.scoreRock > 0);
		if(!wanted || (!everywhere && z != where.z))
			continue;
		const int x0 = everywhere ? 0 : std::max(0, where.x - reveal.radius);
		const int x1 = everywhere ? size.x - 1 : std::min(size.x - 1, where.x + reveal.radius);
		const int y0 = everywhere ? 0 : std::max(0, where.y - reveal.radius);
		const int y1 = everywhere ? size.y - 1 : std::min(size.y - 1, where.y + reveal.radius);
		for(int x = x0; x <= x1; x += stride)
		{
			for(int y = y0; y <= y1; y += stride)
			{
				if(!everywhere && (x - where.x) * (x - where.x) + (y - where.y) * (y - where.y) > reveal.radius * reveal.radius)
					continue;
				if(!cb->isVisible(int3(x, y, z)))
					count += stride * stride;
			}
		}
	}
	// a chart of the seas only: most of what we have not seen is land
	if(reveal.scoreSurface <= 0 && reveal.scoreSubterra <= 0 && reveal.scoreRock <= 0)
		count *= 0.3;
	return count;
}

double AdventureAI::battleEdgeValue(const CGHeroInstance * hero, bool luck, int points) const
{
	// Luck or morale for the next battle is worth what it adds to the army that fights it: nothing to
	// a hero that carries a handful of troops, nothing beyond +3, nothing to troops that know no
	// morale - and much to a large army. Luck: the chance of a double blow; morale: turns gained or
	// lost, by the game's own dice.
	if(!hero || points == 0)
		return 0;
	const double army = static_cast<double>(hero->getArmyStrength());
	double edge = 0; // the army's strength in that battle, as a share
	if(luck)
	{
		const auto & rules = cb->getSettings();
		const double dice = std::max<int64_t>(1, rules.getInteger(EGameSettings::COMBAT_LUCK_DICE_SIZE));
		const std::vector<int> good = rules.getVector(EGameSettings::COMBAT_GOOD_LUCK_CHANCE);
		const std::vector<int> bad = rules.getVector(EGameSettings::COMBAT_BAD_LUCK_CHANCE);
		auto damage = [&](int l)
		{
			if(l > 0 && !good.empty())
				return 1.0 + good[std::min<size_t>(l, good.size()) - 1] / dice;
			if(l < 0 && !bad.empty())
				return 1.0 - 0.5 * bad[std::min<size_t>(-l, bad.size()) - 1] / dice;
			return 1.0;
		};
		const int now = hero->valOfBonuses(Selector::type()(BonusType::LUCK));
		edge = damage(now + points) - damage(now);
	}
	else
	{
		std::vector<std::pair<CreatureID, double>> kinds;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(stack && stack->getCreatureID().hasValue())
				kinds.emplace_back(stack->getCreatureID(), stackValue(stack.get()));
		}
		const int shared = sharedMorale(hero);
		edge = army > 0 ? (armyWorth(shared + points, kinds) - armyWorth(shared, kinds)) / army : 0.0;
	}
	// one battle, not the war: about the tenth of the army that a fight worth the name costs
	return edge * army * params.goldPerArmyValue * 0.1 * (isMain(hero) ? 1.0 : 0.3);
}

double AdventureAI::moveLossShare(const CGHeroInstance * hero, const RewardTable & table) const
{
	// The share of the movement a hero has left that a visit takes. A Swan Pond takes all of it for
	// two points of luck in the next battle: with a day's march left that is a day lost, with two
	// steps left it costs nothing.
	double total = 0;
	int weight = 0;
	for(const RewardSample & sample : table.samples)
	{
		double worst = 0;
		for(const auto & visit : sample.visits)
		{
			if(!visit.limiter.heroAllowed(hero))
				continue;
			if(visit.reward.movePercentage >= 0 && visit.reward.movePercentage < 100)
				worst = std::max(worst, 1.0 - visit.reward.movePercentage / 100.0);
			if(table.selectMode == Rewardable::SELECT_FIRST)
				break;
		}
		total += worst * sample.weight;
		weight += sample.weight;
	}
	return weight > 0 ? total / weight : 0.0;
}

double AdventureAI::rewardValue(const CGHeroInstance * hero, const Rewardable::Reward & reward, const int3 & where) const
{
	const bool main = isMain(hero);
	const double goldFactor = 0.4 + 0.6 * economy.goldWeight; // gold matters less when it piles up
	const double armyFactor = std::sqrt(economy.armyPremium); // troops matter more when they are scarce
	double value = 0;

	// resources, by what our towns lack; what the building asks for is counted at the plain rate
	for(const auto & res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		const double amount = reward.resources[res];
		if(amount == 0)
			continue;
		if(res == GameResID::GOLD)
		{
			value += amount * goldFactor;
			continue;
		}
		double need = 1.0;
		if(amount > 0)
		{
			if(auto wanted = resourceNeed.find(res.getNum()); wanted != resourceNeed.end())
				need += params.resourceNeedFactor * std::min(1.0, wanted->second / amount);
			if(params.resourcePlan)
				need = std::max(need, std::clamp(scarcity(res), 0.7, 3.0));
		}
		value += amount * resourceValue(res) * need;
	}

	// experience
	double experience = reward.heroExperience;
	if(reward.heroLevel > 0)
		experience += static_cast<double>(LIBRARY->heroh->reqExp(hero->level + reward.heroLevel)) - static_cast<double>(LIBRARY->heroh->reqExp(hero->level));
	value += experience * expValue(hero);

	// spell points and movement: what the hero would have afterwards against what it has now
	if(hero->hasSpellbook() && (reward.manaDiff != 0 || reward.manaPercentage >= 0))
	{
		// (manaCare) for the main hero at the price the battle AI pays for a spell point
		const double perPoint = params.manaCare && main ? std::max(params.manaValueMain, manaPointGold(hero)) : (main ? params.manaValueMain : 0.25 * params.manaValueMain);
		value += (reward.calculateManaPoints(hero) - hero->mana) * perPoint;
	}
	// (movement a visit takes is not a sum of gold: it is the rest of the day, and counted as time
	// on the way there - see moveLossShare)
	if(reward.movePoints != 0 || reward.movePercentage >= 0)
		value += std::max(0, reward.calculateMovePoints(hero) - hero->movementPointsRemaining()) * (main ? params.moveValueMain : 0.33 * params.moveValueMain);

	// skills
	for(size_t which = 0; which < reward.primary.size(); ++which)
		value += reward.primary[which] * primaryPointValue(hero, static_cast<int>(which), main);
	for(const auto & [skill, level] : reward.secondary)
	{
		const int has = hero->getSecSkillLevel(skill);
		if(has >= level || (has == 0 && !hero->canLearnSkill(skill)))
			continue;
		if(params.skillChoice)
			value += std::max(0.0, skillValue(hero, skill, level) - (has > 0 ? skillValue(hero, skill, has) : 0.0));
		else
			value += (main ? 1000.0 : 300.0) * (level - has);
	}

	// artifacts, scrolls, spells the hero can learn and does not know
	for(const ArtifactID & art : reward.grantedArtifacts)
		value += artifactPickupValue(hero, art);
	value += (hero->hasSpellbook() ? 800.0 : 300.0) * reward.grantedScrolls.size();
	static const std::array<double, 6> spellWorth = {0, 400, 700, 900, 1500, 2500};
	for(const SpellID & spell : reward.spells)
	{
		const auto * taught = spell.toSpell();
		if(!taught || !hero->hasSpellbook() || hero->spellbookContainsSpell(spell) || !hero->canLearnSpell(taught))
			continue;
		value += spellWorth[std::clamp(taught->getLevel(), 1, 5)] * (main ? 1.0 : 0.4);
	}

	// creatures: what the army really gains - and what the building takes or turns into something else
	if(!reward.creatures.empty())
	{
		const double gain = armyGain(hero, reward.creatures);
		value += gain * params.goldPerArmyValue * armyFactor * (main ? reinforcementBoost(gain) : params.ferryFactor);
	}
	for(const auto & taken : reward.takenCreatures)
	{
		if(taken.getCreature())
			value -= static_cast<double>(taken.getCount()) * taken.getCreature()->getAIValue() * params.goldPerArmyValue;
	}
	for(const auto & [from, to] : reward.creaturesChange)
	{
		if(!from.hasValue() || !to.hasValue())
			continue;
		int count = 0;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(stack && stack->getCreatureID() == from)
				count += stack->getCount();
		}
		value += count * (static_cast<double>(to.toCreature()->getAIValue()) - from.toCreature()->getAIValue()) * params.goldPerArmyValue * armyFactor;
	}
	value -= 1000.0 * reward.takenArtifacts.size() + 500.0 * reward.takenScrolls.size();

	// morale, luck, movement for the days to come and the like
	for(const auto & bonus : reward.heroBonuses)
	{
		if(!bonus)
			continue;
		switch(bonus->type)
		{
		case BonusType::MORALE:
		case BonusType::LUCK:
			value += battleEdgeValue(hero, bonus->type == BonusType::LUCK, bonus->val);
			break;
		case BonusType::MOVEMENT:
			value += bonus->val * (main ? 1.0 : 0.3);
			break;
		default:
			value += (main ? 100.0 : 30.0) * (bonus->val < 0 ? -1 : 1);
			break;
		}
	}

	// land revealed (a Cover of Darkness hides land from the others: nothing for the visitor)
	if(reward.revealTiles && !reward.revealTiles->hide)
		value += std::min(6000.0, 0.5 * params.explorationTileValue * unexploredAround(where, *reward.revealTiles)) * std::max(0.4, 1.0 - today / 84.0);
	else if(reward.revealTiles && params.coverDark)
	{
		// (coverDark) A Cover of Darkness hides the land around it from everybody else again: what they
		// saw of our towns and roads they have to find anew. Worth a visit a week while towns of ours lie
		// in its circle (owner's game of 27.11.2026: never visited, it counted nothing).
		// Owner's word of 27.11.2026: after the first visit again whenever an enemy hero has ridden through
		// its circle, best by a secondary hero; else once a week with little weight - dwellings and
		// windmills come first.
		int towns = 0;
		for(const auto * town : perception.ownTowns())
			if(town->visitablePos().z == where.z && town->visitablePos().dist2d(where) <= reward.revealTiles->radius)
				++towns;
		auto last = coverDay.find(where);
		if(towns > 0)
		{
			bool passed = last == coverDay.end();
			if(!passed)
				for(const auto & [id, other] : perception.knownObjects())
					if(other.type == Obj::HERO && isEnemy(other.owner) && other.lastSeenDay > last->second
						&& other.visitablePos.z == where.z && other.visitablePos.dist2d(where) <= reward.revealTiles->radius)
						passed = true;
			if(passed)
				value += (600.0 + 900.0 * towns) * (main ? 0.3 : 1.0);
			else if(today - last->second >= 7)
				value += main ? 0.0 : 250.0;
		}
	}
	return value;
}

double AdventureAI::tableValue(const CGHeroInstance * hero, const RewardTable & table, const std::vector<int> * only, const int3 & where) const
{
	double total = 0;
	int weight = 0;
	std::vector<double> options;
	auto add = [&](const RewardSample & sample)
	{
		// the rewards this hero qualifies for, as the game would offer them
		options.clear();
		for(const auto & visit : sample.visits)
		{
			if(!visit.limiter.heroAllowed(hero))
				continue;
			options.push_back(rewardValue(hero, visit.reward, where));
			if(table.selectMode == Rewardable::SELECT_FIRST)
				break;
		}
		double worth = 0;
		if(!options.empty())
		{
			switch(table.selectMode)
			{
			case Rewardable::SELECT_ALL:
				worth = std::accumulate(options.begin(), options.end(), 0.0);
				break;
			case Rewardable::SELECT_RANDOM:
				worth = std::accumulate(options.begin(), options.end(), 0.0) / options.size();
				break;
			case Rewardable::SELECT_PLAYER:
				worth = options.back(); // the choice we make when asked (chooseSelection)
				break;
			default:
				worth = options.front();
				break;
			}
		}
		total += worth * sample.weight;
		weight += sample.weight;
	};
	if(only)
	{
		for(int index : *only)
			add(table.samples[index]);
	}
	else
	{
		for(const auto & sample : table.samples)
			add(sample);
	}
	return weight > 0 ? total / weight : 0.0;
}

AdventureAI::FightForecast AdventureAI::forecastGuards(const CGHeroInstance * hero, const std::vector<std::pair<CreatureID, int>> & guards, const std::string & layoutName, bool useCache) const
{
	FightForecast result;
	if(!hero || guards.empty() || hero->stacksCount() == 0)
		return result;

	// same question, same answer: the hero's army does not change between planning steps
	const uint64_t signature = fightSignature(hero);
	uint64_t setup = 1469598103934665603ULL;
	for(const auto & [creature, count] : guards)
		setup = ((setup ^ static_cast<uint64_t>(creature.getNum())) * 1099511628211ULL ^ static_cast<uint64_t>(count)) * 1099511628211ULL;
	for(char c : layoutName)
		setup = (setup ^ static_cast<uint64_t>(static_cast<unsigned char>(c))) * 1099511628211ULL;
	const auto key = std::make_tuple(hero->id.getNum(), signature ^ (setup * 0x9E3779B97F4A7C15ULL), -1, static_cast<int>(setup & 0x7fffffff));
	if(useCache)
	{
		if(auto cached = forecastCache.find(key); cached != forecastCache.end())
			return cached->second;
	}

	std::vector<Combat::StackSpec> stacks;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(stack && stack->getCreature() && stack->getCount() > 0)
			stacks.push_back({stack.get(), stack->getCreature(), stack->getCount(), BattleSide::ATTACKER});
	}
	for(const auto & [creature, count] : guards)
	{
		const CCreature * type = creature.toCreature();
		if(type && count > 0)
			stacks.push_back({type, type, count, BattleSide::DEFENDER});
	}
	try
	{
		const JsonNode & layouts = cb->getSettings().getValue(EGameSettings::COMBAT_LAYOUTS);
		const JsonNode & layout = layouts[layoutName].isNull() ? layouts["default"] : layouts[layoutName];
		Combat::HeroSpec spec;
		const Combat::Forecast forecast = Combat::forecastBattle(stacks, BattleSide::ATTACKER, layout, 30, Combat::Stance::CHARGE, ownSpells(hero, spec), nullptr, guardForecastOptions());
		const double pointShare = manaPointShare(hero);
		const int plan = forecast.bestPlan(pointShare * forecast.ownBefore);
		result.win = forecast.win(plan);
		result.lossShare = forecast.lossShare(plan);
		result.lossValue = result.lossShare * forecast.ownBefore;
		result.mana = forecast.manaSpent[plan];
		result.manaShare = pointShare * result.mana;
	}
	catch(const std::exception & e)
	{
		logAi->warn("FairAI %s: battle forecast failed (%s)", me.toString(), e.what());
	}
	if(useCache)
		forecastCache[key] = result;
	return result;
}

AdventureAI::GuardedPlan AdventureAI::guardedPlan(const CGHeroInstance * hero, const ObservedObject & object, bool useCache) const
{
	GuardedPlan plan;
	plan.known = object.guardsShown;
	if(!hero || !object.table)
		return plan;
	const RewardTable & table = *object.table;
	const double army = static_cast<double>(hero->getArmyStrength());
	const double limit = isMain(hero) ? std::min(0.6, params.maxLossShare + params.maxLossShareIdle * idleDays) : (leads(hero) ? params.maxLossShare : params.maxLossShareSecondary);

	// the states the building can be in, as far as we know
	struct Possible
	{
		double chance;
		std::vector<std::pair<CreatureID, int>> guards;
		const std::vector<int> * samples;
		double strength;
	};
	std::vector<Possible> possible;
	if(object.guardsShown)
	{
		if(object.shownGuards.empty())
			return plan; // nobody guards it any more: somebody has been here before us
		// the game lists the guards kind by kind: which state of the table is that?
		std::map<CreatureID, int> listed;
		for(const auto & [creature, count] : object.shownGuards)
			listed[creature] += count;
		const GuardState * match = nullptr;
		for(const auto & state : table.states)
		{
			std::map<CreatureID, int> counted;
			for(const auto & [creature, count] : state.guards)
				counted[creature] += count;
			if(counted == listed)
			{
				match = &state;
				break;
			}
		}
		if(match)
			possible.push_back({1.0, match->guards, &match->samples, static_cast<double>(match->strength)});
		else
		{
			// guards the table does not know - what a lost battle left of them, say: we fight what
			// is listed, for what a building of this kind holds on average
			double strength = 0;
			for(const auto & [creature, count] : object.shownGuards)
				strength += static_cast<double>(creature.toCreature()->getAIValue()) * count;
			possible.push_back({1.0, object.shownGuards, nullptr, strength});
		}
	}
	else
	{
		for(const auto & state : table.states)
			possible.push_back({state.chance, state.guards, &state.samples, static_cast<double>(state.strength)});
	}

	// Does the game show us the guards before the fight begins? Then the hero may still turn back
	// at the door, and it is enough that some of the states are worth the fight.
	const bool blind = !object.guardsShown && (table.forceCombat || !cb->getSettings().getBoolean(EGameSettings::BANKS_SHOW_GUARDS_COMPOSITION));

	for(const auto & state : possible)
	{
		double worth = tableValue(hero, table, state.samples, object.visitablePos);
		if(state.guards.empty())
		{
			if(worth > 0)
			{
				plan.chance += state.chance;
				plan.value += state.chance * worth;
			}
			continue;
		}
		bool take = false;
		double cost = 0;
		double share = 0;
		// (an army worth a third of the guards has no chance: no need to play the battle through)
		if(army >= 0.33 * state.strength)
		{
			const FightForecast forecast = forecastGuards(hero, state.guards, table.layout, useCache);
			if(forecast.win && forecast.lossShare <= limit)
			{
				double health = 0;
				for(const auto & [creature, count] : state.guards)
					health += static_cast<double>(creature.toCreature()->getMaxHealth()) * count;
				worth += health * expValue(hero);
				share = forecast.lossShare;
				cost = (share + forecast.manaShare) * army * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
				take = worth > cost;
			}
		}
		if(take)
		{
			plan.chance += state.chance;
			plan.value += state.chance * worth;
			plan.loss += state.chance * cost;
			plan.lossShare += state.chance * share;
		}
		else if(blind)
		{
			// a fight we cannot turn away from must be worth it whatever waits inside
			GuardedPlan none;
			none.known = plan.known;
			return none;
		}
	}
	if(plan.chance > 0)
		plan.lossShare /= plan.chance;
	return plan;
}

double AdventureAI::levelWorth(const CGHeroInstance * hero) const
{
	// (expPlaces) one more level: the primary point the hero's class brings at its level - counted as
	// statPlaces counts a point - and for a leader the secondary skill it learns with it (half a point)
	if(!hero)
		return 0;
	const bool leader = leads(hero);
	double sum = 0;
	double total = 0;
	if(const auto * heroClass = hero->getHeroClass())
	{
		const auto & chances = hero->level < 10 ? heroClass->primarySkillLowLevel : heroClass->primarySkillHighLevel;
		for(int k = 0; k < 4 && k < static_cast<int>(chances.size()); ++k)
		{
			sum += chances[k] * primaryPointValue(hero, k, leader);
			total += chances[k];
		}
	}
	const double point = total > 0 ? sum / total : primaryPointValue(hero, 0, leader);
	return leader ? 1.5 * point : point;
}

double AdventureAI::experienceWorth(const CGHeroInstance * hero, TExpType exp) const
{
	// (expPlaces) the levels the experience brings by the game's table (Learning counted), each worth a level
	if(!hero || exp <= 0)
		return 0;
	const auto position = [](TExpType e)
	{
		ui32 level = 1;
		while(level < 100 && LIBRARY->heroh->reqExp(level + 1) <= e)
			++level;
		const TExpType from = LIBRARY->heroh->reqExp(level);
		const TExpType to = LIBRARY->heroh->reqExp(level + 1);
		return level + (to > from ? static_cast<double>(e - from) / static_cast<double>(to - from) : 0.0);
	};
	const double gained = position(hero->exp + hero->calculateXp(exp)) - position(hero->exp);
	return std::max(0.0, gained) * levelWorth(hero);
}

bool AdventureAI::pricePayable(const ResourceSet & price, bool leader) const
{
	// (payEval) Gold that no town waits for (spendable keeps what the towns save). A rare resource
	// (owner's word of 3.12.2026: 10 gems for a Tree only when the Portal of Glory and its upgrade stay
	// affordable and gems come in regularly): every town's best dwelling and its upgrade stay affordable,
	// so does a week of their creatures, and a mine of ours brings more.
	// (payEval 2) A leader's gold: what we have (owner's word of 27.11.2026: the 1000 gold for a point
	// always pay with the main hero - a level is worth more).
	const ResourceSet stock = spendable();
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		const TResource amount = price[res];
		if(amount <= 0)
			continue;
		if(res == GameResID::GOLD)
		{
			if((leader && params.payEval >= 2 ? cb->getResourceAmount(GameResID::GOLD) : stock[res]) < amount)
				return false;
			continue;
		}
		if(stock[res] < amount)
			return false;
		TResource needed = 0;
		for(const auto * town : perception.ownTowns())
		{
			const CTown * info = town->getTown();
			for(const BuildingID id : {BuildingID(BuildingID::DWELL_LVL_7), BuildingID(BuildingID::DWELL_LVL_7_UP)})
			{
				const auto it = info->buildings.find(id);
				if(it != info->buildings.end() && !town->hasBuilt(id))
					needed += it->second->resources[res];
			}
			if(town->hasBuilt(BuildingID::DWELL_LVL_7) && info->creatures.size() >= 7 && !info->creatures[6].empty())
			{
				const bool upgraded = town->hasBuilt(BuildingID::DWELL_LVL_7_UP) && info->creatures[6].size() > 1;
				const CCreature * best = (upgraded ? info->creatures[6][1] : info->creatures[6][0]).toCreature();
				if(best)
					needed += best->getFullRecruitCost()[res] * std::max(1, town->creatureGrowth(6));
			}
		}
		if(stock[res] - amount < needed)
			return false;
		bool mine = false;
		for(const auto & [id, object] : perception.knownObjects())
			mine = mine || (object.type == Obj::MINE && object.owner == me && object.subtype.getNum() == res.getNum());
		if(!mine)
			return false;
	}
	return true;
}

double AdventureAI::priceWorth(const ResourceSet & price) const
{
	double worth = 0;
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
		worth += std::max<TResource>(0, price[res]) * resourceValue(res);
	return worth;
}

ResourceSet AdventureAI::offerPrice(const std::vector<Component> & components) const
{
	ResourceSet price;
	for(const Component & c : components)
	{
		if(c.type == ComponentType::RESOURCE && c.value && *c.value < 0)
			price[c.subType.as<GameResID>()] += -*c.value;
	}
	return price;
}

double AdventureAI::offerGain(const CGHeroInstance * hero, const std::vector<Component> & components) const
{
	// (payEval) what a question offers this hero, in gold - by the rules the planning uses
	if(!hero)
		return 0;
	const bool leader = leads(hero);
	double gain = 0;
	for(const Component & c : components)
	{
		const int value = c.value.value_or(0);
		switch(c.type)
		{
		case ComponentType::LEVEL:
			gain += std::max(1, value) * (params.expPlaces ? levelWorth(hero) : (isMain(hero) ? 1500.0 : 300.0));
			break;
		case ComponentType::EXPERIENCE:
			gain += params.expPlaces ? experienceWorth(hero, value) : value * expValue(hero);
			break;
		case ComponentType::PRIM_SKILL:
		{
			const PrimarySkill skill = c.subType.as<PrimarySkill>();
			const int which = skill == PrimarySkill::ATTACK ? 0 : (skill == PrimarySkill::DEFENSE ? 1 : (skill == PrimarySkill::SPELL_POWER ? 2 : 3));
			gain += std::max(1, value) * primaryPointValue(hero, which, leader);
			break;
		}
		case ComponentType::SEC_SKILL:
			gain += 0.5 * (params.expPlaces ? levelWorth(hero) : (isMain(hero) ? 1500.0 : 300.0));
			break;
		case ComponentType::ARTIFACT:
			gain += std::max(0.0, artifactValue(hero, c.subType.as<ArtifactID>().toArtifact(), leader));
			break;
		case ComponentType::SPELL:
			gain += value >= 0 && hero->hasSpellbook() ? 300.0 : 0.0;
			break;
		case ComponentType::CREATURE:
			if(const CCreature * creature = c.subType.as<CreatureID>().toCreature())
				gain += std::max(0, value) * creature->getAIValue() * params.goldPerArmyValue * (leader ? 1.0 : 0.5);
			break;
		case ComponentType::RESOURCE:
			if(value > 0)
				gain += value * resourceValue(c.subType.as<GameResID>());
			break;
		case ComponentType::MORALE:
		case ComponentType::LUCK:
			gain += 150.0 * value;
			break;
		default:
			break;
		}
	}
	return gain;
}

double AdventureAI::treeWorth(const CGHeroInstance * hero, const ObservedObject & object) const
{
	// (expPlaces/payEval) a level, its price taken off
	const double gain = params.expPlaces ? levelWorth(hero) : (isMain(hero) ? 1500.0 : 300.0);
	if(!params.payEval)
		return gain;
	// the price of this one, as the game shows it on right-click once a hero of ours has been there
	if(object.priceShown)
	{
		const ResourceSet & price = object.shownPrice;
		if(!price.nonZero())
			return gain;
		const double cost = priceWorth(price);
		return pricePayable(price, leads(hero)) && gain > cost ? gain - cost : 0.0;
	}
	// not seen yet - by the rules of its kind a third is free, a third wants 2000 gold, a third 10 gems
	ResourceSet gold;
	gold[GameResID::GOLD] = 2000;
	ResourceSet gems;
	gems[GameResID::GEMS] = 10;
	const double paidGold = pricePayable(gold, leads(hero)) ? std::max(0.0, gain - priceWorth(gold)) : 0.0;
	const double paidGems = pricePayable(gems, leads(hero)) ? std::max(0.0, gain - priceWorth(gems)) : 0.0;
	return (gain + paidGold + paidGems) / 3.0;
}

double AdventureAI::artifactsFor(const CGHeroInstance * leader, const CGHeroInstance * carrier) const
{
	// (artCarry) what the carrier's artifacts - worn or in the pack - would add to the leader
	if(!leader || !carrier || leader == carrier)
		return 0;
	double gain = 0;
	for(const auto & [slot, worn] : carrier->artifactsWorn)
	{
		if(slot == ArtifactPosition::SPELLBOOK || (slot >= ArtifactPosition::MACH1 && slot <= ArtifactPosition::MACH4) || worn.locked)
			continue;
		if(const CArtifactInstance * art = carrier->getArt(slot, false))
			gain += artifactGain(leader, art->getTypeId());
	}
	for(const auto & packed : carrier->artifactsInBackpack)
		if(const CArtifactInstance * art = packed.getArt())
			gain += artifactGain(leader, art->getTypeId());
	return gain;
}

bool AdventureAI::confirmVisit(const std::vector<Component> & components, const std::string & text)
{
	// Yes/no questions are answered "yes": FairAI only walks into what it wants to visit. The one
	// exception is the door of a guarded building, where the game shows who guards it - what the
	// hero came for was a guess at that.
	const int heroNum = activeHero.load();
	const int objectNum = guardedTarget.load();
	if(params.armyFit && heroNum >= 0)
	{
		// (armyFit) Wandering creatures that offer to join (for nothing or for gold) - or to run: the
		// game names no creature in that question, the monster is the one the hero went for or whose
		// ground it stands on. The main hero says no to troops that cost its army more in morale than
		// they bring (owner's game of 27.11.2026: walking dead, wights and nomads among the demons);
		// then they fight - and the hero had come to fight them.
		bool creatureShown = false;
		for(const Component & c : components)
			creatureShown = creatureShown || c.type == ComponentType::CREATURE;
		const CGHeroInstance * hero = ownHero(ObjectInstanceID(heroNum));
		if(!creatureShown && hero && isMain(hero))
		{
			ObjectInstanceID monster(monsterTarget.load());
			if(!monster.hasValue())
			{
				const auto guards = cb->getGuardingCreatures(hero->visitablePos());
				if(guards.size() == 1 && guards.front())
					monster = guards.front()->id;
			}
			const auto known = perception.knownObjects();
			const auto it = monster.hasValue() ? known.find(monster) : known.end();
			if(it != known.end() && it->second.type == Obj::MONSTER && it->second.army)
			{
				for(const auto & unit : it->second.army->units)
				{
					if(!unit.creature.hasValue())
						continue;
					const double value = 0.5 * (unit.minCount + unit.maxCount) * unit.creature.toCreature()->getAIValue();
					const double share = fitShare(hero, unit.creature, value);
					if(share < 0)
					{
						logAi->info("FairAI %s: %s says no to the %s at %s that offer to join: they would take %.0f%% of their worth from the army",
							me.toString(), hero->getNameTranslated(), unit.creature.toCreature()->getJsonKey(), it->second.visitablePos.toString(), -100 * share);
						return false;
					}
				}
			}
		}
	}
	if(params.payEval && heroNum >= 0)
	{
		// (payEval) A question that asks a price is weighed, never answered "yes" by default (owner's
		// word of 3.12.2026: four secondary heroes paid 10 gems or 2000 gold for one level each).
		const CGHeroInstance * hero = ownHero(ObjectInstanceID(heroNum));
		ResourceSet price = offerPrice(components);
		double gain = 0;
		std::string what = "what it offers";
		if(hero && !price.nonZero() && components.size() == 1 && components.front().type == ComponentType::RESOURCE
			&& components.front().subType.as<GameResID>() == GameResID::GOLD && components.front().value.value_or(0) > 0)
		{
			// creatures that would join for gold: the monster the hero came for, or whose ground it stands on;
			// how many the question says (its first number), else the middle of what the map shows
			ObjectInstanceID monster(monsterTarget.load());
			if(!monster.hasValue())
			{
				const auto guards = cb->getGuardingCreatures(hero->visitablePos());
				if(guards.size() == 1 && guards.front())
					monster = guards.front()->id;
			}
			const auto known = perception.knownObjects();
			const auto it = monster.hasValue() ? known.find(monster) : known.end();
			if(it != known.end() && it->second.army && !it->second.army->units.empty() && it->second.army->units.front().creature.hasValue())
			{
				const ObservedStack & unit = it->second.army->units.front();
				int count = static_cast<int>(0.5 * (unit.minCount + unit.maxCount));
				std::smatch number;
				if(std::regex_search(text, number, std::regex("[0-9]+")))
					count = std::max(1, std::stoi(number.str()));
				const CCreature * creature = unit.creature.toCreature();
				price[GameResID::GOLD] = *components.front().value;
				gain = count * creature->getAIValue() * params.goldPerArmyValue * (leads(hero) ? 1.0 : 0.5);
				what = std::to_string(count) + " " + creature->getJsonKey() + " that would join";
			}
		}
		else if(hero && price.nonZero())
			gain = offerGain(hero, components);
		if(hero && price.nonZero())
		{
			const double cost = priceWorth(price);
			const bool payable = pricePayable(price, leads(hero));
			const bool yes = payable && gain > cost;
			std::string asked;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				if(price[res] > 0)
					asked += (asked.empty() ? "" : ", ") + std::to_string(price[res]) + " " + res.toResource()->getJsonKey();
			logAi->info("FairAI %s: %s %s %s for %s (worth %.0f against %.0f%s)", me.toString(), hero->getNameTranslated(),
				yes ? "pays" : "does not pay", asked, what, gain, cost, payable ? "" : ", not to be spared");
			return yes;
		}
	}
	if(params.tables < 2 || heroNum < 0 || objectNum < 0)
		return true;
	std::vector<std::pair<CreatureID, int>> shown;
	for(const Component & c : components)
	{
		if(c.type == ComponentType::CREATURE && c.value && *c.value > 0)
			shown.emplace_back(c.subType.as<CreatureID>(), *c.value);
	}
	if(shown.empty())
		return true; // the game does not tell: the decision was made before the hero came

	const CGHeroInstance * hero = ownHero(ObjectInstanceID(heroNum));
	const auto known = perception.knownObjects();
	const auto it = known.find(ObjectInstanceID(objectNum));
	if(!hero || it == known.end() || !it->second.table || !it->second.table->guarded)
		return true;
	// is this the question of that building? Its guards are creatures its table knows
	std::set<CreatureID> kinds;
	for(const auto & state : it->second.table->states)
		for(const auto & [creature, count] : state.guards)
			kinds.insert(creature);
	for(const auto & [creature, count] : shown)
	{
		if(!kinds.count(creature))
			return true;
	}

	ObservedObject seen = it->second;
	seen.guardsShown = true;
	seen.shownGuards = shown;
	const GuardedPlan plan = guardedPlan(hero, seen, false);
	const bool fight = plan.chance > 0;
	guardAnswer = fight ? 1 : 0;
	guardForecast = static_cast<int>(std::lround(1000 * plan.lossShare));
	std::string list;
	for(const auto & [creature, count] : shown)
		list += boost::str(boost::format(" %d %s") % count % creature.toCreature()->getJsonKey());
	logAi->info("FairAI %s: %s at the door of building %d/%d %s, guards:%s -> %s (worth %.0f, forecast loss %.0f = %.0f%% of the army)", me.toString(),
		hero->getNameTranslated(), it->second.type.getNum(), it->second.subtype.getNum(), it->second.visitablePos.toString(), list,
		fight ? "fights" : "turns back", plan.value, plan.loss, 100 * plan.lossShare);
	return fight;
}

void AdventureAI::onGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down)
{
	// Creatures are handed to a hero whose army has no free slot - by a building, or by monsters
	// that join: the game opens the exchange window with them waiting on the other side. Whatever
	// stays there is lost. (FairAI used to close the window at once: joiners worth a third of the
	// army were sent away while a handful of gremlins kept their slot.)
	if(!up || !down || down->tempOwner != me || up->tempOwner.isValidPlayer())
		return; // towns and garrisons of ours are handled where the hero visits them
	if(up->ID == Obj::HERO || up->ID == Obj::TOWN || up->ID == Obj::GARRISON || up->ID == Obj::GARRISON2)
		return;
	const uint64_t before = down->getArmyStrength();
	// (with armyFit only what the army gains by: pickBestCreatures judges each stack)
	pickBestCreatures(down, up, true);
	if(down->getArmyStrength() != before)
		logAi->info("FairAI %s: %s takes creatures offered at object %d/%d (army %llu -> %llu)", me.toString(), down->getNameTranslated(), up->ID.getNum(),
			up->subID.getNum(), static_cast<unsigned long long>(before), static_cast<unsigned long long>(down->getArmyStrength()));
}

void AdventureAI::updateThreats()
{
	rememberStaticObjects();
	threats.clear();
	const auto known = perception.knownObjects();
	if((params.heroModel || params.leaderFocus) && guildDay != today)
	{
		// the thieves' guild in our tavern: the other players' best heroes, with their skills from two taverns on
		guildDay = today;
		const GuildInfo guild = perception.thievesGuild();
		for(const auto & [color, shown] : guild.bestHero)
		{
			if(shown.skills && isEnemy(color))
				noteHeroSkills(shown.hero, *shown.skills);
		}
		guildTownPlace = guild.townPlace;
		guildBestHero.clear();
		for(const auto & [color, shown] : guild.bestHero)
			guildBestHero[color] = shown.hero.getNum();
	}
	{
		// Battles against enemy heroes since the last look: an army we destroyed is no opposition any
		// more. (Its last sighting used to count for three weeks, growing by 3 % a day - after the
		// decisive battle the enemy looked stronger than before it, and the campaign never began.)
		std::vector<BattleOutcome> outcomes;
		{
			std::unique_lock lock(intelMutex);
			outcomes.swap(pendingOutcomes);
		}
		for(const auto & outcome : outcomes)
		{
			auto seen = enemySightings.find(outcome.hero);
			if(outcome.ownHero >= 0 && outcome.ownStrength > 0 && outcome.enemyStrength > 0)
			{
				// (calibration) the battle as the hero model saw it before it was fought - our hero's
				// factor as last looked at, theirs as we gave it at the last sighting - and how it ended
				auto mine = ownFactorSeen.find(outcome.ownHero);
				const double ownFactor = mine != ownFactorSeen.end() ? mine->second : -1;
				const double theirFactor = seen != enemySightings.end() && seen->second.factor > 0 ? seen->second.factor : -1;
				const double theirLost = 1.0 - std::clamp(outcome.remainingShare, 0.0, 1.0);
				int64_t modelDistance = -1;
				int64_t sightingAge = -1;
				if(!outcome.weAttack)
				{
					if(auto mineSeen = threatDistanceSeen.find(outcome.ownHero); mineSeen != threatDistanceSeen.end())
						if(auto it = mineSeen->second.find(outcome.hero); it != mineSeen->second.end())
						{
							modelDistance = it->second.first;
							sightingAge = it->second.second;
						}
				}
				fightNotes.push_back({static_cast<int64_t>(outcome.day), outcome.weAttack ? 1 : 0, outcome.siege ? 1 : 0,
					static_cast<int64_t>(outcome.ownStrength), static_cast<int64_t>(std::lround(ownFactor * 100)),
					static_cast<int64_t>(outcome.enemyStrength), static_cast<int64_t>(std::lround(theirFactor * 100)),
					outcome.gone ? 1 : 0, static_cast<int64_t>(std::lround(outcome.ownLostShare * 100)), static_cast<int64_t>(std::lround(theirLost * 100)),
					modelDistance, sightingAge,
					seen != enemySightings.end() && seen->second.army > 0 ? static_cast<int64_t>(seen->second.army) : -1});
				if((params.threatReach || params.race) && !outcome.weAttack && modelDistance >= 0 && modelDistance < 9999 && sightingAge == 0)
					learnReach(outcome.hero, modelDistance / 10.0, "attacked us from");
				const HeroTypeID type(outcome.hero);
				const std::string reach = outcome.weAttack ? std::string() : (modelDistance < 0 ? std::string("; it was not among the threats we knew")
					: boost::str(boost::format("; our reach model had it %.1f tiles away (sighting %d day(s) old)") % (modelDistance / 10.0) % sightingAge));
				logAi->info("FairAI %s day %d: hero battle on day %d (%s%s) against %s: our %.0f x %.2f, their %.0f x %.2f - model ratio %.2f - %s, we lost %.0f %%, they %.0f %%%s",
					me.toString(), today, outcome.day, outcome.weAttack ? "we attack" : "we are attacked", outcome.siege ? ", at the walls" : "",
					type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?"),
					outcome.ownStrength, ownFactor, outcome.enemyStrength, theirFactor,
					ownFactor > 0 && theirFactor > 0 ? outcome.ownStrength * ownFactor / (outcome.enemyStrength * theirFactor) : -1.0,
					outcome.gone ? "won" : "lost", outcome.ownLostShare * 100, theirLost * 100, reach);
			}
			if(outcome.gone)
			{
				double strongest = 0;
				for(const auto & [type, sighting] : enemySightings)
					if(today - sighting.day <= 21)
						strongest = std::max(strongest, sighting.strength);
				// the strongest enemy army we knew of (or close to it), and no skirmish: the way is open
				// (a hero that came out of the fog has no sighting: its army as counted in the battle, without the hero's worth)
				const bool wasMain = seen != enemySightings.end() ? seen->second.strength >= 0.7 * strongest : outcome.enemyStrength >= 0.5 * strongest;
				if(wasMain && outcome.enemyStrength >= 0.2 * outcome.ownStrength && outcome.enemyStrength >= 20000)
				{
					decisiveVictoryDay = today;
					logAi->info("FairAI %s day %d: decisive victory - the strongest enemy army we knew of (%.0f) is beaten", me.toString(), today, outcome.enemyStrength);
				}
				defeatedDay[outcome.hero] = today;
				if(seen != enemySightings.end())
					enemySightings.erase(seen);
			}
			else if(seen != enemySightings.end())
			{
				seen->second.day = today;
				seen->second.strength *= std::clamp(outcome.remainingShare, 0.0, 1.0);
				if(outcome.pos.x >= 0)
					seen->second.pos = outcome.pos;
			}
			else
			{
				// it came out of the fog and beat one of our armies: now we know it (its hero's worth unknown: a usual one)
				enemySightings[outcome.hero] = Sighting{today, outcome.enemyStrength * std::clamp(outcome.remainingShare, 0.0, 1.0) * 1.3, outcome.pos};
			}
		}
	}
	for(const auto & [id, object] : known)
	{
		if(object.type != Obj::HERO || !isEnemy(object.owner) || !object.army)
			continue;
		const int age = today - object.lastSeenDay;
		if(age > 3)
			continue;
		// a memory of a hero we have beaten since (its tile is hidden, so the record stayed)
		if(auto beaten = defeatedDay.find(object.subtype.getNum()); beaten != defeatedDay.end() && beaten->second >= object.lastSeenDay && !object.visibleNow)
			continue;
		Threat t;
		t.pos = object.visitablePos;
		const double factor = heroFactor(object);
		t.strength = observedDanger(object) * factor * (1.0 + params.threatGrowth * age);
		if(age == 0 && (params.threatReach || params.race))
		{
			// seen yesterday and today: it has walked the way between in one day (the enemy moves once between our turns)
			auto previous = enemySightings.find(object.subtype.getNum());
			if(previous != enemySightings.end() && previous->second.day == today - 1 && previous->second.pos.x >= 0 && previous->second.pos != object.visitablePos)
			{
				const double moved = enemyDistance(id, previous->second.pos, observedDanger(object) * factor, object.visitablePos, 45.0);
				if(std::isfinite(moved))
					learnReach(object.subtype.getNum(), moved, "moved");
			}
		}
		if(age == 0 && params.enemyMobility)
		{
			// (enemyMobility) owner's rule of 7.12.2026: which enemy heroes have Town Portal, Dimension Door or Fly is
			// remembered - by what we saw them do: further in a day than any march, or into a town of their own from
			// far off where no way leads
			auto previous = enemySightings.find(object.subtype.getNum());
			// (both sightings on land and on the same level: a boat trip or a way underground explains a long way, too)
			const TerrainTile * fromTile = previous != enemySightings.end() && previous->second.pos.x >= 0 ? cb->getTile(previous->second.pos, false) : nullptr;
			const TerrainTile * toTile = cb->getTile(object.visitablePos, false);
			if(fromTile && toTile && !fromTile->isWater() && !toTile->isWater() && today - previous->second.day <= 2
				&& previous->second.pos != object.visitablePos && previous->second.pos.z == object.visitablePos.z)
			{
				const int days = std::max(1, today - previous->second.day);
				const int3 from = previous->second.pos;
				const double straight = from.dist2d(object.visitablePos);
				const double walk = enemyDistance(id, from, observedDanger(object) * factor, object.visitablePos, 45.0 * days);
				// no way we know of explains it: none at all within 45 tiles a day, or one more than twice as long as the straight line
				const bool unexplained = !std::isfinite(walk) || walk > 2.0 * straight + 10.0;
				// water on the straight line: it may have sailed (a boat goes 15 to 30 tiles a day)
				bool waterBetween = false;
				const int steps = static_cast<int>(std::ceil(straight));
				for(int s = 1; s < steps && !waterBetween; ++s)
				{
					const double f = static_cast<double>(s) / steps;
					const int3 p(from.x + static_cast<int>(std::lround((object.visitablePos.x - from.x) * f)),
						from.y + static_cast<int>(std::lround((object.visitablePos.y - from.y) * f)), from.z);
					const TerrainTile * t = cb->getTile(p, false);
					waterBetween = t && t->isWater();
				}
				// a teleporter near where it stood: it may have gone through
				bool teleporterNear = false;
				bool inOwnTown = false;
				for(const auto & [otherId, other] : known)
				{
					inOwnTown = inOwnTown || (other.type == Obj::TOWN && other.owner == object.owner && other.visitablePos == object.visitablePos);
					teleporterNear = teleporterNear || (teleportChannels.count(otherId) && other.visitablePos.z == from.z && other.visitablePos.dist2d(from) <= 30.0 * days);
				}
				const bool portal = inOwnTown && unexplained && !teleporterNear && straight > (waterBetween ? 30.0 : 15.0) * days;
				const bool jump = !portal && !inOwnTown && unexplained && !teleporterNear && !waterBetween && straight > 6.0 * days;
				if(portal || jump)
				{
					auto & mobile = mobileHeroes[object.subtype.getNum()];
					if(mobile.first < 0 || mobile.first == 0)
					{
						const HeroTypeID type(object.subtype.getNum());
						logAi->info("FairAI %s day %d: %s went from %s to %s in %d day(s) - %s: we count on it from now on", me.toString(), today,
							type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?"), previous->second.pos.toString(),
							object.visitablePos.toString(), days, portal ? "Town Portal (it can start from any town of its owner)" : "Dimension Door or Fly (it reaches half again as far)");
					}
					mobile.first = today;
					mobile.second = mobile.second || portal;
				}
			}
		}
		if(age == 0)
		{
			enemySightings[object.subtype.getNum()] = Sighting{today, observedDanger(object) * factor, object.visitablePos, observedDanger(object), factor};
			std::unique_lock lock(intelMutex);
			heroFirstSeen.emplace(object.subtype.getNum(), today);
		}
		t.reach = reachEstimate(object);
		t.reachFull = params.wardens > 0 ? std::max(t.reach, reachEstimate(object, true)) : t.reach;
		t.radius = t.reach * (1 + 0.5 * age);
		t.age = age;
		t.hero = id;
		if(params.enemyMobility)
		{
			if(auto mobile = mobileHeroes.find(object.subtype.getNum()); mobile != mobileHeroes.end())
			{
				if(mobile->second.second)
				{
					for(const auto & [otherId, other] : known)
						if(other.type == Obj::TOWN && other.owner == object.owner)
							t.portalFrom.push_back(other.visitablePos);
				}
				else
				{
					t.jumps = true;
					t.radius *= 1.5;
					t.reach *= 1.5;
				}
			}
		}
		threats.push_back(t);
	}
	// the opposition we know of: enemy heroes seen in the last three weeks (they grow meanwhile), guards on the map
	oppositionHeroes = 0;
	oppositionHero = -1;
	for(const auto & [type, seen] : enemySightings)
	{
		if(today - seen.day <= 21 && seen.strength * (1.0 + 0.03 * (today - seen.day)) > oppositionHeroes)
		{
			oppositionHeroes = seen.strength * (1.0 + 0.03 * (today - seen.day));
			oppositionHero = type;
		}
	}
	hiddenMain = 0;
	for(const auto & [type, seen] : enemySightings)
	{
		if(seen.day != today && today - seen.day <= 21)
			hiddenMain = std::max(hiddenMain, seen.strength * (1.0 + 0.03 * (today - seen.day)));
	}
	ambushTowns.clear();
	oppositionGuards = 0;
	std::map<PlayerColor, int> townsKnown;
	for(const auto & [id, object] : known)
	{
		if(object.type == Obj::TOWN && isEnemy(object.owner))
			ambushTowns.push_back(object.visitablePos);
		if(object.type == Obj::MONSTER && object.army)
			oppositionGuards = std::max(oppositionGuards, observedDanger(object));
		if(object.type == Obj::TOWN && object.owner.isValidPlayer())
			++townsKnown[object.owner];
		if(contactDay < 0 && (object.type == Obj::TOWN || object.type == Obj::HERO) && isEnemy(object.owner))
			contactDay = today; // the first enemy hero or town we get to see
		if((object.type == Obj::TOWN || object.type == Obj::HERO) && isEnemy(object.owner))
		{
			std::unique_lock lock(intelMutex);
			playerContact.emplace(object.owner.getNum(), today);
		}
	}
	// Campaign: our main hero is clearly the strongest force we know of - time to end the game. On at
	// campaignEdge times the strongest enemy hero seen in the last three weeks, off again well below
	// that. "Know of" must include each enemy's best hero (the thieves' guild shows who that is):
	// while we have not seen it for four weeks we do not know their main army, and marching out
	// against scouts only is how a main hero gets caught in the open.
	{
		const CGHeroInstance * leader = ownHero(mainHero);
		const bool before = campaignMode;
		bool mainsSeen = oppositionHeroes > 0;
		bool guildKnown = false;
		for(const auto & [color, type] : guildBestHero)
		{
			if(color == me || !isEnemy(color) || cb->getPlayerStatus(color, false) != EPlayerStatus::INGAME)
				continue;
			guildKnown = true;
			auto seen = enemySightings.find(type);
			auto beaten = defeatedDay.find(type);
			if(beaten != defeatedDay.end() && today - beaten->second <= 28)
				continue; // we know where that army is: we destroyed it
			if(seen == enemySightings.end() || today - seen->second.day > 28)
				mainsSeen = false;
		}
		// pursuit: for three weeks after beating the enemy's main army nothing more needs to be seen
		const bool pursuit = decisiveVictoryDay > 0 && today - decisiveVictoryDay <= 21;
		// no tavern, no guild: at least something of weight must have shown itself
		if(!guildKnown && leader && oppositionHeroes < 0.25 * fieldStrength(leader))
			mainsSeen = false;
		oppositionKnown = mainsSeen || pursuit; // (secondArmy asks the same question)
		// (campaignPrior) The strongest enemy hero we happened to see is a poor measure of what the
		// enemy has: its main army may never have shown itself (a campaign begun at 3.6 times the
		// strongest hero seen ran into an army twice that size). Until proven otherwise the enemy is
		// taken to be as rich as we are, town for town, with half of its army in one hand.
		double reference = oppositionHeroes;
		if(params.campaignPrior && leader)
		{
			double ownTotal = 0;
			for(const auto * hero : perception.ownHeroes())
				ownTotal += static_cast<double>(hero->getArmyStrength());
			for(const auto * town : perception.ownTowns())
				for(const auto & slot : town->Slots())
					ownTotal += stackValue(slot.second.get());
			const int ownTowns = std::max<int>(1, static_cast<int>(perception.ownTowns().size()));
			auto ownPlace = guildTownPlace.find(me);
			double worst = 0;
			for(int c = 0; c < PlayerColor::PLAYER_LIMIT_I; ++c)
			{
				const PlayerColor color(c);
				if(color == me || cb->getPlayerStatus(color, false) != EPlayerStatus::INGAME || !isEnemy(color))
					continue;
				int theirTowns = std::max(1, townsKnown[color]);
				auto place = guildTownPlace.find(color);
				if(place != guildTownPlace.end() && ownPlace != guildTownPlace.end())
				{
					if(place->second < ownPlace->second)
						theirTowns = std::max(theirTowns, ownTowns + 1);
					else if(place->second == ownPlace->second)
						theirTowns = std::max(theirTowns, ownTowns);
				}
				else
					theirTowns = std::max(theirTowns, ownTowns); // no guild: no reason to think them poorer
				worst = std::max(worst, std::clamp(static_cast<double>(theirTowns) / ownTowns, 0.25, 2.0));
			}
			const double leaderFactor = fieldStrength(leader) / std::max(1.0, static_cast<double>(leader->getArmyStrength()));
			reference = std::max(reference, 0.5 * ownTotal * leaderFactor * worst);
		}
		if(!params.leaderFocus || !leader || today < 21 || (oppositionHeroes <= 0 && !pursuit))
			campaignMode = false;
		else
		{
			const double edge = reference > 0 ? fieldStrength(leader) / reference : 1e9;
			if(edge >= params.campaignEdge && (mainsSeen || pursuit))
				campaignMode = true;
			else if(edge < 0.65 * params.campaignEdge)
				campaignMode = false;
		}
		if(before != campaignMode)
			logAi->info("FairAI %s day %d: campaign %s (main hero %.0f, strongest enemy hero seen lately %.0f, measured against %.0f, their best heroes seen: %s%s)", me.toString(), today,
				campaignMode ? "on" : "off", fieldStrength(leader), oppositionHeroes, reference, mainsSeen ? "yes" : "no", pursuit ? ", in pursuit after a decisive victory" : "");
		// On campaign the hero does not walk home for a trickle. But what has grown at home to a good
		// part of its own army is what decides the war (a campaign fought with half of our troops,
		// the other half waiting in the towns, was how games were lost): fetch it, then march again.
		const bool refillBefore = refillMode;
		// (townWorth: the main hero goes for towns on any day, so the troops at home interrupt it on any day)
		if((campaignMode || (params.townWorth && today >= 21)) && leader && params.refillShare > 0)
		{
			double stock = 0;
			for(const auto * town : perception.ownTowns())
				stock += townTroops(town, leader);
			const double army = std::max(1.0, static_cast<double>(leader->getArmyStrength()));
			if(stock >= params.refillShare * army)
				refillMode = true;
			else if(stock < 0.4 * params.refillShare * army)
				refillMode = false;
			if(refillBefore != refillMode)
				logAi->info("FairAI %s day %d: campaign %s (troops waiting in our towns %.0f, main hero's army %.0f)", me.toString(), today,
					refillMode ? "interrupted to fetch troops" : "resumed", stock, army);
		}
		else
			refillMode = false;
		// (muster) What waits in one town and is worth a good part of the leader's army is fetched by
		// the leader, however far that town is. The leader looks four days ahead and the capital is
		// further from the middle of the game on; in games played to the end 60 to 80 % of our army
		// stood in garrisons from then on, and games were lost with more troops than the enemy had.
		const ObjectInstanceID musterBefore = musterTown;
		musterTown = ObjectInstanceID();
		musterUrgent = false;
		if(params.muster && leader && today >= 14)
		{
			const double army = std::max(1.0, static_cast<double>(leader->getArmyStrength()));
			const double share = (campaignMode ? 2.0 : 1.0) * params.musterShare;
			auto stockOf = [&](const CGTownInstance * town)
			{
				double stock = townTroops(town, leader);
				if(auto left = townLeftover.find(town->id); left != townLeftover.end() && params.antiOscillation)
					stock = std::max(0.0, stock - left->second);
				return stock;
			};
			// (what a courier is bringing is not fetched; the town the leader stands in needs no march)
			auto open = [&](const CGTownInstance * town)
			{
				return leader->getVisitedTown() != town && !(supply && !supply->returning && !supply->waiting && supply->town == town->id);
			};
			const CGTownInstance * chosen = nullptr;
			double chosenStock = 0;
			// the town the leader is already marching to stays its goal down to half the bar - whatever
			// has grown elsewhere meanwhile (two towns whose stocks overtook each other had the leader
			// turn round every other day)
			for(const auto * town : perception.ownTowns())
			{
				if(town->id != musterBefore || !open(town))
					continue;
				const double stock = stockOf(town);
				if(stock >= 0.5 * share * army)
				{
					chosen = town;
					chosenStock = stock;
				}
			}
			if(!chosen)
			{
				// else the largest stock that lies beyond the days the leader looks ahead anyway (a town
				// within them is judged as ever) and that it has a way to
				std::vector<std::pair<double, const CGTownInstance *>> candidates;
				for(const auto * town : perception.ownTowns())
				{
					if(!open(town))
						continue;
					const double stock = stockOf(town);
					if(stock >= share * army)
						candidates.emplace_back(stock, town);
				}
				if(!candidates.empty())
				{
					std::sort(candidates.begin(), candidates.end(), [](const auto & a, const auto & b) { return a.first > b.first; });
					auto way = computePaths(leader, false, 30);
					for(const auto & [stock, town] : candidates)
					{
						const CGPathNode * node = way->getPathInfo(town->visitablePos());
						if(!node || !node->reachable() || node->turns <= std::max(params.maxTravelTurns, params.mainHorizon))
							continue;
						chosen = town;
						chosenStock = stock;
						break;
					}
				}
			}
			if(chosen)
			{
				musterTown = chosen->id;
				musterUrgent = chosenStock >= 2.0 * share * army;
			}
			if(musterTown != musterBefore)
			{
				if(chosen)
				{
					logAi->info("FairAI %s day %d: muster - %.0f wait in %s, the main hero leads %.0f: it goes there for them%s", me.toString(), today, chosenStock,
						chosen->getNameTranslated(), army, musterUrgent ? " and leaves everything else" : "");
					if(statsFile)
						stats[phaseOf(today)]["fetchFar"] += 1;
				}
				else
					logAi->info("FairAI %s day %d: muster over", me.toString(), today);
			}
		}
	}
	// Does an enemy still have towns we have not found? Every enemy in the game has at least one
	// (or is about to drop out); the thieves' guild ranks the players by their number of towns.
	huntWanted = false;
	int deficit = 0;
	const int myTowns = static_cast<int>(perception.ownTowns().size());
	auto myPlace = guildTownPlace.find(me);
	for(int c = 0; c < PlayerColor::PLAYER_LIMIT_I; ++c)
	{
		const PlayerColor color(c);
		if(color == me || cb->getPlayerStatus(color, false) != EPlayerStatus::INGAME || !isEnemy(color))
			continue;
		int expected = 1;
		auto place = guildTownPlace.find(color);
		if(place != guildTownPlace.end() && myPlace != guildTownPlace.end())
		{
			if(place->second < myPlace->second)
				expected = myTowns + 1;
			else if(place->second == myPlace->second)
				expected = std::max(1, myTowns);
		}
		if(townsKnown[color] < expected)
			huntWanted = true;
		deficit = std::max(deficit, std::max(townsKnown[color], place != guildTownPlace.end() && myPlace != guildTownPlace.end() && place->second < myPlace->second ? myTowns + 1 : 0) - myTowns);
	}
	townDeficit = deficit;
	// Test hook for the arena (FAI_TEST_PURSUER=<day>): from that day on, whenever a Sanctuary lies
	// within today's march of the main hero, an army five times its strength stands next to it. Rare
	// situations cannot be checked by counting wins; this one is staged and read in the log.
	if(const char * test = std::getenv("FAI_TEST_PURSUER"))
	{
		const CGHeroInstance * leader = ownHero(mainHero);
		if(leader && today >= std::atoi(test) && !sanctuaries.empty())
		{
			auto paths = computePaths(leader, false);
			bool townToday = false; // a town of ours within today's march is the better shelter: not the case to stage
			for(const auto * town : perception.ownTowns())
			{
				const CGPathNode * home = paths->getPathInfo(town->visitablePos());
				townToday = townToday || (home && home->reachable() && home->turns == 0);
			}
			for(const int3 & tile : sanctuaries)
			{
				const CGPathNode * node = paths->getPathInfo(tile);
				if(townToday || !node || !node->reachable() || node->turns > 0)
					continue;
				Threat staged;
				staged.pos = leader->visitablePos();
				staged.strength = 5.0 * fieldStrength(leader) + 1000;
				staged.radius = 40;
				staged.reach = 40;
				staged.hero = ObjectInstanceID(1000000); // nobody's: a threat without a hero is skipped
				threats.push_back(staged);
				logAi->info("FairAI %s day %d: TEST a pursuer of %.0f stands next to %s at %s; Sanctuary at %s is %.2f days away", me.toString(), today,
					staged.strength, leader->getNameTranslated(), staged.pos.toString(), tile.toString(), node->cost);
				break;
			}
		}
	}
}

void AdventureAI::noteHeroSkills(HeroTypeID hero, const std::array<int, 4> & skills)
{
	if(!hero.hasValue())
		return;
	std::unique_lock lock(intelMutex);
	HeroIntel & intel = heroIntel[hero.getNum()];
	intel.day = cb->getDate(Date::DAY);
	for(size_t i = 0; i < 4; ++i)
		intel.skills[i] = skills[i];
}

std::array<double, 4> AdventureAI::heroSkillsEstimate(const ObservedObject & hero) const
{
	const HeroTypeID type(hero.subtype.getNum());
	const CHero * heroType = type.hasValue() ? type.toHeroType() : nullptr;
	const CHeroClass * heroClass = heroType ? heroType->heroClass : nullptr;

	// How much of a main hero is it? Judged by the army it leads against our biggest.
	double ownBest = 1;
	for(const auto * own : perception.ownHeroes())
		ownBest = std::max(ownBest, static_cast<double>(own->getArmyStrength()));
	const double army = hero.army ? static_cast<double>(hero.army->expectedStrength()) : 0.0;
	const double weight = std::clamp(army / (0.5 * ownBest), 0.25, 1.0);

	// What `levels` level-ups add: the class decides where the points go; a hero that fights its way
	// across the map also collects skill points at map objects and wears artifacts.
	auto grow = [&](std::array<double, 4> & skills, double fromLevel, double levels)
	{
		for(size_t i = 0; i < 4; ++i)
		{
			double perLevel = 0.25;
			if(heroClass && heroClass->primarySkillLowLevel.size() >= 4 && heroClass->primarySkillHighLevel.size() >= 4)
			{
				const double low = std::clamp(10.0 - fromLevel, 0.0, levels); // levels gained below level 10
				perLevel = levels > 0 ? (low * heroClass->primarySkillLowLevel[i] + (levels - low) * heroClass->primarySkillHighLevel[i]) / (100.0 * levels) : 0.0;
			}
			skills[i] += levels * (perLevel + 0.2 * weight);
		}
	};

	std::array<double, 4> skills{};
	if(hero.heroSkills)
	{
		for(size_t i = 0; i < 4; ++i)
			skills[i] = (*hero.heroSkills)[i];
		return skills;
	}
	{
		std::unique_lock lock(intelMutex);
		auto intel = heroIntel.find(hero.subtype.getNum());
		if(intel != heroIntel.end() && intel->second.day >= 0)
		{
			// shown to us before: it has grown since (main heroes gain a level every four to five days)
			skills = intel->second.skills;
			const double level = 1.0 + weight * intel->second.day / 5.5;
			grow(skills, level, weight * std::max(0, today - intel->second.day) / 5.5);
			return skills;
		}
	}
	if(heroClass && heroClass->primarySkillInitial.size() >= 4)
		for(size_t i = 0; i < 4; ++i)
			skills[i] = heroClass->primarySkillInitial[i];
	// (freshHeroes) Since when has it been growing? A hero that shows up long after we met its owner
	// is one hired lately - the enemy hands the armies of its fallen leaders to new heroes. Not so the
	// one the thieves' guild names as the owner's best, and not the heroes of the first two weeks of
	// contact: those may have been at it since day 1.
	int since = 1;
	if(params.freshHeroes)
	{
		std::unique_lock lock(intelMutex);
		auto first = heroFirstSeen.find(hero.subtype.getNum());
		auto contact = playerContact.find(hero.owner.getNum());
		const int firstDay = first != heroFirstSeen.end() ? first->second : today;
		const int contactDay = contact != playerContact.end() ? contact->second : today;
		auto best = guildBestHero.find(hero.owner);
		const bool named = best != guildBestHero.end() && best->second == hero.subtype.getNum();
		if(firstDay - contactDay > 14 && !named)
			since = std::max(1, firstDay - 14);
	}
	grow(skills, 1.0, std::min(25.0, weight * (today - since + 1) / 5.5));
	return skills;
}

double AdventureAI::heroFactor(const ObservedObject & hero) const
{
	if(!params.heroModel)
		return params.enemyHeroFactor;
	// Attack and defence only. In 266 logged open-field battles against Nullkiller2 the ratio
	// own army / (enemy army x this factor of the enemy hero) told the outcome: from 1.3 on every
	// battle was won, around 1.0 it was a coin flip; spell power and knowledge added nothing to that.
	const auto skills = heroSkillsEstimate(hero);
	double factor = std::sqrt((1.0 + 0.05 * skills[0]) * (1.0 + 0.05 * skills[1]));

	// What every player knows of a hero by its face: the skills it starts with and its specialty.
	// A hero keeps raising the skills it starts with; an offence or armourer specialist (Crag Hack,
	// Tazar ...) gains a twentieth of the skill's effect with every level - the outliers of the log.
	const HeroTypeID type(hero.subtype.getNum());
	const CHero * heroType = type.hasValue() ? type.toHeroType() : nullptr;
	if(heroType)
	{
		double initial = 0;
		if(heroType->heroClass && heroType->heroClass->primarySkillInitial.size() >= 4)
			for(int v : heroType->heroClass->primarySkillInitial)
				initial += v;
		// level: every level-up gives one skill point; about a fifth more comes from the map
		const double level = std::clamp(1.0 + (skills[0] + skills[1] + skills[2] + skills[3] - initial) / 1.2, 1.0, 40.0);
		double melee = 0;
		double armour = 0;
		for(const auto & [skill, mastery] : heroType->secSkillsInit)
		{
			const CSkill * info = skill.toSkill();
			if(!info)
				continue;
			const int reached = level >= 6 ? 3 : std::clamp<int>(mastery, 1, 3);
			for(const auto & effect : info->at(reached).effects)
			{
				if(effect->type == BonusType::PERCENTAGE_DAMAGE_BOOST && effect->subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeMelee))
					melee += effect->val / 100.0;
				else if(effect->type == BonusType::GENERAL_DAMAGE_REDUCTION)
					armour += effect->val / 100.0;
			}
		}
		for(const auto & bonus : heroType->specialty)
		{
			if(bonus->type == BonusType::PERCENTAGE_DAMAGE_BOOST && bonus->subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeMelee))
				melee *= 1.0 + bonus->val / 100.0 * level;
			else if(bonus->type == BonusType::GENERAL_DAMAGE_REDUCTION)
				armour *= 1.0 + bonus->val / 100.0 * level;
		}
		factor *= std::sqrt((1.0 + melee) / std::max(0.3, 1.0 - armour));
	}
	// Magic we have seen this hero cast. In the early battles of the log spells decided nothing; late
	// in a game a hero that slows or hastens a whole army at once (a master of the school) wins
	// battles its numbers would lose: 346k of ours were destroyed by 205k under a mass Slow.
	{
		std::unique_lock lock(intelMutex);
		auto known = heroIntel.find(hero.subtype.getNum());
		if(known != heroIntel.end())
			factor *= params.magicWorth ? magicWorthOf(known->second, skills) : known->second.magic;
	}
	return factor;
}

std::string AdventureAI::describeEstimate(HeroTypeID hero) const
{
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type != Obj::HERO || object.subtype.getNum() != hero.getNum() || !object.army)
			continue;
		const auto skills = heroSkillsEstimate(object);
		return boost::str(boost::format("estimated army %.0f (seen day %d), attack %.1f defence %.1f power %.1f knowledge %.1f, hero factor %.2f")
			% observedDanger(object) % object.lastSeenDay % skills[0] % skills[1] % skills[2] % skills[3] % heroFactor(object));
	}
	return "never seen on the map";
}

double AdventureAI::magicWorthOf(const HeroIntel & intel, const std::array<double, 4> & skills) const
{
	// Measured in staged battles against BattleAI, the combat AI of Nullkiller2 (arena/magic_calib.py):
	// by how much our army must grow to keep winning half of the battles when the enemy hero has the
	// spell. Spells on a whole army count for little, damage for what it takes off our army.
	double worth = 1.0;
	if(intel.massSpeed || intel.massOther)
		worth = 1.05;
	if(intel.raises)
		worth = std::max(worth, 1.15);
	if(intel.blinds)
		worth = std::max(worth, 1.2);
	if(!intel.damageSpells.empty())
	{
		// the damage it can cast in a battle - its best spell we know of, at the power and with the
		// spell points we estimate, five rounds at most - against the health of our main army
		const int power = std::max(1, static_cast<int>(std::lround(skills[2])));
		const double mana = 10.0 * std::max(1.0, skills[3]);
		double damage = 0;
		for(int id : intel.damageSpells)
		{
			const CSpell * spell = SpellID(id).toSpell();
			if(!spell)
				continue;
			const auto & info = spell->getLevelInfo(1);
			double perCast = static_cast<double>(spell->calculateRawEffectValue(1, power, 1));
			// a chain goes on at half strength each time, a blast or a whole-field spell hits about two stacks
			for(const auto & [name, node] : info.battleEffects.Struct())
			{
				if(node["chainLength"].Integer() > 1)
					perCast *= 1.9;
			}
			if(info.range.empty() || info.range.size() > 1)
				perCast *= 1.5;
			const int cost = std::max(1, spell->getCost(1));
			damage = std::max(damage, perCast * std::min(5.0, std::floor(mana / cost)));
		}
		double health = 0;
		if(const CGHeroInstance * leader = ownHero(mainHero))
		{
			for(const auto & [slot, stack] : leader->Slots())
			{
				if(stack && stack->getCreature())
					health += static_cast<double>(stack->getCount()) * stack->getCreature()->getMaxHealth();
			}
		}
		if(health > 0)
			worth = std::max(worth, 1.0 + 0.7 * std::min(1.0, damage / health));
	}
	return worth;
}

void AdventureAI::noteBattleOutcome(HeroTypeID hero, bool gone, double remainingShare, double ownStrength, double enemyStrength, const int3 & pos,
	int ownHero, bool weAttack, bool siege, double ownLostShare, int day)
{
	if(!hero.hasValue())
		return;
	std::unique_lock lock(intelMutex);
	pendingOutcomes.push_back(BattleOutcome{hero.getNum(), gone, remainingShare, ownStrength, enemyStrength, pos, ownHero, weAttack, siege, ownLostShare, day});
}

double AdventureAI::outmatchedBy(const CGHeroInstance * hero) const
{
	// Whenever the enemy attacked our biggest army it won: it comes only when it is the stronger, and
	// it comes unseen (out of unexplored land, through a portal). What we can know: an army stronger
	// than ours has shown itself on our side of the map in the last days, or has beaten one of ours
	// there. Until it is seen no more, or we have outgrown it, the main hero sleeps behind walls.
	// (lastStand) With one town left the same holds wherever that army was seen: it will come for the
	// town, and without a town the game is over in seven days. The last town is not left to it.
	// "Last" town: we have held more (level 1), or four weeks have passed (level 2) - not the one town
	// everybody starts with, where every stronger hero that walks by would keep ours at home.
	// (test) FAI_TEST_LASTSTAND=2: whatever we hold counts as our last town
	static const bool stagedLast = std::getenv("FAI_TEST_LASTSTAND") != nullptr && std::string(std::getenv("FAI_TEST_LASTSTAND")) == "2";
	const bool lastTown = params.lastStand && ((perception.ownTowns().size() == 1 && (townsPeak >= 2 || (params.lastStand >= 2 && today > 28))) || (stagedLast && !perception.ownTowns().empty()));
	if((!params.fortress && !lastTown) || !hero)
		return 0;
	const double own = fieldStrength(hero);
	const int3 here = hero->visitablePos();
	double worst = 0;
	for(const auto & [type, seen] : enemySightings)
	{
		const int age = today - seen.day;
		if(age > params.fortressDays || (seen.pos.x < 0 && !lastTown))
			continue;
		const double strength = seen.strength * (1.0 + 0.03 * age);
		if(strength <= params.fortressRatio * own || strength <= worst)
			continue;
		bool near = lastTown || seen.pos.dist2d(here) <= params.fortressRadius;
		for(const auto * town : perception.ownTowns())
			near = near || town->visitablePos().dist2d(seen.pos) <= params.fortressRadius;
		if(near)
			worst = strength;
	}
	return worst;
}

void AdventureAI::noteHeroSpell(HeroTypeID hero, SpellID spell, int affected)
{
	if(!hero.hasValue() || !spell.hasValue())
		return;
	{
		std::unique_lock lock(intelMutex);
		HeroIntel & seen = heroIntel[hero.getNum()];
		const auto * info = spell.toSpell();
		if(info && info->isDamage())
			seen.damageSpells.insert(spell.getNum());
		else if(spell == SpellID::BLIND)
			seen.blinds = true;
		else if(spell == SpellID::RESURRECTION || spell == SpellID::ANIMATE_DEAD)
			seen.raises = true;
		else if(affected >= 4 && (spell == SpellID::SLOW || spell == SpellID::HASTE))
			seen.massSpeed = true;
		else if(affected >= 4)
			seen.massOther = true;
	}
	double magic = 1.0;
	if(spell == SpellID::SLOW || spell == SpellID::HASTE)
		magic = affected >= 4 ? (spell == SpellID::SLOW ? 1.6 : 1.4) : 1.1;
	else if(spell == SpellID::BLIND || spell == SpellID::BERSERK || spell == SpellID::HYPNOTIZE || spell == SpellID::FORGETFULNESS)
		magic = affected >= 4 ? 1.6 : 1.15;
	else if(spell == SpellID::IMPLOSION || spell == SpellID::CHAIN_LIGHTNING || spell == SpellID::METEOR_SHOWER || spell == SpellID::ARMAGEDDON
		|| spell == SpellID::RESURRECTION || spell == SpellID::ANIMATE_DEAD || spell == SpellID::CLONE)
		magic = 1.4;
	else if(affected >= 4)
		magic = 1.15; // a mass blessing or curse
	if(magic <= 1.0)
		return;
	std::unique_lock lock(intelMutex);
	HeroIntel & intel = heroIntel[hero.getNum()];
	if(magic > intel.magic)
	{
		logAi->info("FairAI %s: enemy hero %s casts %s on %d units - counted as %.2f times its strength from now on", me.toString(),
			hero.toHeroType() ? hero.toHeroType()->getNameTranslated() : std::string("?"), spell.toSpell()->getNameTranslated(), affected, magic);
		intel.magic = magic;
	}
}

double AdventureAI::heroFightLoss(const CGHeroInstance * hero, const ObservedObject & enemy, double * shareOut) const
{
	if(shareOut)
		*shareOut = -1.0; // (its army unknown: nothing to say)
	if(!hero || !enemy.army || enemy.army->units.empty() || hero->stacksCount() == 0)
		return -1;
	const auto skills = heroSkillsEstimate(enemy);
	const int attack = static_cast<int>(std::lround(skills[0]));
	const int defence = static_cast<int>(std::lround(skills[1]));
	// the enemy casts every round and ours does too: what counts is who is the better mage
	const double magic = std::clamp(std::sqrt((1.0 + 0.05 * skills[2]) * (1.0 + 0.05 * skills[3])) / std::max(1.0, hero->getMagicStrength()), 0.8, 1.6);

	// (spellForecast) our damage spells are played, and the enemy's as far as we saw it cast them:
	// with the power we estimate and a full store of spell points
	Combat::HeroSpec ownSpec;
	Combat::HeroSpec enemySpec;
	const Combat::HeroSpec * enemySpells = nullptr;
	if(params.spellForecast)
	{
		std::unique_lock lock(intelMutex);
		auto intel = heroIntel.find(enemy.subtype.getNum());
		if(intel != heroIntel.end() && !intel->second.damageSpells.empty())
		{
			enemySpec.power = std::max(1, static_cast<int>(std::lround(skills[2])));
			enemySpec.mana = 10 * std::max(1, static_cast<int>(std::lround(skills[3])));
			for(int spell : intel->second.damageSpells)
				enemySpec.spells.emplace_back(SpellID(spell), 1);
			enemySpells = &enemySpec;
		}
	}
	const double pointShare = manaPointShare(hero);

	auto simulate = [&](bool upper) -> FightForecast
	{
		FightForecast result;
		std::vector<Combat::StackSpec> stacks;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(stack && stack->getCreature() && stack->getCount() > 0)
				stacks.push_back({stack.get(), stack->getCreature(), stack->getCount(), BattleSide::ATTACKER});
		}
		for(const auto & unit : enemy.army->units)
		{
			if(!unit.creature.hasValue())
				continue;
			const CCreature * type = unit.creature.toCreature();
			const int count = upper ? unit.maxCount : std::max(1, (unit.minCount + unit.maxCount + 1) / 2);
			if(type && count > 0)
				stacks.push_back({type, type, count, BattleSide::DEFENDER, attack, defence});
		}
		try
		{
			const JsonNode & layout = cb->getSettings().getValue(EGameSettings::COMBAT_LAYOUTS)["default"];
			Combat::ForecastOptions casting;
			casting.casters = params.casterForecast != 0; // (casterForecast) faerie dragons in an enemy hero's army cast too
			const Combat::Forecast forecast = Combat::forecastBattle(stacks, BattleSide::ATTACKER, layout, 30, Combat::Stance::CHARGE, ownSpells(hero, ownSpec), enemySpells, casting);
			// against a hero the spell points are well spent: the plan that keeps most of the army
			const int plan = forecast.bestPlan(0);
			result.win = forecast.win(plan);
			result.lossShare = forecast.lossShare(plan);
			result.mana = forecast.manaSpent[plan];
			result.manaShare = pointShare * result.mana;
		}
		catch(const std::exception & e)
		{
			logAi->warn("FairAI %s: battle forecast failed (%s)", me.toString(), e.what());
		}
		return result;
	};
	const FightForecast likely = simulate(false);
	const FightForecast worst = simulate(true);
	if(!likely.win || !worst.win)
	{
		if(shareOut)
			*shareOut = 2.0; // (lost)
		return -1;
	}
	const double share = std::min(1.0, (0.7 * likely.lossShare + 0.3 * worst.lossShare) * magic);
	if(shareOut)
		*shareOut = share;
	logAi->debug("FairAI %s: %s against hero %d: forecast loss %.2f (at most %.2f), enemy attack %d defence %d, magic x%.2f, our spells %d points, its spells known %d", me.toString(),
		hero->getNameTranslated(), enemy.subtype.getNum(), likely.lossShare, worst.lossShare, attack, defence, magic, likely.mana, static_cast<int>(enemySpec.spells.size()));
	// (heroDuel) owner's rule 1 of 5.12.2026: the main hero attacks below 95 per cent of its army
	if(share > (isMain(hero) ? (params.heroDuel ? 0.95 : 0.6) : 0.3))
		return -1;
	return share * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
}

bool AdventureAI::surrenderWorth(int cost, double ownValue, double enemyLoss) const
{
	if(!params.surrender)
		return false;
	// the hero must be hired back from the tavern this week
	bool tavern = false;
	for(const auto * town : perception.ownTowns())
		tavern = tavern || town->hasBuilt(BuildingID::TAVERN);
	const double gold = cb->getResourceAmount(GameResID::GOLD);
	if(!tavern || cost + GameConstants::HERO_GOLD_COST > gold || static_cast<int>(perception.ownHeroes().size()) > params.maxHeroes)
		return false;
	if(params.surrender >= 2)
	{
		// (surrender 2) Buying an army free costs the gold its creatures cost to recruit. That is a
		// good use of gold that lies idle - troops beyond what our dwellings grow - and a bad one of
		// gold the troops waiting in our dwellings need (the first version bought handfuls of
		// creatures free again and again while towns went unbuilt). So: a real army only, paid from
		// what is left once everything that waits at home is paid for, and not twice within three days.
		if(ownValue < params.surrenderMinArmy || cb->getDate(Date::DAY) - lastSurrenderDay.load() < 3)
			return false;
		// The tavern is dealt anew when the week ends, and the army with it: on a week's last day the
		// hero can only come back if our own turn of today is still to come (players move in the
		// order of their colours).
		if((cb->getDate(Date::DAY) - 1) % 7 == 6)
		{
			bool turnToCome = cb->isPlayerMakingTurn(me);
			for(int colour = 0; colour < me.getNum() && !turnToCome; ++colour)
				turnToCome = cb->isPlayerMakingTurn(PlayerColor(colour));
			if(!turnToCome)
				return false;
		}
		if(gold - cost - GameConstants::HERO_GOLD_COST < waitingTroopGold.load())
			return false;
		// the army stays ours, the enemy's hero gets no experience for it, and ours keeps its levels
		return (ownValue - 0.5 * enemyLoss) * params.goldPerArmyValue * economy.armyPremium > (cost + GameConstants::HERO_GOLD_COST) * economy.goldWeight * 0.8;
	}
	// Fighting on costs the army but hurts the enemy; surrendering costs gold. Army counts for more
	// and gold for less when gold piles up (creatures, not gold, are what we lack then).
	const double fightOn = (ownValue - enemyLoss) * params.goldPerArmyValue * economy.armyPremium;
	const double price = (cost + GameConstants::HERO_GOLD_COST) * economy.goldWeight;
	return fightOn > price;
}

bool AdventureAI::mustPickKind(const CGHeroInstance * hero, const ObservedObject & object, const CGObjectInstance * instance) const
{
	const bool main = isMain(hero);
	switch(object.type.toEnum())
	{
	// what is picked up or flagged
	case Obj::RESOURCE: case Obj::TREASURE_CHEST: case Obj::CAMPFIRE: case Obj::ARTIFACT: case Obj::SPELL_SCROLL:
	case Obj::FLOTSAM: case Obj::SEA_CHEST: case Obj::SHIPWRECK_SURVIVOR: case Obj::WAGON: case Obj::LEAN_TO: case Obj::CORPSE:
		return true;
	case Obj::MINE: case Obj::ABANDONED_MINE:
	case Obj::CREATURE_GENERATOR1: case Obj::CREATURE_GENERATOR2: case Obj::CREATURE_GENERATOR3: case Obj::CREATURE_GENERATOR4:
	case Obj::LIGHTHOUSE:
		return object.owner != me;
	// weekly producers: not visited this week (the value says so)
	case Obj::WINDMILL: case Obj::WATER_WHEEL: case Obj::MYSTICAL_GARDEN:
		return true;
	// not visited yet
	case Obj::OBELISK:
		return instance && !instance->wasVisited(me);
	case Obj::SEER_HUT:
	{
		// a seer counts as visited once it is in our quest log (the game keeps no other mark for it)
		if(!instance || sitesDone.count(object.id))
			return false;
		for(const QuestInfo & entry : cb->getMyQuests())
			if(entry.obj == object.id)
				return false;
		return true;
	}
	// spell points: missing, not today, and no Mysticism
	case Obj::MAGIC_WELL:
		return hero->mana < hero->manaLimit() && !(instance && instance->wasVisited(hero)) && hero->getSecSkillLevel(SecondarySkill::MYSTICISM) == 0;
	// stables: not this week's bonus yet, and not on the last day of the week
	case Obj::STABLES:
		return !hero->hasBonusFrom(BonusSource::OBJECT_TYPE, BonusSourceID(Obj(Obj::STABLES))) && today % 7 != 0;
	// for the main hero only: what costs a price, and the scholar
	case Obj::SCHOLAR: case Obj::SCHOOL_OF_MAGIC: case Obj::SCHOOL_OF_WAR: case Obj::UNIVERSITY:
		return main;
	case Obj::TREE_OF_KNOWLEDGE:
		return main || (object.priceShown && object.shownPrice.empty());
	// free skills, luck, morale, sight
	case Obj::LEARNING_STONE: case Obj::MARLETTO_TOWER: case Obj::MERCENARY_CAMP: case Obj::GARDEN_OF_REVELATION: case Obj::STAR_AXIS:
	case Obj::ARENA: case Obj::WITCH_HUT: case Obj::SHRINE_OF_MAGIC_INCANTATION: case Obj::SHRINE_OF_MAGIC_GESTURE:
	case Obj::SHRINE_OF_MAGIC_THOUGHT: case Obj::FOUNTAIN_OF_FORTUNE: case Obj::FOUNTAIN_OF_YOUTH: case Obj::FAERIE_RING:
	case Obj::IDOL_OF_FORTUNE: case Obj::TEMPLE: case Obj::OASIS: case Obj::WATERING_HOLE: case Obj::RALLY_FLAG: case Obj::MERMAID:
	case Obj::BUOY: case Obj::REDWOOD_OBSERVATORY: case Obj::PILLAR_OF_FIRE: case Obj::KEYMASTER: case Obj::PRISON:
		return true;
	// a hill fort when there are troops to upgrade and the gold for it
	case Obj::HILL_FORT:
	{
		if(spendable()[EGameResID::GOLD] < 500)
			return false;
		for(const auto & [slot, stack] : hero->Slots())
			if(stack && stack->getCreature() && !stack->getCreature()->upgrades.empty())
				return true;
		return false;
	}
	default:
		// never by this rule: libraries of enlightenment, swan ponds, freelancers' guilds, trading posts,
		// black markets, cartographers, refugee camps, sirens, warriors' tombs, banks, our towns and heroes...
		return false;
	}
}

std::optional<Target> AdventureAI::shooterFetchTarget(const CGHeroInstance * hero, const CPathsInfo & paths)
{
	for(const auto * town : perception.ownTowns())
	{
		const int level = firstShooterLevel(town);
		const BuildingID goal = firstShooterGoal(town);
		if(level < 0 || goal == BuildingID::NONE || !town->hasBuilt(goal))
			continue;
		// one trip home in the first week: once the main hero has been there with the shooters ready,
		// the weekly ones come by courier (rule 4) - without this the hero went home after every step
		// all week long (the town kept a few of them it could not take or pay)
		if(fetchDone.count(town->id))
			continue;
		const auto & kinds = town->getTown()->creatures[level];
		if(kinds.empty())
			continue;
		if(hero->getVisitedTown() == town)
		{
			fetchDone.insert(town->id); // there already: the town visit takes, buys, upgrades and merges
			continue;
		}
		const int64_t gold = spendable()[GameResID::GOLD];
		// ready: in the garrison and the hero has room for them, or in the dwelling and we can pay for some
		bool ready = false;
		for(const auto & [slot, stack] : town->getUpperArmy()->Slots())
			ready = ready || (stack && vstd::contains(kinds, stack->getCreatureID()) && hero->getSlotFor(stack->getCreatureID()).validSlot());
		if(level < static_cast<int>(town->creatures.size()) && town->creatures[level].first > 0
			&& gold >= kinds.back().toCreature()->getRecruitCost(GameResID::GOLD))
			ready = true;
		// the hero's own shooters of the base form want the upgrade there (and we can pay for it)
		bool baseOnHero = false;
		const int64_t upgradePrice = kinds.size() > 1 ? kinds.back().toCreature()->getRecruitCost(GameResID::GOLD) - kinds.front().toCreature()->getRecruitCost(GameResID::GOLD) : 0;
		for(const auto & [slot, stack] : hero->Slots())
			baseOnHero = baseOnHero || (stack && kinds.size() > 1 && stack->getCreatureID() == kinds.front() && gold >= upgradePrice * stack->getCount());
		if(!ready && !baseOnHero)
			continue;
		const CGPathNode * node = paths.getPathInfo(town->visitablePos());
		if(!node || !node->reachable() || failedToday.count({hero->id.getNum(), town->visitablePos()}))
			continue;
		Target t;
		t.tile = town->visitablePos();
		t.object = town->id;
		t.value = 1e6;
		t.loss = 0;
		t.travel = node->cost;
		t.score = 1e7;
		t.description = "fetch shooters";
		if(fetchLogged != today)
			logAi->info("FairAI %s day %d: %s goes home to %s for the first shooters (%s)", me.toString(), today, hero->getNameTranslated(), town->getNameTranslated(),
				kinds.back().toCreature()->getNamePluralTranslated());
		fetchLogged = today;
		if(today <= 7)
			fetchLog = today; // (the last day of the first week with a trip home under way)
		return t;
	}
	return std::nullopt;
}

bool AdventureAI::upgradesHere(const CGTownInstance * town, CreatureID creature) const
{
	// (upgradeRun) a town of ours where the creature's upgraded dwelling stands
	if(!town || town->tempOwner != me || !creature.hasValue())
		return false;
	const auto & levels = town->getTown()->creatures;
	for(size_t level = 0; level < levels.size(); ++level)
	{
		if(levels[level].empty() || levels[level].front() != creature)
			continue;
		for(int upgrade = 1; upgrade < 3; ++upgrade)
			if(town->hasBuilt(BuildingID::getDwellingFromLevel(static_cast<int>(level), upgrade)))
				return true;
	}
	return false;
}

void AdventureAI::handOverForUpgrade(const CGHeroInstance * main, const CGHeroInstance * other)
{
	// (upgradeRun) owner's rule 2 of 5.12.2026: shooters of a kind both upgraded and plain in the main
	// hero's army - the plain ones go to the other hero, who has them upgraded and brings them back
	if(!params.upgradeRun || !main || !other || main == other || !isMain(main) || isMain(other))
		return;
	const ObjectInstanceID mainId = main->id;
	const ObjectInstanceID otherId = other->id;
	for(int round = 0; round < GameConstants::ARMY_SIZE; ++round)
	{
		main = ownHero(mainId);
		other = ownHero(otherId);
		if(!main || !other || main->stacksCount() < 2)
			return;
		SlotID plain;
		CreatureID kind;
		for(const auto & [slot, stack] : main->Slots())
		{
			if(!stack || !stack->getCreature())
				continue;
			const CCreature * type = stack->getCreature();
			for(const auto & [slot2, stack2] : main->Slots())
			{
				if(slot2 == slot || !stack2 || !stack2->getCreature())
					continue;
				const CCreature * better = stack2->getCreature();
				if(better->hasBonusOfType(BonusType::SHOOTER) && type->isMyDirectOrIndirectUpgrade(better))
				{
					plain = slot;
					kind = type->getId();
				}
			}
			if(plain.validSlot())
				break;
		}
		if(!plain.validSlot())
			return;
		// only where a town of ours can upgrade them
		bool somewhere = false;
		for(const auto * town : perception.ownTowns())
			somewhere = somewhere || upgradesHere(town, kind);
		const SlotID room = other->getSlotFor(kind);
		if(!somewhere || !room.validSlot())
			return;
		logAi->info("FairAI %s: %s gives %d %s to %s - upgraded in a town of ours, they come back", me.toString(), main->getNameTranslated(),
			main->getStackCount(plain), kind.toCreature()->getNamePluralTranslated(), other->getNameTranslated());
		// (no waiting for open queries here: this runs while the meeting's own query is open)
		cb->mergeOrSwapStacks(main, other, plain, room);
		upgradeErrands[otherId].insert(kind);
	}
}

std::optional<Target> AdventureAI::errandTarget(const CGHeroInstance * hero, const CPathsInfo & paths)
{
	auto errand = upgradeErrands.find(hero ? hero->id : ObjectInstanceID());
	if(!params.upgradeRun || errand == upgradeErrands.end())
		return std::nullopt;
	// what it still carries of the errand: plain, or upgraded on the way
	std::set<CreatureID> plain;
	bool carries = false;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		for(const CreatureID & kind : errand->second)
		{
			if(stack->getCreatureID() == kind)
			{
				plain.insert(kind);
				carries = true;
			}
			else if(kind.toCreature()->isMyDirectOrIndirectUpgrade(stack->getCreature()))
				carries = true;
		}
	}
	if(!carries)
	{
		upgradeErrands.erase(errand);
		return std::nullopt;
	}
	// in a town that upgrades them: done here, with what gold there is
	if(const auto * town = hero->getVisitedTown(); town && !plain.empty())
	{
		for(int round = 0; round < GameConstants::ARMY_SIZE; ++round)
		{
			bool done = false;
			for(const auto & [slot, stack] : hero->Slots())
			{
				if(!stack || !plain.count(stack->getCreatureID()))
					continue;
				UpgradeInfo info(stack->getCreatureID());
				cb->fillUpgradeInfo(hero, slot, info);
				if(!info.canUpgrade())
					continue;
				const ResourceSet cost = info.getUpgradeCosts() * stack->getCount();
				if(!cb->getResourceAmount().canAfford(cost))
					continue;
				logAi->info("FairAI %s: %s has the main hero's %d %s upgraded in %s", me.toString(), hero->getNameTranslated(), stack->getCount(),
					stack->getCreature()->getNamePluralTranslated(), town->getNameTranslated());
				cb->upgradeCreature(hero, slot, info.getUpgrade());
				gateway.waitTillFree();
				done = true;
				break;
			}
			hero = ownHero(errand->first);
			if(!hero || !done)
				break;
		}
		if(!hero)
			return std::nullopt;
		plain.clear();
		for(const auto & [slot, stack] : hero->Slots())
			for(const CreatureID & kind : errand->second)
				if(stack && stack->getCreatureID() == kind)
					plain.insert(kind);
	}
	Target t;
	t.score = 1e7;
	if(!plain.empty())
	{
		// (only with the gold for it: else the hero goes about its work and comes when there is)
		int64_t price = 0;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || !plain.count(stack->getCreatureID()))
				continue;
			int64_t cheapest = -1;
			for(const auto & upgrade : stack->getCreature()->upgrades)
			{
				const int64_t step = std::max<int64_t>(0, upgrade.toCreature()->getRecruitCost(GameResID::GOLD) - stack->getCreature()->getRecruitCost(GameResID::GOLD));
				cheapest = cheapest < 0 ? step : std::min(cheapest, step);
			}
			price += std::max<int64_t>(0, cheapest) * stack->getCount();
		}
		if(price > spendable()[GameResID::GOLD])
			return std::nullopt;
		// to the nearest town of ours that upgrades them
		const CGTownInstance * best = nullptr;
		float bestCost = 1e9;
		for(const auto * town : perception.ownTowns())
		{
			bool fits = false;
			for(const CreatureID & kind : plain)
				fits = fits || upgradesHere(town, kind);
			const CGPathNode * node = fits ? paths.getPathInfo(town->visitablePos()) : nullptr;
			if(!node || !node->reachable() || failedToday.count({hero->id.getNum(), town->visitablePos()}))
				continue;
			if(const auto * visitor = town->getVisitingHero(); visitor && visitor != hero)
				continue;
			if(node->cost < bestCost)
			{
				best = town;
				bestCost = node->cost;
			}
		}
		if(!best || hero->getVisitedTown() == best)
			return std::nullopt; // (no town for it, or no gold yet: the hero goes about its work)
		t.tile = best->visitablePos();
		t.object = best->id;
		t.value = 1000;
		t.travel = bestCost;
		t.description = "to be upgraded";
		return t;
	}
	// upgraded: back to the main hero
	const CGHeroInstance * leader = ownHero(mainHero);
	const CGPathNode * node = leader ? paths.getPathInfo(leader->visitablePos()) : nullptr;
	if(!node || !node->reachable() || failedToday.count({hero->id.getNum(), leader->visitablePos()}))
		return std::nullopt;
	t.tile = leader->visitablePos();
	t.object = leader->id;
	t.value = 1000;
	t.travel = node->cost;
	t.description = "upgraded back";
	return t;
}

std::optional<Target> AdventureAI::duelTarget(const CGHeroInstance * hero, const CPathsInfo & paths, bool & stay)
{
	stay = false;
	if(!params.heroDuel || !hero || !isMain(hero))
		return std::nullopt;
	const auto known = perception.knownObjects();
	std::set<int3> gates;
	for(const auto & [id, object] : known)
		if(object.type == Obj::TOWN)
			gates.insert(object.visitablePos);
	const int3 here = hero->visitablePos();
	auto reaches = [this](ObjectInstanceID enemy, const int3 & tile)
	{
		for(const auto & t : threats)
			if(t.hero == enemy)
				return enemyDistance(t.hero, t.pos, t.strength, tile, t.radius) <= t.radius;
		return false;
	};
	std::optional<Target> attack;
	double bestShare = 0.95;
	std::string outmatched;
	for(const auto & [id, object] : known)
	{
		// an enemy hero in the open (in a town's gate it is a siege)
		if(object.type != Obj::HERO || !isEnemy(object.owner) || !object.visibleNow || gates.count(object.visitablePos))
			continue;
		double share = -1.0;
		heroFightLoss(hero, object, &share);
		if(share < 0)
			continue; // (its army is not known)
		const CGPathNode * node = paths.getPathInfo(object.visitablePos);
		const bool today = node && node->reachable() && node->turns == 0 && guardDanger(object.visitablePos) <= 0
			&& !failedToday.count({hero->id.getNum(), object.visitablePos});
		if(today && share < bestShare)
		{
			bestShare = share;
			Target t;
			t.tile = object.visitablePos;
			t.object = id;
			t.value = std::max(1.0, observedDanger(object));
			t.travel = node->cost;
			t.score = 1e7;
			t.description = "duel";
			attack = t;
		}
		else if(share >= 0.95 && reaches(id, here))
			outmatched = boost::str(boost::format("hero at %s (forecast loss %s)") % object.visitablePos.toString() % (share > 1.0 ? std::string("all") : boost::str(boost::format("%.0f%%") % (100 * share))));
	}
	if(attack)
	{
		if(duelLogDay != today)
			logAi->info("FairAI %s day %d: %s meets the enemy hero at %s - forecast loss %.0f%% of the army: attacks", me.toString(), today,
				hero->getNameTranslated(), attack->tile.toString(), 100 * bestShare);
		duelLogDay = today;
		return attack;
	}
	if(outmatched.empty())
	{
		// Once it turned for home today, home it goes: the enemy out of sight for a step is not gone (a test game:
		// one step home, one step out again, all day long)
		if(auto sticky = duelHome.find(hero->id); sticky == duelHome.end() || sticky->second != today)
			return std::nullopt;
		outmatched = "enemy hero seen today";
	}
	duelHome[hero->id] = today;
	// too strong: home to the walls, buying troops there
	if(const auto * town = hero->getVisitedTown(); town && town->tempOwner == me)
	{
		if(duelLogDay != today)
			logAi->info("FairAI %s day %d: %s stays behind the walls of %s - the %s is too strong", me.toString(), today, hero->getNameTranslated(),
				town->getNameTranslated(), outmatched);
		duelLogDay = today;
		stay = true;
		return std::nullopt;
	}
	const CGTownInstance * best = nullptr;
	double bestScore = -1;
	float bestCost = 0;
	for(const auto * town : perception.ownTowns())
	{
		const CGPathNode * node = paths.getPathInfo(town->visitablePos());
		if(!node || !node->reachable() || failedToday.count({hero->id.getNum(), town->visitablePos()}))
			continue;
		if(const auto * visitor = town->getVisitingHero(); visitor && visitor != hero)
			continue;
		const double walls = town->fortLevel() >= CGTownInstance::CASTLE ? 1.6 : town->fortLevel() >= CGTownInstance::CITADEL ? 1.4
			: town->fortLevel() >= CGTownInstance::FORT ? 1.2 : 1.0;
		const double score = walls / (1.0 + node->cost);
		if(score > bestScore)
		{
			best = town;
			bestScore = score;
			bestCost = node->cost;
		}
	}
	if(!best)
		return std::nullopt;
	if(duelLogDay != today)
		logAi->info("FairAI %s day %d: %s goes home to %s - the %s is too strong", me.toString(), today, hero->getNameTranslated(),
			best->getNameTranslated(), outmatched);
	duelLogDay = today;
	Target t;
	t.tile = best->visitablePos();
	t.object = best->id;
	t.value = 1000;
	t.travel = bestCost;
	t.score = 1e7;
	t.description = "home";
	return t;
}

void AdventureAI::courierCareFor(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets, bool & stay)
{
	stay = false;
	if(!params.courierCare || !hero || isMain(hero))
		return;
	const bool courier = (supply && supply->courier == hero->id) || upgradeErrands.count(hero->id);
	if(!courier)
		return;
	const double own = fieldStrength(hero);
	// (in the reach of a seen enemy until our next turn)
	auto stronger = [this, own](const int3 & tile) { return threatAt(tile) > own; };
	auto dayEnd = [&paths](const int3 & tile) -> int3
	{
		const CGPathNode * node = paths.getPathInfo(tile);
		while(node && node->turns > 0 && node->theNodeBefore)
			node = node->theNodeBefore;
		return node ? node->coord : tile;
	};
	const auto before = targets.size();
	vstd::erase_if(targets, [&](const Target & t)
	{
		const std::string & d = t.description;
		if(d == "retreat" || d == "flee" || d == "home" || d == "fortress" || d == "evacuate" || d == "aside" || d == "way out" || d == "relocate")
			return false;
		// handed over today, next to the main hero
		if(t.object.hasValue() && t.object == mainHero && t.travel < 1.0)
			return false;
		return stronger(t.travel < 1.0 ? t.tile : dayEnd(t.tile));
	});
	if(targets.size() != before)
		logAi->debug("FairAI %s: %s (courier) keeps out of the reach of stronger enemies: %d targets dropped", me.toString(), hero->getNameTranslated(),
			static_cast<int>(before - targets.size()));
	if(!stronger(hero->visitablePos()))
		return;
	// threatened where it stands: into the nearest town of ours
	if(const auto * town = hero->getVisitedTown(); town && town->tempOwner == me)
	{
		stay = true;
		return;
	}
	const CGTownInstance * best = nullptr;
	float bestCost = 1e9;
	for(const auto * town : perception.ownTowns())
	{
		const CGPathNode * node = paths.getPathInfo(town->visitablePos());
		if(!node || !node->reachable() || failedToday.count({hero->id.getNum(), town->visitablePos()}))
			continue;
		if(const auto * visitor = town->getVisitingHero(); visitor && visitor != hero)
			continue;
		if(node->cost < bestCost)
		{
			best = town;
			bestCost = node->cost;
		}
	}
	if(!best)
		return;
	if(courierCareLog.insert({today, hero->id.getNum()}).second)
		logAi->info("FairAI %s day %d: %s (courier) shuts itself into %s - a stronger enemy reaches it", me.toString(), today, hero->getNameTranslated(), best->getNameTranslated());
	Target t;
	t.tile = best->visitablePos();
	t.object = best->id;
	t.value = 1000;
	t.travel = bestCost;
	t.score = 1e7;
	t.description = "home";
	targets.clear();
	targets.push_back(t);
}

std::optional<Target> AdventureAI::mustPickTarget(const CGHeroInstance * hero, const CPathsInfo & paths)
{
	if(!params.mustPick || !hero)
		return std::nullopt;
	if(mustPickDay != today)
	{
		mustPickTried.clear();
		mustPickLogged.clear();
		mustPickDay = today;
	}
	const bool firstWeek = today <= 7;
	if(!firstWeek && isMain(hero))
		return std::nullopt; // (rule 3) from day 8 on the main hero follows its own way
	if(supply && supply->courier == hero->id)
		return std::nullopt; // (rule 3) the courier brings the main hero its troops first
	const int radius = firstWeek ? 3 : 5;
	const int maxSteps = firstWeek ? 5 : 7;
	const int3 pos = hero->visitablePos();
	std::optional<Target> best;
	int bestSteps = 1000;
	double bestValue = 0;
	for(const auto & [id, object] : perception.knownObjects())
	{
		const int3 tile = object.visitablePos;
		if(tile.z != pos.z || tile == pos || std::max(std::abs(tile.x - pos.x), std::abs(tile.y - pos.y)) > radius)
			continue;
		if(mustPickTried.count({hero->id.getNum(), id.getNum()}) || failedToday.count({hero->id.getNum(), tile}))
			continue;
		if(auto f = fruitless.find({hero->id.getNum(), id}); f != fruitless.end() && f->second == today)
			continue; // been there today and gained nothing
		const CGObjectInstance * instance = perception.visibleObject(id);
		if(!mustPickKind(hero, object, instance))
			continue;
		const CGPathNode * node = paths.getPathInfo(tile);
		if(!node || !node->reachable() || node->turns > 0)
			continue;
		int steps = 0;
		for(const CGPathNode * n = node; n && n->theNodeBefore; n = n->theNodeBefore)
			++steps;
		if(steps > maxSteps)
			continue;
		// no fight: nothing guards the tile it is taken from, and nothing waits at the place
		const int3 standTile = instance && instance->isBlockedVisitable() && node->theNodeBefore ? node->theNodeBefore->coord : tile;
		if(!cb->getGuardingCreatures(standTile).empty() || fightsAtVisit(tile))
			continue;
		bool otherOnItsWay = false; // another hero of ours is on its way there
		for(const auto & entry : reservedBy)
			otherOnItsWay = otherOnItsWay || (entry.first != hero->id && entry.second == id && ownHero(entry.first));
		if(otherOnItsWay)
			continue;
		const double value = objectValue(hero, object, instance);
		const bool always = object.type == Obj::SEER_HUT || object.type == Obj::OBELISK;
		if(value <= 0 && !always)
			continue;
		if(steps < bestSteps || (steps == bestSteps && value > bestValue))
		{
			bestSteps = steps;
			bestValue = value;
			Target t;
			t.tile = tile;
			t.object = id;
			t.value = std::max(value, 1.0);
			t.loss = 0;
			t.travel = node->cost;
			t.score = 1e7;
			t.description = "must pick";
			best = t;
		}
	}
	if(best && mustPickLogged.insert({hero->id.getNum(), best->object.getNum()}).second)
	{
		// (struck off once the hero has been there - in the step loop - or when the way there failed)
		logAi->debug("FairAI %s day %d: %s must take what lies at %s first (%d steps, value %.0f)", me.toString(), today, hero->getNameTranslated(),
			best->tile.toString(), bestSteps, best->value);
	}
	return best;
}

bool AdventureAI::leaderWaitsInTavern() const
{
	const int fled = fledLeader.load();
	const int day = cb->getDate(Date::DAY);
	return fled >= 0 && day - fledDay.load() < 7 && (day - 1) / 7 == (fledDay.load() - 1) / 7 && !perception.ownTowns().empty();
}

void AdventureAI::noteRetreat(const CGHeroInstance * hero)
{
	if(!hero || !isMain(hero))
		return;
	fledLeader = hero->getHeroTypeID().getNum();
	fledDay = cb->getDate(Date::DAY);
}

double AdventureAI::manaPointGold(const CGHeroInstance * hero) const
{
	// the battle AI weighs a spell point at manaShare of the army it fights for, spread over the store
	// of points (FairBattleAI::trySpellByOutcome) - here without the urgency of the moment
	if(!hero || !hero->hasSpellbook())
		return 0.0;
	return params.manaShare * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue / std::max(30, hero->manaLimit());
}

void AdventureAI::noteSurrender(HeroTypeID hero)
{
	rehireHero = hero.getNum();
	rehireDay = cb->getDate(Date::DAY);
	lastSurrenderDay = cb->getDate(Date::DAY);
}

double AdventureAI::fetchFactor(const CGHeroInstance * hero) const
{
	// On campaign the main hero is strong enough: what grows at home stays there and holds the towns;
	// walking back for it pays only when nothing else is left to do (any positive value wins then).
	if(campaign(hero))
		return 0.2;
	// With couriers the troops come to the hero: its own days are for fighting, not for the road home
	if(params.couriers && perception.ownHeroes().size() > 1)
		return 0.35;
	// - while a supply run is really on its way; troops that no courier can bring are the leader's to fetch
	if(params.supplyRuns && supply && !supply->returning && !supply->waiting)
		return 0.35;
	return 1.0;
}

double AdventureAI::superiority(const CGHeroInstance * hero) const
{
	if(!hero || oppositionHeroes <= 0)
		return 0;
	return fieldStrength(hero) / oppositionHeroes;
}

double AdventureAI::reachEstimate(const ObservedObject & hero, bool force) const
{
	if(!params.threatReach && !force)
		return params.threatRadius;
	// What a player sees of an enemy hero: the creatures in its army - the slowest one sets the daily
	// march (the game's table) - and its face and skills. A seasoned hero is taken to have Expert
	// Logistics and Boots of Speed, the worst case a careful player reckons with; and no hero comes
	// less far than we have seen it come in a day.
	int lowest = std::numeric_limits<int>::max();
	if(hero.army && hero.army->known)
		for(const auto & stack : hero.army->units)
			if(const auto * creature = stack.creature.hasValue() ? stack.creature.toCreature() : nullptr)
				lowest = std::min(lowest, static_cast<int>(creature->getMovementRange()));
	const auto & table = cb->getSettings().getValue(EGameSettings::HEROES_MOVEMENT_POINTS_LAND).Vector();
	double points = 2000; // (army not seen: as fast as any)
	if(!table.empty())
		points = static_cast<double>((lowest >= 0 && lowest < static_cast<int>(table.size()) ? table[lowest] : table.back()).Integer());
	const auto skills = heroSkillsEstimate(hero);
	double initial = 0;
	const HeroTypeID type(hero.subtype.getNum());
	if(const CHero * heroType = type.hasValue() ? type.toHeroType() : nullptr; heroType && heroType->heroClass)
		for(int v : heroType->heroClass->primarySkillInitial)
			initial += v;
	const double level = std::clamp(1.0 + (skills[0] + skills[1] + skills[2] + skills[3] - initial) / 1.2, 1.0, 40.0);
	const bool seasoned = level >= 8;
	double tiles = points / 100.0 * (seasoned ? 1.3 : 1.1) + (seasoned ? 6.0 : 0.0);
	if(auto learned = learnedReach.find(hero.subtype.getNum()); learned != learnedReach.end())
		tiles = std::max(tiles, learned->second);
	return std::max(tiles, params.threatRadius);
}

void AdventureAI::learnReach(int heroType, double tiles, const char * how)
{
	// (a town portal or dimension door would make it look further: no march is longer than 40 tiles)
	const double value = std::min(40.0, tiles + 0.5);
	double & learned = learnedReach[heroType];
	if(value > learned + 0.99)
	{
		const HeroTypeID type(heroType);
		logAi->debug("FairAI %s day %d: %s %s %.1f tiles in a day - reach now %.1f", me.toString(), today,
			type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?"), how, tiles, value);
	}
	learned = std::max(learned, value);
}

double AdventureAI::threatAt(const int3 & tile, ObjectInstanceID ignoreHero, bool cautious) const
{
	double worst = 0;
	for(const auto & t : threats)
	{
		if(t.hero == ignoreHero || t.strength <= worst)
			continue;
		// (wardens) A warden judges by how far the enemy's army can really march: it leads a second
		// army, and what catches it is the army that is stronger. (In the first probe game four wardens
		// with 180,000 to 270,000 stood in towns the enemy's main hero reached from 20 tiles away.)
		const bool wide = cautious || reachView;
		if(!wide && t.age > 2)
			continue;
		// (cautious: as far as two more days of marching, eight tiles a day; with the old fixed reach both are the same)
		double radius = wide ? std::max(t.radius, (reachView ? t.reachFull : t.reach) + 8.0 * t.age) : t.radius;
		if(enemyDistance(t.hero, t.pos, t.strength, tile, radius) <= radius)
			worst = t.strength;
		else
		{
			// (enemyMobility) a hero seen to use Town Portal starts its march from any gate of its owner's towns
			for(const int3 & gate : t.portalFrom)
				if(gate.z == tile.z && gate.dist2d(tile) <= t.reach && enemyDistance(t.hero, gate, t.strength, tile, t.reach) <= t.reach)
				{
					worst = t.strength;
					break;
				}
		}
	}
	// (townAmbush) An enemy hero we have seen lately but cannot see now may well sit in one of its
	// towns - a hero inside a town does not show on the map. Within a day's march of an enemy town
	// that army has to be reckoned with. (A main hero went collecting mines beside the enemy's town
	// with 29k; the enemy's main army came out of the gate.)
	if(params.townAmbush && ambushCounts && hiddenMain > worst)
	{
		for(const auto & pos : ambushTowns)
		{
			if(pos.z == tile.z && pos.dist2d(tile) <= params.threatRadius)
			{
				worst = hiddenMain;
				break;
			}
		}
	}
	return worst;
}

double AdventureAI::enemyDistance(ObjectInstanceID enemy, const int3 & from, double strength, const int3 & tile, double maxTiles) const
{
	if(!cb->isInTheMap(tile) || !cb->isInTheMap(from))
		return std::numeric_limits<double>::infinity();
	if(!params.pathThreats)
	{
		const double straight = from.dist2d(tile);
		return from.z == tile.z && straight <= maxTiles ? straight : std::numeric_limits<double>::infinity();
	}
	ReachMap & reach = reachCache[{enemy.getNum(), from}];
	if(reach.day != today || reach.strength != strength || reach.maxTiles < maxTiles)
		computeReach(reach, from, strength, std::max(maxTiles, reach.day == today ? reach.maxTiles : 0.0));
	const int3 size = cb->getMapSize();
	const float d = reach.tiles[(static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x];
	return d < 0 || d > maxTiles ? std::numeric_limits<double>::infinity() : d;
}

void AdventureAI::checkReachAgainstEngine(const CGHeroInstance * hero)
{
	// our own hero, guards ignored on both sides: where the game's pathfinder can go, our model must go too
	rememberStaticObjects();
	auto engine = computePaths(hero, true);
	ReachMap model;
	computeReach(model, hero->visitablePos(), 1e18, 1e9, true);
	const int3 size = cb->getMapSize();
	int both = 0, onlyEngine = 0, onlyModel = 0;
	std::string examples, modelExamples;
	for(int z = 0; z < size.z; ++z)
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
			{
				const int3 tile(x, y, z);
				const CGPathNode * node = engine->getPathInfo(tile);
				const bool e = node && node->reachable();
				const bool m = model.tiles[(static_cast<size_t>(z) * size.y + y) * size.x + x] >= 0;
				if(e && m)
					++both;
				else if(e)
				{
					if(++onlyEngine <= 5)
						examples += " " + tile.toString();
				}
				else if(m)
				{
					if(++onlyModel <= 4)
					{
						const TerrainTile * t = cb->getTile(tile, false);
						modelExamples += " " + tile.toString() + (node ? "[acc " + std::to_string(static_cast<int>(node->accessible)) + "]" : "[-]");
						if(t)
							for(const auto & id : t->visitableObjects)
								if(const auto * o = cb->getObj(id, true))
									modelExamples += o->getObjectName() + ";";
					}
				}
			}
	logAi->info("FairAI %s reach check day %d (%s at %s%s): both %d, only engine %d%s, only model %d%s", me.toString(), today,
		hero->getNameTranslated(), hero->visitablePos().toString(), hero->isGarrisoned() ? " garrisoned" : "", both, onlyEngine, examples, onlyModel, modelExamples);
}

void AdventureAI::rememberStaticObjects()
{
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type == Obj::TOWN)
		{
			// walls and towers show on the map; they can grow, so look again whenever the town is in sight
			if(const auto * town = dynamic_cast<const CGTownInstance *>(perception.visibleObject(id)))
				townFortLevel[id] = town->fortLevel();
		}
		if((object.type == Obj::CREATURE_GENERATOR1 || object.type == Obj::CREATURE_GENERATOR4) && !dwellingKinds.count(id))
		{
			// what a dwelling breeds shows on the map: remembered for when it is out of sight (its guards follow from it)
			if(const auto * dwelling = dynamic_cast<const CGDwelling *>(perception.visibleObject(id)))
			{
				auto & kinds = dwellingKinds[id];
				for(const auto & level : dwelling->creatures)
					if(!level.second.empty())
						kinds.push_back(level.second.front());
			}
		}
		if(object.type == Obj::HERO || (entryMasks.count(id) && teleportChannels.count(id)))
			continue;
		const CGObjectInstance * instance = perception.visibleObject(id);
		if(!instance)
			continue;
		if(!entryMasks.count(id))
		{
			// only objects that block their entrance restrict the direction (game rule, see CMap::checkForVisitableDir)
			uint16_t mask = 0x1FF;
			if(instance->blockingAt(instance->visitablePos()))
			{
				mask = 0;
				for(int dx = -1; dx <= 1; ++dx)
					for(int dy = -1; dy <= 1; ++dy)
						if((dx || dy) && instance->appearance->isVisitableFrom(dx, dy))
							mask |= 1 << ((dy + 1) * 3 + dx + 1);
			}
			entryMasks[id] = mask;
		}
		if(object.type == Obj::MONOLITH_ONE_WAY_ENTRANCE || object.type == Obj::MONOLITH_TWO_WAY
			|| object.type == Obj::SUBTERRANEAN_GATE || object.type == Obj::WHIRLPOOL)
		{
			if(const auto * teleport = dynamic_cast<const CGTeleport *>(instance))
				teleportChannels[id] = teleport->channel;
		}
	}
}

bool AdventureAI::inPass(const int3 & tile, const CPathsInfo & paths, const int3 * alsoOpen) const
{
	// A tile whose open neighbours fall into two or more groups that do not touch each other: a
	// hero standing there cuts the way for everybody else. (Moving diagonally past a corner is
	// allowed, so neighbours that touch at a corner count as connected.)
	static const int ring[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
	bool open[8];
	int count = 0;
	for(int i = 0; i < 8; ++i)
	{
		const int3 n(tile.x + ring[i][0], tile.y + ring[i][1], tile.z);
		open[i] = false;
		if(!cb->isInTheMap(n))
			continue;
		if(alsoOpen && n == *alsoOpen)
			open[i] = true; // the tile the hero is leaving
		else if(const CGPathNode * node = paths.getPathInfo(n))
			open[i] = node->accessible == EPathAccessibility::ACCESSIBLE || node->accessible == EPathAccessibility::GUARDED;
		count += open[i] ? 1 : 0;
	}
	if(count < 2)
		return count == 1 ? false : true; // a dead end blocks nobody; a tile with no way on is no place to stand
	int group[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
	int groups = 0;
	for(int i = 0; i < 8; ++i)
	{
		if(!open[i] || group[i] >= 0)
			continue;
		group[i] = groups;
		int stack[8];
		int top = 0;
		stack[top++] = i;
		while(top > 0)
		{
			const int a = stack[--top];
			for(int b = 0; b < 8; ++b)
			{
				if(!open[b] || group[b] >= 0)
					continue;
				if(std::abs(ring[a][0] - ring[b][0]) <= 1 && std::abs(ring[a][1] - ring[b][1]) <= 1)
				{
					group[b] = groups;
					stack[top++] = b;
				}
			}
		}
		++groups;
	}
	return groups >= 2;
}

std::vector<uint16_t> AdventureAI::fogDistances(const int3 & from) const
{
	// Steps from `from` to every tile of its level through land we know to be open and land we have
	// not seen (taken for open): how a player guesses the way to a town that shows beyond the fog.
	const int3 size = cb->getMapSize();
	const size_t width = size.x;
	std::vector<uint16_t> dist(width * size.y, UINT16_MAX);
	if(!cb->isInTheMap(from))
		return dist;
	std::vector<uint8_t> blocked(dist.size(), 0);
	for(int y = 0; y < size.y; ++y)
		for(int x = 0; x < size.x; ++x)
		{
			const TerrainTile * t = cb->getTile(int3(x, y, from.z), false);
			if(t && (!t->getTerrain()->isPassable() || t->isWater() || (t->blocked() && !t->visitable())))
				blocked[y * width + x] = 1;
		}
	std::vector<uint32_t> queue;
	queue.reserve(dist.size());
	const size_t start = from.y * width + from.x;
	dist[start] = 0;
	queue.push_back(static_cast<uint32_t>(start));
	for(size_t head = 0; head < queue.size(); ++head)
	{
		const uint32_t i = queue[head];
		const int x = static_cast<int>(i % width);
		const int y = static_cast<int>(i / width);
		for(int dx = -1; dx <= 1; ++dx)
			for(int dy = -1; dy <= 1; ++dy)
			{
				const int nx = x + dx;
				const int ny = y + dy;
				if((!dx && !dy) || nx < 0 || ny < 0 || nx >= size.x || ny >= size.y)
					continue;
				const size_t n = ny * width + nx;
				if(blocked[n] || dist[n] != UINT16_MAX)
					continue;
				dist[n] = static_cast<uint16_t>(dist[i] + 1);
				queue.push_back(static_cast<uint32_t>(n));
			}
	}
	return dist;
}

void AdventureAI::computeReach(ReachMap & reach, const int3 & from, double strength, double maxTiles, bool validation) const
{
	const int3 size = cb->getMapSize();
	const size_t width = size.x;
	const size_t height = size.y;
	auto indexOf = [&](const int3 & pos) { return (static_cast<size_t>(pos.z) * height + pos.y) * width + pos.x; };
	reach.origin = from;
	reach.day = today;
	reach.strength = strength;
	reach.maxTiles = maxTiles;
	reach.tiles.assign(width * height * size.z, -1.f);

	// what we know of the land: 0 open, 1 blocked, 2 ends the walk (our towns: attacking them)
	std::vector<uint8_t> kind(reach.tiles.size(), 0);
	std::vector<float> stepCost(reach.tiles.size(), 1.f);
	const TerrainTile * start = cb->getTile(from, false);
	const bool onWater = start && start->isWater();
	for(int z = 0; z < size.z; ++z)
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
			{
				const int3 pos(x, y, z);
				const TerrainTile * t = cb->getTile(pos, false);
				const size_t i = indexOf(pos);
				if(!t)
				{
					if(validation)
						kind[i] = 1;
					continue; // never seen: assume open land
				}
				// resources, artifacts and other things to pick up do not block: the hero takes them and walks on
				if(!t->getTerrain()->isPassable() || (t->isWater() != onWater) || (t->blocked() && !t->visitable()))
					kind[i] = 1;
				else if(t->hasRoad())
					stepCost[i] = std::max(0.5f, t->getRoad()->movementCost / 100.f);
			}
	// known monsters this hero would not beat block the tiles they guard
	const auto known = perception.knownObjects();
	for(const auto & [id, object] : known)
	{
		if(object.type != Obj::MONSTER || observedDanger(object) <= strength)
			continue;
		for(int dx = -1; dx <= 1; ++dx)
			for(int dy = -1; dy <= 1; ++dy)
			{
				const int3 pos = object.visitablePos + int3(dx, dy, 0);
				if(cb->isInTheMap(pos))
					kind[indexOf(pos)] = 1;
			}
	}
	for(const auto * town : perception.ownTowns())
		if(!validation)
			kind[indexOf(town->visitablePos())] = 2;
	// entrances that only open to some sides (towns, mines, dwellings...): entered and left only there
	std::vector<uint16_t> entry(reach.tiles.size(), 0x1FF);
	for(const auto & [id, mask] : entryMasks)
	{
		auto object = known.find(id);
		if(object != known.end() && mask != 0x1FF)
			entry[indexOf(object->second.visitablePos)] &= mask;
	}
	auto dirBit = [](int dx, int dy) { return static_cast<uint16_t>(1 << ((dy + 1) * 3 + dx + 1)); };

	// teleporters and subterranean gates: entrance tile -> exit tiles we have seen
	std::map<size_t, std::vector<size_t>> jumps;
	for(const auto & [id, channel] : teleportChannels)
	{
		auto entrance = known.find(id);
		if(entrance == known.end())
			continue;
		for(ObjectInstanceID exitId : cb->getTeleportChannelExits(channel, me))
		{
			auto exit = known.find(exitId);
			if(exitId != id && exit != known.end())
				jumps[indexOf(entrance->second.visitablePos)].push_back(indexOf(exit->second.visitablePos));
		}
	}

	using Entry = std::pair<float, size_t>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
	const size_t startIndex = indexOf(from);
	reach.tiles[startIndex] = 0;
	open.emplace(0.f, startIndex);
	auto relax = [&](size_t next, float total)
	{
		if(kind[next] == 1 || total > maxTiles || (reach.tiles[next] >= 0 && reach.tiles[next] <= total))
			return;
		reach.tiles[next] = total;
		open.emplace(total, next);
	};
	while(!open.empty())
	{
		auto [cost, index] = open.top();
		open.pop();
		if(cost > reach.tiles[index])
			continue;
		if(index != startIndex && kind[index] == 2)
			continue; // attacking our town ends the move
		const int x = static_cast<int>(index % width);
		const int y = static_cast<int>((index / width) % height);
		const int z = static_cast<int>(index / (width * height));
		for(int dx = -1; dx <= 1; ++dx)
			for(int dy = -1; dy <= 1; ++dy)
			{
				const int3 next(x + dx, y + dy, z);
				if((dx == 0 && dy == 0) || !cb->isInTheMap(next))
					continue;
				const size_t n = indexOf(next);
				// leaving an entrance and entering one: only through the sides it opens to
				if(!(entry[index] & dirBit(dx, dy)) || !(entry[n] & dirBit(-dx, -dy)))
					continue;
				relax(n, cost + stepCost[n] * ((dx != 0 && dy != 0) ? 1.41421356f : 1.f));
			}
		if(auto jump = jumps.find(index); jump != jumps.end())
			for(size_t exit : jump->second)
				relax(exit, cost + 1.f);
	}
}

ObjectInstanceID AdventureAI::homeKeeper() const
{
	// (collectorRing 2) the secondary hero nearest to a town of ours stays near home (for the supply runs)
	if(keeperDay == today)
		return keeperId;
	keeperDay = today;
	keeperId = ObjectInstanceID();
	double best = 1e9;
	const auto towns = perception.ownTowns();
	for(const auto * hero : perception.ownHeroes())
	{
		if(!hero || hero->id == mainHero || leads(hero) || scoutsToday.count(hero->id))
			continue;
		double near = 1e6;
		for(const auto * town : towns)
			near = std::min(near, town->visitablePos().z == hero->visitablePos().z ? static_cast<double>(town->visitablePos().dist2d(hero->visitablePos())) : 1e5);
		if(near < best || (near == best && keeperId.hasValue() && hero->id.getNum() < keeperId.getNum()))
		{
			best = near;
			keeperId = hero->id;
		}
	}
	return keeperId;
}

bool AdventureAI::inTerritory(const int3 & tile) const
{
	auto towns = perception.ownTowns();
	if(towns.empty())
		return true;
	for(const auto * town : towns)
	{
		if(town->visitablePos().z == tile.z && town->visitablePos().dist2d(tile) <= params.collectorRadius)
			return true;
	}
	// (collectorRing) the land within homeRingDays of march of our towns is home too: twelve tiles as
	// the crow flies left a secondary hero standing for weeks while treasures lay three days out
	// (owner's game of 27.11.2026; what an enemy in reach means is judged by the threats as before)
	if(params.collectorRing && homeTilesDay == today && !homeTiles.empty() && cb->isInTheMap(tile))
	{
		const int3 size = cb->getMapSize();
		return homeTiles[(static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x] != 0;
	}
	return false;
}

bool AdventureAI::enemySeenNear(const int3 & tile, int days, double radius) const
{
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type != Obj::HERO || !object.owner.isValidPlayer() || object.owner == me)
			continue;
		if(today - object.lastSeenDay > days)
			continue;
		if(cb->getPlayerRelations(me, object.owner) == PlayerRelations::ENEMIES
			&& enemyDistance(id, object.visitablePos, observedDanger(object) * heroFactor(object), tile, radius) <= radius)
			return true;
	}
	return false;
}

void AdventureAI::dumpKnowledge() const
{
	// what we know, as ASCII: ' ' unknown, '.' seen, objects by letter (debugging aid)
	const int3 size = cb->getMapSize();
	std::vector<std::string> rows(size.y, std::string(size.x, ' '));
	for(int y = 0; y < size.y; ++y)
		for(int x = 0; x < size.x; ++x)
			if(cb->isVisible(int3(x, y, 0)))
				rows[y][x] = '.';
	for(const auto & [id, o] : perception.knownObjects())
	{
		if(o.visitablePos.z != 0)
			continue;
		char c = 'o';
		switch(o.type.toEnum())
		{
		case Obj::MONSTER: c = 'M'; break;
		case Obj::TOWN: c = o.owner == me ? 'T' : (o.owner.isValidPlayer() ? 'E' : 't'); break;
		case Obj::HERO: c = o.owner == me ? 'H' : 'X'; break;
		case Obj::MINE: c = o.owner == me ? 'm' : 'n'; break;
		case Obj::MONOLITH_TWO_WAY:
		case Obj::MONOLITH_ONE_WAY_ENTRANCE:
		case Obj::MONOLITH_ONE_WAY_EXIT:
		case Obj::SUBTERRANEAN_GATE: c = usedTeleporters.count(id) ? 'u' : 'O'; break;
		case Obj::RESOURCE: c = 'r'; break;
		default: break;
		}
		rows[o.visitablePos.y][o.visitablePos.x] = c;
	}
	std::string out;
	for(const auto & r : rows)
		out += "|" + r + "|\n";
	logAi->info("FairAI %s knowledge on day %d (M monster, T/E/t town own/enemy/neutral, H/X hero, m/n mine, O/u monolith new/used):\n%s",
		me.toString(), today, out);
}

double AdventureAI::defenceWalls(const CGTownInstance * town) const
{
	if(town->fortLevel() >= CGTownInstance::CITADEL)
		return params.defenceWallsCitadel;
	return town->fortLevel() >= CGTownInstance::FORT ? params.defenceWallsFort : 1.0;
}

double AdventureAI::tolerance(const CGHeroInstance * hero) const
{
	// with the hero model strengths are comparable: an enemy as strong as we are is one to avoid
	if(params.heroModel)
		return leads(hero) ? params.heroTolerance : 0.9 * params.heroTolerance;
	return isMain(hero) ? params.threatTolerance : params.threatToleranceSecondary;
}

double AdventureAI::defenceAt(const CGHeroInstance * hero, const int3 & tile) const
{
	// in a Sanctuary nobody can attack: worth nothing while no enemy is near, the place to be when a
	// stronger hero would catch us tomorrow
	if(sanctuaries.count(tile))
		return 1e12;
	double strength = fieldStrength(hero);
	for(const auto * town : perception.ownTowns())
	{
		if(town->visitablePos() != tile)
			continue;
		double garrison = 0;
		for(const auto & slot : town->Slots())
			garrison += stackValue(slot.second.get());
		if(const auto * guard = town->getGarrisonHero(); guard && guard != hero)
		{
			if(params.nightWatch && guard->tempOwner == me && !hero->isGarrisoned())
			{
				// (nightWatch) Two heroes in one town: the one in the gate meets the attacker in the
				// open, alone. By nightfall the better commander is inside with the best troops of
				// both (arrangeTowns); the other one's troops are safe there, the hero itself is not.
				if(commanderFactor(hero) <= commanderFactor(guard) * 1.02)
					return strength;
				garrison += static_cast<double>(guard->getArmyStrength()) * commanderFactor(hero);
			}
			else
				garrison += static_cast<double>(guard->getArmyStrength());
		}
		strength = (strength + garrison) * defenceWalls(town);
	}
	return strength;
}

double AdventureAI::townNeed(const CGTownInstance * town, const CGHeroInstance * mainHero) const
{
	const double threat = threatAt(town->visitablePos());
	if(threat <= 0)
		return 0;
	double local = 0;
	for(const auto & slot : town->Slots())
		local += stackValue(slot.second.get());
	if(const auto * guard = town->getGarrisonHero(); guard && guard != mainHero)
		local += static_cast<double>(guard->getArmyStrength());
	if(const auto * visitor = town->getVisitingHero(); visitor && visitor != mainHero && visitor->tempOwner == me)
		local += static_cast<double>(visitor->getArmyStrength());
	// troops still for sale are bought when the enemy shows up (defendTowns)
	local += static_cast<double>(recruitableValue(town, spendable()[GameResID::GOLD]));
	local *= defenceWalls(town);
	if(threat <= local)
		return 0;
	return std::min(1.0, (threat - local) / threat);
}

double AdventureAI::siegeOverhead(const CGHeroInstance * hero, int fortLevel) const
{
	if(!params.siegeCost || fortLevel < CGTownInstance::CITADEL)
		return 0; // a fort has walls only: no moat, no arrow tower
	// moat: up to 70 damage to every stack that crosses (game config: moatDamage); arrow towers ignore
	// defence and shoot every round: keep 10+2L..2x, side towers 6+L..2x (L = buildings in town,
	// not visible on the map: assumed 10 for a citadel, 15 for a castle); about four rounds until the
	// walls fall and the fight is decided
	constexpr double moatDamage = 70;
	constexpr double rounds = 4;
	const double level = fortLevel >= CGTownInstance::CASTLE ? 15 : 10;
	double hpLoss = 1.5 * (10 + 2 * level) * rounds;
	if(fortLevel >= CGTownInstance::CASTLE)
		hpLoss += 2 * 1.5 * (6 + level) * rounds;
	double totalHp = 0;
	for(const auto & slot : hero->Slots())
	{
		const CStackInstance * stack = slot.second.get();
		if(!stack || !stack->getCreature())
			continue;
		const double stackHp = static_cast<double>(stack->getCount()) * stack->getCreature()->getMaxHealth();
		totalHp += stackHp;
		hpLoss += std::min(moatDamage, stackHp);
	}
	if(totalHp <= 0)
		return 0;
	return std::min(1.0, hpLoss / totalHp) * static_cast<double>(hero->getArmyStrength());
}

void AdventureAI::planSupplyRun()
{
	// Supply runs: what has grown in a town is brought to the main hero by a hero that stands in
	// that town, as soon as it is worth a share of the leader's army. The leader fights on instead
	// of walking home every week - in the logged games that walk took four days out of ten, and
	// weeks of growth waited in the towns meanwhile.
	supplyPossible = false;
	if(!params.supplyRuns)
		return;
	const CGHeroInstance * leader = ownHero(mainHero);
	if(supply)
	{
		const CGHeroInstance * courier = ownHero(supply->courier);
		if(!courier || !leader || courier->id == mainHero || today - supply->startDay > 2 * params.supplyDays + 3)
		{
			logAi->debug("FairAI %s day %d: supply run ended (%s)", me.toString(), today, !courier ? "courier lost" : "given up");
			supply.reset();
		}
		else if(const auto * town = courier->getVisitedTown(); town && !supply->returning && !courier->isGarrisoned())
		{
			// waiting in a town for a way to the leader: what grows meanwhile comes along
			const ObjectInstanceID courierId = courier->id;
			recruitInTown(town, courier, economy.rho > 1.5 ? 0 : 1000);
			if(const auto * now = ownHero(courierId))
				pickBestCreatures(now, town);
		}
	}
	if(supply || !leader)
		return;
	const double army = std::max(1.0, static_cast<double>(leader->getArmyStrength()));
	const CGTownInstance * bestTown = nullptr;
	const CGHeroInstance * bestCarrier = nullptr;
	double bestStock = 0;
	double allStock = 0;
	for(const auto * town : perception.ownTowns())
	{
		// a hero of ours in the gate carries; one in the garrison comes out when the gate is free
		const CGHeroInstance * carrier = town->getVisitingHero();
		if(carrier && (carrier->tempOwner != me || carrier->id == mainHero))
			continue; // the leader itself is here (or a guest): it takes what it needs
		if(!carrier)
			carrier = town->getGarrisonHero();
		if(carrier && (carrier->tempOwner != me || carrier->id == mainHero))
			continue;
		// (supplyRuns 2) nobody stands there: a hero of ours is called to the town, or one is hired
		if(!carrier && params.supplyRuns < 2)
			continue;
		if(carrier)
			supplyPossible = true;
		double stock = townTroops(town, leader);
		allStock += stock;
		// (firstShooter) the first shooters of the faction wait here and the main hero has none of them:
		// they go to it at once (owner's word of 3.12.2026)
		if(params.firstShooter && firstShootersWaiting(town, leader))
			stock = std::max(stock, std::max(carrier ? 1500.0 : 3000.0, params.supplyShare * army) + 1.0);
		if(stock < std::max(carrier ? 1500.0 : 3000.0, params.supplyShare * army) || stock <= bestStock)
			continue;
		bestTown = town;
		bestCarrier = carrier;
		bestStock = stock;
	}
	if(!bestTown && allStock >= params.supplyShare * army && supplyLog != today)
	{
		logAi->debug("FairAI %s day %d: troops worth %.0f wait in our towns, in none of them enough for a run (the leader's army %.0f)", me.toString(), today, allStock, army);
		supplyLog = today;
	}
	if(!bestTown || leader->getVisitedTown() == bestTown)
		return;
	if(!bestCarrier)
	{
		// (supplyRuns 2) No hero of ours stands in the town. In probe games the troops of a week
		// waited there - the others were out collecting -, so no run started (three in 45 days) and
		// the leader walked home itself: nine days out of thirty, and the town it had just taken
		// fell behind its back. Only when the leader is near enough for a run and not next door (by
		// its own way to the town; the courier's way is checked when it has loaded).
		auto leaderPaths = computePaths(leader, false, params.supplyDays);
		const CGPathNode * back = leaderPaths->getPathInfo(bestTown->visitablePos());
		if(!back || !back->reachable() || back->turns < 1 || back->turns > params.supplyDays)
		{
			if(supplyLog != today && back && back->reachable() && back->turns >= 1)
				logAi->debug("FairAI %s day %d: troops worth %.0f wait in %s, no hero of ours stands there and the leader is %d days away", me.toString(), today, bestStock,
					bestTown->getNameTranslated(), static_cast<int>(back->turns));
			else if(supplyLog != today && !(back && back->reachable()) && logAi->isDebugEnabled())
			{
				// (what bars the way? the same question with the guards left aside, and without a limit of days)
				auto freeWay = computePaths(leader, true, 60);
				const CGPathNode * open = freeWay->getPathInfo(bestTown->visitablePos());
				logAi->debug("FairAI %s day %d: troops worth %.0f wait in %s (%s), no hero of ours stands there and the leader at %s has no way there (leaving guards aside: %s; %s)", me.toString(), today, bestStock,
					bestTown->getNameTranslated(), bestTown->visitablePos().toString(), leader->visitablePos().toString(),
					open && open->reachable() ? (boost::format("%d days") % static_cast<int>(open->turns)).str() : "no way either",
					open && open->reachable() ? stuckAt(*leaderPaths, bestTown->visitablePos(), freeWay.get()) : stuckAt(*freeWay, bestTown->visitablePos()));
			}
			supplyLog = today;
			return;
		}
		// (muster) A load that is a good part of what the leader leads, and that an enemy hero seen
		// lately could beat, does not spend a night on the road with a courier: the leader comes for
		// it. (Couriers were lost with 542,000 and 610,000 on two days of one game, and with 114,000
		// to 309,000 in three others - one in twelve runs is caught.)
		if(params.muster && bestStock >= params.musterShare * army && bestStock < oppositionHeroes)
		{
			if(supplyLog != today)
				logAi->debug("FairAI %s day %d: troops worth %.0f wait in %s - too much to send by courier over %d night(s) (the leader leads %.0f, the strongest enemy hero seen lately counts %.0f)",
					me.toString(), today, bestStock, bestTown->getNameTranslated(), static_cast<int>(back->turns), army, oppositionHeroes);
			supplyLog = today;
			return;
		}
		// A hero of ours that reaches the town today or tomorrow is called there (a light one: not a
		// leader, not one that holds an army of its own) ...
		{
			const CGHeroInstance * runner = nullptr;
			double runnerCost = 1e9;
			for(const auto * candidate : perception.ownHeroes())
			{
				if(candidate->id == mainHero || leads(candidate) || candidate->isGarrisoned() || candidate->getVisitedTown() == bestTown
					|| static_cast<double>(candidate->getArmyStrength()) >= params.heavyPartValue)
					continue;
				auto way = computePaths(candidate, false);
				const CGPathNode * node = way->getPathInfo(bestTown->visitablePos());
				if(!node || !node->reachable() || node->turns > 1 || node->cost >= runnerCost)
					continue;
				runner = candidate;
				runnerCost = node->cost;
			}
			if(runner)
			{
				supply = SupplyRun{runner->id, bestTown->id, today, false, false, true};
				supplyPossible = true;
				if(statsFile)
					stats[phaseOf(today)]["courierCalled"] += 1;
				logAi->info("FairAI %s day %d: supply run - %s is called to %s (%.1f days) for the %.0f troops waiting there; the leader is %d day(s) away", me.toString(), today,
					runner->getNameTranslated(), bestTown->getNameTranslated(), runnerCost, bestStock, static_cast<int>(back->turns));
				return;
			}
		}
		// ... else a courier is hired in the tavern, for a load worth the 2,500 gold
		// (courierFund) the gold kept back for a courier is there for the courier
		const TResource courierGold = spendable()[GameResID::GOLD] + (params.courierFund && today - courierFundDay <= 2 ? GameConstants::HERO_GOLD_COST : 0);
		if(params.courierFund && bestStock >= 5000 && bestTown->hasBuilt(BuildingID::TAVERN) && static_cast<int>(perception.ownHeroes().size()) < params.maxHeroes
			&& courierGold < GameConstants::HERO_GOLD_COST + params.heroGoldReserve)
		{
			if(courierFundDay != today)
				logAi->info("FairAI %s day %d: troops worth %.0f wait in %s and only a courier could bring them - the price of a hero is kept back", me.toString(), today,
					bestStock, bestTown->getNameTranslated());
			courierFundDay = today;
		}
		if(bestStock < 5000 || !bestTown->hasBuilt(BuildingID::TAVERN) || static_cast<int>(perception.ownHeroes().size()) >= params.maxHeroes
			|| courierGold < GameConstants::HERO_GOLD_COST + params.heroGoldReserve)
		{
			if(supplyLog != today)
				logAi->debug("FairAI %s day %d: troops worth %.0f wait in %s, nobody to carry them (%s)", me.toString(), today, bestStock, bestTown->getNameTranslated(),
					bestStock < 5000 ? "not worth a hired hero" : !bestTown->hasBuilt(BuildingID::TAVERN) ? "no tavern" :
					static_cast<int>(perception.ownHeroes().size()) >= params.maxHeroes ? "we have as many heroes as we may" : "no gold for a hero");
			supplyLog = today;
			return;
		}
		const CGHeroInstance * best = nullptr;
		for(const auto * candidate : cb->getAvailableHeroes(bestTown))
		{
			if(!best || candidate->getArmyStrength() > best->getArmyStrength())
				best = candidate;
		}
		if(!best)
			return;
		logAi->info("FairAI %s day %d: hiring %s (level %d) in %s as courier for the %.0f troops waiting there (the leader is %d day(s) away)", me.toString(), today,
			best->getNameTranslated(), static_cast<int>(best->level), bestTown->getNameTranslated(), bestStock, static_cast<int>(back->turns));
		cb->recruitHero(bestTown, best);
		courierFundDay = -100; // (courierFund) spent on its courier
		gateway.waitTillFree();
		perception.refresh();
		leader = ownHero(mainHero);
		bestCarrier = bestTown->getVisitingHero();
		if(!leader || !bestCarrier || bestCarrier->tempOwner != me || bestCarrier->id == mainHero)
			return;
		if(statsFile)
			stats[phaseOf(today)]["courierHired"] += 1;
		supplyPossible = true;
	}
	const ObjectInstanceID carrierId = bestCarrier->id;
	if(bestCarrier->isGarrisoned())
	{
		if(bestTown->getVisitingHero())
			return;
		swapGarrison(bestTown);
		gateway.waitTillFree();
	}
	const CGHeroInstance * carrier = ownHero(carrierId);
	if(!carrier || carrier->isGarrisoned())
		return;
	// is the leader within reach, and the road safe for what the courier will carry?
	auto paths = computePaths(carrier, false, params.supplyDays);
	const CGPathNode * node = paths->getPathInfo(leader->visitablePos());
	// (safeParts) the courier must arrive the same day: nothing of weight spends a night on the road
	if(!node || !node->reachable() || node->turns > (params.safeParts ? 0 : params.supplyDays))
	{
		std::string why = node && node->reachable() ? (boost::format("%d days") % static_cast<int>(node->turns)).str() : "no way";
		if(!(node && node->reachable()) && logAi->isDebugEnabled())
		{
			// (what bars the way? the same question with the guards left aside, and without a limit of days)
			auto freeWay = computePaths(carrier, true, 60);
			const CGPathNode * open = freeWay->getPathInfo(leader->visitablePos());
			why += boost::str(boost::format("; from %s to %s; leaving guards aside: %s; %s") % carrier->visitablePos().toString() % leader->visitablePos().toString()
				% (open && open->reachable() ? (boost::format("%d days") % static_cast<int>(open->turns)).str() : "no way either")
				% (open && open->reachable() ? stuckAt(*paths, leader->visitablePos(), freeWay.get()) : stuckAt(*freeWay, leader->visitablePos())));
		}
		logAi->debug("FairAI %s day %d: troops worth %.0f wait in %s, the leader is out of reach (%s)", me.toString(), today, bestStock,
			bestTown->getNameTranslated(), why);
		return;
	}
	const double carried = static_cast<double>(carrier->getArmyStrength()) + bestStock;
	// (muster) see above: such a load travels only when it arrives today
	if(params.muster && node->turns > 0 && bestStock >= params.musterShare * army && carried < oppositionHeroes)
	{
		logAi->debug("FairAI %s day %d: troops worth %.0f wait in %s - too much to send by courier over %d night(s) (the leader leads %.0f, the strongest enemy hero seen lately counts %.0f)",
			me.toString(), today, bestStock, bestTown->getNameTranslated(), static_cast<int>(node->turns), army, oppositionHeroes);
		return;
	}
	if(threatAt(leader->visitablePos(), ObjectInstanceID(), true) > fieldStrength(leader) + carried
		|| supplyRoadThreat(node) > carried)
	{
		logAi->debug("FairAI %s day %d: troops worth %.0f wait in %s, the road to the leader is not safe", me.toString(), today, bestStock,
			bestTown->getNameTranslated());
		return;
	}
	recruitInTown(bestTown, carrier, economy.rho > 1.5 ? 0 : 1000);
	carrier = ownHero(carrierId);
	if(!carrier)
		return;
	pickBestCreatures(carrier, bestTown);
	carrier = ownHero(carrierId);
	if(!carrier)
		return;
	supply = SupplyRun{carrierId, bestTown->id, today, false};
	if(statsFile)
		stats[phaseOf(today)]["supplyRun"] += 1;
	logAi->info("FairAI %s day %d: supply run - %s takes %llu from %s to %s (army %llu, %.1f days away)", me.toString(), today,
		carrier->getNameTranslated(), static_cast<unsigned long long>(carrier->getArmyStrength()), bestTown->getNameTranslated(),
		leader->getNameTranslated(), static_cast<unsigned long long>(leader->getArmyStrength()), node->cost);
}

double AdventureAI::supplyRoadThreat(const CGPathNode * node) const
{
	// the strongest known enemy that can reach a place where the courier ends a day
	double worst = 0;
	int turns = -1;
	for(const CGPathNode * n = node; n; n = n->theNodeBefore)
	{
		if(n->turns != turns)
		{
			turns = n->turns;
			worst = std::max(worst, threatAt(n->coord, ObjectInstanceID(), true));
		}
	}
	return worst;
}

// ======================================================================= wardens (second armies)

bool AdventureAI::isWarden(const CGHeroInstance * hero) const
{
	return hero && params.wardens > 0 && hero->id != mainHero && wardenHeroes.count(hero->id) > 0;
}

bool AdventureAI::mainCanUse(CreatureID type, double value) const
{
	// as usefulSlots decides for a stack that stands somewhere: a kind the main hero leads, a kind
	// it has a slot for, or a stack clearly better than its weakest
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader)
		return false;
	double weakest = std::numeric_limits<double>::max();
	int stacks = 0;
	for(const auto & [slot, stack] : leader->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		if(stack->getCreatureID() == type)
			return true;
		weakest = std::min(weakest, stackValue(stack.get()));
		++stacks;
	}
	return stacks < GameConstants::ARMY_SIZE || value >= 1.1 * weakest;
}

double AdventureAI::secondLine(const CGTownInstance * town) const
{
	// What stands in the town and what is for sale there, as far as the main hero cannot use it.
	// (In probe games our towns held 1.2 times the main hero's army, and it could take an eighth of
	// its army from them: seven slots against four to six kinds of towns.)
	if(!town)
		return 0;
	double value = 0;
	const CArmedInstance * holder = town->getUpperArmy();
	if(const auto * guard = town->getGarrisonHero(); guard && (guard->id == mainHero || isWarden(guard) || guard->tempOwner != me))
		holder = nullptr;
	if(holder)
	{
		const auto useful = usefulSlots(holder);
		for(const auto & [slot, stack] : holder->Slots())
			if(stack && stack->getCreature() && !useful.count(slot))
				value += stackValue(stack.get());
	}
	int64_t gold = spendable()[GameResID::GOLD];
	for(int level = static_cast<int>(town->creatures.size()) - 1; level >= 0 && gold > 0; --level)
	{
		const auto & entry = town->creatures[level];
		if(entry.first == 0 || entry.second.empty())
			continue;
		const CCreature * type = entry.second.back().toCreature();
		if(mainCanUse(type->getId(), static_cast<double>(entry.first) * type->getAIValue()))
			continue;
		const int cost = std::max(1, type->getRecruitCost(GameResID::GOLD));
		const int64_t amount = std::min<int64_t>(entry.first, gold / cost);
		gold -= amount * cost;
		value += static_cast<double>(amount) * type->getAIValue();
	}
	return value;
}

void AdventureAI::takeSecondLine(ObjectInstanceID heroId, const CGTownInstance * town)
{
	const CGHeroInstance * hero = ownHero(heroId);
	if(!hero || !town || town->tempOwner != me)
		return;
	// what is for sale and no use to the main hero is bought for this army
	recruitOnly = 2;
	recruitInTown(town, hero, economy.rho > 1.5 ? 0 : 1000);
	recruitOnly = 0;
	hero = ownHero(heroId);
	if(!hero || hero->isGarrisoned() || town->getGarrisonHero())
		return; // it holds the garrison already (or another hero of ours does)
	// from the garrison: the strongest stacks the main hero cannot use; what it can use stays for it
	for(int guard = 0; guard < 2 * GameConstants::ARMY_SIZE + 2; ++guard)
	{
		gateway.checkInterruption();
		hero = ownHero(heroId);
		if(!hero)
			return;
		const auto useful = usefulSlots(town);
		SlotID from;
		double best = 0;
		for(const auto & [slot, stack] : town->Slots())
		{
			if(!stack || !stack->getCreature() || useful.count(slot))
				continue;
			const double value = stackValue(stack.get());
			if(value > best)
			{
				best = value;
				from = slot;
			}
		}
		if(!from.validSlot())
			return;
		const SlotID to = hero->getSlotFor(town->getStackPtr(from)->getCreatureID());
		if(to.validSlot())
		{
			cb->mergeOrSwapStacks(town, hero, from, to);
			continue;
		}
		// no slot left: against its weakest stack, if clearly better
		SlotID weak;
		double weakValue = std::numeric_limits<double>::max();
		for(const auto & [slot, stack] : hero->Slots())
		{
			const double value = stackValue(stack.get());
			if(value < weakValue)
			{
				weakValue = value;
				weak = slot;
			}
		}
		if(!weak.validSlot() || best < 1.1 * weakValue)
			return;
		cb->swapCreatures(town, hero, from, weak);
	}
}

void AdventureAI::formWardens()
{
	// Wardens: the troops the main hero cannot lead get heroes of their own. They hold what the main
	// hero takes - the towns taken lately, the towns with enemy heroes about - and meet the raiders
	// there; where they stand they buy what grows for them. (Against Nullkiller2 we won every siege,
	// 16 to 57 a game, and the enemy took the towns back behind the main hero: 182,000 against 41,000
	// without a hero, two and a half days after we had taken them.)
	wardenCall = ObjectInstanceID();
	if(params.wardens <= 0)
	{
		wardenHeroes.clear();
		wardenHunting.clear();
		return;
	}
	for(auto it = wardenHeroes.begin(); it != wardenHeroes.end();)
	{
		const CGHeroInstance * hero = ownHero(*it);
		const double floor = 0.5 * (wardenBar.count(*it) ? wardenBar[*it] : params.wardenMinValue);
		if(!hero || hero->id == mainHero || static_cast<double>(hero->getArmyStrength()) < floor)
		{
			logAi->info("FairAI %s day %d: warden %s leads no longer (army %.0f, at least %.0f)", me.toString(), today,
				hero ? hero->getNameTranslated() : std::string("(lost)"), hero ? static_cast<double>(hero->getArmyStrength()) : 0.0, floor);
			wardenBar.erase(*it);
			wardenHunting.erase(*it);
			it = wardenHeroes.erase(it);
		}
		else
			++it;
	}
	// Hunter or keeper: a warden that beats the strongest enemy hero seen lately goes for the enemy's
	// heroes and towns like a leader; a weaker one holds our towns - behind the walls at night, out
	// for a day, gone before the army that beats it arrives. (As free leaders all of them, four
	// wardens of 150,000 to 270,000 were caught in a game where the enemy's best counted 1,700,000.)
	// (The enemy's best: the strongest of its heroes we have seen in the last sixty days and not
	// beaten since, grown by 3 % a day up to twice what we saw. Not the last three weeks only: a
	// warden hunted on the day the only enemy in sight was a scout, with the enemy's main hero - 15
	// times that - a week out of sight.)
	updateThreats();
	double foe = 0;
	bool armySeen = false;
	for(const auto & [type, seen] : enemySightings)
	{
		if(today - seen.day > 60)
			continue;
		foe = std::max(foe, seen.strength * std::min(2.0, 1.0 + 0.03 * (today - seen.day)));
		armySeen = armySeen || seen.army >= 20000;
	}
	for(const ObjectInstanceID & id : wardenHeroes)
	{
		const CGHeroInstance * hero = ownHero(id);
		if(!hero)
			continue;
		const bool was = wardenHunting.count(id) > 0;
		const double strength = fieldStrength(hero);
		bool now = armySeen && strength >= (was ? 1.0 : params.secondArmyEdge) * foe;
		// (back to the hunt three days after it gave it up at the earliest: in a probe game a warden changed its role 19 times)
		if(now && !was && wardenModeDay.count(id) && today - wardenModeDay[id] < 3)
			now = false;
		if(now != was)
		{
			wardenModeDay[id] = today;
			logAi->info("FairAI %s day %d: warden %s %s (in the field %.0f; the strongest enemy hero seen in sixty days counts %.0f%s)", me.toString(), today, hero->getNameTranslated(),
				now ? "hunts" : "keeps to our towns", strength, foe, armySeen ? "" : ", none with an army");
			if(now)
				wardenHunting.insert(id);
			else
				wardenHunting.erase(id);
		}
	}
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader)
		return;
	// where a warden stands in a town of ours, what has grown for it there is its own
	for(const ObjectInstanceID & id : std::set<ObjectInstanceID>(wardenHeroes))
	{
		const CGHeroInstance * hero = ownHero(id);
		const CGTownInstance * town = hero ? hero->getVisitedTown() : nullptr;
		if(!town || town->tempOwner != me)
			continue;
		const uint64_t before = hero->getArmyStrength();
		takeSecondLine(id, town);
		if(const auto * now = ownHero(id); now && now->getArmyStrength() > before)
			logAi->info("FairAI %s day %d: warden %s takes on troops in %s: army %llu -> %llu", me.toString(), today, now->getNameTranslated(), town->getNameTranslated(),
				static_cast<unsigned long long>(before), static_cast<unsigned long long>(now->getArmyStrength()));
	}
	if(static_cast<int>(wardenHeroes.size()) >= params.wardens || today < params.wardenFromDay)
		return;
	// a new one, where most waits for it
	const double bar = std::max(params.wardenMinValue, params.wardenShare * static_cast<double>(leader->getArmyStrength()));
	const CGTownInstance * best = nullptr;
	double bestStock = 0;
	for(const auto * town : perception.ownTowns())
	{
		const CGHeroInstance * guard = town->getGarrisonHero();
		const CGHeroInstance * visitor = town->getVisitingHero();
		if((guard && (isWarden(guard) || guard->id == mainHero)) || (visitor && (isWarden(visitor) || visitor->id == mainHero)))
			continue;
		const double stock = secondLine(town);
		if(stock >= bar && stock > bestStock)
		{
			best = town;
			bestStock = stock;
		}
	}
	if(!best)
		return;
	// who leads it: a hero of ours that stands there and is no link of the chain; else one is hired
	const CGHeroInstance * taker = nullptr;
	for(const CGHeroInstance * candidate : {best->getGarrisonHero(), best->getVisitingHero()})
	{
		if(!candidate || candidate->tempOwner != me || candidate->id == mainHero || leads(candidate)
			|| (chainActive && chainLinkOf(candidate->id)) || (supply && supply->courier == candidate->id))
			continue;
		taker = candidate;
		break;
	}
	if(!taker)
	{
		wardenCall = best->id; // hireHeroes: one for this town
		return;
	}
	const ObjectInstanceID id = taker->id;
	if(taker->isGarrisoned())
	{
		// out of the garrison with all of it; what the main hero can use goes back in
		if(best->getVisitingHero())
			return; // the gate is taken today
		swapGarrison(best);
		gateway.waitTillFree();
		for(int guard = 0; guard < GameConstants::ARMY_SIZE; ++guard)
		{
			const CGHeroInstance * now = ownHero(id);
			if(!now || now->isGarrisoned() || now->stacksCount() <= 1)
				break;
			const auto useful = usefulSlots(now);
			SlotID from;
			SlotID to;
			for(const SlotID & slot : useful)
			{
				const SlotID target = best->getSlotFor(now->getStackPtr(slot)->getCreatureID());
				if(target.validSlot())
				{
					from = slot;
					to = target;
					break;
				}
			}
			if(!from.validSlot())
				break;
			cb->mergeOrSwapStacks(now, best, from, to);
		}
	}
	takeSecondLine(id, best);
	const CGHeroInstance * now = ownHero(id);
	if(!now)
		return;
	const double army = static_cast<double>(now->getArmyStrength());
	if(army < 0.7 * bar)
	{
		logAi->debug("FairAI %s day %d: %s took the second line of %s, but %.0f is no army (needed %.0f)", me.toString(), today, now->getNameTranslated(), best->getNameTranslated(), army, bar);
		return;
	}
	wardenHeroes.insert(id);
	wardenBar[id] = bar;
	if(statsFile)
		stats[phaseOf(today)]["warden"] += 1;
	logAi->info("FairAI %s day %d: warden %s leads the second line of %s: army %.0f (needed %.0f; the main hero leads %llu)", me.toString(), today,
		now->getNameTranslated(), best->getNameTranslated(), army, bar, static_cast<unsigned long long>(leader->getArmyStrength()));
}

// ======================================================================= hero chain (relayChain)

const AdventureAI::ChainLink * AdventureAI::chainLinkOf(ObjectInstanceID hero) const
{
	for(const auto & link : chainLinks)
		if(link.hero == hero)
			return &link;
	return nullptr;
}

double AdventureAI::chainLoad(const CGHeroInstance * hero) const
{
	const CGHeroInstance * leader = ownHero(mainHero);
	return leader && hero && leader != hero ? transferGain(leader, hero) : 0.0;
}

std::set<SlotID> AdventureAI::usefulSlots(const CArmedInstance * army) const
{
	// Which stacks of `army` the main hero could take, as pickBestCreatures decides: its own kinds, as
	// many new kinds as it has free slots (the strongest first), and what is clearly better than its
	// weakest stacks. The rest - the creatures of another town, as a rule - is no load for the chain.
	std::set<SlotID> useful;
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader || !army)
		return useful;
	std::set<CreatureID> held;
	std::vector<double> ownValues;
	for(const auto & [slot, stack] : leader->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		held.insert(stack->getCreatureID());
		ownValues.push_back(stackValue(stack.get()));
	}
	std::sort(ownValues.begin(), ownValues.end());
	int room = GameConstants::ARMY_SIZE - static_cast<int>(held.size());
	std::vector<std::pair<double, SlotID>> order;
	for(const auto & [slot, stack] : army->Slots())
		if(stack && stack->getCreature() && stack->getCount() > 0)
			order.emplace_back(stackValue(stack.get()), slot);
	std::sort(order.begin(), order.end(), [](const auto & a, const auto & b) { return a.first > b.first; });
	size_t replaced = 0;
	for(const auto & [value, slot] : order)
	{
		const CreatureID kind = army->getStackPtr(slot)->getCreatureID();
		if(held.count(kind))
			useful.insert(slot);
		else if(room > 0)
		{
			--room;
			held.insert(kind);
			useful.insert(slot);
		}
		else if(replaced < ownValues.size() && value >= 1.1 * ownValues[replaced])
		{
			++replaced;
			held.insert(kind);
			useful.insert(slot);
		}
	}
	return useful;
}

void AdventureAI::relayTransfer(ObjectInstanceID receiverId, ObjectInstanceID giverId)
{
	const CGHeroInstance * receiver = ownHero(receiverId);
	const CGHeroInstance * giver = ownHero(giverId);
	if(!receiver || !giver)
		return;
	pickBestCreatures(receiver, giver);
	// The receiver's slots may be full of what the main hero cannot use (the army it was hired with,
	// creatures of another town): those change places with what the giver still carries for the main
	// hero. Whatever the giver ends up with goes back with it.
	for(int guard = 0; guard < GameConstants::ARMY_SIZE && receiverId != mainHero; ++guard)
	{
		gateway.checkInterruption();
		receiver = ownHero(receiverId);
		giver = ownHero(giverId);
		if(!receiver || !giver)
			return;
		SlotID from;
		double best = 0;
		for(const SlotID & slot : usefulSlots(giver))
		{
			const double value = stackValue(giver->getStackPtr(slot));
			if(value > best)
			{
				best = value;
				from = slot;
			}
		}
		const auto keep = usefulSlots(receiver);
		SlotID to;
		double worst = std::numeric_limits<double>::max();
		for(const auto & [slot, stack] : receiver->Slots())
		{
			const double value = stackValue(stack.get());
			if(!keep.count(slot) && value < worst)
			{
				worst = value;
				to = slot;
			}
		}
		// (what is left with the giver is worth less than what it would push out: done)
		if(!from.validSlot() || !to.validSlot() || best <= worst || best < 300)
			return;
		cb->swapCreatures(giver, receiver, from, to);
		receiver = ownHero(receiverId);
		giver = ownHero(giverId);
		if(receiver && giver)
			pickBestCreatures(receiver, giver);
	}
}

void AdventureAI::relayReturn(ObjectInstanceID receiverId, ObjectInstanceID giverId)
{
	// The other way at the same meeting: what the receiver holds and the main hero cannot use goes
	// back with the giver, a post nearer to the hub at every hand-over - until the hub's link leaves
	// it in the town. (Else it stays with the links: slow heroes in the open with a third of our troops.)
	if(receiverId == mainHero)
		return;
	for(int guard = 0; guard < GameConstants::ARMY_SIZE; ++guard)
	{
		gateway.checkInterruption();
		const CGHeroInstance * receiver = ownHero(receiverId);
		const CGHeroInstance * giver = ownHero(giverId);
		if(!receiver || !giver || receiver->stacksCount() <= 1)
			return;
		const auto keep = usefulSlots(receiver);
		if(keep.empty())
			return; // nothing for the main hero arrived: its own troops stay with it
		SlotID from;
		SlotID to;
		for(const auto & [slot, stack] : receiver->Slots())
		{
			if(!stack || !stack->getCreature() || keep.count(slot))
				continue;
			const SlotID target = giver->getSlotFor(stack->getCreatureID());
			if(target.validSlot())
			{
				from = slot;
				to = target;
				break;
			}
		}
		if(!from.validSlot())
			return;
		cb->mergeOrSwapStacks(receiver, giver, from, to);
	}
}

void AdventureAI::leaveTroops(ObjectInstanceID heroId, const CGTownInstance * town)
{
	// everything but one creature of the kind the hero keeps goes into the town's garrison
	for(int guard = 0; guard < 2 * GameConstants::ARMY_SIZE; ++guard)
	{
		gateway.checkInterruption();
		const CGHeroInstance * hero = ownHero(heroId);
		if(!hero || !town)
			return;
		const SlotID keep = keeperSlot(hero);
		SlotID from;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(stack && stack->getCreature() && slot != keep)
			{
				from = slot;
				break;
			}
		}
		if(from.validSlot())
		{
			const SlotID target = town->getSlotFor(hero->getStackPtr(from)->getCreatureID());
			if(!target.validSlot())
				return;
			cb->mergeOrSwapStacks(hero, town, from, target);
			continue;
		}
		const CStackInstance * last = keep.validSlot() ? hero->getStackPtr(keep) : nullptr;
		if(!last || last->getCount() <= 1)
			return;
		const SlotID target = town->getSlotFor(last->getCreatureID());
		if(target.validSlot())
			cb->splitStack(hero, town, keep, target, town->getStackCount(target) + last->getCount() - 1);
		return;
	}
}

void AdventureAI::loadChain(ObjectInstanceID heroId, const CGTownInstance * town)
{
	// A link takes on its load: troops before buildings - what waits is bought now -, and what the
	// main hero can use goes along. What it cannot use stays in the town and holds the walls.
	const CGHeroInstance * hero = ownHero(heroId);
	if(!hero || !town)
		return;
	if(hero->isGarrisoned())
	{
		const CGHeroInstance * visitor = town->getVisitingHero();
		if(visitor && visitor->tempOwner != me)
			return;
		swapGarrison(town); // into the gate (a hero of ours there changes places with it)
		gateway.waitTillFree();
		hero = ownHero(heroId);
		if(!hero || hero->isGarrisoned())
			return;
	}
	if(town->getGarrisonHero())
	{
		// another hero of ours holds the garrison: what is for sale and of use to the main hero goes
		// to the link, and so does what that hero holds of the main hero's kinds (the rest is its own)
		const ObjectInstanceID holderId = town->getGarrisonHero()->id;
		recruitOnly = 1;
		recruitInTown(town, hero, economy.rho > 1.5 ? 0 : 1000);
		recruitOnly = 0;
		for(int guard = 0; guard < GameConstants::ARMY_SIZE; ++guard)
		{
			hero = ownHero(heroId);
			const CGHeroInstance * holder = ownHero(holderId);
			if(!hero || !holder || holder->id == mainHero || holder->stacksCount() <= 1)
				break;
			SlotID from;
			SlotID to;
			for(const SlotID & slot : usefulSlots(holder))
			{
				const SlotID target = hero->getSlotFor(holder->getStackPtr(slot)->getCreatureID());
				if(target.validSlot())
				{
					from = slot;
					to = target;
					break;
				}
			}
			if(!from.validSlot())
				break;
			cb->mergeOrSwapStacks(holder, hero, from, to);
		}
		return;
	}
	recruitInTown(town, town->getUpperArmy(), economy.rho > 1.5 ? 0 : 1000);
	hero = ownHero(heroId);
	if(!hero)
		return;
	// out of the link's slots what is no load (one stack stays with a hero in any case: its fastest)
	{
		const auto useful = usefulSlots(hero);
		std::vector<SlotID> junk;
		SlotID fastest;
		int speed = -1;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || !stack->getCreature())
				continue;
			if(!useful.count(slot))
				junk.push_back(slot);
			if(stack->getInitiative() > speed)
			{
				speed = stack->getInitiative();
				fastest = slot;
			}
		}
		for(const SlotID & slot : junk)
		{
			hero = ownHero(heroId);
			if(!hero || hero->stacksCount() <= 1 || !hero->hasStackAtSlot(slot))
				break;
			if(junk.size() == hero->Slots().size() && slot == fastest)
				continue;
			const SlotID target = town->getSlotFor(hero->getStackPtr(slot)->getCreatureID());
			if(target.validSlot())
				cb->mergeOrSwapStacks(hero, town, slot, target);
		}
	}
	// ... and into them what is: the strongest first
	for(int guard = 0; guard < 2 * GameConstants::ARMY_SIZE; ++guard)
	{
		gateway.checkInterruption();
		hero = ownHero(heroId);
		if(!hero)
			return;
		SlotID from;
		SlotID to;
		double best = 0;
		for(const SlotID & slot : usefulSlots(town))
		{
			const CStackInstance * stack = town->getStackPtr(slot);
			const SlotID target = hero->getSlotFor(stack->getCreatureID());
			if(target.validSlot() && stackValue(stack) > best)
			{
				best = stackValue(stack);
				from = slot;
				to = target;
			}
		}
		if(!from.validSlot())
		{
			// no slot left for it: the link's weakest stack that is no load makes room
			const auto useful = usefulSlots(hero);
			const auto waiting = usefulSlots(town);
			SlotID out;
			double worst = std::numeric_limits<double>::max();
			for(const auto & [slot, stack] : hero->Slots())
			{
				if(!useful.count(slot) && stackValue(stack.get()) < worst)
				{
					worst = stackValue(stack.get());
					out = slot;
				}
			}
			if(waiting.empty() || !out.validSlot())
				return;
			cb->swapCreatures(hero, town, out, *waiting.begin());
			continue;
		}
		cb->mergeOrSwapStacks(town, hero, from, to);
	}
}

void AdventureAI::planChain(bool morning)
{
	// The hero chain. What grows in our towns reaches the main hero on the day it is bought: light
	// heroes stand a day's march apart on the road between the hub - the town where most grows -
	// and the main hero, and hand the load on from one to the next (a hero's movement points are
	// set in the morning; the army it takes over at noon does not slow it down today). In the logged
	// games 40 to 60 % of our troops stood in the towns from day 60 on, the first big battle was
	// lost by the side that had more troops than the attacker brought, and the main hero spent four
	// days out of ten walking home.
	const std::vector<ChainLink> before = chainLinks;
	const bool wasActive = chainActive;
	chainLinks.clear();
	chainActive = false;
	chainComplete = false;
	chainNeeded = 0;
	chainShort = 0;
	if(!params.relayChain)
		return;
	const CGHeroInstance * leader = ownHero(mainHero);
	const auto towns = perception.ownTowns();
	if(!leader || towns.empty())
		return;
	updateThreats();
	auto leaderPaths = computePaths(leader, false, 30);
	const double dayPoints = std::max(1, leader->movementPointsLimit(true));
	struct Source
	{
		const CGTownInstance * town;
		double growth;
		double cost;
	};
	std::vector<Source> sources;
	for(const auto * town : towns)
	{
		const CGPathNode * node = leaderPaths->getPathInfo(town->visitablePos());
		if(!node || !node->reachable())
			continue;
		double growth = 0;
		for(size_t level = 0; level < town->creatures.size(); ++level)
		{
			if(town->creatures[level].second.empty())
				continue;
			growth += town->creatureGrowth(static_cast<int>(level)) * town->creatures[level].second.back().toCreature()->getAIValue();
		}
		sources.push_back({town, growth, static_cast<double>(node->cost)});
	}
	if(sources.empty())
		return;
	// the hub: where most grows - the heaviest load takes the fast road. Once chosen it stays while
	// it grows four fifths of the best (posts that jump with every new dwelling are no posts)
	const Source * hub = &sources.front();
	for(const auto & source : sources)
		if(source.growth > hub->growth)
			hub = &source;
	for(const auto & source : sources)
		if(source.town->id == chainHub && source.growth >= 0.8 * hub->growth)
			hub = &source;
	chainHub = hub->town->id;
	// who could stand on a post
	std::vector<const CGHeroInstance *> pool;
	for(const auto * hero : perception.ownHeroes())
	{
		if(hero->id == mainHero || leads(hero) || isWarden(hero) || (supply && supply->courier == hero->id))
			continue;
		// (wardens) the hero hired for a town's second line waits there for it
		if(wardenCall.hasValue() && hero->getVisitedTown() && hero->getVisitedTown()->id == wardenCall && !chainLinkOf(hero->id))
			continue;
		pool.push_back(hero);
	}
	// How far apart: a fixed distance, below what a light hero marches in a day. (Taken from what our
	// links march at the moment, it changed from day to day - and with it every post on the road.)
	const double spacing = params.chainSpacing;
	const int hops = static_cast<int>(std::ceil(hub->cost * dayPoints / spacing));
	// The main hero within a march of the hub comes itself, as ever. (A chain once set up stays until
	// the main hero is well inside that march: heroes that are links one day and collectors the next
	// are neither.)
	if(hops < 2 && !(wasActive && hub->cost * dayPoints >= 0.7 * spacing))
		return;
	CGPath path;
	if(!leaderPaths->getPath(path, hub->town->visitablePos()) || path.nodes.size() < 3)
		return;
	chainActive = true;
	if(!wasActive && chainLastDelivery < today - 10)
		chainLastDelivery = today; // (the days without a delivery count from the day the chain is set up)

	std::vector<ChainLink> wanted;
	wanted.push_back({ObjectInstanceID(), hub->town->visitablePos(), hub->town->id, hub->cost});
	// posts on the road, counted from the hub (nodes[0] is the hub, nodes.back() the main hero's tile)
	auto standable = [&](const CGPathNode & node)
	{
		if(node.layer != EPathfindingLayer::LAND || node.action != EPathNodeAction::NORMAL || node.accessible != EPathAccessibility::ACCESSIBLE)
			return false;
		if(!cb->getVisitableObjs(node.coord, false).empty())
			return false;
		return threatAt(node.coord, ObjectInstanceID(), true) <= 0; // a light hero stands where no enemy we know of reaches
	};
	size_t lowest = 1;
	for(int k = 1; k < hops; ++k)
	{
		const double want = hub->cost - k * spacing / dayPoints; // days from the main hero
		size_t index = lowest;
		while(index + 2 < path.nodes.size() && path.nodes[index + 1].cost >= want)
			++index;
		// not a place to stand: back towards the hub, half a post's distance at most
		const double limit = want + 0.5 * spacing / dayPoints;
		while(index >= lowest && !standable(path.nodes[index]) && path.nodes[index].cost <= limit)
			--index;
		if(index < lowest || index + 1 >= path.nodes.size() || !standable(path.nodes[index]))
			break; // the road is not ours from here on: the chain ends at the post before
		wanted.push_back({ObjectInstanceID(), path.nodes[index].coord, ObjectInstanceID(), static_cast<double>(path.nodes[index].cost)});
		lowest = index + 1;
	}
	const int roadPosts = static_cast<int>(wanted.size()) - 1;
	// side towns: a link stands in each (the two that grow most) and brings what grows there to the
	// nearest link on the road, or to the main hero
	std::vector<const Source *> side;
	for(const auto & source : sources)
		if(source.town != hub->town && source.growth >= std::max(1500.0, 0.15 * hub->growth))
			side.push_back(&source);
	std::sort(side.begin(), side.end(), [](const Source * a, const Source * b) { return a->growth > b->growth; });
	for(size_t i = 0; i < side.size() && i < 2; ++i)
		wanted.push_back({ObjectInstanceID(), side[i]->town->visitablePos(), side[i]->town->id, side[i]->cost});
	chainNeeded = std::min<int>(static_cast<int>(wanted.size()), params.chainMaxLinks);
	// (wardens) of the eight heroes the game allows, the wardens' places stay free
	if(params.wardens > 0 && today >= params.wardenFromDay)
		chainNeeded = std::min(chainNeeded, std::max(1, params.maxHeroes - 1 - params.wardens));

	// who stands where: whoever held a post yesterday keeps it, else the nearest hero
	// (the first three weeks the scouts go on scouting: what they find is what the chain will feed)
	const int spare = today < 22 ? std::max(0, params.scouts) : 0;
	const int most = std::min(chainNeeded, static_cast<int>(pool.size()) - spare);
	for(size_t i = 0; i < wanted.size() && static_cast<int>(chainLinks.size()) < most; ++i)
	{
		const ChainLink & want = wanted[i];
		size_t best = pool.size();
		double bestCost = std::numeric_limits<double>::max();
		for(size_t h = 0; h < pool.size(); ++h)
		{
			const int3 at = pool[h]->visitablePos();
			double cost = std::max(std::abs(at.x - want.post.x), std::abs(at.y - want.post.y)) + (at.z != want.post.z ? 60 : 0);
			for(const auto & old : before)
			{
				if(old.hero != pool[h]->id)
					continue;
				if(want.town.hasValue() ? old.town == want.town : (!old.town.hasValue() && old.post.z == want.post.z && old.post.dist2d(want.post) <= 8))
					cost -= 1000;
			}
			if(cost < bestCost)
			{
				bestCost = cost;
				best = h;
			}
		}
		if(best >= pool.size())
			break;
		ChainLink link = want;
		link.road = static_cast<int>(i) <= roadPosts;
		link.hero = pool[best]->id;
		pool.erase(pool.begin() + best);
		chainLinks.push_back(link);
	}
	chainShort = static_cast<int>(wanted.size()) - static_cast<int>(chainLinks.size());
	// the road is manned when the hub and every post between it and the main hero has its hero
	chainComplete = roadPosts == hops - 1 && static_cast<int>(chainLinks.size()) >= hops;
	if(morning && logAi->isDebugEnabled())
	{
		for(const auto & link : chainLinks)
		{
			const bool known = std::any_of(before.begin(), before.end(), [&](const ChainLink & old) { return old.hero == link.hero && old.post == link.post; });
			const CGHeroInstance * hero = ownHero(link.hero);
			if(!known && hero)
				logAi->debug("FairAI %s day %d: chain post %s at %s%s (%.1f days from the main hero, now at %s)", me.toString(), today, hero->getNameTranslated(), link.post.toString(),
					link.town.hasValue() ? (link.town == chainHub ? " - the hub" : " - a side town") : "", link.fromMain, hero->visitablePos().toString());
		}
	}
	if(morning && chainLogDay != today)
	{
		chainLogDay = today;
		logAi->info("FairAI %s day %d: chain of %d links (%d posts on the road of %d wanted %.0f points apart, short by %d), hub %s %.1f days from the main hero", me.toString(), today,
			static_cast<int>(chainLinks.size()), roadPosts, hops - 1, spacing, chainShort, hub->town->getNameTranslated(), hub->cost);
	}
}

bool AdventureAI::walkTo(ObjectInstanceID heroId, const int3 & tile)
{
	// tile by tile towards `tile`, as far as today's movement points go; true when the hero got somewhere
	bool moved = false;
	for(int step = 0; step < 80; ++step)
	{
		gateway.checkInterruption();
		const CGHeroInstance * hero = ownHero(heroId);
		if(!hero || hero->movementPointsRemaining() <= 0 || hero->visitablePos() == tile)
			return moved;
		auto paths = computePaths(hero, false, 8);
		const int3 from = hero->visitablePos();
		const int points = hero->movementPointsRemaining();
		const int met = exchanges.load();
		activeHero = heroId.getNum();
		const bool sent = stepTowards(hero, tile, *paths);
		if(sent)
			gateway.waitTillFree();
		activeHero = -1;
		hero = ownHero(heroId);
		if(!hero || !sent)
			return moved;
		if(exchanges.load() != met)
			return true; // met the hero that stands there
		if(hero->visitablePos() == from && !madeWay)
			return moved || hero->movementPointsRemaining() != points; // a visit next door (a town with our hero inside), or no way on
		moved = true;
	}
	return moved;
}

std::vector<ObjectInstanceID> AdventureAI::chainRoute(ObjectInstanceID start) const
{
	// From `start` to the main hero over links that have their day's march before them, every hop
	// within today's reach of the hero that makes it - by its own ways, from where it really stands.
	// The fewest hops. Empty: no way today. (Asking only whether everybody stood on its post, three
	// weeks out of four began without a delivery: the road changes with every step of the main hero.)
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader || !ownHero(start) || start == mainHero)
		return {};
	std::vector<ObjectInstanceID> nodes;
	for(const auto & link : chainLinks)
	{
		const CGHeroInstance * hero = ownHero(link.hero);
		if(link.hero == start || !hero || chainUsedToday.count(link.hero) || hero->movementPointsRemaining() < 0.9 * hero->movementPointsLimit(true))
			continue;
		nodes.push_back(link.hero);
	}
	std::map<ObjectInstanceID, ObjectInstanceID> from;
	std::set<ObjectInstanceID> seen{start};
	std::vector<ObjectInstanceID> queue{start};
	for(size_t head = 0; head < queue.size(); ++head)
	{
		const ObjectInstanceID at = queue[head];
		const CGHeroInstance * hero = ownHero(at);
		if(!hero)
			continue;
		auto paths = computePaths(hero, false, 2);
		auto reaches = [&](const CGHeroInstance * other)
		{
			const CGPathNode * node = other ? paths->getPathInfo(other->visitablePos()) : nullptr;
			return node && node->reachable() && node->turns == 0;
		};
		if(reaches(leader))
		{
			std::vector<ObjectInstanceID> route{mainHero, at};
			for(ObjectInstanceID step = at; from.count(step); step = from[step])
				route.push_back(from[step]);
			std::reverse(route.begin(), route.end());
			return route;
		}
		for(const ObjectInstanceID & id : nodes)
		{
			if(seen.count(id) || !reaches(ownHero(id)))
				continue;
			seen.insert(id);
			from[id] = at;
			queue.push_back(id);
		}
	}
	return {};
}

void AdventureAI::relayRun(const std::vector<ObjectInstanceID> & route)
{
	const CGHeroInstance * leader = ownHero(mainHero);
	const CGHeroInstance * first = route.empty() ? nullptr : ownHero(route.front());
	if(!leader || !first || route.size() < 2)
		return;
	const double load = chainLoad(first);
	const std::string from = first->getVisitedTown() ? first->getVisitedTown()->getNameTranslated() : first->visitablePos().toString();
	const uint64_t leaderBefore = leader->getArmyStrength();
	std::string way = first->getNameTranslated();
	bool delivered = false;
	int handed = 0;
	ObjectInstanceID carrierId = route.front();
	for(size_t hop = 0; hop + 1 < route.size(); ++hop)
	{
		gateway.checkInterruption();
		carrierId = route[hop];
		const ObjectInstanceID next = route[hop + 1];
		const CGHeroInstance * carrier = ownHero(carrierId);
		const CGHeroInstance * receiver = ownHero(next);
		if(!carrier || !receiver)
			break;
		if(carrier->isGarrisoned())
		{
			// out of the garrison (a hero of ours in the gate changes places with it)
			const CGTownInstance * town = carrier->getVisitedTown();
			if(!town || (town->getVisitingHero() && town->getVisitingHero()->tempOwner != me))
				break;
			swapGarrison(town);
			gateway.waitTillFree();
			carrier = ownHero(carrierId);
			if(!carrier || carrier->isGarrisoned())
				break;
		}
		if(receiver->isGarrisoned() && next != mainHero)
		{
			// a link inside a town comes to the gate: there it is met like any hero
			const CGTownInstance * town = receiver->getVisitedTown();
			if(town && !town->getVisitingHero())
			{
				swapGarrison(town);
				gateway.waitTillFree();
			}
		}
		receiver = ownHero(next);
		if(!receiver)
			break;
		relayTo = next;
		const int met = exchanges.load();
		walkTo(carrierId, receiver->visitablePos());
		relayTo = ObjectInstanceID();
		chainUsedToday.insert(carrierId);
		carrier = ownHero(carrierId);
		receiver = ownHero(next);
		if(!carrier || !receiver)
			break;
		if(exchanges.load() == met)
		{
			// in a town with the other one in its garrison nobody announces a meeting
			const CGTownInstance * town = carrier->getVisitedTown();
			if(!town || receiver->getVisitedTown() != town)
			{
				way += " > did not reach " + receiver->getNameTranslated();
				break;
			}
			relayTransfer(next, carrierId);
			relayReturn(next, carrierId);
		}
		++handed;
		way += " > " + receiver->getNameTranslated();
		if(next == mainHero)
			delivered = true;
	}
	leader = ownHero(mainHero);
	const double got = leader ? static_cast<double>(leader->getArmyStrength()) - static_cast<double>(leaderBefore) : 0.0;
	if(delivered)
		chainLastDelivery = today;
	if(statsFile)
		stats[phaseOf(today)][delivered ? "chainDelivered" : "chainStuck"] += 1;
	std::string rest;
	if(const CGHeroInstance * last = ownHero(carrierId); delivered && last && logAi->isDebugEnabled())
	{
		for(const auto & [slot, stack] : last->Slots())
			if(stack && stack->getCreature())
				rest += boost::str(boost::format(" %d %s") % stack->getCount() % stack->getCreature()->getJsonKey());
		rest = "; the last link keeps" + rest;
	}
	logAi->info("FairAI %s chain day %d: %d links, load %.0f from %s, delivered %.0f to %s (short by %d links); handed on %d times: %s%s", me.toString(), today,
		static_cast<int>(chainLinks.size()), load, from, std::max(0.0, got), leader ? leader->getNameTranslated() : std::string("?"), chainShort, handed, way, rest);
}

void AdventureAI::runRelay()
{
	chainUsedToday.clear();
	if(!params.relayChain || !chainActive || chainLinks.empty())
		return;
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader)
		return;
	const double army = std::max(1.0, static_cast<double>(leader->getArmyStrength()));
	const double least = std::max(800.0, 0.03 * army);
	auto fresh = [this](const CGHeroInstance * hero)
	{
		return hero && !chainUsedToday.count(hero->id) && hero->movementPointsRemaining() >= 0.9 * hero->movementPointsLimit(true);
	};
	// 1. A load that did not get through yesterday goes on, as soon as there is a way.
	{
		std::vector<ObjectInstanceID> carriers;
		for(const auto & link : chainLinks)
		{
			const CGHeroInstance * hero = ownHero(link.hero);
			const CGTownInstance * town = hero ? hero->getVisitedTown() : nullptr;
			if(fresh(hero) && !(town && town->id == link.town) && chainLoad(hero) >= least)
				carriers.push_back(link.hero);
		}
		for(const ObjectInstanceID & id : carriers)
		{
			if(!fresh(ownHero(id)))
				continue;
			const auto route = chainRoute(id);
			if(!route.empty())
				relayRun(route);
		}
	}
	// 2. What waits in the towns where a link stands: the hub first, then where most waits. On the
	// first day of a week (the towns have grown), and on its second to fifth day when enough waits -
	// on the first day of the next the links are back on their posts.
	struct Job
	{
		ObjectInstanceID hero;
		const CGTownInstance * town;
		double stock;
	};
	std::vector<Job> jobs;
	for(const auto & link : chainLinks)
	{
		const CGHeroInstance * hero = ownHero(link.hero);
		const CGTownInstance * town = hero ? hero->getVisitedTown() : nullptr;
		if(!fresh(hero) || !town || town->id != link.town || town->tempOwner != me)
			continue;
		jobs.push_back({link.hero, town, townTroops(town, leader) + (hero->isGarrisoned() ? 0.0 : transferGain(leader, hero))});
	}
	std::sort(jobs.begin(), jobs.end(), [this](const Job & a, const Job & b)
	{
		if((a.town->id == chainHub) != (b.town->id == chainHub))
			return a.town->id == chainHub;
		return a.stock > b.stock;
	});
	const int weekday = (today - 1) % 7;
	for(const Job & job : jobs)
	{
		auto last = chainTownRun.find(job.town->id);
		const bool due = job.stock >= least
			&& (weekday == 0 || (weekday <= 4 && job.stock >= params.chainShare * army && (last == chainTownRun.end() || today - last->second >= 3)));
		if(!due || !fresh(ownHero(job.hero)))
			continue;
		const auto route = chainRoute(job.hero);
		if(route.empty())
		{
			// the load waits in the town - where the main hero can come for it, as before the chain
			std::string missing;
			for(const auto & link : chainLinks)
			{
				const CGHeroInstance * hero = ownHero(link.hero);
				if(link.road && hero && (hero->visitablePos().z != link.post.z
					|| std::max(std::abs(hero->visitablePos().x - link.post.x), std::abs(hero->visitablePos().y - link.post.y)) > 2))
					missing += " " + hero->getNameTranslated() + " at " + hero->visitablePos().toString() + " for " + link.post.toString();
			}
			logAi->info("FairAI %s chain day %d: %.0f waits in %s, no way along the chain to the main hero today (road manned %d, short by %d; not on their posts:%s): no run", me.toString(), today,
				job.stock, job.town->getNameTranslated(), chainComplete ? 1 : 0, chainShort, missing.empty() ? " -" : missing);
			continue;
		}
		chainLastRun = today;
		chainTownRun[job.town->id] = today;
		loadChain(job.hero, job.town);
		if(chainLoad(ownHero(job.hero)) < least)
			continue;
		relayRun(route);
	}
}

std::vector<Target> AdventureAI::supplyTargets(const CGHeroInstance * hero, const CPathsInfo & paths)
{
	std::vector<Target> targets;
	if(!supply)
		return targets;
	const CGHeroInstance * leader = ownHero(mainHero);
	if(leader == hero)
		leader = nullptr; // no run to oneself (chooseMainHero ends such a run; this is the second lock)
	// can the hero still take a step towards `tile` today? (a path exists, and the next tile is within today's movement)
	auto stepToday = [&](const int3 & tile) -> int // 1 yes, 0 not today, -1 no way
	{
		CGPath path;
		if(!paths.getPath(path, tile) || path.nodes.size() < 2 || failedToday.count({hero->id.getNum(), tile}))
			return -1;
		return path.nodes[path.nodes.size() - 2].turns > 0 ? 0 : 1;
	};
	if(supply->loading)
	{
		// (supplyRuns 2) called to the town: walk there and load
		const CGTownInstance * town = nullptr;
		for(const auto * t : perception.ownTowns())
			if(t->id == supply->town)
				town = t;
		if(!town)
		{
			supply.reset(); // the town is lost
			return targets;
		}
		if(hero->getVisitedTown() != town)
		{
			const int step = stepToday(town->visitablePos());
			const CGPathNode * node = paths.getPathInfo(town->visitablePos());
			if(step < 0 || !node || (town->getVisitingHero() && town->getVisitingHero() != hero))
			{
				logAi->debug("FairAI %s day %d: supply run of %s given up (no way to %s, or another hero stands in its gate)", me.toString(), today,
					hero->getNameTranslated(), town->getNameTranslated());
				supply.reset();
				return targets;
			}
			if(step == 1)
			{
				Target t;
				t.tile = town->visitablePos();
				t.object = town->id;
				t.value = 100000;
				t.travel = node->cost;
				t.score = 100000;
				t.description = "load";
				targets.push_back(t);
			}
			return targets;
		}
		const ObjectInstanceID heroId = hero->id;
		recruitInTown(town, hero, economy.rho > 1.5 ? 0 : 1000);
		if(const auto * now = ownHero(heroId))
			pickBestCreatures(now, town);
		hero = ownHero(heroId);
		leader = ownHero(mainHero);
		if(!hero)
			return targets;
		if(leader == hero)
			leader = nullptr;
		supply->loading = false;
		logAi->info("FairAI %s day %d: supply run - %s takes %llu from %s to %s", me.toString(), today, hero->getNameTranslated(),
			static_cast<unsigned long long>(hero->getArmyStrength()), town->getNameTranslated(), leader ? leader->getNameTranslated() : std::string("?"));
	}
	if(leader && !supply->returning && leader->getVisitedTown() && leader->getVisitedTown() == hero->getVisitedTown())
	{
		// both in the same town, one in the gate and one in the garrison: hand over on the spot
		const ObjectInstanceID heroId = hero->id;
		pickBestCreatures(leader, hero);
		hero = ownHero(heroId);
		leader = ownHero(mainHero);
		if(!hero)
			return targets;
		supply->returning = true;
		logAi->debug("FairAI %s day %d: supply run of %s: handed over in town", me.toString(), today, hero->getNameTranslated());
	}
	if(!leader || transferGain(leader, hero) < 1)
	{
		if(!supply->returning)
			logAi->debug("FairAI %s day %d: supply run of %s: delivered", me.toString(), today, hero->getNameTranslated());
		supply->returning = true;
	}
	if(!supply->returning)
	{
		const CGPathNode * node = paths.getPathInfo(leader->visitablePos());
		int step = stepToday(leader->visitablePos());
		// (safeParts) the load does not spend a night on the road: the courier sets out only when it
		// arrives today, and waits in a town of ours otherwise
		if(params.safeParts && step >= 0 && node && node->turns > 0)
			step = -1;
		const bool unsafe = step >= 0 && node && supplyRoadThreat(node) > static_cast<double>(hero->getArmyStrength());
		if(step == 1 && !unsafe)
		{
			Target t;
			t.tile = leader->visitablePos();
			t.object = leader->id;
			t.value = 100000;
			t.travel = node->cost;
			t.score = 100000;
			t.description = "supply";
			targets.push_back(t);
			supply->waiting = false;
			return targets;
		}
		if(step == 0 && !unsafe)
			return targets; // on the way: tomorrow
		supply->waiting = true;
		// no way, or enemies about: wait in a town of ours (below) and try again tomorrow
		if(supplyLog != today)
			logAi->debug("FairAI %s day %d: supply run of %s at %s waits (%s; leader at %s%s%s, node %s accessible %d action %d turns %d)", me.toString(), today,
				hero->getNameTranslated(), hero->visitablePos().toString(), unsafe ? "the road is not safe" : "no way to the leader",
				leader->visitablePos().toString(), leader->getVisitedTown() ? " in town" : "", leader->isGarrisoned() ? " garrisoned" : "",
				node && node->reachable() ? "reachable" : "unreachable", node ? static_cast<int>(node->accessible) : -1,
				node ? static_cast<int>(node->action) : -1, node ? static_cast<int>(node->turns) : -1);
		supplyLog = today;
	}
	// to a town of ours: the one it came from, else the nearest
	if(hero->getVisitedTown())
	{
		if(supply->returning)
			supply.reset(); // done; with troops still to deliver it waits here for a way
		return targets;
	}
	const CGTownInstance * home = nullptr;
	double homeCost = 1e9;
	double realCost = 0;
	for(const auto * town : perception.ownTowns())
	{
		if(town->getVisitingHero())
			continue;
		const CGPathNode * node = paths.getPathInfo(town->visitablePos());
		if(!node || !node->reachable() || stepToday(town->visitablePos()) < 0)
			continue;
		const double cost = node->cost - (town->id == supply->town ? 0.5 : 0.0);
		if(cost < homeCost)
		{
			home = town;
			homeCost = cost;
			realCost = node->cost;
		}
	}
	if(!home)
	{
		if(supply->returning)
			supply.reset(); // nowhere to go: it plays as any other hero from tomorrow
		return targets;
	}
	if(stepToday(home->visitablePos()) != 1)
		return targets;
	Target t;
	t.tile = home->visitablePos();
	t.object = home->id;
	t.value = 1;
	t.travel = realCost;
	t.score = 1;
	t.description = "home";
	targets.push_back(t);
	return targets;
}

bool AdventureAI::swapGarrison(const CGTownInstance * town)
{
	// The server's own rules for the swap (CGameHandler::garrisonSwap): a hero going into the garrison takes the
	// town's troops into its army - they must fit into its seven slots; a hero coming out must not be one too many
	// on the map; with nobody in the town there is nothing to swap. A request the server refuses is announced to
	// every player as "Server encountered a problem" (owner's game of 6.12.2026: such messages every day).
	if(!town)
		return false;
	const CGHeroInstance * inside = town->getGarrisonHero();
	const CGHeroInstance * gate = town->getVisitingHero();
	const char * why = nullptr;
	if(!inside && !gate)
		why = "nobody is in the town";
	else if(!inside && !gate->canBeMergedWith(*town))
		why = "the town's troops do not fit into the army of the hero in the gate";
	else if(inside && !gate && cb->howManyHeroes(false) >= cb->getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP))
		why = "no more heroes of ours may stand on the map";
	if(why)
	{
		if(swapLog.insert({today, town->id.getNum()}).second)
			logAi->debug("FairAI %s day %d: no garrison swap in %s - %s", me.toString(), today, town->getNameTranslated(), why);
		return false;
	}
	cb->swapGarrisonHero(town);
	return true;
}

void AdventureAI::clearGate(const CGTownInstance * town, const CGHeroInstance * mainHero)
{
	const CGHeroInstance * visitor = town->getVisitingHero();
	if(!visitor || visitor == mainHero || visitor->tempOwner != me)
		return;
	if(!town->getGarrisonHero() && visitor->canBeMergedWith(*town))
	{
		logAi->debug("FairAI %s: %s steps into the garrison of %s to let %s in", me.toString(), visitor->getNameTranslated(),
			town->getNameTranslated(), mainHero->getNameTranslated());
		swapGarrison(town);
		gateway.waitTillFree();
		return;
	}
	// The garrison is taken by another hero of ours, or its troops and the visitor's do not fit into
	// one army: the visitor leaves the gate by the nearest free tile instead - once the main hero is
	// about to arrive. (With both places taken the main hero could never enter: it kept walking up
	// to the gate for the troops inside, day after day.)
	const int3 gate = town->visitablePos();
	if(mainHero->visitablePos().z != gate.z || mainHero->visitablePos().dist2d(gate) > 10)
		return;
	leaveGate(town, mainHero->visitablePos(), mainHero->getNameTranslated());
}

bool AdventureAI::leaveGate(const CGTownInstance * town, const int3 & keepFree, const std::string & forWhom)
{
	// our hero in the gate steps onto the nearest free tile next to it (it needs movement points for that)
	const CGHeroInstance * visitor = town->getVisitingHero();
	if(!visitor || visitor->tempOwner != me)
		return false;
	const int3 gate = town->visitablePos();
	auto paths = computePaths(visitor, false);
	int3 best(-1);
	float bestCost = std::numeric_limits<float>::max();
	for(int dx = -1; dx <= 1; ++dx)
	{
		for(int dy = -1; dy <= 1; ++dy)
		{
			const int3 tile(gate.x + dx, gate.y + dy, gate.z);
			if(tile == gate || tile == keepFree || !cb->isInTheMap(tile))
				continue;
			const CGPathNode * node = paths->getPathInfo(tile);
			if(node && node->reachable() && node->turns == 0 && node->action == EPathNodeAction::NORMAL && node->cost < bestCost)
			{
				best = tile;
				bestCost = node->cost;
			}
		}
	}
	if(!best.isValid())
		return false;
	logAi->debug("FairAI %s: %s leaves the gate of %s to let %s in", me.toString(), visitor->getNameTranslated(),
		town->getNameTranslated(), forWhom);
	cb->moveHero(visitor, visitor->convertFromVisitablePos(best), false);
	gateway.waitTillFree();
	return !town->getVisitingHero();
}

bool AdventureAI::wouldLead(const CGHeroInstance * candidate) const
{
	// clearly the more experienced leader: five levels or more above the hero that leads now, and
	// worth a tenth more to an army (a hero of level 20 is not replaced by one of level 24: the
	// walk to hand over the army costs more than the difference brings)
	const CGHeroInstance * current = ownHero(mainHero);
	if(!current)
		return true;
	if(current == candidate)
		return false;
	return candidate->level >= current->level + 5 && commanderFactor(candidate) >= 1.1 * commanderFactor(current);
}

void AdventureAI::takeCommand(const CGHeroInstance * veteran, const CGTownInstance * town, bool returning)
{
	// (veterans 2) An experienced hero is back - as a rule our own main hero, which fled from a lost
	// battle and waits in the tavern with its levels, skills, spells and artifacts until the week
	// ends. Until now nobody hired it: the troops at home went to whoever held most of them, a hero
	// of level 1 (in one game such a hero lost 173,000 to an army of 222,000 that lost 4,000; its
	// level 12 predecessor sat in the tavern). The veteran leads again if it is clearly the more
	// experienced: it takes the troops that stand in this town and those of the hero that led until
	// now if that one is here, and for a week the lead is its own - whoever holds troops elsewhere
	// brings them, as heroes do for the main hero.
	// (rehireLeader) our main hero back from its retreat always leads again (owner's word of 4.12.2026:
	// the main hero stays the same)
	if(!returning && !wouldLead(veteran))
		return;
	const CGHeroInstance * old = ownHero(mainHero);
	const ObjectInstanceID id = veteran->id;
	const ObjectInstanceID oldId = old ? old->id : ObjectInstanceID();
	const std::string oldName = old ? old->getNameTranslated() + " (level " + std::to_string(old->level) + ")" : std::string("nobody");
	const double before = static_cast<double>(veteran->getArmyStrength());
	mainHero = id;
	veteranMain = id;
	veteranUntil = today + 7;
	const CGHeroInstance * guard = town->getGarrisonHero();
	if(guard && guard != veteran && guard->tempOwner == me && (guard == old || !params.townHeroes))
	{
		// (a town's hero keeps the town's troops - townHeroes -, the leader it replaces hands over)
		pickBestCreatures(veteran, guard);
		if(const auto * now = ownHero(id))
			exchangeArtifacts(now, town->getGarrisonHero());
	}
	else if(!guard)
		pickBestCreatures(veteran, town);
	// the hero that led until now has just stepped out of the gate: it walks back in and hands over
	old = ownHero(oldId);
	if(old && !old->isGarrisoned() && old->visitablePos() != town->visitablePos() && old->visitablePos().z == town->visitablePos().z
		&& old->visitablePos().dist2d(town->visitablePos()) < 2 && old->movementPointsRemaining() > 0)
	{
		cb->moveHero(old, old->convertFromVisitablePos(town->visitablePos()), false);
		gateway.waitTillFree();
	}
	const CGHeroInstance * now = ownHero(id);
	if(!now)
	{
		mainHero = oldId;
		return;
	}
	if(statsFile)
		stats[phaseOf(today)]["veteranBack"] += 1;
	logAi->info("FairAI %s day %d: %s (level %d) is back and takes command in %s: army %.0f -> %.0f; the lead was with %s", me.toString(), today, now->getNameTranslated(),
		static_cast<int>(now->level), town->getNameTranslated(), before, static_cast<double>(now->getArmyStrength()), oldName);
}

double AdventureAI::commanderFactor(const CGHeroInstance * hero) const
{
	if(!hero)
		return 1.0;
	return fieldStrength(hero) / std::max(1.0, static_cast<double>(hero->getArmyStrength()));
}

namespace
{
std::map<CreatureID, int> armyKinds(const CArmedInstance * army)
{
	std::map<CreatureID, int> kinds;
	for(const auto & [slot, stack] : army->Slots())
	{
		if(stack && stack->getCreature())
			kinds[stack->getCreatureID()] += stack->getCount();
	}
	return kinds;
}
}

void AdventureAI::arrangeTowns()
{
	if(!params.nightWatch)
		return;
	for(const auto * town : perception.ownTowns())
	{
		const CGHeroInstance * visitor = town->getVisitingHero();
		const CGHeroInstance * guard = town->getGarrisonHero();
		if(!visitor || !guard || visitor->tempOwner != me || guard->tempOwner != me)
			continue;
		// Whoever stands in the gate meets the attacker first - in the open field and alone (the
		// game's rule for a town that holds a hero in the garrison and one in the gate). A hero that
		// beats whatever can come is the best gate there is; anything less belongs behind the walls.
		const double threat = threatAt(town->visitablePos());
		if(threat <= 0 || fieldStrength(visitor) >= params.heroEdge * threat)
			continue;
		const bool visitorCommands = commanderFactor(visitor) > commanderFactor(guard) * 1.02;
		const ObjectInstanceID insideId = visitorCommands ? visitor->id : guard->id;
		const ObjectInstanceID outsideId = visitorCommands ? guard->id : visitor->id;
		NightLoan loan;
		loan.inside = insideId;
		loan.outside = outsideId;
		loan.insideHad = armyKinds(visitorCommands ? visitor : guard);
		loan.outsideHad = armyKinds(visitorCommands ? guard : visitor);
		const double before = static_cast<double>((visitorCommands ? visitor : guard)->getArmyStrength());
		const double gateAlone = fieldStrength(visitor);
		if(visitorCommands)
		{
			swapGarrison(town);
			gateway.waitTillFree();
		}
		const CGHeroInstance * inside = ownHero(insideId);
		const CGHeroInstance * outside = ownHero(outsideId);
		if(!inside || !outside || town->getGarrisonHero() != inside || town->getVisitingHero() != outside)
			continue; // the swap was refused: nothing pooled, nothing to undo
		pickBestCreatures(inside, outside);
		inside = ownHero(insideId);
		outside = ownHero(outsideId);
		if(!inside || !outside)
			continue;
		nightLoans.push_back(loan);
		if(statsFile)
			stats[phaseOf(today)]["nightWatch"] += 1;
		logAi->info("FairAI %s day %d: night watch in %s (up to %.0f could come, the gate alone held %.0f) - %s commands inside the walls with %.0f (had %.0f), %s waits in the gate with %.0f",
			me.toString(), today, town->getNameTranslated(), threat, gateAlone, inside->getNameTranslated(),
			static_cast<double>(inside->getArmyStrength()), before, outside->getNameTranslated(), static_cast<double>(outside->getArmyStrength()));
	}
}

void AdventureAI::restoreNightWatch()
{
	// What was pooled for the night goes back: every hero gets the kinds and numbers it had (less
	// what fell, should the town have been attacked). A hero that fell leaves its share with the other.
	for(const auto & loan : nightLoans)
	{
		const CGHeroInstance * inside = ownHero(loan.inside);
		const CGHeroInstance * outside = ownHero(loan.outside);
		if(!inside || !outside || !inside->getVisitedTown() || inside->getVisitedTown() != outside->getVisitedTown())
			continue;
		struct Party
		{
			const CGHeroInstance * hero;
			const std::map<CreatureID, int> * had;
		};
		const std::array<Party, 2> parties = {Party{inside, &loan.insideHad}, Party{outside, &loan.outsideHad}};
		auto surplus = [](const Party & party, const CreatureID & kind)
		{
			int have = 0;
			for(const auto & [slot, stack] : party.hero->Slots())
				have += stack && stack->getCreature() && stack->getCreatureID() == kind ? stack->getCount() : 0;
			auto it = party.had->find(kind);
			return have - (it != party.had->end() ? it->second : 0);
		};
		for(int guard = 0; guard < 40; ++guard)
		{
			gateway.checkInterruption();
			bool acted = false;
			// a kind one hero holds more of than it owned goes to the other: into its stack of that kind or a free slot
			for(int side = 0; side < 2 && !acted; ++side)
			{
				const Party & from = parties[side];
				const Party & to = parties[1 - side];
				for(const auto & [slot, stack] : from.hero->Slots())
				{
					if(!stack || !stack->getCreature())
						continue;
					int move = std::min<int>(surplus(from, stack->getCreatureID()), stack->getCount());
					if(from.hero->stacksCount() == 1 && move >= stack->getCount())
						move = stack->getCount() - 1; // a hero keeps one creature
					if(move <= 0)
						continue;
					const SlotID target = to.hero->getSlotFor(stack->getCreatureID());
					if(!target.validSlot())
						continue;
					if(move >= stack->getCount())
						cb->mergeOrSwapStacks(from.hero, to.hero, slot, target);
					else
						cb->splitStack(from.hero, to.hero, slot, target, to.hero->getStackCount(target) + move);
					acted = true;
					break;
				}
			}
			if(acted)
				continue;
			// both armies full of the other's kinds: two whole stacks in the wrong army change places
			SlotID wrong[2];
			for(int side = 0; side < 2; ++side)
			{
				for(const auto & [slot, stack] : parties[side].hero->Slots())
				{
					if(stack && stack->getCreature() && surplus(parties[side], stack->getCreatureID()) >= stack->getCount())
					{
						wrong[side] = slot;
						break;
					}
				}
			}
			if(!wrong[0].validSlot() || !wrong[1].validSlot())
				break;
			cb->swapCreatures(inside, outside, wrong[0], wrong[1]);
		}
		logAi->debug("FairAI %s day %d: after the night watch %s has %.0f again, %s %.0f", me.toString(), today, inside->getNameTranslated(),
			static_cast<double>(inside->getArmyStrength()), outside->getNameTranslated(), static_cast<double>(outside->getArmyStrength()));
	}
	nightLoans.clear();
}

double AdventureAI::townTroops(const CGTownInstance * town, const CGHeroInstance * hero) const
{
	// what the hero's army can really take (free slots, same kinds, clearly better stacks)
	double troops = 0;
	const auto * guard = town->getGarrisonHero();
	if(!guard || guard == hero)
		troops += hero ? transferGain(hero, town) : 0.0;
	// troops recruited while a hero guards the garrison sit in that hero's army
	if(guard && guard != hero && guard->tempOwner == me)
		troops += hero ? transferGain(hero, guard) : transferableValue(guard);
	troops += recruitableValue(town, spendable()[GameResID::GOLD]);
	return troops;
}

double AdventureAI::transferableValue(const CGHeroInstance * from) const
{
	double total = 0;
	double weakest = std::numeric_limits<double>::max();
	for(const auto & slot : from->Slots())
	{
		double v = stackValue(slot.second.get());
		total += v;
		if(slot.second && slot.second->getCreature())
			weakest = std::min(weakest, static_cast<double>(slot.second->getCreature()->getAIValue()));
	}
	if(weakest == std::numeric_limits<double>::max())
		return 0;
	return std::max(0.0, total - weakest);
}

SlotID AdventureAI::keeperSlot(const CArmedInstance * source) const
{
	// The one creature that stays with a hero when it hands its army on: of its fastest kind - a hero
	// marches as fast as its slowest troop -, but not a creature that is an army by itself (a link of
	// the chain kept its single Archangel as "the fastest" and carried it up and down for weeks).
	SlotID fast;
	int fastSpeed = -1;
	double fastUnit = std::numeric_limits<double>::max();
	SlotID cheap;
	double cheapUnit = std::numeric_limits<double>::max();
	for(const auto & [slot, stack] : source->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		const int speed = stack->getInitiative();
		const double unit = stack->getCreature()->getAIValue();
		if(unit < cheapUnit)
		{
			cheapUnit = unit;
			cheap = slot;
		}
		if(unit > 1500)
			continue;
		if(speed > fastSpeed || (speed == fastSpeed && unit < fastUnit))
		{
			fastSpeed = speed;
			fastUnit = unit;
			fast = slot;
		}
	}
	return fast.validSlot() ? fast : cheap;
}

bool AdventureAI::keepsKeeper(const CArmedInstance * source) const
{
	return source && source->ID == Obj::HERO && source->id != mainHero && source->stacksCount() >= 1
		&& (params.fastKeeper || (params.relayChain && chainLinkOf(source->id)));
}

double AdventureAI::transferGain(const CArmedInstance * destination, const CArmedInstance * source) const
{
	// What pickBestCreatures(destination, source) would really move, in army value: stacks that join
	// one of the same kind, fill a free slot, or are clearly better than the destination's weakest
	// stack. Troops that cannot be taken are no reason to walk anywhere - valuing them kept two
	// heroes bumping into each other for weeks.
	struct Stack
	{
		CreatureID type;
		double value;
		int count;
		double unit;
	};
	auto list = [](const CArmedInstance * army)
	{
		std::vector<Stack> stacks;
		for(const auto & [slot, stack] : army->Slots())
		{
			if(stack && stack->getCreature() && stack->getCount() > 0)
				stacks.push_back({stack->getCreatureID(), stackValue(stack.get()), static_cast<int>(stack->getCount()), static_cast<double>(stack->getCreature()->getAIValue())});
		}
		return stacks;
	};
	if(!destination || !source || destination == source)
		return 0;
	std::vector<Stack> dest = list(destination);
	std::vector<Stack> src = list(source);
	const bool sourceIsHero = source->ID == Obj::HERO;
	// (fastKeeper, relayChain) one creature of the kind the hero keeps is no part of the load - exactly as pickBestCreatures decides
	bool keeperStays = false;
	if(keepsKeeper(source))
	{
		if(const SlotID keep = keeperSlot(source); keep.validSlot())
		{
			const CStackInstance * kept = source->getStackPtr(keep);
			auto it = std::find_if(src.begin(), src.end(), [&](const Stack & stack) { return stack.type == kept->getCreatureID() && stack.count == kept->getCount(); });
			// (with every slot taken there is no room to set one aside: the last stack stays, as without a keeper)
			if(it != src.end() && (it->count == 1 || source->getFreeSlot().validSlot()))
			{
				keeperStays = true;
				it->count -= 1;
				it->value -= it->unit;
				if(it->count <= 0)
					src.erase(it);
			}
		}
	}
	if(!sourceIsHero && params.keepGarrison && destination->ID == Obj::HERO && !src.empty())
	{
		// a token guard stays in the town: a third of a single stack, else the weakest stack
		if(src.size() == 1)
		{
			const int keep = std::max(1, src.front().count / 3);
			const int move = src.front().count - keep;
			const bool fits = dest.size() < GameConstants::ARMY_SIZE
				|| std::any_of(dest.begin(), dest.end(), [&](const Stack & d) { return d.type == src.front().type; });
			return fits ? move * src.front().unit : 0.0;
		}
		src.erase(std::min_element(src.begin(), src.end(), [](const Stack & a, const Stack & b) { return a.value < b.value; }));
	}

	// (armyFit) which stacks, by what they do to the army as it fights - exactly as pickBestCreatures decides
	const bool fit = params.armyFit && destination->ID == Obj::HERO;
	const int shared = fit ? sharedMorale(dynamic_cast<const CGHeroInstance *>(destination)) : 0;
	double gained = 0;
	for(int guard = 0; guard < 32 && !src.empty(); ++guard)
	{
		const bool lastOfHero = sourceIsHero && !keeperStays && src.size() == 1; // a hero keeps one creature
		// 1. join a stack of the same kind
		bool joined = false;
		for(size_t i = 0; i < src.size(); ++i)
		{
			auto same = std::find_if(dest.begin(), dest.end(), [&](const Stack & d) { return d.type == src[i].type; });
			if(same == dest.end())
				continue;
			if(lastOfHero)
				return gained + std::max(0, src[i].count - 1) * src[i].unit;
			same->value += src[i].value;
			gained += src[i].value;
			src.erase(src.begin() + i);
			joined = true;
			break;
		}
		if(joined)
			continue;
		if(fit)
		{
			std::vector<FitStack> have;
			std::vector<FitStack> offer;
			for(size_t i = 0; i < dest.size(); ++i)
				have.push_back({dest[i].type, dest[i].value, static_cast<int>(i)});
			for(size_t i = 0; i < src.size(); ++i)
				offer.push_back({src[i].type, src[i].value, static_cast<int>(i)});
			const bool full = dest.size() >= GameConstants::ARMY_SIZE;
			FitMove move;
			if(!fitMove(shared, have, offer, full, move))
				return gained;
			if(!full)
			{
				if(lastOfHero)
					return gained + move.gain * std::max(0, src[move.take].count - 1) / std::max(1, src[move.take].count);
				gained += move.gain;
				dest.push_back(src[move.take]);
				src.erase(src.begin() + move.take);
				continue;
			}
			if(lastOfHero)
				return gained;
			gained += move.gain;
			std::swap(src[move.take], dest[move.drop]);
			continue;
		}
		// 2. the strongest remaining stack into a free slot
		auto best = std::max_element(src.begin(), src.end(), [](const Stack & a, const Stack & b) { return a.value < b.value; });
		if(dest.size() < GameConstants::ARMY_SIZE)
		{
			if(lastOfHero)
				return gained + std::max(0, best->count - 1) * best->unit;
			gained += best->value;
			dest.push_back(*best);
			src.erase(best);
			continue;
		}
		// 3. full: swap with the weakest stack if clearly better
		auto weak = std::min_element(dest.begin(), dest.end(), [](const Stack & a, const Stack & b) { return a.value < b.value; });
		if(lastOfHero || best->value < 1.1 * weak->value)
			return gained;
		gained += best->value - weak->value;
		std::swap(*best, *weak);
	}
	return gained;
}

double AdventureAI::decisiveBoost(double troops) const
{
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!params.gather || !leader || oppositionHeroes <= 0 || troops <= 0)
		return 0;
	const double own = fieldStrength(leader);
	const double now = own / oppositionHeroes;
	const double then = (own + troops * commanderFactor(leader)) / oppositionHeroes;
	const double edge = heroEdgeNow();
	if(now >= 0.5 && now < edge)
		return 1.0 + 2.0 * std::clamp((then - now) / (edge - now), 0.0, 1.0);
	return 0;
}

double AdventureAI::reinforcementBoost(double troops) const
{
	// Troops in a garrison win nothing. For the main hero a reinforcement that is big compared with
	// its army is worth more than its size: guards it had to leave alone come into reach.
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader)
		return 1.0;
	const double army = std::max(1.0, static_cast<double>(leader->getArmyStrength()));
	// (gather) Troops that turn a battle we would not take into one we would - against the strongest
	// enemy hero seen in the last three weeks - are worth more than their size: they are what the
	// decisive battle waits for. Counted while our leader is within reach of the edge it asks for
	// (from half the enemy's strength on): three times their value when they carry it over the edge,
	// in between by the share of the gap they close.
	const double decisive = decisiveBoost(troops);
	if(params.fetchByShare)
	{
		// Troops waiting in a town do not run away: fetching them only brings their use forward. A
		// trickle (a few per cent of the army) is not worth a trip - it would keep the hero circling
		// its town; a week's growth that makes the army half as big again is.
		return std::max(decisive, std::clamp(troops / (params.fetchShare * army), 0.1, 1.5));
	}
	if(!params.couriers)
		return std::max(decisive, 1.0);
	return std::max(decisive, 1.0 + std::min(2.0, troops / army));
}

double AdventureAI::objectValue(const CGHeroInstance * hero, const ObservedObject & object, const CGObjectInstance * instance) const
{
	// (ownerPlan) the main hero visits everything it can deal with once - also what FairAI counts for nothing
	if(params.ownerPlan && hero && leads(hero) && instance && !instance->wasVisited(hero) && !instance->wasVisited(me))
	{
		switch(object.type.toEnum())
		{
			case Obj::REDWOOD_OBSERVATORY:
			case Obj::PILLAR_OF_FIRE:
			case Obj::KEYMASTER:
			case Obj::HUT_OF_MAGI:
			case Obj::DEN_OF_THIEVES:
			case Obj::COVER_OF_DARKNESS:
				return 300;
			default:
				break;
		}
	}
	// (a second leader counts skill points, artifacts and the like as the main hero does; towns and
	// heroes of ours have rules for it below)
	const bool main = leads(hero);
	const bool second = main && !isMain(hero);
	const bool own = object.owner == me;
	const bool enemy = isEnemy(object.owner);
	// towns, heroes, mines and dwellings of team mates are neither targets nor ours to take
	if(isAlly(object.owner))
		return 0;
	auto visitedByHero = [&]() { return instance && instance->wasVisited(hero); };
	auto visitedByUs = [&]() { return instance && instance->wasVisited(me); };
	const double primary = main ? params.primarySkillValueMain : params.primarySkillValueOther;
	const double goldFactor = 0.4 + 0.6 * economy.goldWeight;   // gold matters less when it piles up
	const double armyFactor = std::sqrt(economy.armyPremium);   // troops matter more when they are scarce

	switch(object.type.toEnum())
	{
	case Obj::RESOURCE:
	{
		GameResID res(object.subtype.getNum());
		if(!res.hasValue() || res.getNum() >= GameResID::COUNT)
			return 0;
		double amount = res == GameResID::GOLD ? 750 : ((res == GameResID::WOOD || res == GameResID::ORE) ? 7.5 : 4.5);
		double need = 1.0;
		auto wanted = resourceNeed.find(res.getNum());
		if(wanted != resourceNeed.end())
			need += params.resourceNeedFactor * std::min(1.0, wanted->second / amount);
		if(params.resourcePlan && res != GameResID::GOLD)
			need = std::max(need, std::clamp(scarcity(res), 0.7, 3.0));
		return amount * resourceValue(res) * (res == GameResID::GOLD ? goldFactor : need);
	}
	case Obj::CAMPFIRE:
		return 500 + 5 * resourceValue(GameResID::MERCURY);
	case Obj::FLOTSAM:
		return 400;
	case Obj::SEA_CHEST:
		return 900;
	case Obj::SHIPWRECK_SURVIVOR:
		return 1500;
	case Obj::TREASURE_CHEST:
		return main ? 1500 : 1300;
	case Obj::SCHOLAR:
		return main ? 1000 : 400;
	case Obj::PRISON:
		return 5000;
	case Obj::PANDORAS_BOX:
		return 2500;
	case Obj::LEAN_TO:
	case Obj::WAGON:
		return visitedByUs() ? 0 : 600; // they stay on the map when emptied
	case Obj::CORPSE:
		return visitedByUs() ? 0 : 400;
	case Obj::WARRIORS_TOMB:
		return visitedByUs() ? 0 : 900;
	case Obj::SPELL_SCROLL:
		return hero->hasSpellbook() ? 800 : 300;
	case Obj::ARTIFACT:
	{
		ArtifactID art(object.subtype.getNum());
		if(art == ArtifactID::SPELL_SCROLL)
			return hero->hasSpellbook() ? 800 : 300;
		if(!art.hasValue())
			return 1000;
		// (sites) somebody in our quest log asks for exactly this artifact
		const double wished = questArtifacts.count(art) ? 3000.0 : 0.0;
		if(params.artifactCare)
		{
			// what it would do for the hero leading our army; the others fetch it for that hero.
			// Even an artifact that only does harm is worth picking up: the enemy shall not have it.
			const CGHeroInstance * leader = ownHero(mainHero);
			const double forLeader = artifactValue(leader ? leader : hero, art.toArtifact(), true);
			const double forMe = main ? forLeader : std::max(artifactValue(hero, art.toArtifact(), false), 0.8 * forLeader);
			return wished + std::clamp(std::max(forMe, 0.1 * art.toArtifact()->getPrice()), 300.0, 20000.0);
		}
		double value = 1000;
		switch(art.toArtifact()->aClass)
		{
		case EArtifactClass::ART_TREASURE: value = 1200; break;
		case EArtifactClass::ART_MINOR: value = 2500; break;
		case EArtifactClass::ART_MAJOR: value = 5000; break;
		case EArtifactClass::ART_RELIC: value = 9000; break;
		default: break;
		}
		return wished + (main ? value : 0.8 * value);
	}
	case Obj::MINE:
	{
		if(own)
			return 0;
		GameResID res(object.subtype.getNum());
		if(!res.hasValue() || res.getNum() >= GameResID::COUNT)
			return 0;
		double perDay = res == GameResID::GOLD ? 1000 : ((res == GameResID::WOOD || res == GameResID::ORE) ? 2 : 1);
		double value = perDay * resourceValue(res) * params.incomeHorizonDays * (res == GameResID::GOLD ? goldFactor : 1.0);
		if(params.resourcePlan && res != GameResID::GOLD)
			value *= std::clamp(scarcity(res), 0.6, 3.5); // what our towns will need, not only what blocks us today
		else if(resourceNeed.count(res.getNum()))
			value *= 1.0 + 0.5 * params.resourceNeedFactor;
		if(params.mineWeek && today <= 7 && (res == GameResID::WOOD || res == GameResID::ORE))
		{
			// (mineWeek) owner's rule of 7.12.2026: in the first week a sawmill and an ore mine come first while
			// we have none of the kind - every building of the first weeks wants wood and ore
			if(ownMineKindsDay != today)
			{
				ownMineKindsDay = today;
				ownMineKinds.clear();
				for(const auto * mine : cb->getMyObjects())
					if(mine->ID == Obj::MINE)
						ownMineKinds.insert(mine->subID.getNum());
			}
			if(!ownMineKinds.count(res.getNum()))
				value *= 3.0;
		}
		return enemy ? 1.5 * value : value;
	}
	case Obj::CREATURE_GENERATOR1:
	case Obj::CREATURE_GENERATOR2:
	case Obj::CREATURE_GENERATOR3:
	case Obj::CREATURE_GENERATOR4:
	{
		if(own && params.dwellingRounds && (main || params.couriers || params.supplyRuns))
		{
			// (dwellingRounds) What has grown in a dwelling of ours waits there until somebody comes: the
			// main hero buys it on its way, a secondary hero buys it for the main hero (the couriers or
			// supply runs take it there). As much as the purse pays for; what does not fit the main
			// army counts for what it adds to it (armyFit).
			double waiting = 0;
			if(const auto * dwelling = dynamic_cast<const CGDwelling *>(instance))
			{
				const ResourceSet purse = spendable();
				const CGHeroInstance * leader = ownHero(mainHero);
				for(const auto & level : dwelling->creatures)
				{
					if(level.first == 0 || level.second.empty())
						continue;
					const CCreature * creature = level.second.back().toCreature();
					int amount = static_cast<int>(level.first);
					for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
					{
						const int cost = creature->getRecruitCost(res);
						if(cost > 0)
							amount = std::min(amount, static_cast<int>(purse[res] / cost));
					}
					if(amount <= 0 || !hero->getSlotFor(creature->getId()).validSlot())
						continue;
					const double raw = static_cast<double>(amount) * creature->getAIValue();
					const double share = params.armyFit ? std::clamp(fitShare(leader ? leader : hero, creature->getId(), raw), 0.0, 1.0) : 1.0;
					waiting += share * raw * params.goldPerArmyValue * (main ? 1.0 : params.ferryFactor);
				}
			}
			return waiting;
		}
		if(own)
		{
			// (relayChain) Our own dwellings are part of a link's weekly round: what has grown there is
			// bought once a week and goes to the main hero with the next delivery. (Until now nobody
			// came back to a dwelling once it carried our flag.)
			if(!params.relayChain || !chainActive || main || !chainLinkOf(hero->id))
				return 0;
			if(auto bought = dwellingWeek.find(object.id); bought != dwellingWeek.end() && bought->second == (today - 1) / 7)
				return 0;
			double waiting = 0;
			if(const auto * dwelling = dynamic_cast<const CGDwelling *>(instance))
			{
				for(const auto & level : dwelling->creatures)
				{
					if(level.second.empty())
						continue;
					const CCreature * creature = level.second.back().toCreature();
					const CGHeroInstance * leader = ownHero(mainHero);
					if(!leader || !leader->getSlotFor(creature->getId()).validSlot())
						continue; // no load for the chain
					waiting += creature->getGrowth() * creature->getAIValue() * params.goldPerArmyValue * params.ferryFactor;
				}
			}
			return waiting;
		}
		double value = 800;
		if(const auto * dwelling = dynamic_cast<const CGDwelling *>(instance))
		{
			// the creature type is visible on the map
			for(const auto & level : dwelling->creatures)
			{
				if(level.second.empty())
					continue;
				const CCreature * creature = level.second.back().toCreature();
				// (armyFit) what its creatures would really add to the army they are meant for
				const CGHeroInstance * leader = ownHero(mainHero);
				const double share = params.armyFit
					? std::clamp(fitShare(leader ? leader : hero, creature->getId(), 4.0 * creature->getGrowth() * creature->getAIValue()), 0.0, 1.0) : 1.0;
				value += share * creature->getGrowth() * creature->getAIValue() * params.goldPerArmyValue * 0.5 * params.dwellingHorizonWeeks * armyFactor;
				// (dwellingEarly) a dwelling of a higher tier counts more, and the earlier it is ours the more
				// has grown there by the time we buy (owner's word of 27.11.2026)
				if(params.dwellingEarly)
					value += share * creature->getGrowth() * creature->getAIValue() * params.goldPerArmyValue * 0.5 * params.dwellingHorizonWeeks * armyFactor
						* (2.0 * std::max(0.0, (21.0 - today) / 21.0) + 0.15 * std::max(0, creature->getLevel() - 1));
				// (dwellingTownGrowth) the dwelling adds one a week to every town of ours that grows its creature
				if(params.dwellingTownGrowth)
				{
					for(const auto * town : perception.ownTowns())
						for(const auto & grown : town->creatures)
							if(vstd::contains(grown.second, creature->getId()))
								value += share * creature->getAIValue() * params.goldPerArmyValue * 0.5 * params.dwellingHorizonWeeks * armyFactor;
				}
			}
		}
		return enemy ? 1.3 * value : value;
	}
	case Obj::WINDMILL:
		return visitedByUs() ? 0 : 4.5 * resourceValue(GameResID::MERCURY);
	case Obj::WATER_WHEEL:
		return visitedByUs() ? 0 : 750;
	case Obj::MYSTICAL_GARDEN:
		return visitedByUs() ? 0 : 500;
	case Obj::LEARNING_STONE:
		if(params.expPlaces)
			return visitedByHero() ? 0 : experienceWorth(hero, 1000); // (expPlaces) the levels it brings
		return visitedByHero() ? 0 : 1000 * expValue(hero);
	case Obj::TREE_OF_KNOWLEDGE:
		if(params.expPlaces || params.payEval)
			return visitedByHero() ? 0 : treeWorth(hero, object); // (expPlaces/payEval) a level, its price taken off
		return visitedByHero() ? 0 : (main ? 1500 : 300);
	case Obj::MARLETTO_TOWER:
		return visitedByHero() ? 0 : primaryPointValue(hero, 1, main);
	case Obj::MERCENARY_CAMP:
		return visitedByHero() ? 0 : primaryPointValue(hero, 0, main);
	case Obj::GARDEN_OF_REVELATION:
	case Obj::STAR_AXIS:
		if(params.statPlaces)
			return visitedByHero() ? 0 : primaryPointValue(hero, object.type == Obj::STAR_AXIS ? 2 : 3, main);
		return visitedByHero() ? 0 : primary;
	case Obj::ARENA:
		if(params.statPlaces) // two points, and the choice goes to the lower of the two (chooseSelection)
			return visitedByHero() ? 0 : 2 * std::max(primaryPointValue(hero, 0, main), primaryPointValue(hero, 1, main));
		return visitedByHero() ? 0 : 2 * primaryPointValue(hero, 0, main);
	case Obj::SCHOOL_OF_MAGIC:
	case Obj::SCHOOL_OF_WAR:
		if(params.statPlaces)
		{
			// (statPlaces) one point for 1,000 gold: a leader pays as soon as it can, the others when
			// gold is not what the towns wait for
			// (ownerPlan) owner's word of 27.11.2026: the 1,000 gold for a point always pay - the main hero
			// pays them whenever it has them, whatever the towns would build
			if(params.ownerPlan && main && !visitedByHero() && cb->getResourceAmount(GameResID::GOLD) >= 1000)
				return std::max(1.0, object.type == Obj::SCHOOL_OF_WAR
					? std::max(primaryPointValue(hero, 0, main), primaryPointValue(hero, 1, main))
					: std::max(primaryPointValue(hero, 2, main), primaryPointValue(hero, 3, main)));
			if(visitedByHero() || spendable()[GameResID::GOLD] < (main ? 1000 : 6000))
				return 0;
			const double point = object.type == Obj::SCHOOL_OF_WAR
				? std::max(primaryPointValue(hero, 0, main), primaryPointValue(hero, 1, main))
				: std::max(primaryPointValue(hero, 2, main), primaryPointValue(hero, 3, main));
			return std::max(0.0, point - 1000 * goldFactor);
		}
		if(visitedByHero() || !main || spendable()[GameResID::GOLD] < 3000)
			return 0;
		return (object.type == Obj::SCHOOL_OF_WAR ? primaryPointValue(hero, 0, main) + primary : 2 * primary) - 1000;
	case Obj::WITCH_HUT:
		return visitedByHero() ? 0 : (main ? 1000 : 300);
	case Obj::SHRINE_OF_MAGIC_INCANTATION:
		return (!hero->hasSpellbook() || visitedByHero()) ? 0 : 400;
	case Obj::SHRINE_OF_MAGIC_GESTURE:
		return (!hero->hasSpellbook() || visitedByHero()) ? 0 : 700;
	case Obj::SHRINE_OF_MAGIC_THOUGHT:
		return (!hero->hasSpellbook() || visitedByHero()) ? 0 : 900;
	case Obj::STABLES:
		return visitedByHero() ? 0 : 400;
	case Obj::SWAN_POND:
		// two points of luck for the next battle - by what they add to this army (nothing if luck
		// stands at +3 already); the movement the visit takes is counted as time on the way
		if(!main || visitedByHero())
			return 0;
		return object.table ? std::max(0.0, tableValue(hero, *object.table, nullptr, object.visitablePos)) : 150.0;
	case Obj::FOUNTAIN_OF_FORTUNE:
	case Obj::FAERIE_RING:
	case Obj::IDOL_OF_FORTUNE:
	case Obj::TEMPLE:
	case Obj::RALLY_FLAG:
	case Obj::OASIS:
	case Obj::WATERING_HOLE:
	case Obj::FOUNTAIN_OF_YOUTH:
		if(visitedByHero())
			return 0;
		// (tables) by what the building gives this hero now: luck and morale by its army, movement by what is missing
		if(params.tables && object.table)
			return std::max(0.0, tableValue(hero, *object.table, nullptr, object.visitablePos));
		return main ? 150 : 0;
	case Obj::WHIRLPOOL:
		// (teleportCare) where the whirlpools lead: a scout looks (owner's rule of 6.12.2026 01:51); the main hero
		// takes them only on its ways, when no other way is left (mainWhirlpools)
		if(!params.teleportCare || usedTeleporters.count(object.id) || !scoutsToday.count(hero->id))
			return 0;
		return teleporterWorth(hero, object);
	case Obj::MONOLITH_TWO_WAY:
	case Obj::MONOLITH_ONE_WAY_ENTRANCE:
	case Obj::SUBTERRANEAN_GATE:
		// stepping in reveals a new region; afterwards the pathfinder knows the way
		if(usedTeleporters.count(object.id))
			return 0;
		if(params.teleportCare && object.type == Obj::MONOLITH_ONE_WAY_ENTRANCE && !scoutsToday.count(hero->id))
		{
			// (teleportCare) a scout goes first and looks for the way back
			const auto channel = teleportChannels.find(object.id);
			if(channel == teleportChannels.end() || !oneWaySafe.count(channel->second))
				return 0;
		}
		// (scoutAll) by the unseen land behind it - for scouts and the main hero; the collectors stay with their work
		if(params.scoutAll && (scoutsToday.count(hero->id) || isMain(hero)))
			return teleporterWorth(hero, object);
		return 40 * params.explorationTileValue * std::max(0.5, 1.0 - today / 56.0);
	case Obj::TOWN:
	{
		if(own)
		{
			const auto * town = dynamic_cast<const CGTownInstance *>(instance);
			if(!town)
				return 0;
			if(isWarden(hero))
			{
				// (wardens) what stands or is for sale there and the main hero cannot use: a warden fetches it
				if(town->getVisitingHero() && town->getVisitingHero() != hero)
					return 0;
				const double troops = secondLine(town);
				if(troops < std::max(2000.0, 0.15 * static_cast<double>(hero->getArmyStrength())))
					return 0;
				return troops * params.goldPerArmyValue * params.reinforceFactor * armyFactor;
			}
			if(second)
			{
				// (secondArmy) more troops for the second army - what the main hero leaves in our towns
				// and what has grown since; a trickle is not worth the way
				const CGHeroInstance * leader = ownHero(mainHero);
				if(leader && leader->getVisitedTown() == town)
					return 0;
				const double troops = townTroops(town, hero);
				if(troops < std::max(800.0, 0.1 * static_cast<double>(hero->getArmyStrength())))
					return 0;
				return troops * params.goldPerArmyValue * params.reinforceFactor * armyFactor;
			}
			if(!main)
			{
				// couriers: troops waiting in a town are worth bringing to the main hero
				const CGHeroInstance * leader = ownHero(mainHero);
				if(!params.couriers || !leader || leader->getVisitedTown() == town)
					return 0;
				double waiting = 0;
				double weakest = std::numeric_limits<double>::max();
				for(const auto & slot : town->Slots())
				{
					const double v = stackValue(slot.second.get());
					waiting += v;
					weakest = std::min(weakest, v);
				}
				if(params.keepGarrison && weakest < std::numeric_limits<double>::max())
					waiting -= weakest; // stays behind as a token guard
				waiting += static_cast<double>(recruitableValue(town, spendable()[GameResID::GOLD]));
				const double leaderArmy = static_cast<double>(leader->getArmyStrength());
				if(waiting < std::max(800.0, 0.1 * leaderArmy))
					return 0;
				return waiting * params.goldPerArmyValue * params.ferryFactor * armyFactor * reinforcementBoost(waiting);
			}
			double troops = townTroops(town, hero);
			// (relayChain) What grows in a town where a link of the chain stands comes to the main hero:
			// it does not walk home for it - unless the chain is short of links, or nothing has come
			// for ten days.
			if(params.relayChain && chainActive && chainComplete && today - chainLastDelivery <= 10)
			{
				// (the hub's: a side town's link brings its load only when it reaches the road or the main hero within a day)
				for(const auto & chained : chainLinks)
					if(chained.town == town->id && chained.road && ownHero(chained.hero))
						troops = 0;
			}
			// what the hero left behind on its last visit (no free slot, garrison share) is no reason to return
			if(auto left = townLeftover.find(town->id); left != townLeftover.end() && params.antiOscillation)
				troops = std::max(0.0, troops - left->second);
			double value = troops * params.goldPerArmyValue * params.reinforceFactor * armyFactor * reinforcementBoost(troops) * fetchFactor(hero);
			// (muster) the stock that calls the main hero home, however far: it counts in full and several times over
			if(town->id == musterTown)
				value = troops * params.goldPerArmyValue * params.reinforceFactor * armyFactor * std::max(reinforcementBoost(troops), params.musterBoost);
			if(!hero->hasSpellbook() && town->hasBuilt(BuildingID::MAGES_GUILD_1))
				value += 300;
			// (magicFocus) spells waiting in the guild for a hero that can learn them
			if(params.magicFocus)
				value += 600.0 * unlearnedGuildLevels(hero, town);
			// (townLearning) what the town teaches the leader (owner's question of 27.11.2026)
			if(params.townLearning && leads(hero))
				value += townLearningValue(hero, town);
			auto trip = roundTrip.find(hero->id);
			const bool onTrip = trip != roundTrip.end() && trip->second.town == town->id;
			if(params.townGuard && !onTrip)
			{
				// the town cannot hold on its own against what can reach it: the main hero should stand guard
				value += (params.townKeep ? 2.0 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0) : params.townDefenceValue) * townNeed(town, hero);
			}
			else if(enemySeenNear(town->visitablePos(), 3, 20))
				value += 2500; // enemies seen near the town: the main hero should stand guard
			return value > 300 ? value : 0;
		}
		// without a town the game is lost after seven days: any town is worth everything
		if(perception.ownTowns().empty())
			return 100000;
		// (wardens) A town the enemy took back from us is the wardens' to fetch - to them it counts
		// double. To the main hero it counts a quarter while a warden of ours is within 30 tiles of it:
		// its way leads on, to the towns the enemy's armies come from. (Against Nullkiller2 the main
		// hero spent 34 to 74 % of its late targets on towns, 16 to 57 sieges a game, all won.)
		double share = 1.0;
		if(params.wardens > 0 && enemy && townLostDay.count(object.id))
		{
			if(isWarden(hero))
				share = 2.0;
			else if(isMain(hero))
			{
				for(const ObjectInstanceID & id : wardenHeroes)
				{
					const CGHeroInstance * guard = ownHero(id);
					if(guard && guard->visitablePos().z == object.visitablePos.z && guard->visitablePos().dist2d(object.visitablePos) <= 30)
						share = 0.25;
				}
			}
		}
		// (islandRule) a town over the water is the main hero's base there on an expedition
		share *= expeditionTownFactor(hero, object.visitablePos);
		// (while the main hero fetches the troops waiting at home - refillShare - towns count little to it)
		// (townReach) owner's rule of 7.12.2026: a town we can get to and take comes first (a target at all only
		// where a way leads and the fight is one to win)
		if(params.townReach)
			share *= 1.5;
		if(!campaign(hero) && (!params.townWorth || (refillMode && isMain(hero))))
			return share * (enemy ? params.enemyTownValue : params.neutralTownValue);
		// On campaign: the enemy's towns are how the game is won, and a town taken late is a built-up one
		// (townWorth: that is what a town is worth on any day and to any hero - gold and growth for
		// four weeks, taken from the enemy; a town is fully built after some twenty weeks)
		double worth = (enemy ? 2.0 * params.enemyTownValue : params.neutralTownValue) * (1.0 + (params.townWorth ? std::min(today, 140) : today) / 28.0);
		if(enemy && params.townWorth && params.lastTowns > 0)
		{
			// (lastTowns) the fewer towns that enemy has left, the more each of them is the game itself
			int held = 0;
			for(const auto & [otherId, other] : perception.knownObjects())
				held += other.type == Obj::TOWN && other.owner == object.owner ? 1 : 0;
			worth *= 1.0 + params.lastTowns / std::max(1, held);
		}
		return share * worth;
	}
	case Obj::HERO:
	{
		if(own)
		{
			const CGHeroInstance * other = ownHero(object.id);
			if(!other || other == hero)
				return 0;
			// (tried twice today to meet it in its town)
			if(other->getVisitedTown())
				if(auto tries = townMeetTries.find({hero->id.getNum(), other->id.getNum()}); tries != townMeetTries.end() && tries->second.first == today && tries->second.second >= 2)
					return 0;
			// the two met already and had nothing for each other; nothing has changed since
			if(auto met = fruitlessMeetings.find({std::min(hero->id.getNum(), other->id.getNum()), std::max(hero->id.getNum(), other->id.getNum())});
				met != fruitlessMeetings.end())
			{
				const uint64_t mine = hero->getArmyStrength();
				const uint64_t theirs = other->getArmyStrength();
				if((met->second.first == mine && met->second.second == theirs) || (met->second.first == theirs && met->second.second == mine))
					return 0;
			}
			// meeting the main hero hands over troops - as far as its army can take them
			double gain = 0;
			if(isWarden(hero) || isWarden(other))
				return 0; // (wardens) the second line keeps what it leads; the main hero has no use for it
			if(second)
			{
				// (secondArmy) a second leader keeps its army: it goes to the main hero only when that
				// would add half the main hero's army (the leader's army is spent), and takes over what
				// the heroes without an army of their own carry
				if(other->id == mainHero)
				{
					gain = transferGain(other, hero);
					// (gather 2) ... or when its troops are what the decisive battle waits for
					if(gain < 0.5 * static_cast<double>(other->getArmyStrength()) && !(params.gather >= 2 && decisiveBoost(gain) >= 2.0))
						gain = 0;
				}
				else if(!leads(other))
					gain = transferGain(hero, other);
			}
			else
				gain = main ? transferGain(hero, other) : (other->id == mainHero ? transferGain(other, hero) : 0.0);
			// (relayChain) A link hands its load on in the morning (runRelay). Later in the day it and
			// the main hero go for each other only with a real load: the few creatures of a weekly
			// round wait for the next delivery.
			const bool chained = params.relayChain && chainActive && (main ? chainLinkOf(other->id) : chainLinkOf(hero->id)) != nullptr;
			if(chained && gain < std::max(800.0, 0.03 * static_cast<double>((main ? hero : other)->getArmyStrength())))
				gain = 0;
			// (artCarry) what the artifacts of a secondary hero would add to the main hero (owner's game of
			// 3.12.2026: two secondary heroes kept artifacts the main hero should have worn)
			double arts = 0;
			if(params.artCarry && !second)
			{
				arts = main ? artifactsFor(hero, other) : (other->id == mainHero ? artifactsFor(other, hero) : 0.0);
				if(arts < (params.artCarry >= 2 ? 150.0 : params.artCarryMin))
					arts = 0;
			}
			if(gain < 1 && arts <= 0)
				return 0;
			if(gain < 1)
				return arts;
			// the main hero walks back for troops only as far as it needs them; the others bring them anyway
			// - but a courier on its supply run is met halfway: both walking, the gap closes twice as fast
			const bool courier = (supply && supply->courier == other->id && !supply->returning) || chained; // (relayChain: a link that waits with its load is met like a courier)
			return arts + gain * params.goldPerArmyValue * params.ferryFactor * armyFactor * reinforcementBoost(gain) * (main && !second && !courier ? fetchFactor(hero) : 1.0);
		}
		if(!enemy || !object.visibleNow || !object.army)
			return 0;
		if(params.race && (main || (params.townGuards && townGuards.count(hero->id))))
		{
			// (race) an army on its way to a town of ours counts that town on top of its own worth: beaten
			// before the gate, the town stays ours and the enemy has no army (a raider: a part of it -
			// it is the town's own business first)
			for(const TownRace & race : races)
			{
				if(race.enemy == object.id && race.plan != 4)
					return 3000 + object.army->expectedStrength() * params.goldPerArmyValue
						+ (race.mainArmy ? 1.0 : 0.25) * 2.0 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0);
			}
		}
		return 3000 + object.army->expectedStrength() * params.goldPerArmyValue;
	}
	default:
		break;
	}

	// buildings with rules of their own (parameter sites)
	if(params.sites)
	{
		const double site = siteValue(hero, object, instance);
		if(tableDebug && (site > 0 || dynamic_cast<const HillFort *>(instance) || dynamic_cast<const CGUniversity *>(instance)
			|| object.type == Obj::REFUGEE_CAMP || object.type == Obj::WAR_MACHINE_FACTORY || object.type == Obj::ABANDONED_MINE))
			*tableDebug += boost::str(boost::format(" [site %d/%d at %s: %.0f]") % object.type.getNum() % object.subtype.getNum() % object.visitablePos.toString() % site);
		if(site > 0)
			return site;
	}

	// Every other building: the public table of its kind tells what a visit can bring (parameter
	// tables). No building is worth nothing as such - it depends on the hero and the day.
	if(!params.tables || !object.table)
		return 0;
	if(visitedByHero())
		return 0; // the game marks it as visited: nothing more for this hero
	if(object.table->guarded)
	{
		if(params.tables < 2)
			return 0;
		if(object.guardsShown && object.shownGuards.empty())
			return 0; // somebody has been here and beaten the guards
		// before the fight is judged (collectTargets does that for the buildings in reach)
	}
	const double worth = std::max(0.0, tableValue(hero, *object.table, nullptr, object.visitablePos));
	if(tableDebug)
		*tableDebug += boost::str(boost::format(" [%d/%d at %s: %.0f]") % object.type.getNum() % object.subtype.getNum() % object.visitablePos.toString() % worth);
	return worth;
}

std::vector<Target> AdventureAI::collectTargets(const CGHeroInstance * hero, const CPathsInfo & paths, const CPathsInfo & freePaths)
{
	std::vector<Target> out;
	// (townAmbush) An army of weight reckons with the enemy's hidden main army around its towns. A
	// hero with next to nothing does not: it risks itself (2,500 gold) for a town - the enemy takes
	// four of ours a game that way, without a battle.
	struct AmbushScope
	{
		bool & flag;
		bool before;
		~AmbushScope() { flag = before; }
	} ambushScope{ambushCounts, ambushCounts};
	ambushCounts = leads(hero) || static_cast<double>(hero->getArmyStrength()) >= params.heavyPartValue;
	bool foreignTownTargeted = false; // (breakout) a town not ours is among this hero's targets
	const auto known = perception.knownObjects();
	const int3 heroPos = hero->visitablePos();
	const int heroNum = hero->id.getNum();
	const int horizon = travelHorizon(hero);
	const int exploreHorizon = campaign(hero) || (isMain(hero) && params.mainHorizon > params.exploreMaxTurns) ? horizon
		: (params.scoutAll && scoutsToday.count(hero->id) ? std::max(params.exploreMaxTurns, params.scoutHorizon) : params.exploreMaxTurns);
	if(params.scoutAll)
		refreshUnseen(); // (what this hero and the others have uncovered since the last step)

	// (muster) the town whose troops the main hero is to fetch counts however far it is
	int3 musterTile(-1, -1, -1);
	if(musterTown.hasValue() && isMain(hero))
	{
		if(auto it = known.find(musterTown); it != known.end())
			musterTile = it->second.visitablePos;
	}
	auto reachable = [&](const CPathsInfo & p, const int3 & tile) -> const CGPathNode *
	{
		const CGPathNode * node = p.getPathInfo(tile);
		if(!node || !node->reachable() || (node->turns > horizon && tile != musterTile))
			return nullptr;
		return node;
	};

	// guards on the guard-free path to a tile: the first one (closest to the hero), where the path
	// meets it (days) and how many different guards the path crosses in all
	struct GuardOnPath
	{
		ObjectInstanceID guard;
		ObjectInstanceID last;
		double cost = 0;
		int count = 0;
	};
	std::map<const CGPathNode *, GuardOnPath> guardMemo;
	std::function<GuardOnPath(const CGPathNode *)> firstGuard = [&](const CGPathNode * node) -> GuardOnPath
	{
		if(!node)
			return GuardOnPath();
		auto memo = guardMemo.find(node);
		if(memo != guardMemo.end())
			return memo->second;
		GuardOnPath result = node->theNodeBefore ? firstGuard(node->theNodeBefore) : GuardOnPath();
		if(node->coord != heroPos && cb->isVisible(node->coord))
		{
			auto guards = cb->getGuardingCreatures(node->coord);
			if(!guards.empty() && guards.front()->id != result.last)
			{
				if(!result.guard.hasValue())
				{
					result.guard = guards.front()->id;
					result.cost = node->cost;
				}
				result.last = guards.front()->id;
				++result.count;
			}
		}
		guardMemo[node] = result;
		return result;
	};
	// what lies behind a guard, credited to beating it. unlockDirect: counted from the guard (the
	// hero stands there after the fight), further guards on the way halve it each; old rule: counted
	// from where the hero stands now
	auto unlockShare = [&](const GuardOnPath & g, const CGPathNode * free) -> double
	{
		if(!params.unlockDirect)
			return 1.0 / (1.0 + free->cost);
		return std::pow(0.5, std::max(0, g.count - 1)) / (1.0 + std::max(0.0, static_cast<double>(free->cost) - g.cost));
	};

	auto reservedByOther = [&](ObjectInstanceID object)
	{
		for(const auto & entry : reservedBy)
		{
			if(entry.first != hero->id && entry.second == object && ownHero(entry.first))
				return true;
		}
		return false;
	};

	const double ownStrength = fieldStrength(hero);
	const double heroWorth = 2000 + ownStrength * params.goldPerArmyValue;

	// where the hero ends the day when heading for `node`
	auto stopTile = [](const CGPathNode * node) -> int3
	{
		while(node && node->turns > 0 && node->theNodeBefore)
			node = node->theNodeBefore;
		return node ? node->coord : int3(-1);
	};
	const bool cautious = !leads(hero);
	const bool scout = scoutsToday.count(hero->id) > 0;
	const bool seenGround = params.collectorRing >= 2 && cautious && (params.ownerPlan || hero->id != homeKeeper());
	struct ReachView
	{
		const AdventureAI & ai;
		~ReachView() { ai.reachView = false; }
	} reachViewGuard{*this};
	reachView = isWarden(hero);
	// (relayChain) A link of the chain works within a leash of its post and is back on it when its
	// day ends: tomorrow morning the load may come, and the next link stands a day's march away.
	const ChainLink * link = params.relayChain && chainActive ? chainLinkOf(hero->id) : nullptr;
	const double linkBudget = link ? static_cast<double>(hero->movementPointsRemaining()) / std::max(1, hero->movementPointsLimit(true)) : -1.0;
	auto linkBack = [&](const int3 & tile)
	{
		// days from there back to the post (as the crow flies, with a margin for what stands in the way)
		if(tile.z != link->post.z)
			return 99.0;
		return 130.0 * std::max(std::abs(tile.x - link->post.x), std::abs(tile.y - link->post.y)) / std::max(1, hero->movementPointsLimit(true));
	};
	// meeting another of our heroes: at the meeting point both armies stand together
	auto ownHeroAt = [&](ObjectInstanceID object) -> const CGHeroInstance *
	{
		return params.concentrate && object.hasValue() ? ownHero(object) : nullptr;
	};
	auto unsafe = [&](const CGPathNode * node, ObjectInstanceID object) -> bool
	{
		int3 tile = node->coord;
		int3 stop = stopTile(node);
		const CGHeroInstance * partner = ownHeroAt(object);
		// collectors are weak: they work close to home (scouts roam, but still avoid known enemies);
		// bringing troops to the main hero is worth the trip
		const bool toMain = (partner && partner->id == mainHero)
			|| (params.couriers && object.hasValue() && object == mainHero);
		// (relayChain: a link's ground is the leash around its post - see addTarget)
		// (collectorRing 2) the land we have uncovered is ours to work - but for the one hero nearest
		// home, who keeps to the ring and carries what the towns grow to the main hero (owner's word of
		// 27.11.2026 14:28: keeping heroes at home is pointless; where a seen enemy can reach them is
		// still judged below)
		auto home = [&](const int3 & t) { return seenGround ? cb->isVisible(t) : inTerritory(t); };
		if(cautious && !scout && !toMain && !link && (!home(tile) || (stop.isValid() && !home(stop))))
			return true;
		if(threats.empty())
			return false;
		// attacking the threat itself is judged by the battle estimate
		const double together = partner ? fieldStrength(partner) : 0.0;
		// (townHop) a foreign town taken today is ours tonight: behind its walls we stand as we do in our own
		double walls = 1.0;
		if(params.townHop && object.hasValue() && node->turns == 0)
		{
			auto town = known.find(object);
			auto fort = townFortLevel.find(object);
			if(town != known.end() && town->second.type == Obj::TOWN && town->second.owner != me && town->second.visitablePos == tile && fort != townFortLevel.end())
				walls = fort->second >= CGTownInstance::CITADEL ? params.defenceWallsCitadel : (fort->second >= CGTownInstance::FORT ? params.defenceWallsFort : 1.0);
		}
		if(threatAt(tile, partner ? ObjectInstanceID() : object, cautious) > tolerance(hero) * (defenceAt(hero, tile) * walls + together))
			return true;
		if(stop.isValid() && stop != tile && threatAt(stop, partner ? ObjectInstanceID() : object, cautious) > tolerance(hero) * defenceAt(hero, stop))
			return true;
		// (nightStops) Every night on the way counts, not tonight's alone. Judged by tonight's stop only, a trip
		// of two days was unsafe in the morning (tonight's stop in reach of a stronger enemy hero) and safe half a
		// day later (tonight's stop now behind a garrison of ours): the main hero walked half a day out and half a
		// day back, for 17 days, between two garrisons (owner's game of 6.12.2026 12:46).
		if(params.nightStops && node->turns > 0)
		{
			for(const CGPathNode * n = node; n && n->theNodeBefore; n = n->theNodeBefore)
			{
				const CGPathNode * before = n->theNodeBefore;
				if(before->turns >= n->turns || before->turns == 0 || before->coord == tile)
					continue; // (not the last step of a day; tonight's stop is judged above)
				// (1: tomorrow night as well - where an enemy hero stands now says little about the nights after that)
				if(params.nightStops < 2 && before->turns > 1)
					continue;
				if(threatAt(before->coord, partner ? ObjectInstanceID() : object, cautious) > tolerance(hero) * defenceAt(hero, before->coord))
					return true;
			}
		}
		return false;
	};

	// standing in a town that cannot hold on its own: only trips that end back home today,
	// except to attack an enemy hero (the threat itself)
	double roundTripBudget = -1;
	if(params.townGuard && isMain(hero) && !bindFree()) // (raceBind: not on the days out)
	{
		if(const auto * home = hero->getVisitedTown(); home && home->visitablePos() == heroPos && townNeed(home, hero) > 0.2)
			roundTripBudget = static_cast<double>(hero->movementPointsRemaining()) / std::max(1, hero->movementPointsLimit(true));
	}
	// (race) The enemy's army can stand at this gate before our next turn, and the town is ours to
	// hold: only trips that end back here today. What else is in a race: how long the main hero has
	// to be there, and its way from where it stands now.
	struct RaceLeash
	{
		const TownRace * race;
		int3 gate;
		double allowed;
		double own; ///< our way to the gate from here, in days (1e9: none)
	};
	std::vector<RaceLeash> raceLeashes;
	if(params.race && isMain(hero))
	{
		for(const TownRace & race : races)
		{
			// (a raider is the town's own business: the main hero comes for it only when nothing of
			// ours holds the town and it is there today)
			const bool raider = race.plan == 1 && !race.guarded;
			if(race.plan != 2 && race.plan != 3 && !raider)
				continue;
			// (raceBind) the days out: the enemy that waits before the town does not hold the main hero
			if(bindFree() && !raider)
				continue;
			// (Three times its strength: let it come - an army that sits in our town cannot get away.
			// Not at twice: behind our walls it counts half as much again and buys what the town
			// sells; a main hero of 946,000 stood before its own town held by 290,000 and found it
			// too strong.)
			if(race.plan == 2 && fieldStrength(hero) >= params.raceFree * race.threat)
				continue;
			const auto * town = ownTownById(race.town);
			if(!town || town->tempOwner != me)
				continue;
			const double allowed = raceAllowed(race);
			if(town->visitablePos() == heroPos)
			{
				raceLeashes.push_back({&race, heroPos, allowed, 0.0});
				continue;
			}
			const CGPathNode * node = paths.getPathInfo(town->visitablePos());
			const double own = node && node->reachable() ? node->cost : 1e9;
			if(raider && own > 1.0)
				continue;
			// (a race we cannot win any more binds nobody: the town is taken back, or traded)
			if(own > allowed && !portalTo(hero, town, heroPos, allowed <= 1.0))
				continue;
			raceLeashes.push_back({&race, town->visitablePos(), allowed, own});
		}
		// One hero holds one town: the one the enemy's main army runs for before the one a raider runs
		// for, and of two the one it can be at first. (With a target for each of two towns the main
		// hero stepped out of the town it had to hold and back in until its movement points were
		// gone, and ended the day one tile outside the gate - job 043, game 3.)
		if(raceLeashes.size() > 1)
		{
			auto primary = std::min_element(raceLeashes.begin(), raceLeashes.end(), [](const RaceLeash & x, const RaceLeash & y)
			{
				if(x.race->mainArmy != y.race->mainArmy)
					return x.race->mainArmy;
				if(x.race->arrival != y.race->arrival)
					return x.race->arrival < y.race->arrival;
				return x.own < y.own;
			});
			const RaceLeash keep = *primary;
			raceLeashes.assign(1, keep);
		}
		if(!raceLeashes.empty() && raceLeashes.front().gate == heroPos && raceLeashes.front().allowed <= 1.0)
			roundTripBudget = static_cast<double>(hero->movementPointsRemaining()) / std::max(1, hero->movementPointsLimit(true));
	}
	// (townGuards) a town's guard: from its town only what ends back there today (and the raider
	// itself, today); outside the town, the way to it
	int3 guardGate(-1, -1, -1);
	bool guardOutside = false;
	if(params.townGuards)
	{
		if(auto post = townGuards.find(hero->id); post != townGuards.end())
		{
			const auto * town = ownTownById(post->second.first);
			if(town && town->tempOwner == me)
			{
				guardGate = town->visitablePos();
				if(guardGate == heroPos)
					roundTripBudget = static_cast<double>(hero->movementPointsRemaining()) / std::max(1, hero->movementPointsLimit(true));
				else
					guardOutside = true;
			}
		}
	}
	// (fortress) outmatched by an army seen near us: from a town of ours only trips that end back
	// there today; outside a town the way home, and what lies on it
	const double outmatched = isMain(hero) ? outmatchedBy(hero) : 0.0;
	bool fortressOutside = false;
	if(outmatched > 0)
	{
		const auto * home = hero->getVisitedTown();
		if(home && home->tempOwner == me && home->visitablePos() == heroPos)
			roundTripBudget = static_cast<double>(hero->movementPointsRemaining()) / std::max(1, hero->movementPointsLimit(true));
		else
			fortressOutside = !perception.ownTowns().empty();
		if(fortressLog != today)
			logAi->debug("FairAI %s day %d: %s is outmatched (own %.0f, an enemy army of %.0f seen %s): %s", me.toString(), today,
				hero->getNameTranslated(), fieldStrength(hero), outmatched, params.lastStand && !params.fortress ? "lately, and we are down to our last town" : "near us lately",
				fortressOutside ? "heading for a town of ours" : "day trips from the town only");
		fortressLog = today;
	}
	// (trade) The enemy's main army is in the race for a town of ours that our main hero cannot meet in
	// the field (behind the walls, or not to be held): a town of that enemy which the main hero reaches
	// tradeMargin days before any army of it that could hold the town (half our strength or more), and
	// can take, is taken instead. On the way there it has only to be first. Not while outmatched (with
	// one town left: lastStand).
	std::set<ObjectInstanceID> tradeTowns;
	bool tradeAdded = false;
	if(params.trade && params.race && isMain(hero) && outmatched <= 0)
	{
		bool pressed = false;
		for(const TownRace & race : races)
			pressed = pressed || race.plan >= 3;
		const double ours = fieldStrength(hero);
		for(const auto & [id, object] : known)
		{
			if(object.type != Obj::TOWN || !isEnemy(object.owner))
				continue;
			// (on our way: the town to take yesterday is still where the main hero is going)
			auto went = tradeDay.find(id.getNum());
			auto goal = currentGoal.find(hero->id);
			const bool going = went != tradeDay.end() && went->second >= today - 1 && goal != currentGoal.end() && goal->second == object.visitablePos;
			if(!pressed && !going)
				continue;
			const CGPathNode * node = reachable(paths, object.visitablePos);
			if(!node)
				continue;
			const double margin = going ? 0.0 : params.tradeMargin;
			// the nearest army of that enemy that could hold the town against us
			double theirs = 1e9;
			std::string by = "none in reach";
			for(const auto & [otherId, other] : known)
			{
				if(other.type != Obj::HERO || other.owner != object.owner || !other.army || today - other.lastSeenDay > 5 || other.visitablePos == object.visitablePos)
					continue;
				if(auto beaten = defeatedDay.find(other.subtype.getNum()); beaten != defeatedDay.end() && beaten->second >= other.lastSeenDay && !other.visibleNow)
					continue;
				const double strength = observedDanger(other) * heroFactor(other);
				if(strength < 0.5 * ours)
					continue;
				const int age = today - other.lastSeenDay;
				const double reach = std::max(8.0, reachEstimate(other, true));
				const double tiles = enemyDistance(otherId, other.visitablePos, strength, object.visitablePos, (node->cost + margin + age + 1.0) * reach);
				if(!std::isfinite(tiles))
					continue;
				const double days = std::max(0.0, tiles / reach - age);
				if(days < theirs)
				{
					theirs = days;
					const HeroTypeID type(other.subtype.getNum());
					by = boost::str(boost::format("%s (%.0f)") % (type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?")) % strength);
				}
			}
			// what holds it: the heroes in it and the town, walls counted
			double defenders = 0;
			for(const auto & [otherId, other] : known)
			{
				if(other.visitablePos != object.visitablePos || other.owner == me)
					continue;
				if(other.type == Obj::HERO)
					defenders += observedDanger(other) * heroFactor(other);
				else if(other.type == Obj::TOWN)
					defenders += observedDanger(other);
			}
			const double danger = guardDanger(object.visitablePos) + defenders * params.wallsFactor;
			const bool first = theirs >= node->cost + margin;
			const bool takes = expectedLoss(hero, danger, false, true) >= 0;
			if(first && takes)
			{
				tradeTowns.insert(id);
				tradeDay[id.getNum()] = today;
			}
			if(tradeLogged.insert({today, id.getNum()}).second)
				logAi->info("FairAI %s day %d: trade - the town at %s%s: we are there in %.1f days, the nearest army of theirs that could hold it: %s%s; held by %.0f (walls counted) against our %.0f - %s",
					me.toString(), today, object.visitablePos.toString(), going ? " (on our way)" : "", node->cost, by,
					theirs < 1e8 ? boost::str(boost::format(", %.1f days away") % theirs) : std::string(), danger, ours,
					!takes ? "too strong" : (!first ? "they are there first" : "the town to take"));
		}
	}
	// (safeParts) A real army in the hands of a hero that is not our main hero does not spend the
	// night in the open: whatever attacks it there wins, and it is attacked only by what wins. From
	// a town of ours it makes trips that end back there today; outside it heads for one. Handing the
	// troops to the main hero is the one errand that counts as arriving.
	bool heavyPart = false;
	bool evacuating = false; // (townHeroes) the town cannot hold: the army leaves for one where it can stand
	const bool warden = isWarden(hero);
	const bool townRules = params.townHeroes || warden; // (wardens) the second line is played as a town's hero
	bool wardenMustLeave = false;
	if((params.safeParts || townRules) && !leads(hero) && !perception.ownTowns().empty())
	{
		const double carried = static_cast<double>(hero->getArmyStrength());
		heavyPart = heavy(hero);
		if(heavyPart)
		{
			const auto * home = hero->getVisitedTown();
			if(home && home->tempOwner == me && home->visitablePos() == heroPos)
				roundTripBudget = static_cast<double>(hero->movementPointsRemaining()) / std::max(1, hero->movementPointsLimit(true));
			else
				fortressOutside = true;
			if(heavyPartLog.insert(today * 1000 + heroNum % 1000).second)
				logAi->debug("FairAI %s day %d: %s carries %.0f - %s", me.toString(), today, hero->getNameTranslated(), carried,
					fortressOutside ? "heading for a town of ours or the main hero" : "day trips from the town only");
		}
	}
	// (townHeroes) The town cannot hold against what can reach it by tomorrow, not even with this army
	// behind its walls: the army leaves for a town of ours where it can stand. A garrison that waits is
	// destroyed for a third of its worth in enemy losses (2,895 defences, 2 % held); the town falls
	// either way.
	const CGTownInstance * refuge = nullptr;
	double refugeCost = 1e9;
	if(townRules && heavyPart && roundTripBudget >= 0 && threatAt(heroPos) > params.evacuateRatio * defenceAt(hero, heroPos))
	{
		for(const auto * town : perception.ownTowns())
		{
			if(town->visitablePos() == heroPos)
				continue;
			const CGPathNode * node = paths.getPathInfo(town->visitablePos());
			if(!node || !node->reachable() || node->cost >= refugeCost || failedToday.count({heroNum, town->visitablePos()}))
				continue;
			if(const auto * visitor = town->getVisitingHero(); visitor && visitor != hero)
				continue; // the gate is taken
			// safe there, and safe on the nights on the way (as a supply courier judges its road)
			if(threatAt(town->visitablePos(), ObjectInstanceID(), true) > tolerance(hero) * defenceAt(hero, town->visitablePos()))
				continue;
			if(node->turns > 0 && supplyRoadThreat(node) > tolerance(hero) * fieldStrength(hero))
				continue;
			refuge = town;
			refugeCost = node->cost;
		}
		evacuating = refuge != nullptr;
		wardenMustLeave = warden && !refuge; // (wardens) no town to stand in: out of the way, into the open (see the flight below)
		if(refuge)
			postOf[hero->id] = refuge->id;
		if(heavyPartLog.insert(today * 1000 + heroNum % 1000 + 500000000).second)
			logAi->info("FairAI %s day %d: %s cannot hold %s (an army of %.0f in reach, we stand at %.0f behind the walls): %s", me.toString(), today,
				hero->getNameTranslated(), hero->getVisitedTown() ? hero->getVisitedTown()->getNameTranslated() : std::string("the town"),
				threatAt(heroPos), defenceAt(hero, heroPos),
				refuge ? (boost::format("leaving for %s, %.1f days away") % refuge->getNameTranslated() % refugeCost).str() : std::string("no town to go to - it stays"));
	}
	// (townHeroes) A town's hero whose town is calm moves to a town of ours that is not: one taken
	// lately, or with enemy heroes about, and no hero of ours in it. Towns change sides about ten
	// times a game each way, and the enemy takes back what the main hero leaves behind it. The road
	// is judged as a supply courier judges its road; the army must be able to stand there.
	const CGTownInstance * post = nullptr;
	double postCost = 1e9;
	double postRank = 1e9;
	if(townRules && heavyPart && !evacuating)
	{
		const CGTownInstance * home = hero->getVisitedTown();
		if(auto goal = postOf.find(hero->id); goal != postOf.end() && home && home->id == goal->second)
		{
			postOf.erase(goal); // arrived
			postSince[hero->id] = today;
		}
		// (a week at least where it went: what makes a town contested comes and goes within days)
		auto since = postSince.find(hero->id);
		if(roundTripBudget >= 0 && home && !contested(home) && (since == postSince.end() || today - since->second >= 7))
		{
			for(const auto * town : perception.ownTowns())
			{
				if(town == home || town->getVisitingHero() || town->getGarrisonHero() || !contested(town))
					continue;
				bool taken = false;
				for(const auto & [other, goal] : postOf)
					taken = taken || (other != hero->id && goal == town->id && ownHero(other));
				const CGPathNode * node = paths.getPathInfo(town->visitablePos());
				if(taken || !node || !node->reachable() || node->turns > (warden ? 12 : 6) || failedToday.count({heroNum, town->visitablePos()}))
					continue;
				// (wardens) the town taken last comes first - that is where the enemy comes back to -, the way counts after that
				double rank = node->cost;
				if(warden)
				{
					auto gained = townGainedDay.find(town->id);
					const int age = gained != townGainedDay.end() ? today - gained->second : 1000;
					rank += age <= 14 ? 0.5 * age : 10.0;
				}
				if(rank >= postRank)
					continue;
				if(threatAt(town->visitablePos(), ObjectInstanceID(), true) > tolerance(hero) * defenceAt(hero, town->visitablePos()))
					continue;
				if(node->turns > 0 && supplyRoadThreat(node) > tolerance(hero) * fieldStrength(hero))
					continue;
				post = town;
				postCost = node->cost;
				postRank = rank;
			}
		}
	}
	// (gather 2) The muster. A town's hero brings its troops to the main hero, up to gatherDays away,
	// when they are what the decisive battle waits for (they close half the gap to the edge or more),
	// or when its town cannot hold and there is no town to go to: troops that wait there are beaten
	// one town after the other by the one army that is stronger than each of them and weaker than
	// all of them. (Logged: on day 84 we had 527,000 against 207,000, the main hero 207,000 of them;
	// the enemy's main hero took two towns with 63,000 and 41,000 in them within three days while
	// ours stood a day's march away, short of the edge by the troops that fell there.)
	bool muster = false;
	if(params.gather >= 2 && heavyPart && !leads(hero))
	{
		const CGHeroInstance * leader = ownHero(mainHero);
		if(leader && leader != hero)
		{
			const double gain = transferGain(leader, hero);
			const bool lastResort = townRules && roundTripBudget >= 0 && !refuge && threatAt(heroPos) > params.evacuateRatio * defenceAt(hero, heroPos);
			muster = gain > 0 && (decisiveBoost(gain) >= 2.0 || lastResort);
			if(muster && heavyPartLog.insert(today * 1000 + heroNum % 1000 + 700000000).second)
			{
				if(statsFile)
					stats[phaseOf(today)]["muster"] += 1;
				logAi->info("FairAI %s day %d: %s musters - its army (%llu, %.0f of it for %s) %s", me.toString(), today, hero->getNameTranslated(),
					static_cast<unsigned long long>(hero->getArmyStrength()), gain, leader->getNameTranslated(),
					lastResort ? "cannot hold its town and has no town to go to" : "is what the decisive battle waits for");
			}
		}
	}
	auto addTarget = [&](const int3 & tile, ObjectInstanceID object, double value, double loss, double travel, const std::string & description)
	{
		if(evacuating && description != "evacuate")
			return;
		// (safeParts) the main hero within today's march: delivering the troops is arriving
		const bool delivery = (heavyPart && object.hasValue() && object == mainHero && (travel < 1.0 || (muster && travel <= params.gatherDays))) || description == "evacuate" || description == "relocate";
		if(fortressOutside && description != "fortress" && description != "retreat" && description != "flee" && travel > 0.25 && !delivery)
		{
			auto it = object.hasValue() ? known.find(object) : known.end();
			const bool ownTown = it != known.end() && it->second.type == Obj::TOWN && it->second.owner == me;
			const bool enemyHeroToday = it != known.end() && it->second.type == Obj::HERO && isEnemy(it->second.owner) && travel < 1.0;
			const bool townToday = heavyPart && it != known.end() && it->second.type == Obj::TOWN && travel < 1.0; // (safeParts) taken today, it is ours tonight
			if(!ownTown && !enemyHeroToday && !townToday)
				return;
		}
		const bool toSafety = description == "retreat" || description == "flee" || description == "home" || description == "aside" || description == "way out"
			|| description == "fortress" || description == "evacuate" || description == "relocate";
		if(guardOutside && description != "guard")
			return;
		// (race, lastChance) the long view is for towns: ours, and any town when we have none
		if(isMain(hero) && !campaign(hero) && !params.townWorth && (params.race || params.lastChance) && description != "race"
			&& travel > std::max(params.maxTravelTurns, params.mainHorizon) + 0.01)
		{
			auto it = object.hasValue() ? known.find(object) : known.end();
			const bool town = it != known.end() && it->second.type == Obj::TOWN && (it->second.owner == me || (params.lastChance && perception.ownTowns().empty()));
			if(!town && !tradeTowns.count(object))
				return;
		}
		// (race) only what leaves the main hero time to be in the town before the enemy's army: the
		// way there and from there to the gate - back the way it came, or straight across at a
		// marching pace on the same level, or by Town Portal the morning after
		if(!raceLeashes.empty() && !toSafety && description != "race" && !tradeTowns.count(object)) // (trade: the town to take instead)
		{
			for(const RaceLeash & leash : raceLeashes)
			{
				// (the army itself only where the battle is today: after an army that keeps a day's
				// march away the hero would walk for days, and the town would stand open behind it)
				if(tile == leash.gate || (object.hasValue() && object == leash.race->enemy && travel < 1.0))
					continue;
				double back = travel + leash.own;
				if(tile.z == leash.gate.z)
				{
					const double tilesBack = std::max(std::abs(tile.x - leash.gate.x), std::abs(tile.y - leash.gate.y));
					back = std::min(back, 1.25 * tilesBack * 100.0 / std::max(1500, hero->movementPointsLimit(true)));
				}
				double needed = travel + back;
				const auto * town = ownTownById(leash.race->town);
				if(town && portalTo(hero, town, tile, false))
					needed = std::min(needed, std::ceil(travel + 0.01) + 0.5);
				if(needed > leash.allowed)
				{
					if(raceBoundDay != today)
					{
						raceBoundDay = today;
						++raceBoundCount;
						logAi->debug("FairAI %s day %d: %s is bound by the race for %s (the enemy can be there in %.1f days, we have %.1f days; %s %s would take %.1f) - day %d of being bound",
							me.toString(), today, hero->getNameTranslated(), town ? town->getNameTranslated() : std::string("?"), leash.race->arrival, leash.allowed,
							description, tile.toString(), needed, raceBoundCount);
					}
					return;
				}
			}
		}
		if(link && !toSafety && description != "post" && !(object.hasValue() && object == mainHero && travel < 1.0))
		{
			const double back = linkBack(tile);
			if(back > params.chainLeash + 0.05 || travel + back > linkBudget + 0.05)
				return;
		}
		// (wardens) a warden that cannot hold its town and finds none to go to gets out of the way: its
		// army is worth more than the walls it would die behind
		if(roundTripBudget >= 0 && travel * 2 > roundTripBudget && !delivery && !(warden && toSafety) && !tradeTowns.count(object)) // (trade: never while outmatched)
		{
			auto it = object.hasValue() ? known.find(object) : known.end();
			const bool enemyHero = it != known.end() && it->second.type == Obj::HERO && isEnemy(it->second.owner);
			// (safeParts) another town within today's march is as good a place to end the day - one of
			// ours, or one we take today (the fight is judged like any other): what waits in a town
			// with a real army wins back the towns around it and meets the raiders that come in reach
			const bool otherTownToday = heavyPart && it != known.end() && it->second.type == Obj::TOWN && travel < 1.0;
			// the threat itself may be attacked, but only today: walking off towards it leaves the town open
			if(!otherTownToday && (!enemyHero || (params.antiOscillation && travel > roundTripBudget)))
				return;
		}
		if(params.antiOscillation && description != "retreat" && description != "flee")
		{
			auto gaveUp = abandonedToday.find(hero->id);
			if(gaveUp != abandonedToday.end() && gaveUp->second.count(tile))
				return;
		}
		Target t;
		t.tile = tile;
		t.object = object;
		t.value = value;
		t.loss = loss;
		t.travel = travel;
		t.description = description;
		t.score = (value - loss) / (travel + params.travelOffset);
		// (earlyDetour) owner's word of 27.11.2026: in the first weeks a short detour to something of use
		// that costs no troops is made as a rule - the leader that passes it by does not come back soon
		if(params.earlyDetour && today <= 21 && leads(hero) && value > 0 && travel <= 0.35 && loss <= 0.01 * std::max(1.0, ownStrength))
			t.score *= 2.0;
		auto goal = currentGoal.find(hero->id);
		if(goal != currentGoal.end() && goal->second == tile)
			t.score *= params.stickiness;
		if(object.hasValue() && tradeTowns.count(object))
			tradeAdded = true;
		out.push_back(t);
	};
	if(evacuating)
		addTarget(refuge->visitablePos(), refuge->id, 2000 + 0.5 * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue, 0, refugeCost, "evacuate");
	if(post)
	{
		postOf[hero->id] = post->id;
		if(heavyPartLog.insert(today * 1000 + heroNum % 1000 + 600000000).second)
			logAi->info("FairAI %s day %d: %s moves its army (%llu) from %s to %s, %.1f days away - taken lately or enemy heroes about, and no hero of ours there", me.toString(), today,
				hero->getNameTranslated(), static_cast<unsigned long long>(hero->getArmyStrength()),
				hero->getVisitedTown() ? hero->getVisitedTown()->getNameTranslated() : std::string("?"), post->getNameTranslated(), postCost);
		addTarget(post->visitablePos(), post->id, 3000 + static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue, 0, postCost, "relocate");
	}

	// value hidden behind guards, credited to the guard that blocks it
	std::map<ObjectInstanceID, double> unlockValue;
	std::map<ObjectInstanceID, double> strategicUnlock; ///< the part of it that a campaign is about: foreign towns, land not yet seen
	struct Approach
	{
		int3 town;
		double value = 0;
	};
	std::vector<Approach> approach; ///< enemy towns we know of but cannot find a way to (campaign, seekTowns)
	// Outside a campaign too, a main hero that need not fear the enemy's heroes looks for the way to
	// a town it knows of: the land around a Cover of Darkness is hidden again every day, and without
	// this the hero turned round a day's march from the town to fetch a few troops at home.
	const bool seeking = params.seekTowns && isMain(hero) && !campaign(hero) && today >= 14
		&& (oppositionHeroes <= 0 || fieldStrength(hero) >= params.heroEdge * oppositionHeroes);
	// (seekTowns) Any town not ours that we know of but cannot find a way to - the land between is
	// unseen, or hidden again: the way there is guessed through the fog, and what stands on that
	// guess (a stretch to explore, a guard) is credited with the town.
	struct Seek
	{
		int z = 0;
		double value = 0;
		std::vector<uint16_t> steps;
	};
	std::vector<Seek> seek;
	std::map<std::string, int> rejected; // diagnostics
	const bool bankLog = (params.tables || params.sites) && isMain(hero) && logAi->isDebugEnabled() && tableLogDay != today;
	std::string bankLines;
	std::string tableLines;
	tableDebug = bankLog ? &tableLines : nullptr;

	// (breakout 3) Doors: two-way monoliths and subterranean gates we have never gone through. On
	// generated maps some regions are joined by such a pair instead of a pass - the way out of our
	// corner is then a door, guarded or not, and "land behind a guard" finds nothing. (A main hero
	// of 385,000 stood for thirty days before twenty to forty-nine beholders that watched a
	// monolith: they "opened" 179 gold, and no way out was known with two thirds of the map unseen.)
	std::map<ObjectInstanceID, double> doorBehind;               // guard -> a door behind it
	std::vector<std::pair<ObjectInstanceID, double>> openDoors;  // doors the hero can walk to: id, days
	double unseenShare = 0;
	if(auto seen = seenTilesOn.find(today); seen != seenTilesOn.end() && mapTiles > 0)
		unseenShare = 1.0 - static_cast<double>(seen->second) / mapTiles;

	// (supplyWeek) The hero that keeps near home is in a town of ours when the week begins: it buys what
	// has grown and takes it to the main hero (owner's word of 27.11.2026); on the last day of a week
	// the nearest town of ours is its goal.
	if(params.supplyWeek && params.collectorRing >= 2 && !leads(hero) && hero->id == homeKeeper() && today % 7 == 0)
	{
		const CGTownInstance * home = nullptr;
		const CGPathNode * homeNode = nullptr;
		for(const auto * town : perception.ownTowns())
		{
			const CGPathNode * node = paths.getPathInfo(town->visitablePos());
			if(node && node->reachable() && (!homeNode || node->cost < homeNode->cost))
			{
				home = town;
				homeNode = node;
			}
		}
		if(home && hero->getVisitedTown() != home)
			addTarget(home->visitablePos(), home->id, 6000, 0, homeNode->cost, "supply home");
	}

	// (garrisonBehind) What lies behind a garrison the leader can walk up to: the objects on its far side
	// that no way of ours reaches now, and the land there we have not seen (owner's game of 27.11.2026:
	// a garrison held back a valuable artifact and many treasures and counted 1,500 and a little land)
	garrisonUnlock.clear();
	if(params.garrisonBehind && leads(hero))
	{
		const int3 size = cb->getMapSize();
		auto indexOf = [&](const int3 & pos) { return (static_cast<size_t>(pos.z) * size.y + pos.y) * size.x + pos.x; };
		const double dayTiles = std::max(12.0, hero->movementPointsLimit(true) / 100.0);
		for(const auto & [gid, gate] : known)
		{
			if((gate.type != Obj::GARRISON && gate.type != Obj::GARRISON2) || gate.owner == me || isAlly(gate.owner))
				continue;
			const CGPathNode * at = paths.getPathInfo(gate.visitablePos);
			if(!at || !at->reachable() || at->turns > params.maxTravelTurns)
				continue;
			double behind = 0;
			std::set<ObjectInstanceID> counted;
			for(int dx = -1; dx <= 1; ++dx)
				for(int dy = -1; dy <= 1; ++dy)
				{
					const int3 side = gate.visitablePos + int3(dx, dy, 0);
					if((dx == 0 && dy == 0) || !cb->isInTheMap(side))
						continue;
					const TerrainTile * t = cb->getTile(side, false);
					// a pile of gold or an artifact right behind the gate is no wall: the hero picks it up and
					// walks on (owner's game of 6.12.2026: the gold behind the garrison at (17 114) was seen, the
					// tiles counted as blocked, and the garrison was worth no more than its troops for 400 days)
					if(t && ((t->blocked() && !t->visitable()) || t->isWater()))
						continue;
					const CGPathNode * near = paths.getPathInfo(side);
					if(near && near->reachable())
						continue; // our side of the gate
					ReachMap reach;
					computeReach(reach, side, ownStrength, 2.0 * dayTiles);
					int unseen = 0;
					for(size_t i = 0; i < reach.tiles.size(); ++i)
					{
						if(reach.tiles[i] < 0)
							continue;
						const int x = static_cast<int>(i % size.x);
						const int y = static_cast<int>((i / size.x) % size.y);
						const int z = static_cast<int>(i / (static_cast<size_t>(size.x) * size.y));
						unseen += cb->isVisible(int3(x, y, z)) ? 0 : 1;
					}
					behind += 0.3 * params.explorationTileValue * unseen;
					for(const auto & [oid, other] : known)
					{
						if(other.type == Obj::MONSTER || oid == gid || counted.count(oid) || !cb->isInTheMap(other.visitablePos))
							continue;
						if(reach.tiles[indexOf(other.visitablePos)] < 0)
							continue;
						const CGPathNode * way = paths.getPathInfo(other.visitablePos);
						if(way && way->reachable())
							continue; // we get there without the gate
						counted.insert(oid);
						behind += std::max(0.0, objectValue(hero, other, perception.visibleObject(oid)));
					}
				}
			garrisonUnlock[gid] = behind;
			gateHarvest[gid] = GateHarvest{counted, behind, today};
		}
	}

	// ---- objects other than monsters
	for(const auto & [id, object] : known)
	{
		if(object.type == Obj::MONSTER || object.visitablePos == heroPos)
			continue;
		// (lastChance) without a town: why a town is no target, written down once a day
		const bool townless = params.lastChance && isMain(hero) && object.type == Obj::TOWN && object.owner != me && perception.ownTowns().empty();
		const auto noTarget = [&](const std::string & reason)
		{
			if(townless && raceLogged.insert({today, -200000 - id.getNum()}).second)
				logAi->info("FairAI %s day %d: no town of ours - the town at %s is no target: %s", me.toString(), today, object.visitablePos.toString(), reason);
		};
		if(failedToday.count({heroNum, object.visitablePos}))
		{
			noTarget("the way there failed today");
			continue;
		}
		if(auto f = fruitless.find({heroNum, id}); f != fruitless.end() && today < f->second + 7)
			continue;
		const CGObjectInstance * instance = perception.visibleObject(id);
		double value = objectValue(hero, object, instance);
		// (homeFirst) what lies beside our towns is a secondary hero's first errand in the first weeks
		if(params.homeFirst && value > 0 && today <= 21 && !leads(hero)
			&& (object.type == Obj::RESOURCE || object.type == Obj::TREASURE_CHEST || object.type == Obj::CAMPFIRE || object.type == Obj::ARTIFACT
				|| object.type == Obj::SPELL_SCROLL || object.type == Obj::WAGON || object.type == Obj::LEAN_TO)
			&& nearHome(object.visitablePos))
			value *= 2.0;
		// (trade) the town taken instead of ours counts what a town counts on campaign
		if(tradeTowns.count(id))
			value = std::max(value, params.tradeBoost * 2.0 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0));
		if(params.couriers && id == mainHero && !isMain(hero) && logAi->isDebugEnabled() && courierLog.insert(today * 1000 + heroNum % 1000).second)
		{
			// once a day per hero: why a hero does or does not bring its troops to the leader (diagnostics)
			const CGHeroInstance * leader = ownHero(mainHero);
			const CGPathNode * way = reachable(paths, object.visitablePos);
			const CGPathNode * freeWay = way ? way : reachable(freePaths, object.visitablePos);
			logAi->debug("FairAI %s: %s (army %llu) to the leader %s (army %llu): gain %.0f, value %.0f%s, way %s%s", me.toString(),
				hero->getNameTranslated(), static_cast<unsigned long long>(hero->getArmyStrength()),
				leader ? leader->getNameTranslated() : "?", static_cast<unsigned long long>(leader ? leader->getArmyStrength() : 0),
				leader ? transferGain(leader, hero) : 0.0, value, reservedByOther(id) ? " (another hero is on its way)" : "",
				way ? (boost::format("%.2f days") % way->cost).str() : (freeWay ? "behind a guard" : "none"),
				way && unsafe(way, id) ? ", unsafe" : "");
		}
		// (expPlaces) a place every hero may visit once is not kept from one hero because another goes there
		const bool everyHero = params.expPlaces && (object.type == Obj::LEARNING_STONE || object.type == Obj::TREE_OF_KNOWLEDGE
			|| object.type == Obj::STAR_AXIS || object.type == Obj::GARDEN_OF_REVELATION || object.type == Obj::MARLETTO_TOWER
			|| object.type == Obj::MERCENARY_CAMP || object.type == Obj::ARENA || object.type == Obj::SCHOOL_OF_MAGIC
			|| object.type == Obj::SCHOOL_OF_WAR || object.type == Obj::LIBRARY_OF_ENLIGHTENMENT);
		if(value <= 0 || (reservedByOther(id) && !everyHero))
		{
			noTarget(value <= 0 ? "it counts for nothing" : "another hero of ours is on its way");
			continue;
		}
		if(townless)
		{
			const CGPathNode * way = paths.getPathInfo(object.visitablePos);
			if(!way || !way->reachable())
				noTarget(reachable(freePaths, object.visitablePos) ? "the way is guarded" : "no way known");
			else if(way->turns > horizon)
				noTarget((boost::format("%.1f days away, further than we look (%d days)") % way->cost % horizon).str());
		}
		const bool door = params.breakout >= 3 && leads(hero) && !usedTeleporters.count(id)
			&& (object.type == Obj::MONOLITH_TWO_WAY || object.type == Obj::SUBTERRANEAN_GATE);

		if(const CGPathNode * node = reachable(paths, object.visitablePos))
		{
			const bool foreignHero = object.type == Obj::HERO && object.owner != me;
			const bool foreignTown = object.type == Obj::TOWN && object.owner != me;
			// (townWorth) off campaign the main hero's long view is for foreign towns: a mine, a hero
			// or a town of ours counts as far away as it did before
			if(params.townWorth && isMain(hero) && !campaign(hero) && !foreignTown && id != musterTown
				&& node->turns > std::max(params.maxTravelTurns, params.mainHorizon))
			{
				++rejected["far"];
				continue;
			}
			// An enemy hero further off than today's march will not be there when we arrive: no chase
			// (one standing in a town is that town's defender - the town is the target)
			if((params.noChase == 1 || (params.noChase == 2 && campaign(hero))) && foreignHero && node->turns > 0)
			{
				bool inTown = false;
				for(const auto & [otherId, other] : known)
					inTown = inTown || (other.type == Obj::TOWN && other.visitablePos == object.visitablePos);
				if(!inTown)
				{
					++rejected["no chase"];
					continue;
				}
			}
			// On campaign the main hero has one job - the enemy's towns. Errands are done only on the
			// way; our own towns call it back only when they cannot hold.
			if(campaign(hero) && !foreignTown && !foreignHero && id != musterTown)
			{
				bool needed = false;
				if(object.type == Obj::TOWN)
				{
					const auto * town = dynamic_cast<const CGTownInstance *>(instance);
					needed = town && townNeed(town, hero) > 0.2;
				}
				// (statPlaces) a point for the rest of the game is worth a day of the campaign
				const double errandLimit = object.type == Obj::TOWN || object.type == Obj::HERO ? 0.3 : (params.statPlaces && statPlace(hero, object) ? 1.0 : 0.5);
				// (scoutAll) the way into land we have not seen, while an enemy has towns we have not found, is the campaign itself
				const bool wayOn = params.scoutAll && huntWanted && doorToUnseen(object);
				if(!needed && !wayOn && node->cost > errandLimit)
				{
					++rejected["errand"];
					continue;
				}
			}
			// (approachGuards) what the hero visits from beside is guarded only where it stands to visit
			int3 standTile = object.visitablePos;
			if(params.approachGuards && instance && instance->isBlockedVisitable() && object.type != Obj::MONSTER && object.type != Obj::HERO
				&& object.type != Obj::TOWN && node->theNodeBefore)
				standTile = node->theNodeBefore->coord;
			double danger = guardDanger(standTile);
			ObjectInstanceID siegedTown; // attacking this tile means a siege (a hero in a town gate, too)
			double defenders = 0; // nobody at home: the town is simply taken, no battle
			if((object.type == Obj::HERO || object.type == Obj::TOWN) && object.owner != me && !isAlly(object.owner))
			{
				// everything defending this tile: heroes (with their skills) and a town behind walls
				bool town = false;
				for(const auto & [otherId, other] : known)
				{
					if(other.visitablePos != object.visitablePos || other.owner == me)
						continue;
					if(other.type == Obj::HERO)
						defenders += observedDanger(other) * heroFactor(other);
					else if(other.type == Obj::TOWN)
					{
						defenders += observedDanger(other);
						town = true;
						siegedTown = otherId;
					}
				}
				danger += town ? defenders * params.wallsFactor : defenders;
			}
			const bool desperate = object.type == Obj::TOWN && perception.ownTowns().empty();
			double theirDays = 1e9;
			bool first = false;
			if(params.lastChance && desperate && isMain(hero))
			{
				// (lastChance) Seven days without a town end the game. The nearest town is where the enemy's
				// main army is too: twice the main hero walked up and down between two towns a day apart,
				// the enemy's hero stepped into whichever it came to, and the two towns of the other level
				// stood empty. A town we reach before that army can counts three times; the one we have set
				// out for half as much again.
				if(raceMainId.hasValue())
				{
					const double tiles = enemyDistance(raceMainId, raceMainPos, raceMainStrength, object.visitablePos, 400.0);
					if(std::isfinite(tiles))
						theirDays = std::max(0.0, tiles / std::max(8.0, raceMainReach) - raceMainAge);
				}
				// (their hero steps into whichever town we come to: a day to spare, or there today)
				first = (node->cost <= 1.0 && theirDays > 1.0) || theirDays >= node->cost + 1.5;
				value *= (first ? 3.0 : 1.0) * (id == lastChanceTown ? 1.5 : 1.0);
			}
			const bool versusHero = (object.type == Obj::HERO || object.type == Obj::TOWN) && isEnemy(object.owner);
			// guards only: the simulated battle decides; heroes and towns: army values (their skills and spells are unknown)
			double loss = params.fightForecast && !versusHero && defenders <= 0 && !desperate
				? guardLoss(hero, standTile)
				: expectedLoss(hero, danger, desperate, versusHero);
			// an enemy hero in the open: the simulated battle, with what we assume about the hero, has the last word
			if((params.heroForecast || (params.heroDuel && isMain(hero))) && loss >= 0 && object.type == Obj::HERO && versusHero && !siegedTown.hasValue() && !desperate
				&& guardDanger(object.visitablePos) <= 0)
			{
				const double simulated = heroFightLoss(hero, object);
				loss = simulated < 0 ? -1 : std::max(loss, simulated);
			}
			// (lastChance) Without a town the army is lost in seven days anyway: what a siege costs can
			// never weigh more than the town. (A town held by 770,000 behind the walls against our
			// 946,000 was "a target" worth 100,000 at a loss of more than that - and the main hero
			// picked up a rally flag instead.)
			if(params.lastChance && desperate && isMain(hero) && loss > 0.5 * value)
				loss = 0.5 * value;
			if(params.lastChance && desperate && isMain(hero) && raceLogged.insert({today, -100000 - id.getNum()}).second)
				logAi->info("FairAI %s day %d: no town of ours - the town at %s: %.1f days away, defended by %.0f (walls counted) against our %.0f, the enemy's main army there in %.1f days - %s",
					me.toString(), today, object.visitablePos.toString(), node->cost, danger, fieldStrength(hero), std::min(theirDays, 99.0),
					loss < 0 ? "too strong" : (first ? "a target, and we are there first" : "a target"));
			if(loss < 0 && params.race && isMain(hero) && object.type == Obj::HERO && versusHero && !siegedTown.hasValue() && danger > 0
				&& fieldStrength(hero) >= params.interceptEdge * danger && guardDanger(object.visitablePos) <= 0)
			{
				// (race) the army that comes for a town of ours, and we count ourselves the stronger by
				// less than the edge asked for elsewhere: the simulated battle decides
				bool runs = false;
				for(const TownRace & race : races)
					runs = runs || (race.enemy == id && race.mainArmy && race.plan != 4);
				if(runs)
				{
					const double simulated = heroFightLoss(hero, object);
					if(simulated >= 0)
					{
						loss = simulated;
						if(raceLogged.insert({today, -1 - id.getNum()}).second)
							logAi->info("FairAI %s day %d: %s may meet the army that comes (ours %.0f against %.0f): the simulated battle is won at a loss of %.0f",
								me.toString(), today, hero->getNameTranslated(), fieldStrength(hero), danger, simulated);
					}
				}
			}
			if(loss < 0)
			{
				// (statistics) an enemy hero within today's march that the main hero leaves alone
				// although it is no weaker than ours: how often is there a decisive battle to be had?
				if(statsFile && isMain(hero) && object.type == Obj::HERO && versusHero && node->turns == 0 && danger > 0)
				{
					const double edge = fieldStrength(hero) / danger;
					nearMissToday = std::max(nearMissToday, edge >= 1.0 ? 2 : (edge >= 0.8 ? 1 : 0));
				}
				++rejected["too strong"];
				continue;
			}
			// a creature bank or another guarded building: the fight against what may wait inside
			const bool bank = guardedTable(object);
			if(bank)
			{
				const GuardedPlan plan = guardedPlan(hero, object);
				if(bankLog)
					bankLines += boost::str(boost::format(" [%d/%d at %s, %.1f days: %s, we would fight %.0f%% of what may wait there, worth %.0f, loss %.0f (%.0f%% of the army)]")
						% object.type.getNum() % object.subtype.getNum() % object.visitablePos.toString() % node->cost
						% (plan.known ? "guards listed" : "guards unknown") % (100 * plan.chance) % plan.value % plan.loss % (100 * plan.lossShare));
				if(plan.chance <= 0 || plan.value <= plan.loss)
				{
					++rejected["bank too strong"];
					continue;
				}
				value = plan.value;
				loss += plan.loss;
			}
			// a dwelling of high creatures: the fight against its guards (always on - without it heroes
			// walk into certain death, see dwellingGuards)
			if(object.type == Obj::CREATURE_GENERATOR1 || object.type == Obj::CREATURE_GENERATOR4)
			{
				const auto guards = dwellingGuards(object, instance);
				if(!guards.empty())
				{
					const double fight = dwellingLoss(hero, guards);
					if(fight < 0 || fight >= value)
					{
						++rejected["dwelling guards"];
						continue;
					}
					double health = 0;
					for(const auto & [creature, count] : guards)
						health += static_cast<double>(creature.toCreature()->getMaxHealth()) * count;
					value += health * expValue(hero);
					loss += fight;
				}
			}
			if(params.sites)
			{
				// the fight a visit means: somebody's garrison, the troglodytes of an abandoned mine
				const double fight = siteLoss(hero, object);
				if(fight < 0)
				{
					++rejected["site too strong"];
					continue;
				}
				loss += fight;
			}
			if(siegedTown.hasValue() && !desperate && defenders > 0)
			{
				// moat and arrow towers take their share before the walls fall
				auto fort = townFortLevel.find(siegedTown);
				const double overhead = fort != townFortLevel.end() ? siegeOverhead(hero, fort->second) : 0;
				if(overhead > 0)
				{
					const double left = fieldStrength(hero) - overhead;
					if(overhead > 0.5 * fieldStrength(hero) || left < danger * (params.heroModel ? params.heroEdge : params.safetyRatioHero))
					{
						++rejected["walls"];
						continue;
					}
					loss += overhead * params.lossFactor * params.goldPerArmyValue * params.lossAversion;
				}
			}
			if(!desperate && unsafe(node, object.type == Obj::HERO ? id : ObjectInstanceID()))
			{
				++rejected["unsafe"];
				continue;
			}
			// a threatened own town needs its defender
			if(!params.townGuard && object.type == Obj::TOWN && object.owner == me && isMain(hero))
			{
				double garrison = 0;
				if(const auto * town = dynamic_cast<const CGTownInstance *>(instance))
					for(const auto & slot : town->Slots())
						garrison += stackValue(slot.second.get());
				double threat = threatAt(object.visitablePos);
				if(threat > garrison)
					value += params.townDefenceValue * std::min(1.0, (threat - garrison) / std::max(1.0, threat));
			}
			// Fetching troops at home is a round trip: afterwards the hero stands at home, not where
			// its work is. Counted as twice the way - unless the town calls for its defender.
			if(params.fetchRoundTrip && isMain(hero) && object.type == Obj::TOWN && object.owner == me)
			{
				const auto * town = dynamic_cast<const CGTownInstance *>(instance);
				if(town && townNeed(town, hero) <= 0.2)
					value *= (node->cost + params.travelOffset) / (2.0 * node->cost + params.travelOffset);
			}
			// A visit that takes the movement the hero has left (Swan Pond; Watering Place and Grave
			// of Horn of the Abyss): the rest of that day is its price, as time on top of the way.
			double travel = node->cost;
			if(object.table)
			{
				const double share = moveLossShare(hero, *object.table);
				if(share > 0)
				{
					travel += share * std::max(0, node->moveRemains) / std::max(1, hero->movementPointsLimit(true));
					if(logAi->isDebugEnabled() && moveLossLog.insert({today, heroNum, id.getNum()}).second)
						logAi->debug("FairAI %s day %d: %s and the building %d/%d at %s that takes the movement left: worth %.0f, %.2f days away, %d movement points left on arrival -> counted as %.2f days",
							me.toString(), today, hero->getNameTranslated(), object.type.getNum(), object.subtype.getNum(), object.visitablePos.toString(),
							value, node->cost, node->moveRemains, travel);
				}
			}
			// (heroes: whose - walking up to our own hero hands over troops, an enemy's is a hunt)
			if(object.type == Obj::TOWN && object.owner != me && !isAlly(object.owner))
				foreignTownTargeted = true;
			if(door)
				openDoors.emplace_back(id, travel);
			addTarget(object.visitablePos, id, value, loss, travel, (bank ? "bank " : "object ") + std::to_string(object.type.getNum())
				+ (object.type == Obj::HERO ? (object.owner == me ? " own" : " enemy") : ""));
		}
		else if(const CGPathNode * free = reachable(freePaths, object.visitablePos))
		{
			++rejected["behind guard"];
			if(guardedTable(object))
			{
				// what it is worth once the way is free: after the fight against its own guards
				const GuardedPlan plan = guardedPlan(hero, object);
				value = plan.chance > 0 ? std::max(0.0, plan.value - plan.loss) : 0.0;
			}
			const GuardOnPath g = firstGuard(free);
			if(g.guard.hasValue())
			{
				// (scoutAll) A guard before a door into land we have not seen, while an enemy still has
				// towns we have not found: beaten, it lets our scouts through to them. To a hero that
				// leads it counts half of what finding a town is worth. (On Stronghold efreets guard the
				// only gate between the levels: "not worth it" on day 21, and nobody looked again.)
				double door = 0;
				if(params.scoutAll && huntWanted && leads(hero) && today >= 14 && doorToUnseen(object))
				{
					double share = 0;
					teleporterWorth(hero, object, &share);
					door = 0.5 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0) * share;
				}
				// (seaAccess) the only shipyard behind a guard: our scouts go to sea from there (owner's word of
				// 27.11.2026: clear the shipyard and send one or two secondary heroes over the water)
				const bool seaDoor = params.seaAccess && object.type == Obj::SHIPYARD && unseenShare > 0.15;
				if(seaDoor)
					door = std::max(door, 0.5 * params.enemyTownValue * std::min(1.0, unseenShare / 0.4));
				unlockValue[g.guard] += value * unlockShare(g, free) + door;
				if((object.type == Obj::TOWN && object.owner != me) || door > 0)
					strategicUnlock[g.guard] += value * unlockShare(g, free) + door;
				if(door)
					doorBehind[g.guard] = unseenShare;
			}
		}
		else if((params.seekTowns || params.townReach) && object.type == Obj::TOWN && object.owner != me && !isAlly(object.owner)
			&& (isMain(hero) || scoutsToday.count(hero->id)) && (!isEnemy(object.owner) || seeking || campaign(hero) || !isMain(hero)))
		{
			seek.push_back({object.visitablePos.z, value, fogDistances(object.visitablePos)});
		}
		else if((campaign(hero) || (params.townWorth && isMain(hero))) && object.type == Obj::TOWN && isEnemy(object.owner) && object.visitablePos.z == heroPos.z)
		{
			// an enemy town we know of but cannot find a way to (the land around it is hidden, or the
			// way leads around something): exploring is drawn towards it
			approach.push_back({object.visitablePos, value});
		}
	}

	tableDebug = nullptr;
	if(bankLog && (!bankLines.empty() || !tableLines.empty()))
	{
		// once a day: what the buildings valued by their table are worth to the main hero, and how it
		// judges the guarded ones in reach (diagnostics)
		logAi->debug("FairAI %s day %d: %s (army %d) buildings by table:%s; guarded ones in reach:%s", me.toString(), today, hero->getNameTranslated(),
			static_cast<int>(hero->getArmyStrength()), tableLines.empty() ? " none" : tableLines, bankLines.empty() ? " none" : bankLines);
		tableLogDay = today;
	}

	// ---- exploration
	// on campaign land that was hidden again counts like land never seen: that is where a town with a Cover of Darkness lies
	RevealGrid revealGrid(*cb, perception.staleTiles(), campaign(hero) || !seek.empty() ? 1.0 : params.staleTileWeight);
	double tileValue = params.explorationTileValue;
	{
		RevealGrid & grid = revealGrid;
		const int radius = hero->getSightRadius();
		// exploring stays important until we know where the enemy lives; a strong main hero hunts
		bool enemyTownKnown = false;
		for(const auto & [id, object] : known)
		{
			if(object.type == Obj::TOWN && object.owner.isValidPlayer() && object.owner != me
				&& cb->getPlayerRelations(me, object.owner) == PlayerRelations::ENEMIES)
				enemyTownKnown = true;
		}
		const std::set<int3> * gaveUp = nullptr;
		if(auto it = abandonedToday.find(hero->id); it != abandonedToday.end() && params.antiOscillation)
			gaveUp = &it->second;
		double decay = enemyTownKnown ? std::max(0.25, 1.0 - today / 56.0) : std::max(0.6, 1.0 - today / 56.0);
		if(campaign(hero))
			decay = std::max(0.6, 1.0 - today / 56.0) * params.huntFactor * (huntWanted ? 3.0 : 1.5); // looking for the enemy's towns
		else if(!enemyTownKnown && isMain(hero) && today > 14)
			decay *= params.huntFactor;
		// (scoutAll) to a scout the land it has not seen is worth looking at on any day
		if(params.scoutAll && scoutsToday.count(hero->id))
			decay = std::max(decay, 0.6);
		tileValue = params.explorationTileValue * decay;
		const bool voyaging = params.islandRule && (isMain(hero) || scoutsToday.count(hero->id))
			&& (expedition() || (params.islandTowns && scoutsToday.count(hero->id) && homeIsland().island && hero->inBoat()));
		const int3 size = cb->getMapSize();
		Target bestExplore;
		bestExplore.score = 0;
		// (homeRing) accessible unseen land in the ring, as the last step of this hero found it
		int ringSeen = 0;
		const int ringOpenTiles = ringOpenBefore;
		// (breakout 4) The leader's standing task while no foreign town is among its targets: find the
		// next one. Levels 1 to 3 wait for a standstill - two weeks without new land, or three days
		// without a target worth the army - and the standstill ends with the first step that shows new
		// land or the first decent pile: in probe games the hero set out for a way out, turned to a
		// mine, was "shut in" again three days later. From the third week on the search simply is
		// on: ways out (guards with unseen land behind, doors) count what a town is worth, by how
		// much of the map around the land behind them is unseen.
		const double searchWorth = params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0);
		// On campaign - the leader far stronger than the strongest enemy hero seen lately - the search
		// is on whatever towns are among the targets: the towns within reach are then mostly our own,
		// lost behind our back, and the enemy's base lies in land we never looked at. (A leader of
		// 430,000 to 1,400,000, three to five times the enemy's main hero for six weeks, took back the
		// same three towns of ours again and again; the enemy's capital stood ten tiles beyond the
		// open pass south of the centre, in the third of the map we had not seen by day 200. The
		// enemy's main hero grew from 80,000 to 550,000 meanwhile, and the game was lost.)
		const bool onCampaign = campaign(hero);
		bool searching = params.breakout >= 4 && leads(hero) && (!foreignTownTargeted || onCampaign) && today >= 14 && unseenShare >= 0.1;
		// a way out just opened (its guard beaten, or a door gone through): look at what lies behind
		// it; on campaign open land that runs on into unseen regions counts on any day
		bool lookingBehind = params.breakout >= 4 && leads(hero) && ((!foreignTownTargeted && today < breakoutPauseUntil) || (onCampaign && unseenShare >= 0.1));
		double waitingAtHome = 0;
		if(searching || lookingBehind)
		{
			// ... but not with a part of our army: what waits in our towns and what a courier is
			// bringing must be less than breakoutReady of what the hero leads - else that comes first
			// (fetched, or the courier met). The first version of this level went on from way out to
			// way out with 14,000 for four weeks, across the whole map, while ten times that stood at
			// home; the second walked on into unseen land with 38,000 and met the enemy's main hero
			// with 93,000, its courier two days behind with 46,000.
			for(const auto * town : perception.ownTowns())
			{
				double troops = townTroops(town, hero);
				if(auto left = townLeftover.find(town->id); left != townLeftover.end() && params.antiOscillation)
					troops = std::max(0.0, troops - left->second);
				waitingAtHome += troops;
			}
			if(supply && !supply->returning && supply->courier != hero->id)
			{
				if(const auto * courier = ownHero(supply->courier))
					waitingAtHome += transferGain(hero, courier);
			}
			if(waitingAtHome >= params.breakoutReady * static_cast<double>(hero->getArmyStrength()))
			{
				if(breakoutLogDay != today)
				{
					logAi->info("FairAI %s day %d: %s does not go on looking for the next town - %.0f wait at home or are on their way, it leads %llu", me.toString(), today,
						hero->getNameTranslated(), waitingAtHome, static_cast<unsigned long long>(hero->getArmyStrength()));
					breakoutLogDay = today;
				}
				searching = false;
				lookingBehind = false;
			}
		}
		double bestOpenEnd = 0;
		std::map<ObjectInstanceID, double> behindGuard;
		std::map<ObjectInstanceID, double> fogBehind; // most tiles one step behind the guard would reveal
		std::map<ObjectInstanceID, double> openEnd; // (passage) the land we know behind the guard ends in land we have not seen: how much of the map around there is unseen
		std::map<ObjectInstanceID, double> wayOut; // (breakout) unseen land behind this guard: the largest share of the map around a place there that is unseen
		for(int z = 0; z < size.z; ++z)
		{
			for(int x = 0; x < size.x; ++x)
			{
				for(int y = 0; y < size.y; ++y)
				{
					int3 tile(x, y, z);
					if(tile == heroPos || failedToday.count({heroNum, tile}) || trail[hero->id].count(tile))
						continue;
					if(gaveUp && gaveUp->count(tile))
						continue;
					const CGPathNode * node = reachable(paths, tile);
					const bool normal = node && node->turns <= exploreHorizon && node->action == EPathNodeAction::NORMAL;
					const CGPathNode * free = normal ? nullptr : reachable(freePaths, tile);
					// (passage) The tiles a guard watches on its far side are land behind it as well. On
					// generated maps the guard between two regions stands in a gap one tile wide, and
					// the view often ends right behind it: no open tile lies beyond, so the guard
					// "opened" nothing. (A main hero of 13,000 left 35 troglodytes of 3,000 standing
					// from day 10 to day 28 - they were the only way out of its corner of the map.)
					// (breakout 3) Without passage such a tile counts for one thing only: the guard is a way out.
					bool watched = (params.passage || (params.breakout >= 3 && leads(hero))) && free && free->action == EPathNodeAction::BATTLE;
					if(watched)
					{
						// the far side: no tile we can simply walk to within two steps
						for(int dx = -2; dx <= 2 && watched; ++dx)
							for(int dy = -2; dy <= 2 && watched; ++dy)
							{
								const int3 near(x + dx, y + dy, z);
								if(!cb->isInTheMap(near))
									continue;
								const CGPathNode * walk = reachable(paths, near);
								watched = !(walk && walk->action == EPathNodeAction::NORMAL);
							}
					}
					if(!normal && !(free && free->turns <= exploreHorizon && (free->action == EPathNodeAction::NORMAL || watched)))
						continue;
					double reveal = grid.count(tile, radius);
					if(reveal < 4)
						continue;
					double value = reveal * tileValue;
					// an enemy town we know of but have no way to: uncovering the land around it is how the way is found
					for(const auto & a : approach)
					{
						if(tile.z == a.town.z)
							value *= 1.0 + 4.0 * std::max(0.0, 1.0 - tile.dist2d(a.town) / 24.0);
					}
					// (regionValue) Not a pocket of fog but land for a whole region beyond this tile: it holds
					// mines, treasure and most likely a town - worth more than the strip the first step shows.
					// (A hero that had just broken through a border guard walked home for three days
					// instead of looking around; the town of that region stood eight tiles further on.)
					if(params.regionValue > 0 && isMain(hero) && params.exploreRegion)
						value += params.regionValue * std::clamp((grid.countBox(tile, 12) - 150.0) / 250.0, 0.0, 1.0);
					// (islandRule) on an expedition the map beyond the home island is the work of the main hero
					// and the scouts: exploring it by boat counts five times
					if(voyaging && !homeTile(tile))
						value *= 5.0;
					for(const auto & s : seek)
					{
						// the town's worth, less for every day's march still to go beyond this tile
						const uint16_t steps = z == s.z ? s.steps[static_cast<size_t>(y) * size.x + x] : UINT16_MAX;
						if(steps != UINT16_MAX)
							value += s.value / (1.0 + steps / 15.0);
					}
					if(normal)
					{
						if(unsafe(node, ObjectInstanceID()))
							continue;
						// (breakout 4) For three days after a way out was opened, the land behind it counts
						// what the way out counted: open land that runs on into a region we have not seen.
						// (A hero of 77,000 beat the guard of a gap, turned round and walked home for three
						// days to fetch troops; the town of that region stood eight tiles beyond the gap.)
						// Three days, not for good: with this bonus on every day the main hero became a
						// scout that never came home for its army.
						if(lookingBehind)
						{
							const double part = std::clamp(grid.boxShare(tile, 12) / 0.3, 0.0, 1.0);
							if(part >= 0.2 && reveal >= 10)
							{
								const double open = searchWorth * part * std::clamp(reveal / 40.0, 0.25, 1.0);
								value += open;
								bestOpenEnd = std::max(bestOpenEnd, open);
							}
						}
						// (homeRing) the land around our towns first: scouts count it twice; the main hero
						// goes on into unseen land beyond the ring at half its worth while the ring is
						// open (accessible land in it unseen, or a guard of it to beat)
						if(params.homeRing && homeTilesDay == today)
						{
							const bool ring = inHomeRing(tile);
							if(ring && scoutsToday.count(hero->id))
								value *= 2.0;
							else if(!ring && isMain(hero) && !campaign(hero) && (ringOpenTiles > 0 || homeGuardDay >= today - 1))
								value *= 0.5;
							if(ring)
								++ringSeen;
						}
						double score = value / (node->cost + params.travelOffset);
						if(score > bestExplore.score)
						{
							bestExplore.tile = tile;
							bestExplore.value = value;
							bestExplore.travel = node->cost;
							bestExplore.score = score;
						}
					}
					else
					{
						const GuardOnPath g = firstGuard(free);
						if(g.guard.hasValue())
						{
							if(params.breakout)
								wayOut[g.guard] = std::max(wayOut[g.guard], grid.boxShare(tile, 12));
							if(watched && !params.passage)
								continue; // (breakout 3) a way out, nothing else
							behindGuard[g.guard] = std::max(behindGuard[g.guard], value * unlockShare(g, free));
							if(g.count == 1)
							{
								fogBehind[g.guard] = std::max(fogBehind[g.guard], reveal);
								if(params.passage && grid.edge(tile))
									openEnd[g.guard] = std::max(openEnd[g.guard], grid.boxShare(tile, 12));
							}
						}
					}
				}
			}
		}
		if(params.homeRing && isMain(hero))
			ringOpenBefore = ringSeen;
		if(bestExplore.score > 0)
			addTarget(bestExplore.tile, ObjectInstanceID(), bestExplore.value, 0, bestExplore.travel, "explore");
		if(lookingBehind && bestOpenEnd > 0 && lookBehindLogDay != today)
		{
			logAi->info("FairAI %s day %d: %s looks at what lies behind the way out it opened (until day %d): open land towards unseen regions worth up to %.0f",
				me.toString(), today, hero->getNameTranslated(), breakoutPauseUntil, bestOpenEnd);
			lookBehindLogDay = today;
		}
		for(const auto & [guard, value] : behindGuard)
		{
			unlockValue[guard] += value;
			strategicUnlock[guard] += value;
		}
		// Land we have not seen behind a guard is more than the strip the first step reveals: on a
		// map of zones it is a new region with its mines, treasures and perhaps a town.
		if(params.regionValue > 0 && isMain(hero) && params.passage)
		{
			// (passage) A region lies behind a guard when the land we know beyond it runs on into
			// land we have not seen - not when unseen rock surrounds the pocket it watches. How much
			// of a region: the share of the map around that end that is unseen. A guard whose far
			// side we have not seen yet (seen from afar) is taken for such a one until we know better;
			// the hero looks again at every step, long before it stands next to the guard.
			for(const auto & [id, object] : known)
			{
				if(object.type == Obj::MONSTER && reachable(paths, object.visitablePos) && grid.countBox(object.visitablePos, 2) > 0)
					openEnd[id] = std::max(openEnd[id], grid.boxShare(object.visitablePos, 12));
			}
			for(const auto & [guard, share] : openEnd)
			{
				const double region = params.regionValue * std::clamp(share / 0.3, 0.0, 1.0);
				unlockValue[guard] += region;
				strategicUnlock[guard] += region;
			}
		}
		// (breakout) Shut in: two weeks in which next to nothing of the map was uncovered, and no
		// foreign town the hero could go for. Then the guards with unseen land behind them are the way to the
		// rest of the map - to the towns the game is decided by -, and opening one is worth what
		// such a town is worth, the more the later it is. Counted by how much of the map around the
		// land behind the guard is unseen: a pocket of fog is not a region. (Without this an army of
		// 200,000 to 700,000 stayed in its corner for a hundred days: 20 to 49 pit lords "opened"
		// 358 gold and would have cost 1,700 of the army, so they were "not worth it", and so was
		// every other way out.)
		for(const auto & [guard, share] : doorBehind)
			wayOut[guard] = std::max(wayOut[guard], share);
		if(params.breakout && leads(hero) && breakoutDebugDay != today && logAi->isDebugEnabled())
		{
			std::string ways;
			for(const auto & [guard, share] : wayOut)
			{
				auto it = known.find(guard);
				ways += boost::str(boost::format(" [%s: %.2f, fog behind %.0f]") % (it != known.end() ? it->second.visitablePos.toString() : std::string("?")) % share % fogBehind[guard]);
			}
			logAi->debug("FairAI %s day %d: breakout check for %s: exploring stalled %s, slack days %d, a foreign town among the targets %s, ways out:%s", me.toString(), today,
				hero->getNameTranslated(), exploringStalled() ? "yes" : "no", mainSlackDays, foreignTownTargeted ? "yes" : "no", ways.empty() ? " none" : ways);
			breakoutDebugDay = today;
		}
		if(params.breakout >= 2)
		{
			// a guard we counted as a way out is gone: the gap is open, walk through it first
			for(auto id : breakoutExits)
			{
				if(!known.count(id))
				{
					breakoutPauseUntil = today + 3;
					logAi->info("FairAI %s day %d: a way out is open - no further ways out are forced before day %d", me.toString(), today, breakoutPauseUntil);
					if(statsFile)
						stats[phaseOf(today)]["wayOut"] += 1;
					breakoutExits.clear();
					break;
				}
			}
		}
		if(params.breakout && leads(hero) && ((exploringStalled() && !foreignTownTargeted) || (searching && today >= breakoutPauseUntil)))
		{
			const double worth = searchWorth;
			int exits = 0;
			breakoutExits.clear();
			int dear = 0;
			for(const auto & [guard, share] : wayOut)
			{
				const double part = std::clamp(share / 0.3, 0.0, 1.0);
				if(part < 0.2)
					continue;
				if(params.breakout >= 3)
				{
					// (breakout 3) not at any price: a way out that would cost more than a fifth of the
					// army waits until the army has grown (the worth of a town would pay for half of it)
					auto it = known.find(guard);
					// (breakout 4) the guards of a way out are the strong ones, and the square law is no
					// judge of a close fight: 30 ogres and 15 ogre magi cost 48 % of an army of 35,000
					// where it said 5 % - the simulated battle said 58 to 70 %. Level 4 asks the simulator.
					const double cost = it != known.end() ? monsterLoss(hero, it->second, params.breakout >= 4) : -1;
					if(cost < 0 || cost > params.breakoutLoss * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue)
					{
						++dear;
						continue;
					}
				}
				unlockValue[guard] += worth * part;
				strategicUnlock[guard] += worth * part;
				breakoutExits.insert(guard);
				++exits;
			}
			// (breakout 3) a door we can simply walk through is a way out as well
			const double doorPart = std::clamp(unseenShare / 0.3, 0.0, 1.0);
			for(const auto & [door, days] : openDoors)
			{
				auto it = known.find(door);
				if(it == known.end() || doorPart < 0.2)
					continue;
				addTarget(it->second.visitablePos, door, worth * doorPart, 0, days, "door");
				breakoutExits.insert(door);
				++exits;
			}
			if(breakoutLogDay != today)
			{
				if(searching)
					logAi->info("FairAI %s day %d: %s looks for the next town (%s, %.0f%% of the map unseen, %.0f waiting at home): %d way(s) out worth up to %.0f%s",
						me.toString(), today, hero->getNameTranslated(), foreignTownTargeted ? "on campaign" : "none among its targets", 100.0 * unseenShare, waitingAtHome, exits, worth,
						dear > 0 ? boost::str(boost::format(" (%d more would cost too much yet)") % dear) : std::string());
				else
					logAi->info("FairAI %s day %d: %s is shut in (next to nothing uncovered lately, no foreign town to go for, %d slack day(s)): %d guard(s) with unseen land behind count as ways out worth up to %.0f%s",
						me.toString(), today, hero->getNameTranslated(), mainSlackDays, exits, worth, dear > 0 ? boost::str(boost::format(", %d more would cost too much yet") % dear) : std::string());
				breakoutLogDay = today;
			}
		}
		if(params.regionValue > 0 && isMain(hero) && !params.passage)
		{
			// A guard seen only from afar has no known tile behind it to stand on: count what shows
			// from the guard's own place once it is gone. (Without this the guards on the way out
			// of our corner opened "nothing", and the hero stayed in two regions for four weeks.)
			for(const auto & [id, object] : known)
			{
				if(object.type == Obj::MONSTER && reachable(paths, object.visitablePos))
					fogBehind[id] = std::max(fogBehind[id], grid.count(object.visitablePos, radius));
			}
			for(const auto & [guard, tiles] : fogBehind)
			{
				if(tiles >= 30)
				{
					// no fading with the days: early it is mines and treasure, late it is where the enemy lives
					unlockValue[guard] += params.regionValue * std::min(1.0, tiles / 60.0);
					strategicUnlock[guard] += params.regionValue * std::min(1.0, tiles / 60.0);
				}
			}
		}
	}

	// ---- monsters: experience plus whatever they block
	double weakestRejected = 0;
	std::string forecastLines;
	std::string guardLines;
	const bool guardLog = isMain(hero) && logAi->isDebugEnabled() && guardLogDay != today;
	for(const auto & [id, object] : known)
	{
		if(object.type != Obj::MONSTER || !object.army || failedToday.count({heroNum, object.visitablePos}))
			continue;
		const CGPathNode * node = reachable(paths, object.visitablePos);
		if(!node)
			continue;
		double danger = observedDanger(object);
		// (breakout 4) a guard that counts as a way out is fought on the simulator's word (see there)
		double loss = monsterLoss(hero, object, params.breakout >= 4 && breakoutExits.count(id) > 0);
		if(params.fightForecast && isMain(hero) && forecastLogDay != today * 100 + heroNum % 100 && logAi->isDebugEnabled() && object.army->units.size() == 1)
		{
			// once a day: how the main hero judges every guard in reach (diagnostics)
			const ObservedStack & seen = object.army->units.front();
			if(params.fightForecast >= 2 && seen.creature.hasValue())
			{
				const bool below = params.worstCaseRatio > 0 && static_cast<double>(hero->getArmyStrength()) < params.worstCaseRatio * static_cast<double>(object.army->maxStrength());
				const MonsterJudgement judged = judgeMonster(hero, seen, below);
				const double old = below ? -1 : expectedLoss(hero, danger);
				forecastLines += boost::str(boost::format(" [%s %d-%d: against %d %s %.2f, against %d %s %.2f, scaled by %.2f: %.3f of the army, %s; old rule %s, loss %.0f against %.0f]")
					% seen.creature.toCreature()->getJsonKey() % seen.minCount % seen.maxCount
					% judged.lowCount % (judged.low.win ? "win" : "LOSE") % judged.low.lossShare
					% judged.highCount % (judged.high.win ? "win" : "LOSE") % judged.high.lossShare
					% judged.calibration % judged.share % judged.verdict % (old < 0 ? "no" : "yes") % loss % old);
			}
			else
			{
				const double middle = 0.5 * (seen.minCount + seen.maxCount);
				const int likelyCount = std::max(1, static_cast<int>(std::lround((1 - params.dangerUpperWeight) * middle + params.dangerUpperWeight * seen.maxCount)));
				const FightForecast likely = forecastMonsterFight(hero, seen.creature, likelyCount);
				const FightForecast worst = forecastMonsterFight(hero, seen.creature, seen.maxCount);
				forecastLines += boost::str(boost::format(" [%s %d-%d: %s %.2f, at most %s %.2f, old rule %s, loss %.0f%s]")
					% (seen.creature.hasValue() ? seen.creature.toCreature()->getJsonKey() : std::string("?")) % seen.minCount % seen.maxCount
					% (likely.win ? "win" : "LOSE") % likely.lossShare % (worst.win ? "win" : "LOSE") % worst.lossShare
					% (expectedLoss(hero, danger) < 0 ? "no" : "yes") % loss
					% (likely.mana + worst.mana > 0 ? boost::str(boost::format(", spells for %d to %d points") % likely.mana % worst.mana) : std::string()));
			}
		}
		if(loss < 0 && (weakestRejected == 0 || danger < weakestRejected))
			weakestRejected = danger;
		if(loss < 0)
		{
			++rejected["monster too strong"];
			if(guardLog && object.army->units.size() == 1 && object.army->units.front().creature.hasValue())
			{
				const ObservedStack & seen = object.army->units.front();
				guardLines += boost::str(boost::format(" [%s %d-%d at %s: danger %.0f -> too strong]")
					% seen.creature.toCreature()->getJsonKey() % seen.minCount % seen.maxCount % object.visitablePos.toString() % danger);
			}
			continue;
		}
		if(unsafe(node, ObjectInstanceID()))
		{
			++rejected["monster unsafe"];
			continue;
		}
		double hp = 0;
		for(const auto & unit : object.army->units)
		{
			if(unit.creature.hasValue())
				hp += unit.creature.toCreature()->getMaxHealth() * 0.5 * (unit.minCount + unit.maxCount);
		}
		double value = hp * expValue(hero);
		if(leads(hero))
			value += params.guardKillValue * danger * params.goldPerArmyValue;
		// a guard next to unexplored land probably blocks a way into it
		value += params.guardFogFactor * tileValue * revealGrid.count(object.visitablePos, hero->getSightRadius());
		// on campaign a guard is worth a detour only for what the campaign is about: towns and the way on -
		// (cheapClear) but for a guard the leader beats at almost no loss, or one in the ring around our
		// towns: what it holds back counts on campaign too (owner's game of 27.11.2026: master gremlins
		// before a War Machine Factory and nagas before the shipyard "opened 0" all game long, while the
		// loss forecast was 3 to 12)
		const bool cheap = params.cheapClear && leads(hero)
			&& (loss <= params.cheapClearShare * std::max(1.0, ownStrength) || inHomeRing(object.visitablePos));
		const auto & opened = campaign(hero) && node->cost > 0.5 && !cheap ? strategicUnlock : unlockValue;
		const auto unlock = opened.find(id);
		const double opens = unlock != opened.end() ? params.unlockFactor * unlock->second : 0.0;
		value += opens;
		// (homeRing) A guard within the ring around our towns with unseen land beside it bars a way in:
		// the main hero beats it while that costs at most homeRingLoss of its army, and the scouts look
		// at what lies behind. Whoever comes from there is seen from then on.
		if(params.homeRing && isMain(hero) && inHomeRing(object.visitablePos)
			&& revealGrid.count(object.visitablePos, std::max(3, hero->getSightRadius())) >= 15
			&& loss <= params.homeRingLoss * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue)
		{
			value += 0.5 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0);
			homeGuardDay = today;
			if(guardLog)
				guardLines += boost::str(boost::format(" [ring guard at %s]") % object.visitablePos.toString());
		}
		if(guardLog && object.army->units.size() == 1 && object.army->units.front().creature.hasValue())
		{
			// once a day: how the main hero judges every guard in reach (diagnostics)
			const ObservedStack & seen = object.army->units.front();
			guardLines += boost::str(boost::format(" [%s %d-%d at %s, %.1f days: danger %.0f, loss %.0f, experience %.0f, opens %.0f -> %s]")
				% seen.creature.toCreature()->getJsonKey() % seen.minCount % seen.maxCount % object.visitablePos.toString() % node->cost
				% danger % loss % (hp * expValue(hero)) % opens
				% (value <= loss ? "not worth it" : "target"));
		}
		if(value <= loss)
			continue;
		addTarget(object.visitablePos, id, value, loss, node->cost, "monster");
	}

	if(guardLog)
	{
		std::string reasons;
		for(const auto & [why, count] : rejected)
			reasons += " " + why + "=" + std::to_string(count);
		logAi->debug("FairAI %s day %d: %s (strength %.0f) guards in reach:%s; left aside:%s", me.toString(), today, hero->getNameTranslated(), ownStrength,
			guardLines.empty() ? " none" : guardLines, reasons.empty() ? " nothing" : reasons);
		guardLogDay = today;
	}
	if(!forecastLines.empty())
	{
		logAi->debug("FairAI %s day %d: %s (army %d) forecasts:%s", me.toString(), today, hero->getNameTranslated(), static_cast<int>(hero->getArmyStrength()), forecastLines);
		forecastLogDay = today * 100 + heroNum % 100;
	}
	if(out.empty())
	{
		std::string reasons;
		for(const auto & [why, count] : rejected)
			reasons += " " + why + "=" + std::to_string(count);
		int reachableTiles = 0, freeTiles = 0;
		const int3 size = cb->getMapSize();
		for(int z = 0; z < size.z; ++z)
			for(int x = 0; x < size.x; ++x)
				for(int y = 0; y < size.y; ++y)
				{
					if(reachable(paths, int3(x, y, z)))
						++reachableTiles;
					if(reachable(freePaths, int3(x, y, z)))
						++freeTiles;
				}
		logAi->debug("FairAI %s: %s (strength %.0f) has no target; weakest guard in reach %.0f; reachable tiles %d (ignoring guards %d); rejected:%s", me.toString(),
			hero->getNameTranslated(), ownStrength, weakestRejected, reachableTiles, freeTiles, reasons);
	}

	// ---- (manaCare) a night in one of our towns with a mage guild fills the main hero's spell points
	// (the game does so when a hero starts its day there): worth the points it lacks, if it can get
	// there today; it stays for the night
	if(params.manaCare && isMain(hero) && hero->hasSpellbook() && hero->manaLimit() > 0 && hero->mana * 3 < hero->manaLimit() * 2)
	{
		const double missing = hero->manaLimit() - hero->mana;
		for(const auto * town : perception.ownTowns())
		{
			if(!town->hasBuilt(BuildingID::MAGES_GUILD_1) || town->getVisitingHero())
				continue;
			const CGPathNode * node = paths.getPathInfo(town->visitablePos());
			if(!node || !node->reachable() || node->turns > 0 || failedToday.count({heroNum, town->visitablePos()}))
				continue;
			addTarget(town->visitablePos(), town->id, missing * manaPointGold(hero), 0, node->cost, "refill");
		}
	}

	// ---- standing where a stronger enemy hero can reach us: get away (own towns preferred).
	// Every target above ends the day on a tile that is not threatened, so with the anti-oscillation
	// rules the retreat is the fallback, not a competitor that calls the hero back after every step.
	if(fortressOutside)
	{
		// the town of ours where the hero stands strongest against that army, by the days it takes to get there
		// (safeParts: a heavy part outside a town - any town of ours, the nearest first)
		// (townHeroes) An army on its way to another town of ours - its new post, or the refuge from a
		// town it could not hold - goes on: the town it left a step ago is the nearest, and without
		// this it walked straight back in.
		const CGTownInstance * goalTown = nullptr;
		if(auto goal = postOf.find(hero->id); townRules && heavyPart && goal != postOf.end())
		{
			for(const auto * town : perception.ownTowns())
			{
				const CGPathNode * node = town->id == goal->second ? paths.getPathInfo(town->visitablePos()) : nullptr;
				if(node && node->reachable() && !failedToday.count({heroNum, town->visitablePos()}))
					goalTown = town;
			}
		}
		for(const auto * town : perception.ownTowns())
		{
			const CGPathNode * node = paths.getPathInfo(town->visitablePos());
			if(!node || !node->reachable() || failedToday.count({heroNum, town->visitablePos()}))
				continue;
			if(goalTown && town != goalTown)
				continue;
			double holds = defenceAt(hero, town->visitablePos()) * tolerance(hero) >= outmatched ? 2.0 : 1.0;
			// (townHeroes) an army that left a town it could not hold does not walk back into it
			if(townRules && heavyPart && !goalTown && threatAt(town->visitablePos(), ObjectInstanceID(), true) > tolerance(hero) * defenceAt(hero, town->visitablePos()))
				holds = 0.25;
			addTarget(town->visitablePos(), town->id, holds * 0.5 * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue, 0, node->cost, "fortress");
		}
	}
	// (wardens) A warden whose town cannot hold, with no town to go to, takes its army out of the
	// enemy's way: the enemy comes for the town. (One stayed with 416,000 behind the walls against
	// 1,120,000 "in reach" - and was beaten there.)
	if((out.empty() || !params.antiOscillation || wardenMustLeave) && threatAt(heroPos, ObjectInstanceID(), cautious) > tolerance(hero) * defenceAt(hero, heroPos))
	{
		const int3 size = cb->getMapSize();
		Target bestRetreat;
		bestRetreat.score = 0;
		for(int z = 0; z < size.z; ++z)
			for(int x = 0; x < size.x; ++x)
				for(int y = 0; y < size.y; ++y)
				{
					int3 tile(x, y, z);
					const CGPathNode * node = paths.getPathInfo(tile);
					if(!node || !node->reachable() || node->turns > 0)
						continue;
					bool ownTown = false;
					for(const auto * town : perception.ownTowns())
						ownTown = ownTown || town->visitablePos() == tile;
					const bool haven = sanctuaries.count(tile) > 0 && (node->action == EPathNodeAction::VISIT || node->action == EPathNodeAction::NORMAL);
					if(node->action != EPathNodeAction::NORMAL && !ownTown && !haven)
						continue;
					double margin = defenceAt(hero, tile) * tolerance(hero) - threatAt(tile, ObjectInstanceID(), cautious);
					if(margin <= 0)
						continue;
					double value = heroWorth * params.retreatValue * (ownTown ? 1.2 : 1.0);
					double score = value / (node->cost + params.travelOffset);
					if(score > bestRetreat.score)
					{
						bestRetreat.tile = tile;
						bestRetreat.value = value;
						bestRetreat.travel = node->cost;
						bestRetreat.score = score;
					}
				}
		if(bestRetreat.score > 0)
		{
			if(sanctuaries.count(bestRetreat.tile))
				logAi->info("FairAI %s day %d: %s (strength %.0f) takes shelter in the Sanctuary at %s from an army of %.0f", me.toString(), today,
					hero->getNameTranslated(), ownStrength, bestRetreat.tile.toString(), threatAt(heroPos, ObjectInstanceID(), cautious));
			addTarget(bestRetreat.tile, ObjectInstanceID(), bestRetreat.value, 0, bestRetreat.travel, "retreat");
		}
		else
		{
			// nowhere is safe: get as far away from the threats as we can today
			auto threatDistance = [&](const int3 & tile)
			{
				double nearest = 1e9;
				for(const auto & t : threats)
				{
					if((!cautious ? t.age <= 2 : true) && t.strength > tolerance(hero) * ownStrength)
						nearest = std::min(nearest, enemyDistance(t.hero, t.pos, t.strength, tile, 60));
				}
				return nearest;
			};
			const double here = threatDistance(heroPos);
			Target flee;
			double bestDistance = here + params.fleeGain;
			for(int z = 0; z < size.z; ++z)
				for(int x = 0; x < size.x; ++x)
					for(int y = 0; y < size.y; ++y)
					{
						int3 tile(x, y, z);
						const CGPathNode * node = paths.getPathInfo(tile);
						if(!node || !node->reachable() || node->turns > 0 || node->action != EPathNodeAction::NORMAL)
							continue;
						double d = threatDistance(tile);
						if(d > bestDistance)
						{
							bestDistance = d;
							flee.tile = tile;
							flee.travel = node->cost;
						}
					}
			// (standFast) Behind the walls of a town of ours, or with such a town within today's march,
			// the open field is no refuge: every tile we could flee to is in the enemy's reach as well.
			bool sheltered = false;
			if(params.standFast)
			{
				sheltered = defenceAt(hero, heroPos) > 1.05 * ownStrength;
				if(!sheltered)
				{
					const CGTownInstance * shelter = nullptr;
					double shelterDefence = 1.05 * ownStrength;
					float shelterCost = 0;
					for(const auto * town : perception.ownTowns())
					{
						const CGPathNode * node = paths.getPathInfo(town->visitablePos());
						if(!node || !node->reachable() || node->turns > 0 || failedToday.count({heroNum, town->visitablePos()}))
							continue;
						if(const auto * visitor = town->getVisitingHero(); visitor && visitor != hero)
							continue; // the gate is taken
						const double defence = defenceAt(hero, town->visitablePos());
						if(defence > shelterDefence)
						{
							shelter = town;
							shelterDefence = defence;
							shelterCost = node->cost;
						}
					}
					if(shelter)
					{
						sheltered = true;
						addTarget(shelter->visitablePos(), shelter->id, heroWorth * params.retreatValue * 0.6, 0, shelterCost, "home");
					}
				}
			}
			if(bestDistance > here + params.fleeGain && !sheltered)
				addTarget(flee.tile, ObjectInstanceID(), heroWorth * params.retreatValue * 0.5, 0, flee.travel, "flee");
			logAi->debug("FairAI %s: %s threatened (%.0f vs defence %.0f) and no safe tile today; threat distance here %.1f, best reachable %.1f",
				me.toString(), hero->getNameTranslated(), threatAt(heroPos, ObjectInstanceID(), cautious), defenceAt(hero, heroPos), here,
				bestDistance > here + params.fleeGain ? bestDistance : here);
		}
	}

	// (wardens) Between fights a warden stands where the enemy comes back to: the town of ours taken
	// last, or with enemy heroes about, that no hero of ours holds. From there it reaches the raider.
	if(warden)
	{
		const CGTownInstance * home = hero->getVisitedTown();
		if(!(home && home->tempOwner == me && contested(home)))
		{
			const CGTownInstance * hold = nullptr;
			double holdRank = 1e9;
			double holdCost = 0;
			for(const auto * town : perception.ownTowns())
			{
				if(town == home || !contested(town))
					continue;
				if((town->getVisitingHero() && town->getVisitingHero() != hero) || (town->getGarrisonHero() && town->getGarrisonHero() != hero))
					continue;
				const CGPathNode * node = paths.getPathInfo(town->visitablePos());
				if(!node || !node->reachable() || node->turns > 6 || failedToday.count({heroNum, town->visitablePos()}))
					continue;
				if(threatAt(town->visitablePos(), ObjectInstanceID(), true) > tolerance(hero) * defenceAt(hero, town->visitablePos()))
					continue;
				if(node->turns > 0 && supplyRoadThreat(node) > tolerance(hero) * fieldStrength(hero))
					continue;
				auto gained = townGainedDay.find(town->id);
				const int age = gained != townGainedDay.end() ? today - gained->second : 1000;
				const double rank = node->cost + (age <= 14 ? 0.5 * age : 10.0);
				if(rank < holdRank)
				{
					hold = town;
					holdRank = rank;
					holdCost = node->cost;
				}
			}
			if(hold)
			{
				Target t;
				t.tile = hold->visitablePos();
				t.object = hold->id;
				t.value = 4000 + 0.02 * static_cast<double>(hero->getArmyStrength()) * params.goldPerArmyValue;
				t.travel = holdCost;
				t.score = t.value / (holdCost + params.travelOffset);
				t.description = "hold";
				out.push_back(t);
			}
		}
	}

	// (townGuards) the guard's way to its town
	if(guardOutside)
	{
		const CGPathNode * node = paths.getPathInfo(guardGate);
		if(node && node->reachable() && !failedToday.count({heroNum, guardGate}))
		{
			Target t;
			t.tile = guardGate;
			t.value = 20000;
			t.travel = node->cost;
			t.score = 85000;
			t.description = "guard";
			t.object = townGuards.at(hero->id).first;
			out.push_back(t);
		}
	}
	// (race) the town the main hero has to be in before the enemy's army
	for(const RaceLeash & leash : raceLeashes)
	{
		if(leash.own > 1e8 || leash.gate == heroPos || failedToday.count({heroNum, leash.gate}))
			continue;
		// (trade) behind walls we would be held in: the main hero takes a town of theirs instead
		if(tradeAdded && leash.race->plan >= 3)
			continue;
		Target t;
		t.tile = leash.gate;
		t.object = leash.race->town;
		const double stake = 2.0 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0);
		// another day elsewhere and the way is too long: it sets out today
		const bool now = leash.own + 1.0 > leash.allowed;
		t.value = now ? stake : 0.15 * stake;
		t.travel = leash.own;
		// (of two towns the same army runs for, the one it can be at first: the other is a day further for it too)
		t.score = now ? 90000 + 1000.0 * (5.0 - std::min(5.0, leash.race->arrival)) : std::min(60000.0, t.value / (leash.own + params.travelOffset));
		t.description = "race";
		out.push_back(t);
	}

	// (relayChain) the way back to the post: the last thing a link does with its day
	if(link && heroPos != link->post && !failedToday.count({heroNum, link->post}))
	{
		const CGPathNode * node = paths.getPathInfo(link->post);
		if(node && node->reachable())
		{
			Target t;
			t.tile = link->post;
			t.object = link->town;
			t.value = 10;
			t.travel = node->cost;
			t.score = 1;
			t.description = "post";
			out.push_back(t);
		}
	}

	return out;
}

// ======================================================================= queries

double AdventureAI::skillValue(const CGHeroInstance * hero, SecondarySkill skill, int level) const
{
	const bool leads = isMain(hero) || !ownHero(mainHero);
	if(leads)
		return skillValueAs(hero, skill, level, true);
	// the others collect, ferry and scout - but one of them may lead the army one day
	return skillValueAs(hero, skill, level, false) + 0.2 * skillValueAs(hero, skill, level, true);
}

double AdventureAI::skillValueAs(const CGHeroInstance * hero, SecondarySkill skill, int level, bool fighter) const
{
	// What holding `skill` at `level` is worth to this hero, in gold. Read from the bonuses the game
	// attaches to the skill, so changed values and new skills of mods are covered. A hero who leads
	// the army needs other things than one who collects, ferries troops or scouts.
	const CSkill * info = skill.toSkill();
	if(!hero || !info || level < 1 || level > 3)
		return 0;
	const bool caster = hero->hasSpellbook();
	double shooters = 0;
	double living = 0;
	double army = 0;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		const double v = stackValue(stack.get());
		army += v;
		if(stack->getCreature()->hasBonusOfType(BonusType::SHOOTER))
			shooters += v;
		if(!stack->getCreature()->hasBonusOfType(BonusType::UNDEAD) && !stack->getCreature()->hasBonusOfType(BonusType::NON_LIVING))
			living += v;
	}
	// today's army is a sample of the hero's career: never judge a skill by an extreme mix
	const double rangedShare = army > 0 ? std::clamp(shooters / army, 0.15, 0.6) : 0.3;
	const double livingShare = army > 0 ? std::clamp(living / army, 0.2, 1.0) : 0.8;
	// A skill is chosen for the hero's whole career: the leader's skills are valued for the army it
	// will lead (150k and more from the second month on - one percent of that is 900 in gold), not
	// for today's. With the first figures (140 a percent, the worth of a 23k army) a leader took
	// Estates before Offence.
	const double perPercent = fighter ? 900.0 : 15.0; // one percent more fighting strength
	const double perMove = fighter ? 600.0 : 120.0;   // one percent more movement
	const double magicScale = fighter ? 3.0 : 1.0;    // spells work on the army's scale, too
	// (identifiers carry their mod - "core:necropolis" - and the plain name never matched: with skeletonCare,
	// the skeleton farm of owner's rule 8 of 4.12.2026, a Necropolis hero values Necromancy as meant)
	const std::string heroFaction = hero->getFactionID().hasValue() ? hero->getFactionID().toEntity(LIBRARY)->getJsonKey() : std::string();
	const bool necromancer = heroFaction == "necropolis" || (params.skeletonCare && heroFaction == "core:necropolis");

	double value = 0;
	for(const auto & bonus : info->at(level).effects)
	{
		const double v = bonus->val;
		switch(bonus->type)
		{
		case BonusType::MOVEMENT:
			if(bonus->subtype == BonusSubtypeID(BonusCustomSubtype::heroMovementLand))
				value += v * perMove;
			else
				value += std::min(v, 150.0) * (seaWanted ? 25.0 : 4.0);
			break;
		case BonusType::ROUGH_TERRAIN_DISCOUNT:
			value += v * perMove * 0.15;
			break;
		case BonusType::SIGHT_RADIUS:
			value += v * (fighter ? 250.0 : 700.0);
			break;
		case BonusType::GENERATE_RESOURCE:
			// income is the same whoever holds it - but the main hero's eight places are worth more
			value += v * 20.0 * (fighter ? 0.5 : 1.0);
			break;
		case BonusType::PERCENTAGE_DAMAGE_BOOST:
			value += v * perPercent * (bonus->subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeRanged) ? rangedShare : 1.0 - rangedShare);
			break;
		case BonusType::GENERAL_DAMAGE_REDUCTION:
			value += v * 1.15 * perPercent;
			break;
		case BonusType::MORALE:
			value += v * 4.2 * livingShare * perPercent;
			break;
		case BonusType::LUCK:
			value += v * 4.2 * perPercent;
			break;
		case BonusType::MAGIC_RESISTANCE:
			value += v * 0.25 * perPercent;
			break;
		case BonusType::UNDEAD_RAISE_PERCENTAGE:
			value += v * (fighter ? (necromancer ? 800.0 : 240.0) : 20.0);
			break;
		case BonusType::MAX_LEARNABLE_SPELL_LEVEL:
		{
			// third level spells matter most; the fifth guild level is rarely built
			const double steps = v >= 3 ? 3600 : (v >= 2 ? 3000 : (v >= 1 ? 2000 : 0));
			value += fighter ? magicScale * steps * (caster ? 1.0 : 0.5) : 150.0 * v;
			break;
		}
		case BonusType::MAGIC_SCHOOL_SKILL:
		{
			double school = 2000;
			if(bonus->subtype == BonusSubtypeID(SpellSchool::EARTH))
				school = 3000;
			else if(bonus->subtype == BonusSubtypeID(SpellSchool::AIR))
				school = 2600;
			else if(bonus->subtype == BonusSubtypeID(SpellSchool::WATER))
				school = 1500;
			else if(bonus->subtype == BonusSubtypeID(SpellSchool::FIRE))
				school = 1400;
			value += v * (fighter ? magicScale * school * (caster ? 1.0 : 0.4) : 150.0);
			break;
		}
		case BonusType::MANA_PER_KNOWLEDGE_PERCENTAGE:
			value += v * 20.0 * (fighter ? (caster ? 1.0 : 0.2) : 0.05);
			break;
		case BonusType::MANA_REGENERATION:
			value += v * (fighter && caster ? 150.0 : 20.0);
			break;
		case BonusType::SPELL_DAMAGE:
			value += v * (fighter && caster ? 40.0 : 2.0);
			break;
		case BonusType::WANDERING_CREATURES_JOIN_BONUS:
			value += v * (fighter ? 500.0 : 100.0);
			break;
		case BonusType::SURRENDER_DISCOUNT:
			value += v * 2.0;
			break;
		case BonusType::HERO_EXPERIENCE_GAIN_PERCENT:
			value += v * (fighter ? 60.0 : 5.0);
			break;
		case BonusType::BEFORE_BATTLE_REPOSITION:
			value += v * (fighter ? 80.0 : 5.0); // FairAI does not arrange its troops before a battle yet
			break;
		case BonusType::BEFORE_BATTLE_REPOSITION_BLOCK:
			value += v * (fighter ? 40.0 : 2.0);
			break;
		case BonusType::CATAPULT_EXTRA_SHOTS:
			value += v * (fighter ? 300.0 : 10.0);
			break;
		case BonusType::BONUS_DAMAGE_CHANCE:
			value += v * (fighter ? 6.0 : 0.5);
			break;
		case BonusType::SPECIFIC_SPELL_POWER:
			value += v * (fighter ? 3.0 : 0.3);
			break;
		case BonusType::LEARN_BATTLE_SPELL_CHANCE:
			value += v * (fighter && caster ? 3.0 : 0.3);
			break;
		case BonusType::LEARN_MEETING_SPELL_LIMIT:
			value += v * 60.0;
			break;
		case BonusType::MANUAL_CONTROL:
		case BonusType::IMPROVED_NECROMANCY:
		case BonusType::LEARN_BATTLE_SPELL_LEVEL_LIMIT:
		case BonusType::HERO_GRANTS_ATTACKS:
		case BonusType::BONUS_DAMAGE_PERCENTAGE:
			break; // side effects of a skill valued by its main bonus
		default:
			value += fighter ? 150.0 : 50.0; // a skill FairAI does not know: assume it does something
			break;
		}
	}
	return value;
}

int AdventureAI::skillPlace(const CGHeroInstance * hero, SecondarySkill skill, int asMain) const
{
	using S = SecondarySkill;
	std::vector<std::vector<SecondarySkill>> places;
	const bool main = asMain < 0 ? isMain(hero) : asMain > 0;
	// (skillOrder) owner's lists of 5.12.2026 12:29, changed on 8.12.2026 12:37: for a main hero Wisdom and Earth Magic
	// alone at the top, every other skill one place down; for the others (16:55) Estates at the top, Wisdom and Earth Magic
	// with Diplomacy, Scholar, Learning and Air Magic
	if(!main)
		places = {{S::ESTATES}, {S::SCOUTING, S::PATHFINDING, S::LOGISTICS}, {S::DIPLOMACY, S::SCHOLAR, S::LEARNING, S::AIR_MAGIC, S::WISDOM, S::EARTH_MAGIC}};
	else
	{
		// a warrior: attack and defence grow faster than spell power and knowledge
		const auto * type = hero->getHeroClass();
		const auto & chance = type->primarySkillLowLevel;
		const auto at = [&chance](PrimarySkill skill) { return static_cast<int>(skill) < static_cast<int>(chance.size()) ? chance[static_cast<int>(skill)] : 0; };
		const bool warrior = at(PrimarySkill::ATTACK) + at(PrimarySkill::DEFENSE) > at(PrimarySkill::SPELL_POWER) + at(PrimarySkill::KNOWLEDGE);
		if(warrior)
			places = {{S::WISDOM, S::EARTH_MAGIC}, {S::AIR_MAGIC}, {S::OFFENCE, S::ARMORER, S::TACTICS, S::ARCHERY}, {S::LOGISTICS, S::PATHFINDING, S::FIRST_AID},
				{S::RESISTANCE, S::LEADERSHIP, S::LUCK}};
		else
			places = {{S::WISDOM, S::EARTH_MAGIC}, {S::AIR_MAGIC, S::WATER_MAGIC}, {S::FIRE_MAGIC, S::ARMORER, S::SORCERY, S::TACTICS, S::MYSTICISM},
				{S::RESISTANCE, S::ARCHERY, S::OFFENCE, S::FIRST_AID, S::PATHFINDING, S::LOGISTICS}};
	}
	for(size_t place = 0; place < places.size(); ++place)
		if(vstd::contains(places[place], skill))
			return static_cast<int>(place);
	// Necromancy where our towns are of Necropolis, Runes where they are of Bulwark: just before the rest (owner's word of
	// 8.12.2026: Necromancy is wasted on a hero that leads the troops of another faction - judged by our towns, no longer
	// by the hero's own faction)
	const FactionID ours = ownFaction(hero);
	const std::string faction = ours.hasValue() ? ours.toFaction()->getJsonKey() : std::string();
	const std::string key = skill.toSkill()->getJsonKey();
	const bool runes = key.size() >= 6 && key.compare(key.size() - 6, 6, ":runes") == 0;
	const bool bulwark = faction.size() >= 8 && faction.compare(faction.size() - 8, 8, ":bulwark") == 0;
	if((skill == S::NECROMANCY && faction == "core:necropolis") || (runes && bulwark))
		return static_cast<int>(places.size());
	return static_cast<int>(places.size()) + 1;
}

int AdventureAI::lastSkillPlace(const CGHeroInstance * hero, int asMain) const
{
	// (the place of a skill that is on no list: Ballistics is on none)
	return skillPlace(hero, SecondarySkill(SecondarySkill::BALLISTICS), asMain);
}

FactionID AdventureAI::ownFaction(const CGHeroInstance * hero) const
{
	std::map<FactionID, int> count;
	for(const auto * town : perception.ownTowns())
		if(town && town->getFactionID().hasValue())
			++count[town->getFactionID()];
	FactionID best = FactionID::NONE;
	int most = 0;
	for(const auto & [faction, n] : count)
		if(n > most)
		{
			most = n;
			best = faction;
		}
	if(best.hasValue())
		return best;
	return hero ? hero->getFactionID() : FactionID::NONE;
}

double AdventureAI::heroQuality(const CGHeroInstance * hero) const
{
	// (leaderChoice) what makes a hero lead an army well, by what anyone sees on the hero's screen: its level, its four
	// skills (artifacts worn included), and its secondary skills by the owner's lists for a main hero - a skill of the
	// lowest place takes one of the few places for good, and so does Necromancy outside a Necropolis army
	if(!hero)
		return -1e9;
	double q = 0.5 * hero->level;
	q += hero->getPrimSkillLevel(PrimarySkill::ATTACK) + hero->getPrimSkillLevel(PrimarySkill::DEFENSE);
	q += 0.7 * (hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER) + hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE));
	const int last = lastSkillPlace(hero, 1);
	static const std::array<double, 6> weight = {3.0, 2.2, 1.5, 1.0, 0.6, 0.4};
	for(const auto & [skill, level] : hero->secSkills)
	{
		if(!skill.hasValue() || level <= 0)
			continue;
		const int place = skillPlace(hero, skill, 1);
		if(place >= last)
			q -= skill == SecondarySkill::NECROMANCY ? 3.0 : 2.0;
		else
			q += weight[std::min<size_t>(place, weight.size() - 1)] * level;
	}
	return q;
}

int AdventureAI::chooseSkill(const CGHeroInstance * hero, const std::vector<SecondarySkill> & skills) const
{
	if(skills.size() < 2)
		return 0;
	if(params.skillOrder && hero)
	{
		// (skillOrder) owner's lists of 5.12.2026 12:29 as changed on 8.12.2026 12:37: the higher place wins; on the same
		// place the skill not learned yet (on the lowest the one learned); of two new ones Earth Magic; else what the game
		// makes it worth
		int best = 0;
		std::string text;
		const auto gainOf = [this, hero](SecondarySkill skill)
		{
			const int have = hero->getSecSkillLevel(skill);
			return skillValue(hero, skill, std::min(3, have + 1)) - skillValue(hero, skill, have);
		};
		for(size_t i = 0; i < skills.size(); ++i)
		{
			text += boost::str(boost::format(" %s (place %d%s)") % skills[i].toSkill()->getJsonKey() % (skillPlace(hero, skills[i]) + 1)
				% (hero->getSecSkillLevel(skills[i]) > 0 ? ", learned" : ""));
			if(i == 0)
				continue;
			const SecondarySkill a = skills[i];
			const SecondarySkill b = skills[best];
			const int placeA = skillPlace(hero, a);
			const int placeB = skillPlace(hero, b);
			bool better = false;
			if(placeA != placeB)
				better = placeA < placeB;
			else if((hero->getSecSkillLevel(a) > 0) != (hero->getSecSkillLevel(b) > 0))
				// (on the lowest place the skill learned already: a free place stays free for a better skill - owner's
				// word of 8.12.2026, a main hero filled its last place with Scholar)
				better = placeA >= lastSkillPlace(hero) ? hero->getSecSkillLevel(a) > 0 : hero->getSecSkillLevel(a) == 0;
			else if(hero->getSecSkillLevel(a) == 0 && (a == SecondarySkill::EARTH_MAGIC || b == SecondarySkill::EARTH_MAGIC))
				better = a == SecondarySkill::EARTH_MAGIC;
			else
				better = gainOf(a) > gainOf(b);
			if(better)
				best = static_cast<int>(i);
		}
		logAi->info("FairAI %s: %s%s learns by the list:%s -> %s", me.toString(), hero->getNameTranslated(), isMain(hero) ? " (main)" : "", text, skills[best].toSkill()->getJsonKey());
		return best;
	}
	if(params.skillChoice && hero)
	{
		const int limit = static_cast<int>(cb->getSettings().getInteger(EGameSettings::HEROES_SKILL_PER_HERO));
		const double used = static_cast<double>(hero->secSkills.size()) / std::max(1, limit);
		int best = 0;
		double bestGain = -1e18;
		std::string text;
		for(size_t i = 0; i < skills.size(); ++i)
		{
			const int have = hero->getSecSkillLevel(skills[i]);
			double gain = skillValue(hero, skills[i], std::min(3, have + 1)) - skillValue(hero, skills[i], have);
			if(have == 0)
			{
				// a new skill takes one of the few places for good: count what it can grow into,
				// and the better skill it may keep out later
				gain += 0.35 * (skillValue(hero, skills[i], 3) - skillValue(hero, skills[i], 1));
				gain -= used * used * 1500.0;
			}
			text += boost::str(boost::format(" %s %d->%d: %.0f") % skills[i].toSkill()->getJsonKey() % have % std::min(3, have + 1) % gain);
			if(gain > bestGain)
			{
				bestGain = gain;
				best = static_cast<int>(i);
			}
		}
		logAi->info("FairAI %s: %s%s learns%s -> %s", me.toString(), hero->getNameTranslated(), isMain(hero) ? " (main)" : "", text, skills[best].toSkill()->getJsonKey());
		return best;
	}
	int best = 0;
	double bestScore = -1e9;
	for(size_t i = 0; i < skills.size(); ++i)
	{
		int s = skills[i].getNum();
		double score = (s >= 0 && s < static_cast<int>(SKILL_PRIORITY.size())) ? SKILL_PRIORITY[s] : 3;
		if(hero)
		{
			if(hero->getSecSkillLevel(skills[i]) > 0)
				score += 1.5; // upgrading a skill we chose before
			if(s >= FIRST_MAGIC_SCHOOL && s <= LAST_MAGIC_SCHOOL && !hero->hasSpellbook())
				score -= 2;
		}
		if(score > bestScore)
		{
			bestScore = score;
			best = static_cast<int>(i);
		}
	}
	return best;
}

int AdventureAI::chooseSelection(const std::vector<Component> & components) const
{
	if(components.empty())
		return 0;
	int goldIndex = -1;
	int expIndex = -1;
	for(size_t i = 0; i < components.size(); ++i)
	{
		if(components[i].type == ComponentType::EXPERIENCE)
			expIndex = static_cast<int>(i);
		if(components[i].type == ComponentType::RESOURCE && components[i].subType.as<GameResID>() == GameResID::GOLD)
			goldIndex = static_cast<int>(i);
	}
	if(goldIndex >= 0 && expIndex >= 0)
	{
		// (smallMap) owner's rule of 8.12.2026 12:37: on a map of the size S always the gold, never the experience
		if(params.smallMap && smallMapNow())
			return 1 + goldIndex;
		// main hero takes experience, collectors take gold
		bool main = activeHero.load() >= 0 && ObjectInstanceID(activeHero.load()) == mainHero;
		return 1 + (main ? expIndex : goldIndex);
	}
	if(params.statPlaces && activeHero.load() >= 0)
	{
		// (statPlaces) Arena, schools, Colosseum of the Magi: attack or defence - the lower one (field
		// strength goes with the root of their product; the last option, always taken so far, made
		// heroes of attack 5 and defence 21); spell power or knowledge - knowledge up to 4 (forty
		// spell points: without them there is nothing to cast), then spell power
		const CGHeroInstance * hero = ownHero(ObjectInstanceID(activeHero.load()));
		bool skills = hero != nullptr;
		for(const Component & c : components)
			skills = skills && c.type == ComponentType::PRIM_SKILL;
		if(skills)
		{
			int best = -1;
			double bestWorth = -1;
			for(size_t i = 0; i < components.size(); ++i)
			{
				const PrimarySkill skill = components[i].subType.as<PrimarySkill>();
				const int which = skill == PrimarySkill::ATTACK ? 0 : (skill == PrimarySkill::DEFENSE ? 1 : (skill == PrimarySkill::SPELL_POWER ? 2 : 3));
				double worth = primaryPointValue(hero, which, leads(hero));
				if(which == 3 && hero->hasSpellbook() && hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE) < 4)
					worth *= 3.0;
				if(worth > bestWorth)
				{
					bestWorth = worth;
					best = static_cast<int>(i);
				}
			}
			if(best >= 0)
				return 1 + best;
		}
	}
	return static_cast<int>(components.size());
}

// ======================================================================= artifacts

double AdventureAI::magicReliance(const CGHeroInstance * hero) const
{
	// how much of this hero's fighting rests on spells: 0 a pure warrior, 1 a pure spell caster
	if(!hero || !hero->hasSpellbook())
		return 0.05;
	double reliance = 0.15 + 0.03 * std::min(10, hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER)) + 0.02 * std::min(10, hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE));
	for(const auto & [skill, level] : hero->secSkills)
	{
		const int s = skill.getNum();
		if(s >= FIRST_MAGIC_SCHOOL && s <= LAST_MAGIC_SCHOOL)
			reliance += 0.07 * level;
		if(skill == SecondarySkill::WISDOM)
			reliance += 0.05 * level;
	}
	return std::clamp(reliance, 0.05, 1.0);
}

double AdventureAI::instanceValue(const CGHeroInstance * hero, const CArtifactInstance * art, bool fighter) const
{
	if(!art)
		return 0;
	// The type of an assembled set carries only what the whole adds (Titan's Thunder: Titan's Lightning Bolt) -
	// the parts' bonuses come with their pieces. Valued by its type alone the set looked worth less than its
	// parts: it was never assembled (owner's game of 7.12.2026), and a worn set could be put away for a scroll.
	// (scrollValue) owner's word of 8.12.2026 12:37: a scroll is worth what its spell is worth to the hero
	if(params.scrollValue && art->getTypeId() == ArtifactID::SPELL_SCROLL)
		return scrollSpellValue(hero, art->getScrollSpellID(), fighter);
	double value = artifactValue(hero, art->getType(), fighter);
	// (by the set's recipe: the pieces' own accessors are not exported from the game library on Windows)
	if(art->isCombined() && art->hasParts())
		for(const CArtifact * part : art->getType()->getConstituents())
			value += artifactValue(hero, part, fighter);
	return value;
}

double AdventureAI::scrollSpellValue(const CGHeroInstance * hero, SpellID spellId, bool fighter) const
{
	// (scrollValue) A scroll gives its spell while it is worn - worth nothing to a hero that knows the spell or can learn
	// it in a mage guild of ours on its next visit, little for a spell of the first levels (owner's word of 8.12.2026:
	// scrolls of Curse, Cure - in one of our guilds - and Protection from Fire were worn instead of a Badge of Courage,
	// a Crest of Valor, a Clover of Fortune and a Ladybird of Luck)
	const CSpell * spell = spellId.toSpell();
	if(!hero || !spell)
		return 0;
	if(!hero->hasSpellbook() || hero->spellbookContainsSpell(spellId))
		return 0;
	const int level = std::clamp(spell->getLevel(), 1, 5);
	for(const auto * town : perception.ownTowns())
	{
		if(!town || static_cast<int>(town->spells.size()) < level)
			continue;
		const auto & offered = town->spells[level - 1];
		const int shown = std::min<int>(town->spellsAtLevel(level, true), static_cast<int>(offered.size()));
		for(int i = 0; i < shown; ++i)
			if(offered[i] == spellId && hero->canLearnSpell(spell))
				return fighter ? 20.0 : 2.0;
	}
	if(spell->isAdventure())
	{
		double worth = 100;
		switch(spellId.toEnum())
		{
		case SpellID::TOWN_PORTAL: case SpellID::DIMENSION_DOOR: worth = 4000; break;
		case SpellID::FLY: worth = 3000; break;
		case SpellID::WATER_WALK: worth = seaWanted ? 2000 : 300; break;
		case SpellID::SUMMON_BOAT: worth = seaWanted ? 1000 : 100; break;
		case SpellID::VIEW_AIR: case SpellID::VIEW_EARTH: worth = 200; break;
		default: break;
		}
		return fighter ? worth : 0.3 * worth;
	}
	static const std::array<double, 5> byLevel = {120.0, 300.0, 800.0, 1600.0, 2800.0};
	return byLevel[level - 1] * (fighter ? 0.5 + magicReliance(hero) : 0.1);
}

bool AdventureAI::smallMapNow() const
{
	const int3 size = cb->getMapSize();
	return size.x <= 36 && size.y <= 36;
}

double AdventureAI::artifactValue(const CGHeroInstance * hero, const CArtifact * art, bool fighter) const
{
	// What carrying this artifact is worth to this hero, in gold; negative: it does harm (a hero
	// living on spells with the Orb of Inhibition). Read from the artifact's bonuses, so the same
	// rule covers every artifact of the game and of mods.
	if(!hero || !art)
		return 0;
	const bool caster = hero->hasSpellbook();
	const double reliance = magicReliance(hero);
	double shooters = 0;
	double living = 0;
	double army = 0;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		const double v = stackValue(stack.get());
		army += v;
		if(stack->getCreature()->hasBonusOfType(BonusType::SHOOTER))
			shooters += v;
		if(!stack->getCreature()->hasBonusOfType(BonusType::UNDEAD) && !stack->getCreature()->hasBonusOfType(BonusType::NON_LIVING))
			living += v;
	}
	const double rangedShare = army > 0 ? std::clamp(shooters / army, 0.15, 0.6) : 0.3;
	const double livingShare = army > 0 ? std::clamp(living / army, 0.2, 1.0) : 0.8;
	const double perPercent = fighter ? 140.0 : 15.0;
	const double perMove = fighter ? 200.0 : 120.0;
	const double skillPoint = fighter ? params.primarySkillValueMain : params.primarySkillValueOther;

	double value = 0;
	int known = 0;
	// (artCarry 3) a bonus for the enemy's side (the Demon's Horseshoe: their luck -1) works for us the other way round
	auto enemySide = [](const Bonus & bonus)
	{
		if(!bonus.limiter)
			return false;
		if(std::dynamic_pointer_cast<const OppositeSideLimiter>(bonus.limiter))
			return true;
		if(const auto all = std::dynamic_pointer_cast<const AllOfLimiter>(bonus.limiter))
			for(const auto & part : all->limiters)
				if(std::dynamic_pointer_cast<const OppositeSideLimiter>(part))
					return true;
		return false;
	};
	auto add = [&](const Bonus & bonus)
	{
		const bool theirs = params.artCarry >= 3 && enemySide(bonus);
		const double v = theirs ? -bonus.val : bonus.val;
		const double scope = bonus.limiter && !theirs ? 0.3 : 1.0; // only some troops profit (dragons, one creature kind...)
		++known;
		switch(bonus.type)
		{
		case BonusType::PRIMARY_SKILL:
			if(bonus.subtype == BonusSubtypeID(PrimarySkill::ATTACK) || bonus.subtype == BonusSubtypeID(PrimarySkill::DEFENSE))
				value += v * (params.primaryByArmy || params.artCarry ? primaryPointValue(hero, bonus.subtype == BonusSubtypeID(PrimarySkill::ATTACK) ? 0 : 1, fighter) : skillPoint) * scope;
			else if(params.artCarry && params.statPlaces) // (artCarry) a point worn counts what a point gained counts
				value += v * primaryPointValue(hero, bonus.subtype == BonusSubtypeID(PrimarySkill::SPELL_POWER) ? 2 : 3, fighter);
			else if(bonus.subtype == BonusSubtypeID(PrimarySkill::SPELL_POWER))
				value += v * skillPoint * (0.25 + 0.75 * reliance);
			else
				value += v * skillPoint * (0.2 + 0.6 * reliance);
			break;
		case BonusType::MOVEMENT:
		{
			const double percent = bonus.valType == BonusValueType::ADDITIVE_VALUE ? v / 17.0 : v;
			if(bonus.subtype == BonusSubtypeID(BonusCustomSubtype::heroMovementLand))
				value += percent * perMove;
			else
				value += std::min(percent, 150.0) * (seaWanted ? 25.0 : 4.0);
			break;
		}
		case BonusType::FLYING_MOVEMENT:
			value += fighter ? 6000 : 4000;
			break;
		case BonusType::WATER_WALKING:
			value += seaWanted ? 4000 : 1200;
			break;
		case BonusType::FREE_SHIP_BOARDING:
		case BonusType::WHIRLPOOL_PROTECTION:
			value += seaWanted ? 1500 : 100;
			break;
		case BonusType::SIGHT_RADIUS:
			value += v * (fighter ? 250.0 : 700.0);
			break;
		case BonusType::GENERATE_RESOURCE:
		{
			GameResID res = bonus.subtype.as<GameResID>();
			value += v * (res.hasValue() ? resourceValue(res) : 1.0) * 20.0; // the same for every bearer
			break;
		}
		case BonusType::MORALE:
			if(bonus.valType == BonusValueType::INDEPENDENT_MIN)
			{
				// nobody has morale: cuts both ways - and takes what Leadership gives (skillArtifacts)
				if(params.skillArtifacts)
					value += skillLoss(hero, bonus, perPercent, livingShare);
				break;
			}
			value += v * 4.2 * livingShare * perPercent;
			break;
		case BonusType::LUCK:
			if(bonus.valType == BonusValueType::INDEPENDENT_MIN)
			{
				if(params.skillArtifacts)
					value += skillLoss(hero, bonus, perPercent, livingShare);
				break;
			}
			value += v * 4.2 * perPercent;
			break;
		case BonusType::STACKS_SPEED:
			value += v * 8.0 * perPercent * scope;
			break;
		case BonusType::STACK_HEALTH:
			value += (bonus.valType == BonusValueType::PERCENT_TO_BASE ? v : v * 3.5) * perPercent * scope;
			break;
		case BonusType::HP_REGENERATION:
			value += 3.0 * perPercent;
			break;
		case BonusType::PERCENTAGE_DAMAGE_BOOST:
			value += v * perPercent * (bonus.subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeRanged) ? rangedShare : 1.0 - rangedShare);
			break;
		case BonusType::CREATURE_GROWTH:
			if(params.artCarry >= 2)
			{
				// (artCarry 2) more creatures in the town where the bearer stands when the week begins: worth four
				// weeks of them to a hero that waits in a town then, a quarter of it to the main hero
				const int level = bonus.subtype.getNum();
				double creature = 0;
				int towns = 0;
				for(const auto * town : perception.ownTowns())
				{
					const auto & tiers = town->getTown()->creatures;
					if(level >= 1 && level <= static_cast<int>(tiers.size()) && !tiers[level - 1].empty())
					{
						creature += tiers[level - 1].front().toCreature()->getAIValue();
						++towns;
					}
				}
				if(towns > 0)
					value += v * (creature / towns) * params.goldPerArmyValue * 4.0 * (fighter ? 0.25 : 1.0);
			}
			break;
		case BonusType::GENERAL_DAMAGE_REDUCTION:
			value += v * 1.15 * perPercent;
			break;
		case BonusType::NO_DISTANCE_PENALTY:
			value += 25.0 * rangedShare * perPercent;
			break;
		case BonusType::NO_WALL_PENALTY:
		case BonusType::FREE_SHOOTING:
			value += 8.0 * rangedShare * perPercent;
			break;
		case BonusType::MAGIC_RESISTANCE:
			if(bonus.valType != BonusValueType::INDEPENDENT_MIN)
				value += v * 0.25 * perPercent;
			else if(params.skillArtifacts)
				value += skillLoss(hero, bonus, perPercent, livingShare); // the Orb of Vulnerability against Resistance
			break;
		case BonusType::SPELL_DAMAGE:
			value += v * (fighter ? 60.0 * reliance : 2.0);
			break;
		case BonusType::SPELL_DURATION:
			value += v * (fighter ? 300.0 * reliance : 10.0);
			break;
		case BonusType::MANA_REGENERATION:
			value += v * (fighter ? 300.0 * reliance : 20.0);
			break;
		case BonusType::MANA_PERCENTAGE_REGENERATION:
			value += fighter ? 3000.0 * reliance : 100.0;
			break;
		case BonusType::SPELLS_OF_SCHOOL:
			value += fighter && caster ? 2500.0 + 4000.0 * reliance : 300.0;
			break;
		case BonusType::SPELLS_OF_LEVEL:
			value += fighter && caster ? 2000.0 + 3000.0 * reliance : 300.0;
			break;
		case BonusType::SPELL:
			value += fighter && caster ? 500.0 : 100.0;
			break;
		case BonusType::OPENING_BATTLE_SPELL:
			value += fighter ? 600.0 : 50.0;
			break;
		case BonusType::BLOCK_ALL_MAGIC:
			// nobody casts in battle: good for a warrior facing wizards, ruin for a wizard
			value += fighter ? 6000.0 * (0.5 - reliance) : 0.0;
			break;
		case BonusType::BLOCK_MAGIC_ABOVE:
			value += fighter ? 3000.0 * (0.5 - reliance) : 0.0;
			break;
		case BonusType::SPELL_IMMUNITY:
		case BonusType::LEVEL_SPELL_IMMUNITY:
		case BonusType::MIND_IMMUNITY:
		case BonusType::SPELL_RESISTANCE_AURA:
			value += fighter ? 300.0 : 30.0;
			break;
		case BonusType::NEGATE_ALL_NATURAL_IMMUNITIES:
			value += fighter ? 1500.0 * reliance : 0.0;
			break;
		case BonusType::UNDEAD_RAISE_PERCENTAGE:
			value += v * (fighter ? 150.0 : 10.0);
			break;
		case BonusType::CREATURE_GROWTH_PERCENT:
			value += 1500;
			break;
		case BonusType::SURRENDER_DISCOUNT:
			value += v * 2.0;
			break;
		case BonusType::LEARN_BATTLE_SPELL_CHANCE:
			value += v * (fighter && caster ? 3.0 : 0.3);
			break;
		case BonusType::HERO_EXPERIENCE_GAIN_PERCENT:
			value += v * (fighter ? 60.0 : 5.0);
			break;
		case BonusType::WANDERING_CREATURES_JOIN_BONUS:
			value += v * (fighter ? 500.0 : 100.0);
			break;
		case BonusType::BATTLE_NO_FLEEING:
		case BonusType::IMPROVED_NECROMANCY:
		case BonusType::NONEVIL_ALIGNMENT_MIX:
			break; // side effects, or cutting both ways
		default:
			--known; // unknown to FairAI: the price decides below
			break;
		}
	};
	for(const auto & bonus : art->getExportedBonusList())
		add(*bonus);
	for(const auto & bonus : art->instanceBonuses)
		add(*bonus);
	// what the bonuses do not tell: fall back on the price the game gives the artifact
	if(known == 0)
		return art->getPrice() * (fighter ? 0.25 : 0.05);
	return value;
}

// ======================================================================= (artSwap) artifacts for the moment

static bool artifactHas(const CArtifactInstance * art, BonusType type)
{
	if(!art)
		return false;
	for(const auto & bonus : art->getType()->getExportedBonusList())
		if(bonus->type == type)
			return true;
	for(const auto & bonus : art->getExportedBonusList())
		if(bonus->type == type)
			return true;
	return false;
}

bool AdventureAI::isWarrior(const CGHeroInstance * hero) const
{
	return hero && hero->getHeroClass() && hero->getHeroClass()->affinity == CHeroClass::MIGHT;
}

bool AdventureAI::grantsSpell(const CArtifactInstance * art, SpellID spellId) const
{
	// as the game counts a hero's sources of a spell (CGHeroInstance::getSourcesForSpell): the spell itself
	// (a scroll), its school (a tome) or its level (Spellbinder's Hat)
	const CSpell * spell = spellId.toSpell();
	if(!art || !spell)
		return false;
	auto grants = [&](const Bonus & bonus)
	{
		if(bonus.type == BonusType::SPELL && bonus.subtype == BonusSubtypeID(spellId))
			return true;
		if(bonus.type == BonusType::SPELLS_OF_LEVEL && bonus.subtype == BonusSubtypeID(BonusCustomSubtype::spellLevel(spell->getLevel())))
			return true;
		if(bonus.type == BonusType::SPELLS_OF_SCHOOL)
		{
			bool hit = false;
			spell->forEachSchool([&](const SpellSchool & school, bool & stop)
			{
				if(bonus.subtype == BonusSubtypeID(school))
				{
					hit = true;
					stop = true;
				}
			});
			return hit;
		}
		return false;
	};
	for(const auto & bonus : art->getType()->getExportedBonusList())
		if(grants(*bonus))
			return true;
	for(const auto & bonus : art->getExportedBonusList()) // (a scroll: its spell is a bonus of the scroll itself)
		if(grants(*bonus))
			return true;
	return false;
}

bool AdventureAI::backpackGrants(const CGHeroInstance * hero, SpellID spell) const
{
	if(!params.artSwap || !hero)
		return false;
	for(const auto & slot : hero->artifactsInBackpack)
		if(grantsSpell(slot.getArt(), spell))
			return true;
	return false;
}

bool AdventureAI::putOnFromBackpack(const CGHeroInstance * hero, size_t index, const char * why)
{
	// a free slot, else the slot whose artifact is worth least to this hero (not part of a set, not a big one)
	if(!hero || index >= hero->artifactsInBackpack.size())
		return false;
	const CArtifactInstance * art = hero->artifactsInBackpack[index].getArt();
	if(!art)
		return false;
	const auto & possible = art->getType()->getPossibleSlots();
	auto slots = possible.find(ArtBearer::HERO);
	if(slots == possible.end())
		return false;
	const bool fighter = isMain(hero) || !ownHero(mainHero);
	ArtifactPosition bestSlot = ArtifactPosition::PRE_FIRST;
	double least = std::numeric_limits<double>::max();
	for(const ArtifactPosition & slot : slots->second)
	{
		if(slot == ArtifactPosition::SPELLBOOK || (slot >= ArtifactPosition::MACH1 && slot <= ArtifactPosition::MACH4) || !art->getType()->canBePutAt(hero, slot, true))
			continue;
		const CArtifactInstance * worn = hero->getArt(slot, false);
		double cost = 0;
		if(worn)
		{
			auto wornInfo = hero->artifactsWorn.find(slot);
			if((wornInfo != hero->artifactsWorn.end() && wornInfo->second.locked) || worn->getType()->isBig() || (worn->isCombined() && worn->hasParts()))
				continue;
			cost = instanceValue(hero, worn, fighter);
		}
		if(cost < least)
		{
			least = cost;
			bestSlot = slot;
		}
	}
	if(bestSlot == ArtifactPosition::PRE_FIRST)
		return false;
	const CArtifactInstance * worn = hero->getArt(bestSlot, false);
	logAi->info("FairAI %s day %d: %s puts on %s%s (%s)", me.toString(), today, hero->getNameTranslated(), art->getType()->getJsonKey(),
		worn ? " in place of " + worn->getType()->getJsonKey() : std::string(), why);
	cb->swapArtifacts(ArtifactLocation(hero->id, ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(index))), ArtifactLocation(hero->id, bestSlot));
	return true;
}

bool AdventureAI::wearSpellSource(const CGHeroInstance * hero, SpellID spell)
{
	// owner's rule of 7.12.2026: a hero that has not learned Town Portal, Fly or Dimension Door but carries what
	// casts it (a scroll, Spellbinder's Hat, a tome) puts it on when it wants the spell
	if(!hero || !spell.toSpell())
		return false;
	if(hero->canCastThisSpell(spell.toSpell()))
		return true;
	if(!params.artSwap)
		return false;
	const ObjectInstanceID id = hero->id;
	for(size_t i = 0; i < hero->artifactsInBackpack.size(); ++i)
	{
		if(!grantsSpell(hero->artifactsInBackpack[i].getArt(), spell))
			continue;
		if(!putOnFromBackpack(hero, i, ("for " + spell.toSpell()->getNameTranslated()).c_str()))
			continue;
		const auto * now = ownHero(id);
		return now && now->canCastThisSpell(spell.toSpell());
	}
	return false;
}

void AdventureAI::wearForHeroBattle(const CGHeroInstance * hero)
{
	// owner's rule of 7.12.2026: Shackles of War on for an attack on an enemy hero (nobody leaves that battle: the
	// enemy hero is beaten for good); a warrior puts on what blocks spells (the Orb of Inhibition, Recanter's Cloak)
	if(!params.artSwap || !hero)
		return;
	const ObjectInstanceID id = hero->id;
	for(int round = 0; round < 3; ++round)
	{
		hero = ownHero(id);
		if(!hero)
			return;
		bool changed = false;
		for(size_t i = 0; i < hero->artifactsInBackpack.size() && !changed; ++i)
		{
			const CArtifactInstance * art = hero->artifactsInBackpack[i].getArt();
			if(!art)
				continue;
			const bool shackles = artifactHas(art, BonusType::BATTLE_NO_FLEEING);
			const bool blocker = isWarrior(hero) && (artifactHas(art, BonusType::BLOCK_ALL_MAGIC) || artifactHas(art, BonusType::BLOCK_MAGIC_ABOVE));
			if(shackles || blocker)
				changed = putOnFromBackpack(hero, i, shackles ? "an enemy hero is attacked - nobody leaves this battle" : "an enemy hero is attacked - its spells blocked");
		}
		if(!changed)
			return;
	}
}

void AdventureAI::wearForNight(const CGHeroInstance * hero)
{
	// owner's rule of 7.12.2026: a warrior ends its day with what blocks spells on - the enemy may attack at night
	if(!params.artSwap || !hero || !isWarrior(hero))
		return;
	for(size_t i = 0; i < hero->artifactsInBackpack.size(); ++i)
	{
		const CArtifactInstance * art = hero->artifactsInBackpack[i].getArt();
		if(art && (artifactHas(art, BonusType::BLOCK_ALL_MAGIC) || artifactHas(art, BonusType::BLOCK_MAGIC_ABOVE)))
		{
			putOnFromBackpack(hero, i, "the day ends - an enemy may attack");
			return;
		}
	}
}

void AdventureAI::arrangeArtifacts(const CGHeroInstance * hero)
{
	// Requests are carried out before the call returns (waitTillRealize). No waitTillFree here: this
	// also runs while two heroes meet, when the meeting itself is the open question we would wait for.
	if(!params.artifactCare || !hero)
		return;
	const ObjectInstanceID id = hero->id;
	const bool fighter = isMain(hero) || !ownHero(mainHero);
	auto usable = [](ArtifactPosition slot)
	{
		return slot != ArtifactPosition::SPELLBOOK && !(slot >= ArtifactPosition::MACH1 && slot <= ArtifactPosition::MACH4);
	};
	auto worth = [&](const CGHeroInstance * who, const CArtifactInstance * art)
	{
		// the others carry what helps their errands - and a little of what a leader would want
		const double own = instanceValue(who, art, fighter);
		return fighter ? own : own + 0.2 * std::max(0.0, instanceValue(who, art, true));
	};
	for(int round = 0; round < 24; ++round)
	{
		gateway.checkInterruption();
		hero = ownHero(id);
		if(!hero)
			return;
		bool changed = false;

		// 1. take off what does harm
		for(const auto & [slot, info] : hero->artifactsWorn)
		{
			const CArtifactInstance * art = info.getArt();
			if(!art || info.locked || !usable(slot) || art->getType()->isBig())
				continue;
			if(worth(hero, art) < -1 && ArtifactUtils::isBackpackFreeSlots(hero))
			{
				logAi->info("FairAI %s: %s takes off %s", me.toString(), hero->getNameTranslated(), art->getType()->getJsonKey());
				cb->swapArtifacts(ArtifactLocation(id, slot), ArtifactLocation(id, ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(hero->artifactsInBackpack.size()))));
				changed = true;
				break;
			}
		}
		if(changed)
			continue;

		// 2. wear the best of what is in the backpack
		for(size_t i = 0; i < hero->artifactsInBackpack.size() && !changed; ++i)
		{
			const CArtifactInstance * art = hero->artifactsInBackpack[i].getArt();
			if(!art)
				continue;
			const double mine = worth(hero, art);
			if(mine <= 1)
				continue;
			const auto & possible = art->getType()->getPossibleSlots();
			auto slots = possible.find(ArtBearer::HERO);
			if(slots == possible.end())
				continue;
			ArtifactPosition bestSlot = ArtifactPosition::PRE_FIRST;
			double bestGain = 50; // not worth shuffling for less
			for(const ArtifactPosition & slot : slots->second)
			{
				if(!usable(slot) || !art->getType()->canBePutAt(hero, slot, true))
					continue;
				const CArtifactInstance * worn = hero->getArt(slot, false);
				double gain = mine;
				if(worn)
				{
					auto wornInfo = hero->artifactsWorn.find(slot);
					if(wornInfo != hero->artifactsWorn.end() && wornInfo->second.locked)
						continue; // part of an assembled set
					if(worn->getType()->isBig())
						continue;
					gain = mine - worth(hero, worn);
				}
				if(gain > bestGain)
				{
					bestGain = gain;
					bestSlot = slot;
				}
			}
			if(bestSlot != ArtifactPosition::PRE_FIRST)
			{
				logAi->info("FairAI %s: %s puts on %s (gain %.0f)", me.toString(), hero->getNameTranslated(), art->getType()->getJsonKey(), bestGain);
				cb->swapArtifacts(ArtifactLocation(id, ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(i))), ArtifactLocation(id, bestSlot));
				changed = true;
			}
		}
		if(changed)
			continue;

		// 3. sets: assemble when the whole is worth more than its parts
		for(const auto & [slot, info] : hero->artifactsWorn)
		{
			const CArtifactInstance * art = info.getArt();
			if(!art || info.locked || !usable(slot))
				continue;
			// (all parts worn: the set keeps every part's bonus in the same slots and adds its own - no loss unless
			// what it adds does harm)
			for(const CArtifact * combined : ArtifactUtils::assemblyPossibilities(hero, art->getTypeId(), true))
			{
				if(artifactValue(hero, combined, fighter) < -1)
					continue;
				logAi->info("FairAI %s: %s assembles %s", me.toString(), hero->getNameTranslated(), combined->getJsonKey());
				cb->assembleArtifacts(id, slot, true, combined->getId());
				changed = true;
				break;
			}
			if(changed)
				break;
		}
		if(changed)
			continue;

		// 4. (artSwap) owner's word of 7.12.2026 19:10: a set is taken apart when a piece of the backpack does more
		// in one of its slots than the part there and what the whole adds together (it is put together again
		// once all its parts are worn once more)
		if(params.artSwap && !setsApart.count({id.getNum(), today}))
			for(const auto & [slot, info] : hero->artifactsWorn)
			{
				const CArtifactInstance * set = info.getArt();
				if(!set || info.locked || !set->isCombined() || !set->hasParts() || ArtifactUtils::isSlotBackpack(slot))
					continue;
				const double whole = artifactValue(hero, set->getType(), fighter);
				const auto & placed = set->getPartsInfo();
				for(const CArtifact * pieceType : set->getType()->getConstituents())
				{
					// where the piece stands: the slot of this set it can be worn in
					const auto & pieceSlots = pieceType->getPossibleSlots();
					auto heroSlots = pieceSlots.find(ArtBearer::HERO);
					if(heroSlots == pieceSlots.end())
						continue;
					ArtifactPosition pieceSlot = ArtifactPosition::PRE_FIRST;
					for(const auto & part : placed)
						if(vstd::contains(heroSlots->second, part.slot))
						{
							pieceSlot = part.slot;
							break;
						}
					if(pieceSlot == ArtifactPosition::PRE_FIRST)
						continue;
					const double partWorth = artifactValue(hero, pieceType, fighter);
					for(size_t i = 0; i < hero->artifactsInBackpack.size() && !changed; ++i)
					{
						const CArtifactInstance * other = hero->artifactsInBackpack[i].getArt();
						if(!other || other->isCombined() || other->getType()->isBig())
							continue;
						const auto & possible = other->getType()->getPossibleSlots();
						auto slots = possible.find(ArtBearer::HERO);
						if(slots == possible.end() || !vstd::contains(slots->second, pieceSlot))
							continue;
						const double gain = worth(hero, other) - partWorth - whole;
						if(gain <= 100 || !ArtifactUtils::isBackpackFreeSlots(hero))
							continue;
						logAi->info("FairAI %s: %s takes %s apart - %s does %.0f more where %s sits", me.toString(), hero->getNameTranslated(),
							set->getType()->getJsonKey(), other->getType()->getJsonKey(), gain, pieceType->getJsonKey());
						cb->assembleArtifacts(id, slot, false, ArtifactID());
						setsApart.insert({id.getNum(), today}); // (once a day: no taking apart and putting together in a loop)
						changed = true;
					}
					if(changed)
						break;
				}
				if(changed)
					break;
			}
		if(!changed)
			return;
	}
}

void AdventureAI::exchangeArtifacts(const CGHeroInstance * leader, const CGHeroInstance * other)
{
	// Two of our heroes meet: every artifact goes where it does more good. The leader of the army
	// gets what makes it fight, move and cast better; the other keeps what serves its errands.
	if(!params.artifactCare || !leader || !other || leader == other)
		return;
	const ObjectInstanceID leaderId = leader->id;
	const ObjectInstanceID otherId = other->id;
	auto usable = [](ArtifactPosition slot)
	{
		return slot != ArtifactPosition::SPELLBOOK && !(slot >= ArtifactPosition::MACH1 && slot <= ArtifactPosition::MACH4);
	};
	// what `receiver` gains by getting `art` (it may replace something it wears), given the role it plays
	auto gainFor = [&](const CGHeroInstance * receiver, const CArtifactInstance * art, bool asFighter)
	{
		const double mine = instanceValue(receiver, art, asFighter);
		if(mine <= 0)
			return 0.0;
		const auto & possible = art->getType()->getPossibleSlots();
		auto slots = possible.find(ArtBearer::HERO);
		if(slots == possible.end())
			return 0.0;
		double best = 0;
		for(const ArtifactPosition & slot : slots->second)
		{
			if(!usable(slot))
				continue;
			const CArtifactInstance * worn = receiver->getArt(slot, false);
			auto wornInfo = receiver->artifactsWorn.find(slot);
			if(wornInfo != receiver->artifactsWorn.end() && wornInfo->second.locked)
				continue;
			best = std::max(best, worn ? mine - instanceValue(receiver, worn, asFighter) : mine);
		}
		return best;
	};
	for(int round = 0; round < 40; ++round)
	{
		gateway.checkInterruption();
		leader = ownHero(leaderId);
		other = ownHero(otherId);
		if(!leader || !other)
			return;
		bool moved = false;
		for(int direction = 0; direction < 2 && !moved; ++direction)
		{
			const CGHeroInstance * from = direction == 0 ? other : leader;
			const CGHeroInstance * to = direction == 0 ? leader : other;
			const bool toFighter = direction == 0;
			if(!ArtifactUtils::isBackpackFreeSlots(to))
				continue;
			std::vector<std::pair<ArtifactPosition, const CArtifactInstance *>> carried;
			for(const auto & [slot, info] : from->artifactsWorn)
			{
				if(info.getArt() && !info.locked && usable(slot))
					carried.emplace_back(slot, info.getArt());
			}
			for(size_t i = 0; i < from->artifactsInBackpack.size(); ++i)
			{
				if(const auto * art = from->artifactsInBackpack[i].getArt())
					carried.emplace_back(ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(i)), art);
			}
			for(const auto & [slot, art] : carried)
			{
				if(art->getType()->isBig() || art->getTypeId() == ArtifactID::SPELLBOOK)
					continue;
				const bool worn = ArtifactUtils::isSlotEquipment(slot);
				const double keep = worn ? std::max(0.0, instanceValue(from, art, !toFighter)) : 0.0;
				const double gain = gainFor(to, art, toFighter);
				if(gain <= keep + 100)
					continue;
				logAi->info("FairAI %s: %s hands %s to %s (worth %.0f there, %.0f here)", me.toString(), from->getNameTranslated(),
					art->getType()->getJsonKey(), to->getNameTranslated(), gain, keep);
				cb->swapArtifacts(ArtifactLocation(from->id, slot), ArtifactLocation(to->id, ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(to->artifactsInBackpack.size()))));
				moved = true;
				break;
			}
		}
		if(!moved)
			break;
		// wear it right away: the next comparison must see what is really worn
		arrangeArtifacts(ownHero(leaderId));
		arrangeArtifacts(ownHero(otherId));
	}
}

void AdventureAI::onHeroExchange(ObjectInstanceID first, ObjectInstanceID second)
{
	++exchanges;
	const CGHeroInstance * a = ownHero(first);
	const CGHeroInstance * b = ownHero(second);
	if(!a || !b)
		return;
	if(isMain(b) || (!isMain(a) && b->getTotalStrength() > a->getTotalStrength()))
		std::swap(a, b);
	// (relayChain) at a hand-over of the chain the troops go on towards the main hero, whoever is stronger
	const bool relay = relayTo.hasValue() && (a->id == relayTo || b->id == relayTo);
	if(relay && b->id == relayTo)
		std::swap(a, b);
	const ObjectInstanceID receiver = a->id;
	const ObjectInstanceID giver = b->id;
	const double expected = transferGain(a, b);
	const uint64_t before = a->getArmyStrength();
	auto describe = [](const CGHeroInstance * hero)
	{
		std::string text = hero->getNameTranslated() + ":";
		for(const auto & [slot, stack] : hero->Slots())
			if(stack && stack->getCreature())
				text += boost::str(boost::format(" %d %s") % stack->getCount() % stack->getCreature()->getJsonKey());
		return text;
	};
	const std::string armies = logAi->isDebugEnabled() ? describe(a) + " | " + describe(b) : std::string();
	if(relay)
	{
		relayTransfer(receiver, giver);
		relayReturn(receiver, giver);
	}
	else
		pickBestCreatures(a, b);
	// (upgradeRun) owner's rule 2 of 5.12.2026: the main hero's plain shooters go to be upgraded; brought back
	// upgraded, the errand is done (whatever else of their kind the hero carries)
	if(params.upgradeRun && receiver == mainHero)
	{
		if(auto errand = upgradeErrands.find(giver); errand != upgradeErrands.end())
		{
			bool plainLeft = false;
			if(const auto * other = ownHero(giver))
				for(const auto & [slot, stack] : other->Slots())
					plainLeft = plainLeft || (stack && errand->second.count(stack->getCreatureID()));
			if(!plainLeft)
				upgradeErrands.erase(errand);
		}
		handOverForUpgrade(ownHero(receiver), ownHero(giver));
	}
	if(const auto * now = ownHero(receiver); now && logAi->isDebugEnabled())
	{
		logAi->debug("FairAI %s: hero meeting, expected gain %.0f, army value %llu -> %llu%s", me.toString(), expected,
			static_cast<unsigned long long>(before), static_cast<unsigned long long>(now->getArmyStrength()),
			expected > 0 && now->getArmyStrength() == before ? " NOTHING MOVED [" + armies + "]" : "");
	}
	// the hero that got the troops leads: it gets the artifacts that make an army fight better, too
	// (not from link to link of the chain: the load is only passing through)
	if(!relay || receiver == mainHero)
		exchangeArtifacts(ownHero(receiver), ownHero(giver));
}

void AdventureAI::recruitAtDwelling(const CGDwelling * dwelling, const CArmedInstance * destination)
{
	if(!dwelling || !destination)
		return;
	const bool round = params.relayChain && dwelling->tempOwner == me && destination->ID == Obj::HERO && chainLinkOf(destination->id);
	if(dwelling->tempOwner == me)
		dwellingWeek[dwelling->id] = (today - 1) / 7; // (relayChain) visited this week, bought or not
	for(int level = static_cast<int>(dwelling->creatures.size()) - 1; level >= 0; --level)
	{
		const auto & entry = dwelling->creatures[level];
		if(entry.first == 0 || entry.second.empty())
			continue;
		CreatureID creature = entry.second.back();
		const CCreature * type = creature.toCreature();
		ResourceSet available = spendable();
		int amount = static_cast<int>(entry.first);
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
		{
			int cost = type->getRecruitCost(res);
			if(cost > 0)
				amount = std::min(amount, static_cast<int>(available[res] / cost));
		}
		if(amount <= 0 || !destination->getSlotFor(creature).validSlot())
			continue;
		if(params.sites && creature == CreatureID::FIRST_AID_TENT)
		{
			// (sites) the tent is for a hero with First Aid only
			const auto * buyer = dynamic_cast<const CGHeroInstance *>(destination);
			if(!buyer || buyer->getSecSkillLevel(SecondarySkill::FIRST_AID) <= 0)
				continue;
		}
		if(params.armyFit && dwelling->ID != Obj::WAR_MACHINE_FACTORY)
		{
			// Do they fit the army they are meant for - the leader's, wherever the buyer carries them?
			// Skeletons for a tower army cost its living troops more turns than the skeletons add.
			const CGHeroInstance * leader = ownHero(mainHero);
			const CGHeroInstance * judge = leader ? leader : dynamic_cast<const CGHeroInstance *>(destination);
			const double share = fitShare(judge, creature, static_cast<double>(amount) * type->getAIValue());
			if(share < 0.5)
			{
				logAi->info("FairAI %s: %d %s at %s not bought: they would add only %.0f%% of their worth to the army of %s", me.toString(), amount,
					type->getJsonKey(), dwelling->visitablePos().toString(), 100 * share, judge ? judge->getNameTranslated() : std::string("?"));
				continue;
			}
		}
		if(dwelling->ID == Obj::REFUGEE_CAMP || dwelling->ID == Obj::WAR_MACHINE_FACTORY)
			logAi->info("FairAI %s: %d %s bought at building %d %s", me.toString(), amount, type->getJsonKey(), dwelling->ID.getNum(), dwelling->visitablePos().toString());
		if(round)
		{
			if(statsFile)
				stats[phaseOf(today)]["chainRound"] += 1;
			logAi->info("FairAI %s chain round: %s buys %d %s at own dwelling %s", me.toString(), dynamic_cast<const CGHeroInstance *>(destination)->getNameTranslated(),
				amount, type->getJsonKey(), dwelling->visitablePos().toString());
		}
		cb->recruitCreatures(dwelling, destination, creature, amount, level);
	}
}

// ======================================================================= armies

void AdventureAI::pickBestCreatures(const CArmedInstance * destination, const CArmedInstance * source, bool takeAll)
{
	// never an army with itself: a stack merged into its own slot crashes the server
	if(!destination || !source || destination == source)
		return;
	const bool sourceIsHero = source->ID == Obj::HERO;

	// An empty town is taken by any scout walking in: leave the weakest stack behind
	SlotID reserved;
	if(!sourceIsHero && params.keepGarrison && destination->ID == Obj::HERO && !takeAll)
	{
		if(source->stacksCount() == 1)
		{
			const auto & [slot, stack] = *source->Slots().begin();
			const int keep = std::max(1, static_cast<int>(stack->getCount()) / 3);
			const int move = static_cast<int>(stack->getCount()) - keep;
			SlotID target = destination->getSlotFor(stack->getCreatureID());
			if(move > 0 && target.validSlot())
				cb->splitStack(source, destination, slot, target, destination->getStackCount(target) + move);
			return;
		}
		double weakest = std::numeric_limits<double>::max();
		for(const auto & [slot, stack] : source->Slots())
		{
			double v = stackValue(stack.get());
			if(v < weakest)
			{
				weakest = v;
				reserved = slot;
			}
		}
	}

	// (fastKeeper) A hero that hands over its army keeps one creature - and marches as fast as that
	// creature. One of its fastest kind gets a slot of its own and stays; everything else may go.
	if(keepsKeeper(source))
	{
		const SlotID fastSlot = keeperSlot(source);
		if(fastSlot.validSlot())
		{
			if(source->getStackCount(fastSlot) == 1)
				reserved = fastSlot;
			else if(const SlotID spare = source->getFreeSlot(); spare.validSlot())
			{
				cb->splitStack(source, source, fastSlot, spare, 1);
				if(source->hasStackAtSlot(spare))
					reserved = spare;
			}
		}
	}

	// (firstShooter) the first shooters of our factions belong to the main hero: it takes them first, and
	// nobody else takes them (but the courier of a supply run, who brings them to it) - owner's word of 3.12.2026
	std::set<CreatureID> firstKinds;
	bool toLeader = false;
	if(params.firstShooter && destination->ID == Obj::HERO)
	{
		const auto * receiver = dynamic_cast<const CGHeroInstance *>(destination);
		firstKinds = firstShooterKinds();
		toLeader = receiver && isMain(receiver);
		if(!toLeader && receiver && supply && supply->courier == receiver->id)
			firstKinds.clear(); // the courier carries everything to the main hero
	}
	// (upgradeRun) the main hero's plain shooters on their way to be upgraded stay with the hero carrying them
	std::set<CreatureID> errandKinds;
	if(params.upgradeRun && sourceIsHero)
		if(auto errand = upgradeErrands.find(source->id); errand != upgradeErrands.end())
			errandKinds = errand->second;
	auto keptBack = [&](const CStackInstance * stack)
	{
		return stack && (errandKinds.count(stack->getCreatureID()) || (!toLeader && firstKinds.count(stack->getCreatureID())));
	};
	for(int guard = 0; guard < 24; ++guard)
	{
		gateway.checkInterruption();
		bool acted = false;

		if(toLeader && !firstKinds.empty())
		{
			// the main hero takes the first shooters before anything else
			for(const auto & [slot, stack] : source->Slots())
			{
				if(!stack || !stack->getCreature() || slot == reserved || !firstKinds.count(stack->getCreatureID()) || errandKinds.count(stack->getCreatureID()))
					continue;
				const bool last = sourceIsHero && source->stacksCount() == 1;
				if(last && stack->getCount() <= 1)
					continue;
				SlotID target = destination->getSlotFor(stack->getCreatureID());
				if(target.validSlot() && destination->hasStackAtSlot(target))
				{
					if(last)
						cb->splitStack(source, destination, slot, target, destination->getStackCount(target) + stack->getCount() - 1);
					else
						cb->mergeStacks(source, destination, slot, target);
				}
				else if(target.validSlot())
				{
					if(last)
						cb->splitStack(source, destination, slot, target, stack->getCount() - 1);
					else
						cb->mergeOrSwapStacks(source, destination, slot, target);
				}
				else
				{
					// no room: the weakest stack that is no first shooter makes way
					SlotID weakSlot;
					double weakValue = std::numeric_limits<double>::max();
					for(const auto & [dSlot, dStack] : destination->Slots())
					{
						if(!dStack || firstKinds.count(dStack->getCreatureID()))
							continue;
						const double v = stackValue(dStack.get());
						if(v < weakValue)
						{
							weakValue = v;
							weakSlot = dSlot;
						}
					}
					if(!weakSlot.validSlot() || last)
						continue;
					cb->swapCreatures(source, destination, slot, weakSlot);
				}
				acted = true;
				break;
			}
			if(acted)
				continue;
		}

		// 1. join stacks of the same type
		for(const auto & [slot, stack] : source->Slots())
		{
			if(!stack || !stack->getCreature() || slot == reserved || keptBack(stack.get()))
				continue;
			SlotID target = destination->getSlotFor(stack->getCreatureID());
			if(!target.validSlot() || !destination->hasStackAtSlot(target))
				continue;
			if(sourceIsHero && source->stacksCount() == 1)
			{
				if(stack->getCount() <= 1)
					break;
				cb->splitStack(source, destination, slot, target, destination->getStackCount(target) + stack->getCount() - 1);
			}
			else
				cb->mergeStacks(source, destination, slot, target);
			acted = true;
			break; // armies changed: iterate again
		}
		if(acted)
			continue;

		if(params.armyFit && destination->ID == Obj::HERO)
		{
			// (armyFit) the next stack by what it does to the army as it fights - the morale of the mix
			// included -, not by its face value; transferGain counts the same way
			std::vector<FitStack> have;
			std::vector<FitStack> offer;
			for(const auto & [slot, stack] : destination->Slots())
			{
				if(stack && stack->getCreature())
					have.push_back({stack->getCreatureID(), stackValue(stack.get()), slot.getNum()});
			}
			for(const auto & [slot, stack] : source->Slots())
			{
				if(stack && stack->getCreature() && slot != reserved && !keptBack(stack.get()))
					offer.push_back({stack->getCreatureID(), stackValue(stack.get()), slot.getNum()});
			}
			const SlotID room = destination->getFreeSlot();
			FitMove move;
			if(!fitMove(sharedMorale(dynamic_cast<const CGHeroInstance *>(destination)), have, offer, !room.validSlot(), move))
				return;
			const SlotID from(offer[move.take].slot);
			const CStackInstance * taken = source->getStackPtr(from);
			const bool last = sourceIsHero && source->stacksCount() == 1;
			if(room.validSlot())
			{
				if(last)
				{
					if(!taken || taken->getCount() <= 1)
						return;
					cb->splitStack(source, destination, from, room, taken->getCount() - 1);
				}
				else
					cb->mergeOrSwapStacks(source, destination, from, room);
				continue;
			}
			if(last || move.drop < 0)
				return;
			cb->swapCreatures(source, destination, from, SlotID(have[move.drop].slot));
			continue;
		}

		// 2. strongest remaining stack of the source
		SlotID bestSlot;
		double bestValue = 0;
		for(const auto & [slot, stack] : source->Slots())
		{
			if(slot == reserved || keptBack(stack.get()))
				continue;
			double v = stackValue(stack.get());
			if(v > bestValue)
			{
				bestValue = v;
				bestSlot = slot;
			}
		}
		if(!bestSlot.validSlot())
			return;
		const CStackInstance * best = source->getStackPtr(bestSlot);
		const bool lastOfHero = sourceIsHero && source->stacksCount() == 1;

		SlotID freeSlot = destination->getFreeSlot();
		if(freeSlot.validSlot())
		{
			if(lastOfHero)
			{
				if(best->getCount() <= 1)
					return;
				cb->splitStack(source, destination, bestSlot, freeSlot, best->getCount() - 1);
			}
			else
				cb->mergeOrSwapStacks(source, destination, bestSlot, freeSlot);
			continue;
		}

		// 3. destination full: swap with its weakest stack if clearly better
		SlotID weakSlot;
		double weakValue = std::numeric_limits<double>::max();
		for(const auto & [slot, stack] : destination->Slots())
		{
			double v = stackValue(stack.get());
			if(v < weakValue)
			{
				weakValue = v;
				weakSlot = slot;
			}
		}
		if(!weakSlot.validSlot() || bestValue < 1.1 * weakValue || lastOfHero)
			return;
		cb->swapCreatures(source, destination, bestSlot, weakSlot);
	}
}

// ======================================================================= towns

int64_t AdventureAI::recruitableValue(const CGTownInstance * town, int64_t gold) const
{
	double value = 0;
	for(int level = static_cast<int>(town->creatures.size()) - 1; level >= 0 && gold > 0; --level)
	{
		const auto & entry = town->creatures[level];
		if(entry.first == 0 || entry.second.empty())
			continue;
		const CCreature * type = entry.second.back().toCreature();
		int cost = std::max(1, type->getRecruitCost(GameResID::GOLD));
		int amount = std::min<int64_t>(entry.first, gold / cost);
		gold -= static_cast<int64_t>(amount) * cost;
		value += static_cast<double>(amount) * type->getAIValue();
	}
	return static_cast<int64_t>(value);
}

void AdventureAI::recruitInTown(const CGTownInstance * town, const CArmedInstance * destination, int64_t goldReserve)
{
	// highest level first; (firstShooter) the first shooters of the faction before everything else while
	// the main hero has none of them (owner's word of 3.12.2026)
	std::vector<int> order;
	for(int level = static_cast<int>(town->creatures.size()) - 1; level >= 0; --level)
		order.push_back(level);
	if(params.firstShooter)
	{
		const int first = firstShooterLevel(town);
		// (firstShooter 2) owner's rule 4 of 4.12.2026: every week they come first
		const bool leaderHas = params.firstShooter < 2 && leaderHasFirstShooters(town, ownHero(mainHero));
		if(first >= 0 && first < static_cast<int>(town->creatures.size()) && !leaderHas)
		{
			std::erase(order, first);
			order.insert(order.begin(), first);
		}
	}
	// (firstShooter) while this town builds their upgrade, the first shooters wait in the dwelling: bought
	// tomorrow they come upgraded (the dwelling keeps them until they are bought)
	int waitForUpgrade = params.firstShooter && firstShooterTown == town->id && !town->hasBuilt(firstShooterGoal(town)) ? firstShooterLevel(town) : -1;
	// (firstShooter 2) only while the upgrade is the next building: four vampires waited four days for the
	// Estate's upgrade while the main hero fought without them - bought now, they are upgraded later
	if(waitForUpgrade >= 0 && params.firstShooter >= 2 && nextStepTo(town, firstShooterGoal(town)).second > 1)
		waitForUpgrade = -1;
	for(int level : order)
	{
		gateway.checkInterruption();
		if(level == waitForUpgrade)
			continue;
		const auto & entry = town->creatures[level];
		if(entry.first == 0 || entry.second.empty())
			continue;
		CreatureID creature = entry.second.back();
		const CCreature * type = creature.toCreature();
		// (wardens) only what the main hero can use (1) or only what it cannot (2)
		if(recruitOnly && (recruitOnly == 1) != mainCanUse(creature, static_cast<double>(entry.first) * type->getAIValue()))
			continue;
		auto affordable = [&]()
		{
			ResourceSet available = spendable();
			available[GameResID::GOLD] = std::max<int64_t>(0, available[GameResID::GOLD] - goldReserve);
			int count = static_cast<int>(entry.first);
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			{
				int cost = type->getRecruitCost(res);
				if(cost > 0)
					count = std::min(count, static_cast<int>(available[res] / cost));
			}
			return count;
		};
		int amount = affordable();
		if(amount <= 0)
			continue;
		const CArmedInstance * target = destination;
		// (firstShooter) bought for another hero than the main hero (or the courier that brings them to it):
		// they wait in the garrison for the main hero
		if(params.firstShooter && level == firstShooterLevel(town) && target->ID == Obj::HERO && target != town->getUpperArmy())
		{
			const auto * buyer = dynamic_cast<const CGHeroInstance *>(target);
			if(buyer && !isMain(buyer) && !(supply && supply->courier == buyer->id))
				target = town->getUpperArmy();
		}
		// (armyFit) troops that do not fit the hero's army stay in the garrison: they hold the town
		if(params.armyFit && target->ID == Obj::HERO && target != town->getUpperArmy()
			&& fitShare(dynamic_cast<const CGHeroInstance *>(target), creature, static_cast<double>(amount) * type->getAIValue()) < 0.5)
			target = town->getUpperArmy();
		if(!target->getSlotFor(creature).validSlot())
			target = town->getUpperArmy();
		if(!target->getSlotFor(creature).validSlot())
		{
			if(!makeRoom(town, target, creature, static_cast<double>(amount) * type->getAIValue()))
				continue;
			// making room upgrades the army first, and that costs: what can we still pay for?
			// (the server refused such purchases: "lack of resources")
			amount = affordable();
			if(amount <= 0 || !target->getSlotFor(creature).validSlot())
				continue;
		}
		cb->recruitCreatures(town, target, creature, amount, level);
	}
}

int AdventureAI::townSignature(const CGTownInstance * town) const
{
	return town ? town->mageGuildLevel() * 1000 + static_cast<int>(town->getBuildings().size()) : 0;
}

double AdventureAI::townLearningValue(const CGHeroInstance * hero, const CGTownInstance * town) const
{
	// (townLearning) The guild's spells the hero does not know yet, and the buildings that give a visiting
	// hero something once (Order of Fire, Hall of Valhalla, Wall of Knowledge, Academy of Battle Scholars
	// and the like) - what such a building gives is a rule of the game, read from its definition
	double value = 0;
	if(!hero || !town)
		return 0;
	// what the hero could take there it took when it was last inside: only a new guild level or a new
	// building makes the town worth the way again (owner's test of 27.11.2026 21:19: in and out of the
	// castle all day long)
	if(hero->getVisitedTown() == town)
		return 0;
	if(auto seen = townLearnSeen.find({hero->id, town->id}); seen != townLearnSeen.end() && seen->second == townSignature(town))
		return 0;
	{
				if(hero->hasSpellbook())
				{
					const int limit = std::min(hero->maxSpellLevel(), town->mageGuildLevel());
					for(int level = 0; level < limit && level < static_cast<int>(town->spells.size()); ++level)
					{
						const int shown = std::min<int>(town->spellsAtLevel(level + 1, true), town->spells[level].size());
						for(int i = 0; i < shown; ++i)
							if(!hero->spellbookContainsSpell(town->spells[level][i]))
								value += params.townSpellValue * (level + 1);
					}
				}
				// (what such a building gives is a rule of the game: the building's own definition, read as
				// the rules write it - primary skills and experience, once per hero)
				for(const auto & [building, instance] : town->rewardableBuildings)
				{
					if(!instance || !town->hasBuilt(building) || instance->wasVisited(hero))
						continue;
					auto it = town->getTown()->buildings.find(building);
					if(it == town->getTown()->buildings.end() || !it->second)
						continue;
					const JsonNode & rules = it->second->rewardableObjectInfo.getParameters();
					if(rules["visitMode"].String() != "hero")
						continue; // once per hero only: the weekly ones (Stables and the like) stay as they were
					for(const JsonNode & reward : rules["rewards"].Vector())
					{
						static const std::array<std::string, 4> names = {"attack", "defence", "spellpower", "knowledge"};
						for(int k = 0; k < 4; ++k)
						{
							const JsonNode & points = reward["primary"][names[k]];
							if(points.isNumber() && points.Float() > 0)
								value += points.Float() * primaryPointValue(hero, k, true);
						}
						if(reward["heroExperience"].isNumber())
							value += reward["heroExperience"].Float() * expValue(hero);
					}
				}
				}
	return value;
}

static const char * reportKind(MapObjectID type)
{
	switch(type.toEnum())
	{
		case Obj::RESOURCE: return "resources";
		case Obj::TREASURE_CHEST: case Obj::CAMPFIRE: case Obj::FLOTSAM: case Obj::SEA_CHEST: case Obj::LEAN_TO: case Obj::WAGON:
		case Obj::SHIPWRECK_SURVIVOR: case Obj::OCEAN_BOTTLE: return "chests";
		case Obj::ARTIFACT: case Obj::SPELL_SCROLL: return "artifacts";
		case Obj::PANDORAS_BOX: return "boxes";
		default: return nullptr;
	}
}

static bool lessonPlace(MapObjectID type)
{
	switch(type.toEnum())
	{
		case Obj::LEARNING_STONE: case Obj::TREE_OF_KNOWLEDGE: case Obj::STAR_AXIS: case Obj::GARDEN_OF_REVELATION:
		case Obj::MARLETTO_TOWER: case Obj::MERCENARY_CAMP: case Obj::ARENA: case Obj::SCHOOL_OF_WAR: case Obj::SCHOOL_OF_MAGIC:
		case Obj::LIBRARY_OF_ENLIGHTENMENT:
			return true;
		default:
			return false;
	}
}

void AdventureAI::notePickup(const CGObjectInstance * obj)
{
	if(obj)
		noteTaken(obj->id, obj->ID, activeHero.load() == mainHero.getNum());
}

void AdventureAI::noteTaken(ObjectInstanceID id, MapObjectID type, bool byMain)
{
	const char * kind = reportKind(type);
	if(!kind)
		return;
	std::lock_guard<std::mutex> lock(reportMutex);
	if(pickupsCounted.insert(id).second)
		weekPickups[kind][byMain ? 0 : 1]++;
}

void AdventureAI::weeklyReport()
{
	// once a week (owner's question of 2.12.2026): picked up that week (main hero / others), the places
	// that teach which the main hero has visited (all told) and those known it has not, what is known to
	// lie about still, and how much of the map we have not seen
	const int week = (today - 1) / 7; // the week that has just ended
	if(reportFrom < 0)
		reportFrom = today; // the day this FairAI took the seat (with /gosolo it may come again mid-game)
	if(week < 1 || week == reportWeek)
		return;
	reportWeek = week;
	// what was picked up before this FairAI took the seat is not in the count (3.12.2026: /gosolo typed
	// again on day 8 - the report said "nothing" for the first week)
	const std::string since = reportFrom > 7 * (week - 1) + 1 ? " (counted from day " + std::to_string(reportFrom) + ", when FairAI took the seat)" : std::string();
	std::map<std::string, std::array<int, 2>> picked;
	{
		std::lock_guard<std::mutex> lock(reportMutex);
		picked.swap(weekPickups);
	}
	std::string taken;
	for(const auto & [kind, count] : picked)
		taken += " " + kind + " " + std::to_string(count[0]) + "/" + std::to_string(count[1]);
	const CGHeroInstance * leader = ownHero(mainHero);
	int lessonsMain = 0;
	int lessonsOthers = 0;
	int lessonsOpen = 0;
	std::map<std::string, int> lying;
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(const char * kind = reportKind(object.type))
			lying[kind]++;
		if(!lessonPlace(object.type))
			continue;
		bool byOthers = false;
		for(const auto * hero : perception.ownHeroes())
			if(hero && hero != leader && hero->visitedObjects.count(id))
				byOthers = true;
		if(leader && leader->visitedObjects.count(id))
			++lessonsMain;
		else
			++lessonsOpen;
		lessonsOthers += byOthers ? 1 : 0;
	}
	std::string still;
	for(const auto & [kind, count] : lying)
		still += " " + kind + " " + std::to_string(count);
	const int3 size = cb->getMapSize();
	int unseen = 0;
	int all = 0;
	for(int z = 0; z < size.z; ++z)
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
			{
				++all;
				unseen += cb->isVisible(int3(x, y, z)) ? 0 : 1;
			}
	logAi->info("FairAI %s week %d report: taken (main/others):%s%s; lessons visited by the main hero %d, by others %d, known not visited by the main hero %d; known still lying:%s; unseen %.0f%%",
		me.toString(), week, taken.empty() ? " nothing" : taken, since, lessonsMain, lessonsOthers, lessonsOpen, still.empty() ? " nothing" : still, 100.0 * unseen / std::max(1, all));
	if(statsFile)
	{
		// the same figures for the test bench (kept with the result when the logs are not)
		static const char * kinds[] = {"resources", "chests", "artifacts", "boxes"};
		std::array<int, 17> note{};
		note[0] = week;
		for(int k = 0; k < 4; ++k)
		{
			const auto it = picked.find(kinds[k]);
			note[1 + k] = it == picked.end() ? 0 : it->second[0];
			note[5 + k] = it == picked.end() ? 0 : it->second[1];
			const auto left = lying.find(kinds[k]);
			note[12 + k] = left == lying.end() ? 0 : left->second;
		}
		note[9] = lessonsMain;
		note[10] = lessonsOthers;
		note[11] = lessonsOpen;
		note[16] = static_cast<int>(std::lround(100.0 * unseen / std::max(1, all)));
		weekNotes.push_back(note);
	}
}

void AdventureAI::applyHeroShare(const CGHeroInstance * hero, std::vector<Target> & targets)
{
	// (heroShare) Owner's word of 2.12.2026: every hero judges every target for itself, after every step.
	// What lies right beside it is taken now - only an emergency outbids that; the secondary heroes reach
	// further for piles of resources. The main hero does not ride past a place that gives experience or a
	// point when it is hardly a detour. In week one sawmills and ore pits count double. And what another
	// hero of ours - one that can take it - reaches clearly sooner is left to that hero; the main hero's
	// day counts twice for small things.
	if(!params.heroShare || !hero || targets.empty() || perception.ownTowns().empty())
		return;
	for(const auto & t : targets)
	{
		const std::string & d = t.description;
		if(d == "evacuate" || d == "relocate" || d == "retreat" || d == "flee" || d == "way out" || d == "fortress")
			return; // an emergency: nothing else counts
	}
	const bool main = leads(hero);
	if(shareDay != today || shareHero != hero->id)
	{
		// the others stand still while this hero moves: their ways from where they stand
		shareDay = today;
		shareHero = hero->id;
		sharePaths.clear();
		for(const auto * other : perception.ownHeroes())
			if(other && other->id != hero->id && !other->isGarrisoned())
				sharePaths.emplace_back(other->id, computePaths(other, false));
	}
	const auto known = perception.knownObjects();
	double top = 0;
	for(const auto & t : targets)
		top = std::max(top, t.score);
	for(auto & t : targets)
	{
		if(!t.object.hasValue() || t.value <= 0)
			continue;
		const auto it = known.find(t.object);
		if(it == known.end())
			continue;
		const auto type = it->second.type;
		const bool fight = t.loss > 0 || type == Obj::MONSTER || type == Obj::CREATURE_BANK || t.description.rfind("bank ", 0) == 0
			|| ((type == Obj::TOWN || type == Obj::HERO || type == Obj::GARRISON || type == Obj::GARRISON2) && it->second.owner != me);
		const bool pile = type == Obj::RESOURCE || type == Obj::TREASURE_CHEST || type == Obj::CAMPFIRE || type == Obj::FLOTSAM
			|| type == Obj::SEA_CHEST || type == Obj::WAGON || type == Obj::LEAN_TO;
		const bool lesson = type == Obj::LEARNING_STONE || type == Obj::TREE_OF_KNOWLEDGE || type == Obj::STAR_AXIS || type == Obj::GARDEN_OF_REVELATION
			|| type == Obj::MARLETTO_TOWER || type == Obj::MERCENARY_CAMP || type == Obj::ARENA || type == Obj::SCHOOL_OF_WAR || type == Obj::SCHOOL_OF_MAGIC
			|| type == Obj::LIBRARY_OF_ENLIGHTENMENT;
		// week one: sawmills and ore pits
		if(type == Obj::MINE && today <= 7 && it->second.owner != me && (it->second.subtype.getNum() == 0 || it->second.subtype.getNum() == 2))
			t.score *= 2.0;
		// right beside the hero: now (the order among such things by their own score)
		const double near = pile && !main ? params.nearDaysSecondary : params.nearDays;
		if(!fight && t.travel <= near)
			t.score += 1.5 * top;
		else if(main && lesson && !fight && t.travel <= params.lessonDetour)
			t.score += 1.2 * top;
		// who is there first: another hero of ours that can take it, clearly sooner, gets it
		double others = 1e9;
		for(const auto & [id, ways] : sharePaths)
		{
			const CGHeroInstance * other = ownHero(id);
			if(!other || !ways || (fight && !leads(other)))
				continue;
			if(const CGPathNode * n = ways->getPathInfo(t.tile); n && n->reachable())
				others = std::min(others, static_cast<double>(n->cost));
		}
		const double mine = main && pile ? 2.0 * t.travel : t.travel;
		if(others + 0.5 < mine)
			t.score *= 0.3;
		else if(others > mine + 0.5)
			t.score *= 1.2;
	}
}

void AdventureAI::applyOwnerPlan(const CGHeroInstance * hero, std::vector<Target> & targets, const CPathsInfo & paths)
{
	// (ownerPlan) Owner's word of 27.11.2026 19:27: the main hero beats everything it beats losing at
	// most 2 % of its army - monsters, banks, garrisons, towns - and visits everything on the map once
	// that it can deal with (buildings, treasures, artifacts, resources, a town of ours that teaches it
	// spells or a point); nearest to our main castle first, by the march from there. A fight that costs
	// more waits until it does not. Retreats, flight and enemy heroes go as before.
	if(!params.ownerPlan || !hero || !leads(hero))
		return;
	if(const auto * here = hero->getVisitedTown(); here && here->tempOwner == me)
		townLearnSeen[{hero->id, here->id}] = townSignature(here); // (what it can take there it has taken)
	const CGTownInstance * castle = nullptr;
	for(const auto * town : perception.ownTowns())
		if(!castle || town->getBuildings().size() > castle->getBuildings().size())
			castle = town;
	if(!castle)
		return;
	if(castleReachDay != today || castleReachTown != castle->id)
	{
		computeReach(castleReach, castle->visitablePos(), fieldStrength(hero), 1e9);
		castleReachDay = today;
		castleReachTown = castle->id;
	}
	const int3 size = cb->getMapSize();
	const double dayTiles = std::max(12.0, hero->movementPointsLimit(true) / 100.0);
	auto castleDays = [&](const int3 & t) -> double
	{
		if(!cb->isInTheMap(t) || castleReach.tiles.empty())
			return 99.0;
		const float v = castleReach.tiles[(static_cast<size_t>(t.z) * size.y + t.y) * size.x + t.x];
		return v < 0 ? 99.0 : v / dayTiles;
	};
	const auto known = perception.knownObjects();
	// land of an enemy we have seen (a mine, a town, a dwelling of theirs): from there an enemy may come
	double frontier = 1e9;
	int3 frontierTile;
	for(const auto & [id, object] : known)
	{
		if(!isEnemy(object.owner) || (object.type != Obj::MINE && object.type != Obj::TOWN && object.type != Obj::CREATURE_GENERATOR1 && object.type != Obj::CREATURE_GENERATOR4))
			continue;
		const double days = castleDays(object.visitablePos);
		if(days < frontier)
		{
			frontier = days;
			frontierTile = object.visitablePos;
		}
	}
	if(frontier < 98 && frontierLog != today)
	{
		logAi->info("FairAI %s day %d: enemy land seen at %s, %.1f days from %s - an enemy may come from there; the main hero keeps within that much of home",
			me.toString(), today, frontierTile.toString(), frontier, castle->getNameTranslated());
		frontierLog = today;
	}
	const double armyGold = std::max(1.0, fieldStrength(hero) * params.goldPerArmyValue);
	// Everything the hero can deal with counts, whatever FairAI makes of it otherwise (a Magic Well with
	// the mana full, a building that gives nothing today): what is not on the list yet - unguarded, in
	// reach, not yet visited by us - goes on it (owner's word of 27.11.2026 21:41: wood, then ore, then
	// the well ...). Fights stay with FairAI's own list and its loss forecast.
	{
		std::set<ObjectInstanceID> present;
		for(const auto & t : targets)
			if(t.object.hasValue())
				present.insert(t.object);
		for(const auto & [id, object] : known)
		{
			if(present.count(id) || ownerVisited.count(id) || object.visitablePos == hero->visitablePos())
				continue;
			switch(object.type.toEnum())
			{
				case Obj::MONSTER: case Obj::HERO: case Obj::TOWN: case Obj::GARRISON: case Obj::GARRISON2:
				case Obj::MONOLITH_ONE_WAY_ENTRANCE: case Obj::MONOLITH_ONE_WAY_EXIT: case Obj::MONOLITH_TWO_WAY:
				case Obj::SUBTERRANEAN_GATE: case Obj::WHIRLPOOL: case Obj::BOAT: case Obj::SIGN: case Obj::EVENT:
				case Obj::BORDERGUARD: case Obj::BORDER_GATE: case Obj::QUEST_GUARD: case Obj::SHIPYARD: case Obj::SIRENS:
				case Obj::CREATURE_BANK: case Obj::DRAGON_UTOPIA: case Obj::CRYPT: case Obj::DERELICT_SHIP: case Obj::SHIPWRECK:
				case Obj::HERO_PLACEHOLDER: case Obj::GRAIL:
					continue;
				default:
					break;
			}
			if(object.owner == me || isAlly(object.owner))
				continue; // ours already (a mine, a dwelling)
			const CGObjectInstance * instance = perception.visibleObject(id);
			if(!instance || !instance->isVisitable() || instance->wasVisited(hero) || instance->wasVisited(me))
				continue;
			if(!cb->getGuardingCreatures(object.visitablePos).empty())
				continue; // its guard is a fight: FairAI's list and the loss rule
			const CGPathNode * node = paths.getPathInfo(object.visitablePos);
			if(!node || !node->reachable() || node->turns > params.maxTravelTurns)
				continue;
			Target t;
			t.tile = object.visitablePos;
			t.object = id;
			t.value = 1;
			t.travel = node->cost;
			t.description = "visit";
			targets.push_back(t);
		}
	}
	for(auto & t : targets)
	{
		const std::string & d = t.description;
		if(d == "retreat" || d == "flee" || d == "home" || d == "aside" || d == "way out" || d == "fortress" || d == "evacuate" || d == "relocate")
			continue;
		const auto it = t.object.hasValue() ? known.find(t.object) : known.end();
		if(it != known.end() && it->second.type == Obj::HERO)
			continue; // heroes: as ever
		// once is enough (a well, a windmill, a stable: the supporting hero does the rounds)
		if(it != known.end() && it->second.type != Obj::TOWN && it->second.type != Obj::MONSTER)
		{
			const CGObjectInstance * instance = perception.visibleObject(t.object);
			if(ownerVisited.count(t.object) || (instance && instance->wasVisited(hero)))
			{
				t.score = 0;
				continue;
			}
		}
		bool fight = t.loss > 0 || d.rfind("monster", 0) == 0 || d.rfind("bank ", 0) == 0;
		if(it != known.end())
		{
			const auto type = it->second.type;
			if((type == Obj::TOWN || type == Obj::GARRISON || type == Obj::GARRISON2) && it->second.owner != me && !isAlly(it->second.owner))
				fight = true;
			if(type == Obj::TOWN && it->second.owner == me)
			{
				// a town of ours only for what it teaches - the supporting hero brings the troops (the town is
				// where the castle distance is nought: as a target for troops the hero went back to it after
				// every step - owner's test of 27.11.2026)
				const auto * town = ownTownById(t.object);
				if(!town || townLearningValue(hero, town) <= 0)
				{
					t.score = 0;
					continue;
				}
			}
		}
		if((fight && t.loss > params.ownerLoss * armyGold) || (!fight && t.value <= 0))
		{
			t.score = 0;
			continue;
		}
		const double days = castleDays(t.tile);
		double score = 1e5 / (1.0 + days + 0.5 * t.travel);
		if(frontier < 98 && days > frontier)
			score *= 0.5;
		t.score = score;
	}
	// looking at land is the scout's work: the main hero does it when nothing else is left (tile by tile
	// beside the castle it took the whole day)
	const bool objectLeft = std::any_of(targets.begin(), targets.end(), [](const Target & t) { return t.score > 0 && t.object.hasValue(); });
	if(objectLeft)
		for(auto & t : targets)
			if(!t.object.hasValue() && t.description.rfind("explore", 0) == 0)
				t.score = 0;
	vstd::erase_if(targets, [](const Target & t) { return t.score <= 0; });
}

int AdventureAI::unlearnedGuildLevels(const CGHeroInstance * hero, const CGTownInstance * town) const
{
	// without a book the first visit buys one (manageTownVisit) and the spells come with it
	if(!hero || !town || town->tempOwner != me || !hero->hasSpellbook())
		return 0;
	// levels the hero can learn (Wisdom) that were built - or came into its reach - since its last visit
	const int limit = std::min(hero->maxSpellLevel(), town->mageGuildLevel());
	auto seen = guildSeen.find({hero->id, town->id});
	return std::max(0, limit - (seen == guildSeen.end() ? 0 : seen->second));
}

void AdventureAI::shedMisfits(const CGHeroInstance * hero)
{
	// (armyFit) Whatever brought them - a box, an event, a join, a dwelling of the wrong kind: a stack
	// that takes more from the rest of the army in morale than it adds leaves it. In a town of ours it
	// stays in the garrison, in the field it is let go.
	if(!params.armyFit || !hero || !isMain(hero))
		return;
	for(int round = 0; round < GameConstants::ARMY_SIZE; ++round)
	{
		gateway.checkInterruption();
		hero = ownHero(hero->id);
		if(!hero || hero->stacksCount() < 2)
			return;
		std::map<CreatureID, double> army;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(stack && stack->getCreature())
				army[stack->getCreatureID()] += stackValue(stack.get());
		}
		const int shared = sharedMorale(hero);
		const double now = armyWorth(shared, {army.begin(), army.end()});
		SlotID worst;
		double bestGain = 0.005 * now;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || !stack->getCreature())
				continue;
			auto without = army;
			without[stack->getCreatureID()] -= stackValue(stack.get());
			if(without[stack->getCreatureID()] <= 0)
				without.erase(stack->getCreatureID());
			const double gain = armyWorth(shared, {without.begin(), without.end()}) - now;
			if(gain > bestGain)
			{
				bestGain = gain;
				worst = slot;
			}
		}
		if(!worst.validSlot())
			return;
		const CStackInstance * stack = hero->getStackPtr(worst);
		const CreatureID kind = stack->getCreatureID();
		const int count = stack->getCount();
		const CGTownInstance * town = hero->getVisitedTown();
		const CArmedInstance * keep = town && town->tempOwner == me ? town->getUpperArmy() : nullptr;
		// the hero is the town's garrison itself: no other army there to keep them, and a stack merged
		// into its own slot crashes the server (map::at in joinStack - run of 5.12.2026)
		if(keep == hero)
			return;
		const SlotID room = keep ? keep->getSlotFor(kind) : SlotID();
		logAi->info("FairAI %s: %s %s %d %s: the rest of the army fights better without them (+%.0f)", me.toString(), hero->getNameTranslated(),
			room.validSlot() ? "leaves in the garrison" : "lets go", count, kind.toCreature()->getJsonKey(), bestGain);
		if(room.validSlot())
			cb->mergeOrSwapStacks(hero, keep, worst, room);
		else
			cb->dismissCreature(hero, worst);
		const CGHeroInstance * after = ownHero(hero->id);
		if(!after || (after->getStackPtr(worst) && after->getStackPtr(worst)->getCreatureID() == kind && after->getStackPtr(worst)->getCount() == count))
			return; // refused: do not ask again
	}
}

void AdventureAI::mergeSingles(const CGHeroInstance * hero)
{
	if(!params.fillSlots || !hero || (params.fillSlots < 2 && !isMain(hero)))
		return;
	const ObjectInstanceID id = hero->id;
	mergeDuplicates(hero);
	gateway.waitTillFree();
	(void)id;
}

void AdventureAI::arrangeFormation(const CGHeroInstance * hero)
{
	// (formation) Owner's word of 27.11.2026: the shooters stand at the two ends of the army - little to
	// attack them from, easy to cover - two kinds of shooters one at each end; the single creatures
	// beside them as their shell; everything else in the middle. The game sets up an army by the order
	// of its slots. formation 2 (owner's word of 4.12.2026: "always at the edge"): every hero, not only
	// the main hero.
	if(!params.formation || !hero || hero->stacksCount() < 2)
		return;
	if(params.formation < 2 && params.fillSlots < 2 && !isMain(hero) && !leads(hero))
		return;
	const ObjectInstanceID id = hero->id;
	arrangeFormationOf(hero, [this, id]() -> const CArmedInstance * { return ownHero(id); });
}

void AdventureAI::arrangeGarrisonFormation(const CGTownInstance * town)
{
	// (formation 2) a town's own garrison too: attacked, it stands by the order of its slots as well
	if(params.formation < 2 || !town || town->getGarrisonHero() || town->stacksCount() < 2)
		return;
	const ObjectInstanceID id = town->id;
	arrangeFormationOf(town, [this, id]() -> const CArmedInstance * { return ownTownById(id); });
}

void AdventureAI::arrangeFormationOf(const CArmedInstance * army, const std::function<const CArmedInstance *()> & refetch)
{
	std::vector<SlotID> slots;
	std::vector<const CStackInstance *> shooters;
	std::vector<const CStackInstance *> singles;
	std::vector<const CStackInstance *> others;
	for(const auto & [slot, stack] : army->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		slots.push_back(slot);
		if(stack->getCreature()->hasBonusOfType(BonusType::SHOOTER))
			shooters.push_back(stack.get());
		else if(stack->getCount() == 1)
			singles.push_back(stack.get());
		else
			others.push_back(stack.get());
	}
	std::sort(slots.begin(), slots.end());
	auto worth = [](const CStackInstance * s) { return static_cast<double>(s->getCreature()->getAIValue()) * s->getCount(); };
	std::sort(shooters.begin(), shooters.end(), [&](auto * a, auto * b) { return worth(a) > worth(b); });
	std::sort(others.begin(), others.end(), [&](auto * a, auto * b) { return worth(a) > worth(b); });
	// ends: the two most valuable shooters; then singles next to them; the rest inwards
	std::vector<const CStackInstance *> front;
	std::vector<const CStackInstance *> back;
	if(!shooters.empty())
		front.push_back(shooters[0]);
	if(shooters.size() > 1)
		back.push_back(shooters[1]);
	for(size_t i = 2; i < shooters.size(); ++i)
		(i % 2 ? back : front).push_back(shooters[i]);
	for(size_t i = 0; i < singles.size(); ++i)
		(i % 2 ? back : front).push_back(singles[i]);
	std::vector<const CStackInstance *> order = front;
	order.insert(order.end(), others.begin(), others.end());
	order.insert(order.end(), back.rbegin(), back.rend());
	if(order.size() != slots.size() || shooters.empty())
		return;
	std::vector<CreatureID> wanted;
	std::vector<int> counts;
	for(const auto * s : order)
	{
		wanted.push_back(s->getCreatureID());
		counts.push_back(s->getCount());
	}
	for(size_t i = 0; i < slots.size(); ++i)
	{
		army = refetch();
		if(!army)
			return;
		const CStackInstance * here = army->getStackPtr(slots[i]);
		if(here && here->getCreatureID() == wanted[i] && here->getCount() == counts[i])
			continue;
		// where the wanted stack stands now (a later slot)
		SlotID from;
		for(size_t j = i + 1; j < slots.size(); ++j)
		{
			const CStackInstance * there = army->getStackPtr(slots[j]);
			if(there && there->getCreatureID() == wanted[i] && there->getCount() == counts[i])
			{
				from = slots[j];
				break;
			}
		}
		if(!from.validSlot())
			continue;
		cb->swapCreatures(army, army, slots[i], from);
		gateway.waitTillFree();
	}
}

void AdventureAI::fillSingles(const CGHeroInstance * hero, ObjectInstanceID target)
{
	// (fillSlots) Owner's rule of 27.11.2026: every slot that would stay empty holds a single creature of
	// the weakest kind - one more stack for the enemy to hit and to retaliate on, at the price of one
	// creature each. A slot stays free where creatures are to come: Necromancy raises the dead after the
	// battle, a bank may pay in creatures, wandering creatures may offer to join.
	if(!params.fillSlots || !hero || (params.fillSlots < 2 && !isMain(hero)) || hero->stacksCount() == 0)
		return;
	int keepFree = 0;
	if(hero->valOfBonuses(BonusType::UNDEAD_RAISE_PERCENTAGE) > 0)
	{
		keepFree = 1;
		if(params.skeletonCare)
		{
			// (skeletonCare) owner's rule 8 of 4.12.2026: the raised join their stack - and skeleton warriors
			// take them in when there is no room for skeletons (the game raises warriors then): no free slot needed
			CreatureID raised = CreatureID::NONE;
			for(const auto & bonus : *hero->getBonusesOfType(BonusType::IMPROVED_NECROMANCY))
			{
				const CreatureID kind = bonus->subtype.as<CreatureID>();
				if(kind.hasValue() && (!raised.hasValue() || kind.toCreature()->getLevel() > raised.toCreature()->getLevel()))
					raised = kind;
			}
			for(const auto & [slot, stack] : hero->Slots())
				if(raised.hasValue() && stack && (stack->getCreatureID() == raised || raised.toCreature()->isMyDirectOrIndirectUpgrade(stack->getCreature())))
					keepFree = 0;
		}
	}
	if(target.hasValue())
	{
		const auto known = perception.knownObjects();
		const auto it = known.find(target);
		if(it != known.end() && (it->second.type == Obj::MONSTER || it->second.type == Obj::CREATURE_BANK || it->second.table))
			keepFree = 1;
	}
	const ObjectInstanceID id = hero->id;
	for(int guard = 0; guard < GameConstants::ARMY_SIZE; ++guard)
	{
		hero = ownHero(id);
		if(!hero)
			return;
		const int free = GameConstants::ARMY_SIZE - static_cast<int>(hero->stacksCount());
		if(free <= keepFree)
			return;
		// the weakest kind with more than one creature in its stack (the faster one of two alike)
		SlotID weakest;
		const CCreature * weakestType = nullptr;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || !stack->getCreature() || stack->getCount() < 2)
				continue;
			const CCreature * type = stack->getCreature();
			if(!weakestType || type->getAIValue() < weakestType->getAIValue()
				|| (type->getAIValue() == weakestType->getAIValue() && type->getMovementRange() > weakestType->getMovementRange()))
			{
				weakestType = type;
				weakest = slot;
			}
		}
		const SlotID empty = hero->getFreeSlot();
		if(!weakest.validSlot() || !empty.validSlot())
			return;
		logAi->debug("FairAI %s: %s puts a single %s into slot %d (fillSlots)", me.toString(), hero->getNameTranslated(), weakestType->getJsonKey(), empty.getNum());
		cb->splitStack(hero, hero, weakest, empty, 1);
		gateway.waitTillFree();
		const CGHeroInstance * after = ownHero(id);
		if(!after || !after->hasStackAtSlot(empty))
		{
			logAi->debug("FairAI %s: %s - the split into slot %d did not happen", me.toString(), hero->getNameTranslated(), empty.getNum());
			return; // refused: do not ask again
		}
	}
}

void AdventureAI::mergeDuplicates(const CArmedInstance * army)
{
	for(int guard = 0; guard < GameConstants::ARMY_SIZE && army; ++guard)
	{
		SlotID from;
		SlotID into;
		for(const auto & [slot, stack] : army->Slots())
		{
			if(!stack || !stack->getCreature())
				continue;
			for(const auto & [other, otherStack] : army->Slots())
			{
				if(other != slot && otherStack && otherStack->getCreature() == stack->getCreature())
				{
					from = other;
					into = slot;
					break;
				}
			}
			if(from.validSlot())
				break;
		}
		if(!from.validSlot() || from == into)
			return;
		cb->mergeStacks(army, army, from, into);
	}
}

bool AdventureAI::makeRoom(const CGTownInstance * town, const CArmedInstance * army, CreatureID creature, double batchValue)
{
	// Seven slots fill up with leftovers - the weakest stacks a hero left behind, what a hired hero
	// brought along, troops bought before their dwelling was upgraded. From then on nothing the
	// town grows found a slot, and nothing was bought: in a logged game 42 power liches, 56 vampire
	// lords and more waited in the dwellings of a town whose garrison held four harpies and six gogs.
	if(!params.garrisonRoom || !army || batchValue <= 0)
		return false;
	// 1. what the town can upgrade becomes the kind it sells; two stacks of one kind become one
	upgradeArmy(army);
	mergeDuplicates(army);
	if(army->getSlotFor(creature).validSlot())
		return true;
	// 2. the weakest stack goes, if what comes instead is worth clearly more - a kind this town
	//    does not sell first: its own kinds grow every week and would only be bought again
	auto soldHere = [town](const CStackInstance * stack)
	{
		if(!town || !stack)
			return false;
		for(const auto & entry : town->creatures)
			for(const auto & id : entry.second)
				if(id == stack->getCreatureID())
					return true;
		return false;
	};
	SlotID weakest;
	double weakestValue = std::numeric_limits<double>::max();
	bool weakestForeign = false;
	for(const auto & [slot, stack] : army->Slots())
	{
		const double v = stackValue(stack.get());
		const bool foreign = !soldHere(stack.get());
		if(foreign && params.roomFactor * v > batchValue)
			continue; // worth too much to go: no candidate before one of the town's own kinds
		if((foreign && !weakestForeign) || (foreign == weakestForeign && v < weakestValue))
		{
			weakestValue = v;
			weakest = slot;
			weakestForeign = foreign;
		}
	}
	if(!weakest.validSlot() || army->stacksCount() <= 1 || params.roomFactor * weakestValue > batchValue)
		return false;
	const CStackInstance * stack = army->getStackPtr(weakest);
	if(!stack || !stack->getCreature())
		return false;
	logAi->debug("FairAI %s day %d: %d %s are dismissed (worth %.0f) to make room for %s worth %.0f", me.toString(), today,
		static_cast<int>(stack->getCount()), stack->getCreature()->getJsonKey(), weakestValue, creature.toCreature()->getJsonKey(), batchValue);
	cb->dismissCreature(army, weakest);
	return army->getSlotFor(creature).validSlot();
}

void AdventureAI::leaveGarrison(const CGHeroInstance * hero, const CGTownInstance * town)
{
	// (towerGuard) A town with arrow towers never stands empty: one creature makes the attacker fight,
	// and the towers shoot while he does. The hero leaves one of its cheapest kind.
	if(params.towerGuard && town->fortLevel() >= CGTownInstance::CITADEL && !town->getGarrisonHero() && town->stacksCount() == 0)
	{
		SlotID cheapest;
		double cheapestValue = std::numeric_limits<double>::max();
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || !stack->getCreature() || (stack->getCount() < 2 && hero->stacksCount() < 2))
				continue;
			const double v = stack->getCreature()->getAIValue();
			if(v < cheapestValue)
			{
				cheapestValue = v;
				cheapest = slot;
			}
		}
		const CStackInstance * stack = cheapest.validSlot() ? hero->getStackPtr(cheapest) : nullptr;
		const SlotID target = stack ? town->getSlotFor(stack->getCreatureID()) : SlotID();
		if(stack && target.validSlot())
		{
			logAi->info("FairAI %s day %d: %s leaves one %s in %s for the towers", me.toString(), today, hero->getNameTranslated(),
				stack->getCreature()->getJsonKey(), town->getNameTranslated());
			if(stack->getCount() >= 2)
				cb->splitStack(hero, town, cheapest, target, 1);
			else
				cb->mergeOrSwapStacks(hero, town, cheapest, target);
			gateway.waitTillFree();
			if(statsFile)
				stats[phaseOf(today)]["towerGuard"] += 1;
		}
	}
	// Raiders take empty towns for free. While enemy heroes are about, leave the weakest stacks
	// behind until the garrison is worth a share of the hero's army.
	if(params.garrisonShare <= 0 || town->getGarrisonHero())
		return;
	bool enemiesAbout = false;
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type == Obj::HERO && isEnemy(object.owner) && today - object.lastSeenDay <= 7)
			enemiesAbout = true;
	}
	if(!enemiesAbout)
		return;
	const double heroArmy = static_cast<double>(hero->getArmyStrength());
	for(int guard = 0; guard < GameConstants::ARMY_SIZE; ++guard)
	{
		double garrison = 0;
		for(const auto & slot : town->Slots())
			garrison += stackValue(slot.second.get());
		if(garrison >= params.garrisonShare * (heroArmy + garrison) || hero->stacksCount() <= 1)
			return;
		SlotID weakest;
		double weakestValue = std::numeric_limits<double>::max();
		for(const auto & [slot, stack] : hero->Slots())
		{
			double v = stackValue(stack.get());
			if(v < weakestValue)
			{
				weakestValue = v;
				weakest = slot;
			}
		}
		const CStackInstance * stack = hero->getStackPtr(weakest);
		if(!stack)
			return;
		SlotID target = town->getSlotFor(stack->getCreatureID());
		if(!target.validSlot())
			return;
		if(town->hasStackAtSlot(target))
			cb->mergeStacks(hero, town, weakest, target);
		else
			cb->mergeOrSwapStacks(hero, town, weakest, target);
	}
}

void AdventureAI::mergeBaits(const CGHeroInstance * hero)
{
	if(params.baitStacks <= 0)
		return;
	for(int guard = 0; guard < GameConstants::ARMY_SIZE && hero; ++guard)
	{
		SlotID single;
		SlotID target;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || stack->getCount() != 1)
				continue;
			for(const auto & [other, otherStack] : hero->Slots())
			{
				if(other != slot && otherStack && otherStack->getCreature() == stack->getCreature())
				{
					single = slot;
					target = other;
					break;
				}
			}
			if(single.validSlot())
				break;
		}
		if(!single.validSlot())
			return;
		cb->mergeStacks(hero, hero, single, target);
		gateway.waitTillFree();
		hero = ownHero(hero->id);
	}
}

void AdventureAI::arrangeBaits(const CGHeroInstance * hero)
{
	if(params.baitStacks <= 0 || !hero)
		return;
	int singles = 0;
	const CStackInstance * cheapest = nullptr;
	SlotID cheapestSlot;
	for(const auto & [slot, stack] : hero->Slots())
	{
		if(!stack || !stack->getCreature())
			continue;
		if(stack->getCount() == 1)
			++singles;
		else if(stack->getCount() >= 3 + params.baitStacks)
		{
			const auto * type = stack->getCreature();
			if(!cheapest || type->getAIValue() < cheapest->getCreature()->getAIValue()
				|| (type->getAIValue() == cheapest->getCreature()->getAIValue() && type->getMovementRange() > cheapest->getCreature()->getMovementRange()))
			{
				cheapest = stack.get();
				cheapestSlot = slot;
			}
		}
	}
	for(int wanted = params.baitStacks - singles; wanted > 0 && cheapest; --wanted)
	{
		const SlotID free = hero->getFreeSlot();
		if(!free.validSlot())
			return;
		logAi->debug("FairAI %s: %s splits off one %s as bait", me.toString(), hero->getNameTranslated(), cheapest->getCreature()->getNameSingularTranslated());
		cb->splitStack(hero, hero, cheapestSlot, free, 1);
		gateway.waitTillFree();
		hero = ownHero(hero->id);
		if(!hero)
			return;
		cheapest = hero->getStackPtr(cheapestSlot);
		if(!cheapest || cheapest->getCount() < 3)
			return;
	}
}

void AdventureAI::manageTownVisit(const CGHeroInstance * hero, const CGTownInstance * town)
{
	if(!hero || !town || town->tempOwner != me)
		return;
	const bool main = isMain(hero);
	// whoever leaves the function: what the guild had to teach this hero, it has taught
	struct NoteGuild
	{
		AdventureAI & ai;
		ObjectInstanceID heroId;
		const CGTownInstance * town;
		~NoteGuild()
		{
			if(const auto * now = ai.ownHero(heroId); now && now->hasSpellbook())
				ai.guildSeen[{heroId, town->id}] = std::min(now->maxSpellLevel(), town->mageGuildLevel());
		}
	} noteGuild{*this, hero->id, town};
	// (skillArtifacts) Artifact Merchants here: what our heroes would not wear is sold
	if(params.skillArtifacts && sellUselessArtifacts(town, hero) > 0)
	{
		hero = ownHero(hero->id);
		if(!hero)
			return;
	}
	if(!main)
	{
		// The main hero in this town's garrison: the two meet here (heroes in one town may trade). Before,
		// nothing changed hands - and the visitor came back again and again for the meeting it never had.
		if(const auto * guard = town->getGarrisonHero(); guard && guard != hero && guard->tempOwner == me && isMain(guard))
		{
			const uint64_t mine = hero->getArmyStrength();
			const uint64_t theirs = guard->getArmyStrength();
			onHeroExchange(guard->id, hero->id);
			hero = ownHero(hero->id);
			if(!hero)
				return;
			if(const auto * now = ownHero(guard->id); now && now->getArmyStrength() == theirs && hero->getArmyStrength() == mine)
				fruitlessMeetings[{std::min(hero->id.getNum(), now->id.getNum()), std::max(hero->id.getNum(), now->id.getNum())}] = {mine, theirs};
		}
		// (firstShooter) they wait here for the main hero
		leaveFirstShooters(hero, town);
		hero = ownHero(hero->id);
		if(!hero)
			return;
	}
	if(main)
	{
		// (firstShooter 2) the week-1 trip for the first shooters is made with this visit
		if(params.firstShooter >= 2 && firstShooterLevel(town) >= 0 && town->hasBuilt(firstShooterGoal(town)))
			fetchDone.insert(town->id);
		mergeBaits(hero);
		hero = ownHero(hero->id);
		if(!hero)
			return;
		recruitInTown(town, hero, 0);
		pickBestCreatures(hero, town);
		const CGHeroInstance * garrisoned = town->getGarrisonHero();
		if(garrisoned && garrisoned != hero && garrisoned->tempOwner == me)
			pickBestCreatures(hero, garrisoned);
		leaveGarrison(hero, town);
		if(!hero->hasSpellbook() && town->hasBuilt(BuildingID::MAGES_GUILD_1)
			&& spendable()[GameResID::GOLD] >= GameConstants::SPELLBOOK_GOLD_COST + 500)
		{
			cb->buyArtifact(hero, ArtifactID::SPELLBOOK);
		}
		upgradeArmy(hero);
		// (sites) artifact merchants in this town: gold that lies idle buys what makes the leader stronger
		if(params.sites && buyArtifacts(town, hero) > 0)
		{
			hero = ownHero(hero->id);
			if(!hero)
				return;
		}
		if(params.buyWarMachines)
		{
			// a ballista, tent or ammo cart from the blacksmith helps in every battle
			const ArtifactID machine = town->getWarMachineInBuilding(BuildingID::BLACKSMITH);
			// (the tent only for a hero with First Aid - owner's word of 27.11.2026)
			const bool wasted = machine == ArtifactID::FIRST_AID_TENT && hero->getSecSkillLevel(SecondarySkill::FIRST_AID) <= 0;
			if(machine.hasValue() && !hero->hasArt(machine) && !wasted)
			{
				const int price = static_cast<int>(machine.toArtifact()->getPrice());
				const int64_t reserve = economy.rho > 1.5 ? 500 : 3000;
				if(spendable()[GameResID::GOLD] >= price + reserve)
					cb->buyArtifact(hero, machine);
			}
		}
		if(const auto * now = ownHero(hero->id))
			townLeftover[town->id] = townTroops(town, now);
	}
	else if(params.relayChain && chainActive && chainLinkOf(hero->id))
	{
		// (relayChain) A link travels light: what it holds beyond one creature of its fastest kind -
		// the army it was hired with, what the main hero left with it - stays in the town. (The posts
		// are as far apart as our slower links march in a day.) Not a load on its way to the main hero.
		const CGHeroInstance * leader = ownHero(mainHero);
		const double least = std::max(800.0, 0.03 * (leader ? static_cast<double>(leader->getArmyStrength()) : 0.0));
		if(!hero->isGarrisoned() && !town->getGarrisonHero() && hero->stacksCount() > 0 && hero->getArmyStrength() > 0
			&& (chainLoad(hero) < least || chainLinkOf(hero->id)->town == town->id))
			leaveTroops(hero->id, town);
	}
	else if(ownHero(mainHero) && params.collectorsTakeGarrison && !params.supplyRuns)
	{
		// collectors ferry the garrison to the main hero
		if(params.couriers)
			recruitInTown(town, hero, economy.rho > 1.5 ? 0 : 1000);
		pickBestCreatures(hero, town);
	}
	else if(params.secondArmy && !(supply && supply->courier == hero->id))
	{
		// (secondArmy) What waits in this town makes this hero the leader of a second army, or keeps
		// it one: it takes the best of it. Not while the main hero stands here - that one chooses first.
		const double bar = secondArmyBar();
		const CGHeroInstance * leader = ownHero(mainHero);
		if(bar > 0 && !(leader && leader->getVisitedTown() == town))
		{
			const ObjectInstanceID heroId = hero->id;
			const double army = std::max(1.0, static_cast<double>(hero->getArmyStrength()));
			const double potential = fieldStrength(hero) * (army + townTroops(town, hero)) / army;
			if(leads(hero) || potential >= bar)
			{
				recruitInTown(town, hero, economy.rho > 1.5 ? 0 : 1000);
				if(const auto * now = ownHero(heroId))
					pickBestCreatures(now, town);
				if(const auto * now = ownHero(heroId); now && !now->hasSpellbook() && town->hasBuilt(BuildingID::MAGES_GUILD_1)
					&& spendable()[GameResID::GOLD] >= GameConstants::SPELLBOOK_GOLD_COST + 500)
				{
					cb->buyArtifact(now, ArtifactID::SPELLBOOK);
				}
				if(const auto * now = ownHero(heroId))
					upgradeArmy(now);
				updateSecondLeaders();
			}
		}
	}
}

void AdventureAI::updateResourcePlan()
{
	// What will our towns need, and what comes in? Costs of every building still missing and of four
	// weeks of creatures (the faction's whole line-up: the angels' gems are wanted before the portal
	// stands) against the stock and four weeks of income. All from the game's data, for any faction.
	resourceScarcity.clear();
	if(!params.resourcePlan)
		return;
	ResourceSet demand;
	for(const auto * town : perception.ownTowns())
	{
		const CTown * info = town->getTown();
		for(const auto & [id, building] : info->buildings)
		{
			if(town->hasBuilt(id) || id == BuildingID::GRAIL)
				continue;
			const EBuildingState state = cb->canBuildStructure(town, id);
			if(state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES || state == EBuildingState::PREREQUIRES)
				demand += building->resources;
		}
		for(const auto & tier : info->creatures)
		{
			if(tier.empty())
				continue;
			const CCreature * creature = tier.back().toCreature();
			if(!creature)
				continue;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				demand[res] += 4 * creature->getGrowth() * creature->getRecruitCost(res);
		}
	}
	ResourceSet income;
	for(const auto * object : cb->getMyObjects())
	{
		if(const auto * ownable = dynamic_cast<const IOwnableObject *>(object))
			income += ownable->dailyIncome();
	}
	const ResourceSet stock = cb->getResourceAmount();
	std::string text;
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		if(res == GameResID::GOLD)
			continue;
		const double supply = stock[res] + 28.0 * income[res];
		const double factor = demand[res] <= 0 ? 0.5 : std::clamp(demand[res] / std::max(1.0, supply), 0.5, 4.0);
		resourceScarcity[res.getNum()] = factor;
		text += boost::str(boost::format(" %s %.1f (need %d, have %d, +%d/day)") % res.toResource()->getJsonKey() % factor % demand[res] % stock[res] % income[res]);
	}
	logAi->debug("FairAI %s day %d resource plan:%s", me.toString(), today, text);
}

double AdventureAI::scarcity(GameResID res) const
{
	auto it = resourceScarcity.find(res.getNum());
	return it == resourceScarcity.end() ? 1.0 : it->second;
}

void AdventureAI::updateEconomy()
{
	Economy e;
	for(const auto * t : perception.ownTowns())
	{
		e.weeklyIncome += 7.0 * t->dailyIncome()[GameResID::GOLD];
		for(size_t level = 0; level < t->creatures.size(); ++level)
		{
			if(t->creatures[level].second.empty())
				continue;
			const CCreature * c = t->creatures[level].second.back().toCreature();
			e.weeklyRecruitCost += t->creatureGrowth(static_cast<int>(level)) * c->getRecruitCost(GameResID::GOLD);
		}
	}
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type == Obj::MINE && object.owner == me && object.subtype.getNum() == GameResID::GOLD)
			e.weeklyIncome += 7000;
	}
	{
		// (surrender 2) what the creatures waiting in our dwellings cost: gold that is spoken for
		double waiting = 0;
		for(const auto * t : perception.ownTowns())
		{
			for(const auto & entry : t->creatures)
			{
				if(entry.first > 0 && !entry.second.empty())
					waiting += static_cast<double>(entry.first) * entry.second.back().toCreature()->getRecruitCost(GameResID::GOLD);
			}
		}
		waitingTroopGold = waiting;
	}
	const double stock = spendable()[GameResID::GOLD];
	e.rho = (e.weeklyIncome + 0.5 * stock) / std::max(500.0, e.weeklyRecruitCost);
	e.armyPremium = std::clamp(e.rho, 1.0, 4.0);
	e.goldWeight = 1.0 / e.armyPremium;
	economy = e;
}

void AdventureAI::upgradeArmy(const CArmedInstance * hero)
{
	if(!hero)
		return;
	// (firstShooter) the main hero's first shooters are upgraded before anything else, whatever gold is
	// kept back otherwise (owner's word of 3.12.2026: the gold for their upgrade is there at once)
	if(const auto * leader = dynamic_cast<const CGHeroInstance *>(hero); params.firstShooter && leader && isMain(leader))
	{
		const auto kinds = firstShooterKinds();
		for(int round = 0; round < GameConstants::ARMY_SIZE; ++round)
		{
			gateway.checkInterruption();
			bool done = false;
			for(const auto & [slot, stack] : hero->Slots())
			{
				if(!stack || !stack->getCreature() || !kinds.count(stack->getCreatureID()))
					continue;
				UpgradeInfo info(stack->getCreatureID());
				cb->fillUpgradeInfo(hero, slot, info);
				if(!info.canUpgrade())
					continue;
				const CreatureID upgrade = info.getUpgrade();
				const ResourceSet cost = info.getUpgradeCosts() * stack->getCount();
				ResourceSet available = spendable();
				available += firstShooterReserve(); // kept back for exactly this
				if(!available.canAfford(cost) || !cb->getResourceAmount().canAfford(cost))
					continue;
				logAi->debug("FairAI %s: the main hero's %d %s are upgraded first", me.toString(), stack->getCount(), stack->getCreature()->getNamePluralTranslated());
				shooterReserveDay = -1; // counted again after the upgrade
				cb->upgradeCreature(hero, slot, upgrade);
				gateway.waitTillFree();
				done = true;
				break;
			}
			if(!done)
				break;
		}
		// (firstShooter 2) owner's rule 1 of 4.12.2026: all shooters in one stack, at the edge of the army
		if(params.firstShooter >= 2)
		{
			const ObjectInstanceID id = hero->id;
			mergeDuplicates(hero);
			gateway.waitTillFree();
			if(const auto * now = ownHero(id); now && now->stacksCount() > 1)
				arrangeFormationOf(now, [this, id]() -> const CArmedInstance * { return ownHero(id); });
			hero = ownHero(id);
			if(!hero)
				return;
		}
	}
	// best value gain per gold first; keep a reserve while gold is the bottleneck
	const int64_t reserve = economy.rho > 1.5 ? 0 : 2000;
	for(int round = 0; round < GameConstants::ARMY_SIZE; ++round)
	{
		gateway.checkInterruption();
		SlotID bestSlot;
		CreatureID bestUpgrade;
		double bestGain = 0;
		for(const auto & [slot, stack] : hero->Slots())
		{
			if(!stack || !stack->getCreature())
				continue;
			UpgradeInfo info(stack->getCreatureID());
			cb->fillUpgradeInfo(hero, slot, info);
			if(!info.canUpgrade())
				continue;
			CreatureID upgrade = info.getUpgrade();
			ResourceSet cost = info.getUpgradeCosts() * stack->getCount();
			ResourceSet have = spendable();
			have[GameResID::GOLD] -= reserve;
			if(!have.canAfford(cost))
				continue;
			double gain = static_cast<double>(upgrade.toCreature()->getAIValue() - stack->getCreature()->getAIValue()) * stack->getCount();
			double price = 1;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				price += cost[res] * resourceValue(res);
			if(gain / price > bestGain)
			{
				bestGain = gain / price;
				bestSlot = slot;
				bestUpgrade = upgrade;
			}
		}
		if(!bestSlot.validSlot() || bestGain < 0.3)
			break;
		cb->upgradeCreature(hero, bestSlot, bestUpgrade);
	}
	// (heroMerge) gogs taken along and upgraded later stand beside the magogs the hero had: the game
	// does not put two stacks of one kind together (owner's game of 27.11.2026: 7 and 31 magogs, and
	// the 7 went to a secondary hero)
	if(params.heroMerge && !params.baitStacks && dynamic_cast<const CGHeroInstance *>(hero))
		mergeDuplicates(hero);
}

double AdventureAI::buildingValue(const CGTownInstance * town, BuildingID id) const
{
	const CTown * info = town->getTown();
	auto it = info->buildings.find(id);
	if(it == info->buildings.end())
		return 0;
	const CBuilding * building = it->second.get();

	auto worth = [this](const ResourceSet & set)
	{
		double total = 0;
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			total += set[res] * resourceValue(res);
		return total;
	};

	// gold-bound economy: only part of new growth can be bought
	const double affordability = std::clamp(economy.rho, 0.3, 1.0);
	const double armyWeight = economy.armyPremium * affordability;
	const double goldWeight = economy.goldWeight;

	double value = 0;

	// income (halls, silo, ...): an upgrade replaces the income of what it upgrades
	ResourceSet produce = building->produce;
	if(building->upgrade != BuildingID::NONE)
	{
		auto base = info->buildings.find(building->upgrade);
		if(base != info->buildings.end())
			produce -= base->second->produce;
	}
	{
		// while buildings are waiting gold is scarce whatever today's stock says
		double incomeWeight = goldWeight;
		if(params.earlyGoldDays > 0)
		{
			// economy first lasts until the enemy is found (earlyGoldContact): from then on troops count
			double until = params.earlyGoldDays;
			double fade = 14.0;
			if(params.earlyGoldContact && contactDay >= 0 && contactDay < until)
			{
				until = contactDay;
				fade = 7.0;
			}
			incomeWeight = std::max(goldWeight, std::clamp(1.0 - (today - until) / fade, 0.0, 1.0));
		}
		value += std::max(0.0, worth(produce)) * params.incomeHorizonDays * incomeWeight;
	}

	auto creatureAt = [info](int level, int upgrade) -> const CCreature *
	{
		if(level < 0 || level >= static_cast<int>(info->creatures.size()))
			return nullptr;
		const auto & tier = info->creatures.at(level);
		if(upgrade < 0 || upgrade >= static_cast<int>(tier.size()))
			return nullptr;
		return tier[upgrade].toCreature();
	};

	const double fortBonus = town->fortLevel() >= CGTownInstance::CASTLE ? 2.0 : (town->fortLevel() >= CGTownInstance::CITADEL ? 1.5 : 1.0);

	if(id.isDwelling())
	{
		int level = BuildingID::getLevelIndexFromDwelling(id);
		int upgrade = BuildingID::getUpgradeNoFromDwelling(id);
		const CCreature * creature = creatureAt(level, upgrade);
		if(creature)
		{
			double perUnit = creature->getAIValue();
			if(upgrade > 0)
			{
				const CCreature * base = creatureAt(level, upgrade - 1);
				perUnit = base ? perUnit - base->getAIValue() : perUnit;
			}
			double dwelling = creature->getGrowth() * fortBonus * perUnit * params.goldPerArmyValue * params.dwellingHorizonWeeks * armyWeight;
			// (guildRule 2) an upgraded dwelling also upgrades what we already have of the plain kind (at half:
			// the upgrade itself costs gold) - the Cavaliers of our armies become Champions
			if(params.guildRule >= 2 && upgrade > 0)
			{
				const CCreature * base = creatureAt(level, upgrade - 1);
				int owned = 0;
				auto count = [&owned, base](const CArmedInstance * army)
				{
					if(!army || !base)
						return;
					for(const auto & [slot, stack] : army->Slots())
						if(stack && stack->getCreature() == base)
							owned += stack->getCount();
				};
				for(const auto * hero : perception.ownHeroes())
					count(hero);
				for(const auto * t : perception.ownTowns())
					count(t);
				value += 0.5 * owned * perUnit * params.goldPerArmyValue;
			}
			// (shooterDwellings, a trial) shooters first: they are what makes fights against guards cheap
			if(params.shooterDwellings > 0 && today <= params.shooterDwellingDays && creature->hasBonusOfType(BonusType::SHOOTER))
				dwelling *= params.shooterDwellings;
			value += dwelling;
		}
	}
	else if(id == BuildingID::FORT || id == BuildingID::CITADEL || id == BuildingID::CASTLE)
	{
		double extra = id == BuildingID::CITADEL ? 0.5 : (id == BuildingID::CASTLE ? 0.5 : 0.0);
		double weeklyArmy = 0;
		for(size_t level = 0; level < town->creatures.size(); ++level)
		{
			if(town->creatures[level].second.empty())
				continue;
			const CCreature * c = town->creatures[level].second.back().toCreature();
			weeklyArmy += c->getGrowth() * c->getAIValue();
		}
		value += extra * weeklyArmy * params.goldPerArmyValue * params.dwellingHorizonWeeks * armyWeight;
		value += id == BuildingID::FORT ? 800 : 600; // walls, towers, defence
	}
	else if(id == BuildingID::HORDE_1 || id == BuildingID::HORDE_1_UPGR || id == BuildingID::HORDE_2 || id == BuildingID::HORDE_2_UPGR)
	{
		int which = (id == BuildingID::HORDE_1 || id == BuildingID::HORDE_1_UPGR) ? 0 : 1;
		auto horde = info->hordeLvl.find(which);
		if(horde != info->hordeLvl.end() && horde->second >= 0)
		{
			const CCreature * creature = creatureAt(horde->second, 0);
			if(creature)
				value += std::max(1, creature->getHorde()) * creature->getAIValue() * params.goldPerArmyValue * params.dwellingHorizonWeeks * armyWeight;
		}
	}
	else if(params.magicFocus && id >= BuildingID::MAGES_GUILD_1 && id <= BuildingID::MAGES_GUILD_5)
	{
		// What a guild level does for the hero that leads the army: slowing or hasting a whole army,
		// and from the fourth level on the spells that decide big battles (Chain Lightning,
		// Resurrection, Implosion). Worth it for a hero that can learn the level (spellbook; Wisdom
		// for levels three to five) - a little otherwise: the next leader may. Further towns add
		// other spells of the same levels: half.
		static const std::array<double, 5> worth = {1500, 2500, 3000, 4000, 5000};
		const int level = id.getNum() - BuildingID(BuildingID::MAGES_GUILD_1).getNum() + 1;
		const CGHeroInstance * leader = ownHero(mainHero);
		double share = 0.15;
		if(leader && leader->maxSpellLevel() >= level)
			share = leader->hasSpellbook() || level == 1 ? 1.0 : 0.5;
		int others = 0;
		for(const auto * t : perception.ownTowns())
			others += t != town && t->hasBuilt(id) ? 1 : 0;
		// the army's size is what the spells work on: little early, a lot once the army is big
		const double army = leader ? static_cast<double>(leader->getArmyStrength()) : 0.0;
		const double scale = std::clamp(army / 40000.0, 0.4, 3.0);
		// (magicFocus 2) situational: a guild level is worth a little - too little to be built before
		// dwellings, enough to be built from gold that lies idle (idleBuild)
		value += worth[std::clamp(level, 1, 5) - 1] * share * (others > 0 ? 0.5 : 1.0) * scale * (params.magicFocus >= 2 ? 0.15 : 1.0);
	}
	else if(id == BuildingID::MAGES_GUILD_1)
		value += params.mageGuildValue;
	else if(id == BuildingID::MAGES_GUILD_2)
		value += 0.6 * params.mageGuildValue;
	else if(id == BuildingID::MAGES_GUILD_3)
		value += 0.4 * params.mageGuildValue;
	else if(id == BuildingID::MARKETPLACE)
	{
		// trading unblocks buildings we cannot afford for lack of a resource
		bool anyMarket = false;
		for(const auto * t : perception.ownTowns())
			anyMarket = anyMarket || t->hasBuiltResourceMarketplace();
		value += 800;
		if(!anyMarket && economy.rho > 1.5)
			value += 4000;
	}
	else if(id == BuildingID::TAVERN)
	{
		bool anyTavern = false;
		for(const auto * t : perception.ownTowns())
			anyTavern = anyTavern || t->hasBuilt(BuildingID::TAVERN);
		const int heroes = static_cast<int>(perception.ownHeroes().size());
		// opening: a second hero brings an army and doubles map control
		if(!anyTavern && heroes < 3)
			value += 30000;
		else
			value += heroes < 3 ? 3000 : 300;
	}
	else if(id == BuildingID::BLACKSMITH)
		value += 200;
	else if(id == BuildingID::SHIPYARD)
	{
		value += seaWanted && params.boats ? 6000 : 0;
		// (islandRule) on an expedition a shipyard of our own: boats without a guard to beat or a shipyard to walk to
		if(params.islandRule && params.boats && expedition())
		{
			bool own = false;
			for(const auto * t : perception.ownTowns())
				own = own || t->hasBuilt(BuildingID::SHIPYARD);
			if(!own)
				value += 30000;
		}
	}
	else if(id == BuildingID::SHIP)
		value += 0;
	else if(value <= 0)
		value += 100;

	return value;
}

std::set<CreatureID> AdventureAI::firstShooterKinds() const
{
	std::set<CreatureID> kinds;
	for(const auto * town : perception.ownTowns())
	{
		const int level = firstShooterLevel(town);
		if(level >= 0)
			for(const auto & kind : town->getTown()->creatures[level])
				kinds.insert(kind);
	}
	return kinds;
}

void AdventureAI::leaveFirstShooters(const CGHeroInstance * hero, const CGTownInstance * town)
{
	if(!params.firstShooter || !hero || !town || isMain(hero) || (supply && supply->courier == hero->id))
		return;
	// (upgradeRun) the main hero's plain shooters it carries are upgraded and brought back by this hero
	if(params.upgradeRun && upgradeErrands.count(hero->id))
		return;
	// into the town's own garrison only: a hero in the garrison is the garrison (a stack moved into its own
	// army crashed the server), and another hero there would only hold them in our stead
	if(hero->isGarrisoned() || town->getGarrisonHero())
		return;
	const ObjectInstanceID heroId = hero->id;
	const auto kinds = firstShooterKinds();
	for(int guard = 0; guard < GameConstants::ARMY_SIZE; ++guard)
	{
		hero = ownHero(heroId);
		if(!hero || hero->stacksCount() <= 1)
			return;
		SlotID from;
		for(const auto & [slot, stack] : hero->Slots())
			if(stack && kinds.count(stack->getCreatureID()))
				from = slot;
		if(!from.validSlot())
			return;
		const SlotID target = town->getSlotFor(hero->getStackPtr(from)->getCreatureID());
		if(!target.validSlot())
			return;
		logAi->debug("FairAI %s: %s leaves %d %s in %s for the main hero", me.toString(), hero->getNameTranslated(), hero->getStackCount(from),
			hero->getStackPtr(from)->getCreature()->getNamePluralTranslated(), town->getNameTranslated());
		cb->mergeOrSwapStacks(hero, town, from, target);
		gateway.waitTillFree();
	}
}

bool AdventureAI::fightsAtVisit(const int3 & tile) const
{
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.visitablePos != tile)
			continue;
		if(object.guardsShown)
		{
			if(!object.shownGuards.empty())
				return true;
			continue;
		}
		if(object.table && object.table->guarded)
			return true;
		switch(object.type.toEnum())
		{
		case Obj::CREATURE_BANK: case Obj::DERELICT_SHIP: case Obj::DRAGON_UTOPIA: case Obj::CRYPT: case Obj::SHIPWRECK: case Obj::PYRAMID:
			return true;
		case Obj::CREATURE_GENERATOR1: case Obj::CREATURE_GENERATOR4:
			// a dwelling of high creatures not ours: its guards, renewed every week (owner's game of
			// 5.12.2026: three heroes died before three faerie dragons, sent there as "unguarded")
			if(!dwellingGuards(object, perception.visibleObject(id)).empty())
				return true;
			break;
		default:
			break;
		}
		if(object.army && object.owner != me)
			return true;
	}
	return false;
}

bool AdventureAI::leaderHasFirstShooters(const CGTownInstance * town, const CGHeroInstance * leader) const
{
	// the upgraded form counts (archers with the main hero still want the marksmen)
	const int level = firstShooterLevel(town);
	if(level < 0 || !leader)
		return false;
	const auto & kinds = town->getTown()->creatures[level];
	for(const auto & [slot, stack] : leader->Slots())
	{
		if(!stack)
			continue;
		const auto it = std::find(kinds.begin(), kinds.end(), stack->getCreatureID());
		if(it != kinds.end() && (kinds.size() == 1 || it != kinds.begin()))
			return true;
	}
	return false;
}

bool AdventureAI::firstShootersWaiting(const CGTownInstance * town, const CGHeroInstance * leader) const
{
	const int level = firstShooterLevel(town);
	if(level < 0 || !leader)
		return false;
	const auto & kinds = town->getTown()->creatures[level];
	if(params.firstShooter < 2 && leaderHasFirstShooters(town, leader))
		return false; // (firstShooter 2: owner's rule 4 - the new ones go to it every week)
	for(const auto & [slot, stack] : town->getUpperArmy()->Slots())
		if(stack && vstd::contains(kinds, stack->getCreatureID()))
			return true;
	return false;
}

int AdventureAI::firstShooterLevel(const CGTownInstance * town) const
{
	if(!town || !town->getTown())
		return -1;
	const auto & levels = town->getTown()->creatures;
	// (firstShooter 2) owner's rules 5 and 6 of 4.12.2026: Tower the Arch Magi, Necropolis (shooters only
	// from the fifth level) the Vampire Lords - Conflux's first shooters are the Storm Elementals anyway
	if(params.firstShooter >= 2)
	{
		// (identifiers carry their mod: "core:tower")
		const std::string faction = town->getFactionID().toFaction()->getJsonKey();
		// (owner's word of 8.12.2026 12:37: Stronghold the Thunderbirds, Fortress the Wyvern Monarchs)
		const std::string wanted = faction == "core:tower" ? "core:archMage" : faction == "core:necropolis" ? "core:vampireLord"
			: faction == "core:stronghold" ? "core:thunderbird" : faction == "core:fortress" ? "core:wyvernMonarch" : "";
		if(!wanted.empty())
			for(size_t level = 0; level < levels.size(); ++level)
				for(const auto & kind : levels[level])
					if(kind.toCreature()->getJsonKey() == wanted)
						return static_cast<int>(level);
	}
	for(size_t level = 0; level < levels.size(); ++level)
		for(const auto & kind : levels[level])
			if(kind.toCreature()->hasBonusOfType(BonusType::SHOOTER))
				return static_cast<int>(level);
	return -1;
}

BuildingID AdventureAI::firstShooterGoal(const CGTownInstance * town) const
{
	const int level = firstShooterLevel(town);
	if(level < 0)
		return BuildingID::NONE;
	const CTown * info = town->getTown();
	// the upgraded form (the first upgrade; Conflux: the storm elementals - the air elementals do not shoot)
	BuildingID goal = info->creatures[level].size() > 1 ? BuildingID::getDwellingFromLevel(level, 1) : BuildingID::getDwellingFromLevel(level, 0);
	if(goal == BuildingID::NONE || !info->buildings.count(goal))
		goal = BuildingID::getDwellingFromLevel(level, 0);
	if(goal == BuildingID::NONE || !info->buildings.count(goal))
		return BuildingID::NONE;
	return goal;
}

std::pair<BuildingID, int> AdventureAI::nextStepTo(const CGTownInstance * town, BuildingID goal) const
{
	BuildingID candidate = goal;
	int steps = 1;
	EBuildingState state = cb->canBuildStructure(town, candidate);
	for(int depth = 0; depth < 12 && state == EBuildingState::PREREQUIRES; ++depth)
	{
		auto missing = town->genBuildingRequirements(candidate, false).getFulfillmentCandidates([town](const BuildingID & b)
		{
			return town->hasBuilt(b);
		});
		if(missing.empty() || missing.front() == candidate)
			break;
		candidate = missing.front();
		++steps;
		state = cb->canBuildStructure(town, candidate);
	}
	return {candidate, steps};
}

ResourceSet AdventureAI::missingChainCost(const CGTownInstance * town, BuildingID goal) const
{
	ResourceSet total;
	if(!town || goal == BuildingID::NONE)
		return total;
	const auto & buildings = town->getTown()->buildings;
	std::set<BuildingID> counted;
	std::vector<BuildingID> open = {goal};
	while(!open.empty() && counted.size() < 40)
	{
		const BuildingID building = open.back();
		open.pop_back();
		if(town->hasBuilt(building) || !buildings.count(building) || !counted.insert(building).second)
			continue;
		total += buildings.at(building)->resources;
		// what it needs directly (its predecessor too); what those need comes with them
		const auto needs = town->genBuildingRequirements(building, false).getFulfillmentCandidates([town](const BuildingID & b) { return town->hasBuilt(b); });
		for(const BuildingID & need : needs)
			open.push_back(need);
	}
	return total;
}

void AdventureAI::buildInTown(const CGTownInstance * town)
{
	const CTown * info = town->getTown();
	// (saveFor, threatSpend) a hero that beats what the town holds was seen near it: troops come first
	const bool danger = (params.saveFor || params.threatSpend) && townInDanger(town);
	const int threatPlanToday = danger ? threatPlan(town) : 0; // (threatSpend 2: only where spending for troops can make the town hold)
	// (saveFor) what this town saved is its own to spend today (confirmed again below if the building
	// still cannot be paid); a town in danger needs the gold of any saver
	if(params.saveFor && today - savingsDay <= 1 && (savingsTown == town->id || danger))
	{
		if(danger)
			logAi->debug("FairAI %s day %d: %s is in danger - the savings for a building are released", me.toString(), today, town->getNameTranslated());
		savingsDay = -100;
	}
	const ResourceSet have = spendable();
	// When creatures, not gold, are the bottleneck, gold is cheap: income is worth less and gold
	// costs hurt less, while dwellings are worth more. Rare resources keep their value.
	const double goldWeight = economy.goldWeight;

	auto costOf = [&](BuildingID id)
	{
		auto it = info->buildings.find(id);
		if(it == info->buildings.end())
			return 1e12;
		double total = 0;
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
		{
			double c = it->second->resources[res];
			total += res == GameResID::GOLD ? c * goldWeight : c * resourceValue(res);
		}
		return total;
	};

	struct Option
	{
		BuildingID build;
		EBuildingState state;
		double score;
		std::string reason;
		bool income = false; ///< the goal behind this option raises our gold income (a hall, or what a hall needs)
		bool floor = false;  ///< (guildRule 2) its score was raised to the floor: nothing in a town stays unbuilt
	};
	std::map<BuildingID, Option> options; // best score per buildable candidate

	// only what can be built by hand: an "auto" building (the upgraded horde - Sculptor's Wings for obsidian
	// gargoyles -, the extra hall incomes) comes by itself, and the server refuses a request for it (owner's game
	// of 7.12.2026: Tirith asked for it 238 times, and every refusal went to every player as an error)
	auto byHand = [this, info, town](BuildingID id)
	{
		auto it = info->buildings.find(id);
		if(it == info->buildings.end() || it->second->mode != CBuilding::BUILD_NORMAL)
			return false;
		auto refused = buildRefused.find({town->id.getNum(), id.getNum()});
		return refused == buildRefused.end() || today - refused->second >= 7;
	};
	for(const auto & entry : info->buildings)
	{
		BuildingID goal = entry.first;
		if(town->hasBuilt(goal) || goal == BuildingID::GRAIL || entry.second->mode != CBuilding::BUILD_NORMAL)
			continue;
		EBuildingState state = cb->canBuildStructure(town, goal);
		if(state != EBuildingState::ALLOWED && state != EBuildingState::NO_RESOURCES && state != EBuildingState::PREREQUIRES)
			continue;

		double value = buildingValue(town, goal);
		if(value <= 0)
			continue;

		// walk down missing prerequisites to something we could build today
		BuildingID candidate = goal;
		double chainCost = costOf(goal);
		double chainValue = value;
		for(int depth = 0; depth < 4 && state == EBuildingState::PREREQUIRES; ++depth)
		{
			auto missing = town->genBuildingRequirements(candidate, false).getFulfillmentCandidates([town](const BuildingID & b)
			{
				return town->hasBuilt(b);
			});
			if(missing.empty() || missing.front() == candidate)
				break;
			candidate = missing.front();
			chainCost += costOf(candidate);
			chainValue += buildingValue(town, candidate);
			state = cb->canBuildStructure(town, candidate);
		}
		if((state != EBuildingState::ALLOWED && state != EBuildingState::NO_RESOURCES) || candidate == BuildingID::GRAIL || !byHand(candidate))
			continue;
		auto candidateInfo = info->buildings.find(candidate);
		if(candidateInfo == info->buildings.end() || !candidateInfo->second->resources.nonZero())
			continue;
		// a daily build slot is worth something too: favours big steps when we are rich
		double score = chainValue / (chainCost + 1000.0);
		if(state == EBuildingState::NO_RESOURCES)
			score *= 0.9;
		// does the goal, or the step towards it, raise our gold income? (a hall brings more gold than the one it replaces)
		auto raisesIncome = [&](BuildingID id)
		{
			const CBuilding * building = info->buildings.at(id).get();
			int more = building->produce[GameResID::GOLD];
			if(building->upgrade != BuildingID::NONE)
			{
				auto base = info->buildings.find(building->upgrade);
				if(base != info->buildings.end())
					more -= base->second->produce[GameResID::GOLD];
			}
			return more > 0;
		};
		const bool income = raisesIncome(goal) || raisesIncome(candidate);
		auto existing = options.find(candidate);
		// (a step is a step towards income if any goal behind it is - whichever goal scores best)
		const bool incomeBefore = existing != options.end() && existing->second.income;
		if(existing == options.end() || existing->second.score < score)
			options[candidate] = Option{candidate, state, score, info->buildings.at(goal)->getNameTranslated(), income};
		options[candidate].income = options[candidate].income || income || incomeBefore;
	}

	// (firstShooter) owner's word of 3.12.2026: the first creature of the faction that shoots, in its
	// upgraded form, comes before anything else - its dwelling, the upgrade and what they need
	if(params.firstShooter && firstShooterTown == town->id)
	{
		const BuildingID goal = firstShooterGoal(town);
		// (firstShooter 2) owner's word of 4.12.2026 23:38: while we cannot afford them - the rare resources
		// of every building still missing up to them are not in stock (gold, wood and ore come daily: 5 wood
		// held the Grand Elves back for two days) - the usual build order goes on (the Arch Magi want
		// mercury, sulfur, crystal and gems)
		bool affordable = true;
		if(params.firstShooter >= 2 && goal != BuildingID::NONE && !town->hasBuilt(goal))
		{
			const ResourceSet need = missingChainCost(town, goal);
			const ResourceSet have = spendable();
			std::string lacking;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			{
				if(res == GameResID::GOLD || res == GameResID::WOOD || res == GameResID::ORE || need[res] <= have[res])
					continue;
				affordable = false;
				lacking += boost::str(boost::format("%s%d %s") % (lacking.empty() ? "" : ", ") % (need[res] - have[res]) % res.toResource()->getJsonKey());
			}
			if(!affordable && shooterChainLogDay != today)
			{
				shooterChainLogDay = today;
				logAi->info("FairAI %s day %d: %s cannot be afforded yet in %s (missing %s) - the usual build order until then", me.toString(), today,
					info->buildings.at(goal)->getNameTranslated(), town->getNameTranslated(), lacking);
			}
		}
		if(affordable && goal != BuildingID::NONE && !town->hasBuilt(goal))
		{
			const auto [step, steps] = nextStepTo(town, goal);
			const EBuildingState state = cb->canBuildStructure(town, step);
			if((state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES) && info->buildings.count(step) && step != BuildingID::GRAIL)
			{
				double top = 0;
				for(const auto & entry : options)
					top = std::max(top, entry.second.score);
				options[step] = Option{step, state, 2.0 * top + 1.0, info->buildings.at(goal)->getNameTranslated() + ", the first shooters, " + std::to_string(steps) + " step(s)"};
			}
		}
	}

	// (capitalRule) owner's rule of 7.12.2026: secondary towns come after the capital. Until the capital has its
	// Capitol and a dwelling of the seventh level a secondary town builds its City Hall, then the dwelling of its
	// faction's first shooters (Tower: Mages, Necropolis: Vampires) - unless troops are needed at once - and
	// anything else only where it leaves what the capital's seventh-level dwelling still needs.
	if(params.capitalRule && capitalTown.hasValue() && town->id != capitalTown)
	{
		const auto * capital = ownTownById(capitalTown);
		if(capital && !capitalComplete(capital))
		{
			BuildingID goal = BuildingID::NONE;
			if(info->buildings.count(BuildingID::CITY_HALL) && !town->hasBuilt(BuildingID::CITY_HALL))
				goal = BuildingID::CITY_HALL;
			else if(const int level = firstShooterLevel(town); level >= 0)
			{
				const BuildingID dwelling = BuildingID::getDwellingFromLevel(level, 0);
				if(info->buildings.count(dwelling) && !town->hasBuilt(dwelling))
					goal = dwelling;
			}
			BuildingID step = BuildingID::NONE;
			int steps = 0;
			if(goal != BuildingID::NONE)
			{
				std::tie(step, steps) = nextStepTo(town, goal);
				const EBuildingState state = cb->canBuildStructure(town, step);
				if(state != EBuildingState::ALLOWED && state != EBuildingState::NO_RESOURCES)
					step = BuildingID::NONE;
			}
			const ResourceSet need = capitalNeed(capital);
			const ResourceSet have = spendable();
			std::string dropped;
			for(auto it = options.begin(); it != options.end();)
			{
				bool takes = false;
				if(it->first != step)
				{
					const ResourceSet & cost = info->buildings.at(it->first)->resources;
					for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
						if(cost[res] > 0 && need[res] > 0 && have[res] - cost[res] < need[res])
							takes = true;
				}
				if(takes)
				{
					dropped += (dropped.empty() ? "" : ", ") + info->buildings.at(it->first)->getNameTranslated();
					it = options.erase(it);
				}
				else
					++it;
			}
			if(step != BuildingID::NONE && !danger && info->buildings.count(step))
			{
				double top = 0;
				for(const auto & entry : options)
					top = std::max(top, entry.second.score);
				options[step] = Option{step, cb->canBuildStructure(town, step), 2.0 * top + 1.0,
					info->buildings.at(goal)->getNameTranslated() + ", first in a secondary town, " + std::to_string(steps) + " step(s)"};
			}
			if(!dropped.empty() && capitalLogDay != today)
			{
				capitalLogDay = today;
				logAi->debug("FairAI %s day %d: %s waits for the capital %s (its seventh-level dwelling): %s", me.toString(), today,
					town->getNameTranslated(), capital->getNameTranslated(), dropped);
			}
		}
	}

	// (guildRule) owner's rule of 7.12.2026: as soon as the town's dwelling of the seventh level stands and is
	// upgraded, the mage guild up to its highest level comes first; once every dwelling of the town stands
	// upgraded, no building is left unbuilt (each counts at least as much as the threshold below)
	if(params.guildRule && !danger)
	{
		const BuildingID seventh = BuildingID::getDwellingFromLevel(6, 0);
		const BuildingID seventhUp = BuildingID::getDwellingFromLevel(6, 1);
		// (a level the map forbids counts as done)
		auto standsOrForbidden = [&](BuildingID id)
		{
			return !info->buildings.count(id) || town->hasBuilt(id) || cb->canBuildStructure(town, id) == EBuildingState::FORBIDDEN;
		};
		const bool seventhDone = params.guildRule >= 2 ? standsOrForbidden(seventh) && standsOrForbidden(seventhUp)
			: info->buildings.count(seventh) && town->hasBuilt(seventh) && (!info->buildings.count(seventhUp) || town->hasBuilt(seventhUp));
		// (guildRule 2) owner's word of 7.12.2026 19:10 - the towns it took stayed half built (Upg. Forsaken Palace
		// at 0.17): the way to the seventh-level dwelling and its upgrade counts at least 0.5 in every town (a
		// secondary town once the capital is complete) - built when it can be paid, not before everything else
		// (first ahead of everything, it took the gold of the first month's troops: a test game lost two towns)
		if(params.guildRule >= 2 && !seventhDone)
		{
			const CGTownInstance * capital = params.capitalRule ? ownTownById(capitalTown) : nullptr;
			if(!capital || capital == town || capitalComplete(capital))
			{
				const BuildingID goal = standsOrForbidden(seventh) ? seventhUp : seventh;
				const auto [step, steps] = nextStepTo(town, goal);
				const EBuildingState state = cb->canBuildStructure(town, step);
				if((state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES) && info->buildings.count(step) && step != BuildingID::GRAIL && byHand(step))
				{
					auto existing = options.find(step);
					if(existing == options.end() || existing->second.score < 0.5)
						options[step] = Option{step, state, 0.5, info->buildings.at(goal)->getNameTranslated() + ", the seventh level, "
							+ std::to_string(steps) + " step(s)"};
				}
			}
		}
		BuildingID guild = BuildingID::NONE;
		if(seventhDone)
			for(int level = 1; level <= info->mageLevel && level <= 5; ++level)
			{
				const BuildingID id(BuildingID::MAGES_GUILD_1 + level - 1);
				if(info->buildings.count(id) && !town->hasBuilt(id))
				{
					guild = id;
					break;
				}
			}
		if(guild != BuildingID::NONE)
		{
			const auto [step, steps] = nextStepTo(town, guild);
			const EBuildingState state = cb->canBuildStructure(town, step);
			if((state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES) && info->buildings.count(step) && step != BuildingID::GRAIL && byHand(step))
			{
				double top = 0;
				for(const auto & entry : options)
					top = std::max(top, entry.second.score);
				options[step] = Option{step, state, 2.0 * top + 1.0, info->buildings.at(guild)->getNameTranslated() + ", the seventh level stands upgraded, "
					+ std::to_string(steps) + " step(s)"};
			}
		}
		else
		{
			bool allDwellings = true;
			for(size_t level = 0; level < info->creatures.size(); ++level)
				for(size_t upgrade = 0; upgrade < info->creatures[level].size() && upgrade < 2; ++upgrade)
				{
					const BuildingID dwelling = BuildingID::getDwellingFromLevel(static_cast<int>(level), static_cast<int>(upgrade));
					if(info->buildings.count(dwelling) && !town->hasBuilt(dwelling) && cb->canBuildStructure(town, dwelling) != EBuildingState::FORBIDDEN)
						allDwellings = false;
				}
			// (guildRule 2: whatever dwellings are missing - an upgraded Training Grounds stayed unbuilt because the
			// floor waited for all dwellings, and the dwelling itself scored below it. Dwellings first, then the rest:
			// Brotherhood of the Sword and the like)
			if(seventhDone && (allDwellings || params.guildRule >= 2))
				for(auto & entry : options)
					if(entry.first != BuildingID::SHIP && entry.first != BuildingID::GRAIL)
					{
						const double floor = params.guildRule >= 2 && entry.first.isDwelling() ? 0.4 : 0.3;
						if(entry.second.score < floor)
						{
							entry.second.score = floor;
							entry.second.floor = params.guildRule >= 2;
						}
					}
		}
	}

	// (smallMap) owner's rule of 8.12.2026 12:37: on a map of the size S every town builds all its dwellings first, then
	// the dwelling of the faction's priority unit (firstShooter: Vampire Lords, Marksmen ...), and only then goes on towards
	// the Capitol. A dwelling whose way needs rare resources we lack waits; the others are built meanwhile.
	if(params.smallMap && smallMapNow())
	{
		double top = 0;
		for(const auto & entry : options)
			top = std::max(top, entry.second.score);
		const ResourceSet have = spendable();
		bool dwellingFirst = false;
		for(size_t level = 0; level < info->creatures.size(); ++level)
		{
			const BuildingID dwelling = BuildingID::getDwellingFromLevel(static_cast<int>(level), 0);
			if(dwelling == BuildingID::NONE || !info->buildings.count(dwelling) || town->hasBuilt(dwelling) || cb->canBuildStructure(town, dwelling) == EBuildingState::FORBIDDEN)
				continue;
			const ResourceSet need = missingChainCost(town, dwelling);
			bool affordable = true;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				if(res != GameResID::GOLD && res != GameResID::WOOD && res != GameResID::ORE && need[res] > have[res])
					affordable = false;
			if(!affordable)
				continue;
			const auto [step, steps] = nextStepTo(town, dwelling);
			const EBuildingState state = cb->canBuildStructure(town, step);
			if((state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES) && info->buildings.count(step) && step != BuildingID::GRAIL && byHand(step))
			{
				options[step] = Option{step, state, 4.0 * top + 3.0 - 0.01 * static_cast<double>(level), info->buildings.at(dwelling)->getNameTranslated()
					+ ", every dwelling first (map S), " + std::to_string(steps) + " step(s)"};
				dwellingFirst = true;
			}
		}
		const BuildingID prio = firstShooterGoal(town);
		if(!dwellingFirst && prio != BuildingID::NONE && !town->hasBuilt(prio))
		{
			const auto [step, steps] = nextStepTo(town, prio);
			const EBuildingState state = cb->canBuildStructure(town, step);
			if((state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES) && info->buildings.count(step) && step != BuildingID::GRAIL && byHand(step))
				options[step] = Option{step, state, 4.0 * top + 2.0, info->buildings.at(prio)->getNameTranslated() + ", the priority unit (map S), "
					+ std::to_string(steps) + " step(s)"};
		}
	}

	std::vector<Option> ranked;
	for(const auto & entry : options)
		ranked.push_back(entry.second);
	std::sort(ranked.begin(), ranked.end(), [](const Option & a, const Option & b) { return a.score > b.score; });

	if(!ranked.empty())
		logAi->debug("FairAI %s day %d: best build option in %s: %s (%s, score %.2f)", me.toString(), today, town->getNameTranslated(),
			info->buildings.at(ranked.front().build)->getNameTranslated(), ranked.front().state == EBuildingState::ALLOWED ? "affordable" : "missing resources",
			ranked.front().score);
	{
		// remember what our most wanted buildings lack: heroes value those resources more
		const ResourceSet have = spendable();
		int counted = 0;
		for(const auto & option : ranked)
		{
			if(counted >= 3 || option.score < 0.5)
				break;
			++counted;
			if(option.state != EBuildingState::NO_RESOURCES)
				continue;
			const ResourceSet & cost = info->buildings.at(option.build)->resources;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			{
				if(res == GameResID::GOLD)
					continue;
				int missing = cost[res] - have[res];
				if(missing > 0)
					resourceNeed[res.getNum()] = std::max(resourceNeed[res.getNum()], missing);
			}
		}
	}

	// what the three most wanted buildings cost, plus a little: resources beyond that may be traded away
	ResourceSet keep;
	{
		int counted = 0;
		for(const auto & option : ranked)
		{
			if(counted++ >= 3)
				break;
			const ResourceSet & cost = info->buildings.at(option.build)->resources;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				if(res != GameResID::GOLD)
					keep[res] += cost[res];
		}
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			if(res != GameResID::GOLD)
				keep[res] += (res == GameResID::WOOD || res == GameResID::ORE) ? 10 : 4;
	}

	// (armyFirst) Troops that wait in our dwellings compete with the next building for the same
	// gold. What they are worth per gold piece, in the measure of the building scores:
	double troopGold = 0;
	double troopScore = 0;
	if(params.armyFirst || params.idleBuild)
	{
		double troopValue = 0;
		for(const auto * t : perception.ownTowns())
		{
			for(const auto & entry : t->creatures)
			{
				if(entry.first == 0 || entry.second.empty())
					continue;
				const CCreature * type = entry.second.back().toCreature();
				troopGold += static_cast<double>(entry.first) * type->getRecruitCost(GameResID::GOLD);
				troopValue += static_cast<double>(entry.first) * type->getAIValue();
			}
		}
		if(troopGold > 0)
			troopScore = troopValue * params.goldPerArmyValue * std::sqrt(economy.armyPremium) / (troopGold * goldWeight);
	}

	int attempts = 0;
	for(const auto & option : ranked)
	{
		if(attempts >= 4)
			return;
		if(option.score < 0.25)
		{
			// (idleBuild) Gold nobody needs is built with: what waits in our dwellings is paid for,
			// idleGold more stays in the chest, and the building has a value at all. (Until now
			// nothing below this score was ever built - in long games 100,000 to 250,000 gold lay
			// unused while mage guilds above the first level and the like were missing.)
			if(!params.idleBuild || option.score <= 0.01 || option.state != EBuildingState::ALLOWED)
				continue;
			const ResourceSet & price = info->buildings.at(option.build)->resources;
			const ResourceSet chest = spendable();
			const double left = static_cast<double>(chest[GameResID::GOLD]) - price[GameResID::GOLD] - troopGold;
			if(left < params.idleGold)
				continue;
			// wood, ore and the rare resources: what this town's wanted buildings cost stays, and a stock for the others
			bool spare = true;
			for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			{
				if(res == GameResID::GOLD || price[res] <= 0)
					continue;
				int reserve = (res == GameResID::WOOD || res == GameResID::ORE) ? 15 : 8;
				for(const auto & wanted : ranked)
					if(wanted.score >= 0.25)
						reserve += info->buildings.at(wanted.build)->resources[res];
				spare = spare && chest[res] - price[res] >= reserve;
			}
			if(!spare)
				continue;
		}
		// a building that would leave troops unbought has to be worth more per gold than they are
		if(params.armyFirst && option.score >= 0.25 && option.score < troopScore
			&& static_cast<double>(spendable()[GameResID::GOLD]) - info->buildings.at(option.build)->resources[GameResID::GOLD] < troopGold)
		{
			if(armyFirstLog != today)
				logAi->debug("FairAI %s day %d: %s in %s waits (score %.2f) - troops for %.0f gold come first (worth %.2f per gold)", me.toString(), today,
					info->buildings.at(option.build)->getNameTranslated(), town->getNameTranslated(), option.score, troopGold, troopScore);
			armyFirstLog = today;
			return;
		}
		// (guildRule 2) what only the floor score brings in: three a day over all towns, the troops get the rest
		if(option.floor && ruleBuildDay == today && ruleBuildsToday >= 3)
			continue;
		const ResourceSet & price = info->buildings.at(option.build)->resources;
		if(params.threatSpend && danger && threatPlanToday > 0)
		{
			// (threatSpend) the enemy is coming: only walls, and what leaves the troops waiting here paid for
			const bool walls = option.build == BuildingID::FORT || option.build == BuildingID::CITADEL || option.build == BuildingID::CASTLE;
			int64_t waiting = 0;
			for(const auto & entry : town->creatures)
				if(entry.first > 0 && !entry.second.empty())
					waiting += static_cast<int64_t>(entry.first) * entry.second.back().toCreature()->getRecruitCost(GameResID::GOLD);
			if(!walls && static_cast<int64_t>(spendable()[GameResID::GOLD]) - price[GameResID::GOLD] < waiting)
			{
				if(threatSpendLog != today)
					logAi->info("FairAI %s day %d: %s is in danger - %s waits, troops for %lld gold come first", me.toString(), today, town->getNameTranslated(),
						info->buildings.at(option.build)->getNameTranslated(), static_cast<long long>(waiting));
				threatSpendLog = today;
				continue;
			}
		}
		// (saveFor) another town saves for something lesser than this: its savings may pay for it
		const bool otherSaves = params.saveFor && today - savingsDay <= 1 && savingsTown != town->id;
		const int savedDay = savingsDay;
		if(otherSaves && option.score > savingsScore)
			savingsDay = -100;
		bool pays = (option.state != EBuildingState::NO_RESOURCES || buyResourcesFor(town, price, false, &keep)) && spendable().canAfford(price);
		// (saveFor) Only for what raises our income - a hall or what a hall needs: that gold comes
		// back within days. (Saving for every best building left the main hero with a smaller army:
		// 110,000 against 125,000 on day 45 in 16 games, because nothing was bought on 12 to 32 days.)
		if(!pays && params.saveFor && option.score >= params.saveMinScore && logAi->isDebugEnabled() && saveCheckLog != today)
		{
			saveCheckLog = today;
			logAi->debug("FairAI %s day %d: %s in %s cannot be paid (score %.2f, raises income: %s, town in danger: %s, another town saves: %s)", me.toString(), today,
				info->buildings.at(option.build)->getNameTranslated(), town->getNameTranslated(), option.score, option.income ? "yes" : "no", danger ? "yes" : "no",
				otherSaves ? "yes" : "no");
		}
		if(!pays && params.saveFor && (option.income || params.saveFor >= 2) && option.score >= params.saveMinScore && !danger
			&& !(otherSaves && option.score <= savingsScore))
		{
			// What is missing, in gold: the gold itself and what the market asks for the other resources
			// (-1: a resource is missing and nobody sells it)
			const IMarket * market = resourceMarket();
			auto shortfall = [&]() -> int64_t
			{
				const ResourceSet stock = spendable();
				int64_t gold = static_cast<int64_t>(stock[GameResID::GOLD]) - price[GameResID::GOLD];
				int64_t bought = 0;
				for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				{
					const int lack = res == GameResID::GOLD ? 0 : price[res] - stock[res];
					if(lack <= 0)
						continue;
					int give = 0;
					int get = 0;
					if(!market || !market->getOffer(GameResID::GOLD, res, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0)
						return -1;
					bought += static_cast<int64_t>((lack + get - 1) / get) * give;
				}
				return std::max<int64_t>(0, bought + (bought > 0 ? 1000 : 0) - gold);
			};
			int64_t missing = shortfall();
			if(missing > 0)
			{
				// surplus wood, ore and rare resources are sold for it
				ResourceSet keepToo = keep;
				for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
					if(res != GameResID::GOLD)
						keepToo[res] = std::max(keepToo[res], price[res]);
				// (only when that pays for the building today: a sale that leaves it a day away gains nothing)
				if(sellForGold(missing, keepToo, true) > 0)
				{
					pays = (cb->canBuildStructure(town, option.build) == EBuildingState::ALLOWED || buyResourcesFor(town, price, false, &keep)) && spendable().canAfford(price);
					missing = pays ? 0 : shortfall();
				}
			}
			if(!pays && savingsLog != today && logAi->isDebugEnabled())
				logAi->debug("FairAI %s day %d: %s in %s lacks %lld gold, income %.0f a week - %s", me.toString(), today, info->buildings.at(option.build)->getNameTranslated(),
					town->getNameTranslated(), static_cast<long long>(missing), economy.weeklyIncome,
					missing > 0 && economy.weeklyIncome > 0 && static_cast<double>(missing) * 7.0 / economy.weeklyIncome <= params.saveDays ? "saving" : "too far to save for");
			if(!pays && missing > 0 && economy.weeklyIncome > 0 && static_cast<double>(missing) * 7.0 / economy.weeklyIncome <= params.saveDays)
			{
				savings = price;
				savingsDay = today;
				savingsTown = town->id;
				savingsBuilding = option.build;
				savingsScore = option.score;
				if(savingsLog != today)
					logAi->info("FairAI %s day %d: saving for %s in %s (score %.2f): %lld gold missing, %.1f days of income", me.toString(), today,
						info->buildings.at(option.build)->getNameTranslated(), town->getNameTranslated(), option.score, static_cast<long long>(missing),
						static_cast<double>(missing) * 7.0 / economy.weeklyIncome);
				savingsLog = today;
				if(statsFile)
					stats[phaseOf(today)]["savingDays"] += 1;
				return;
			}
		}
		if(!pays)
		{
			if(otherSaves)
				savingsDay = savedDay;
			continue; // the rest is put aside (see earmark)
		}
		if(otherSaves && savingsDay != savedDay)
			logAi->debug("FairAI %s day %d: %s in %s (score %.2f) is paid from what was saved for a building that scores %.2f", me.toString(), today,
				info->buildings.at(option.build)->getNameTranslated(), town->getNameTranslated(), option.score, savingsScore);
		// (asked only when the game itself says it can be built now: a refusal is an error message for every player)
		if(!byHand(option.build) || cb->canBuildStructure(town, option.build) != EBuildingState::ALLOWED)
			continue;
		++attempts;
		logAi->info("FairAI %s day %d: building %s in %s (for %s, score %.2f)", me.toString(), today,
			info->buildings.at(option.build)->getNameTranslated(), town->getNameTranslated(), option.reason, option.score);
		cb->buildBuilding(town, option.build);
		if(otherSaves)
			savingsDay = savedDay; // the saver goes on saving (and counts again tomorrow)
		if(town->hasBuilt(option.build))
		{
			if(option.floor)
			{
				if(ruleBuildDay != today)
					ruleBuildsToday = 0;
				ruleBuildDay = today;
				++ruleBuildsToday;
			}
			return;
		}
		buildRefused[{town->id.getNum(), option.build.getNum()}] = today;
		logAi->warn("FairAI %s: building %s was rejected (not asked again for a week)", me.toString(), info->buildings.at(option.build)->getNameTranslated());
	}
}

const IMarket * AdventureAI::resourceMarket() const
{
	// any own town with a marketplace will do
	for(const auto * t : perception.ownTowns())
	{
		if(t->hasBuiltResourceMarketplace())
		{
			if(const IMarket * market = cb->getMarket(t->id))
				return market;
		}
	}
	return nullptr;
}

int64_t AdventureAI::sellForGold(int64_t goldWanted, const ResourceSet & keep, bool onlyIfEnough)
{
	const IMarket * market = resourceMarket();
	if(goldWanted <= 0 || !market)
		return 0;
	if(onlyIfEnough)
	{
		// what the surplus would bring
		int64_t possible = 0;
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
		{
			const int surplus = res == GameResID::GOLD ? 0 : static_cast<int>(spendable()[res]) - keep[res];
			int give = 0;
			int get = 0;
			if(surplus > 0 && market->getOffer(res, GameResID::GOLD, give, get, EMarketMode::RESOURCE_RESOURCE) && give > 0 && get > 0)
				possible += static_cast<int64_t>(surplus / give) * get;
		}
		if(possible < goldWanted)
			return 0;
	}
	const int64_t before = cb->getResourceAmount()[GameResID::GOLD];
	int64_t expected = 0;
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		if(res == GameResID::GOLD || expected >= goldWanted)
			continue;
		const int surplus = static_cast<int>(spendable()[res]) - keep[res];
		int give = 0;
		int get = 0;
		if(surplus <= 0 || !market->getOffer(res, GameResID::GOLD, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0)
			continue;
		const int64_t lots = std::min<int64_t>(surplus / give, (goldWanted - expected + get - 1) / get);
		if(lots <= 0)
			continue;
		logAi->info("FairAI %s day %d: selling %lld %s for %lld gold", me.toString(), today, static_cast<long long>(lots * give), res.toResource()->getJsonKey(),
			static_cast<long long>(lots * get));
		cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, res, GameResID(GameResID::GOLD), static_cast<int>(lots * give));
		gateway.waitTillFree();
		expected += lots * get;
	}
	const int64_t gained = static_cast<int64_t>(cb->getResourceAmount()[GameResID::GOLD]) - before;
	if(statsFile && gained > 0)
		stats[phaseOf(today)]["soldForGold"] += static_cast<double>(gained);
	return gained;
}

double AdventureAI::weeklyCreatureGold() const
{
	// what every creature of a week costs in gold: the growth of each level in our towns (in the best form
	// built there) and of the dwellings we own. (tradeRule 2: only creatures whose other resources we have -
	// gold that waits for angels without gems waits for nothing; the gems are what it may buy)
	const ResourceSet stock = cb->getResourceAmount();
	auto payable = [&](const CCreature * creature)
	{
		if(params.tradeRule < 2)
			return true;
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			if(res != GameResID::GOLD && creature->getRecruitCost(res) > stock[res])
				return false;
		return true;
	};
	double gold = 0;
	for(const auto * town : perception.ownTowns())
	{
		for(size_t level = 0; level < town->creatures.size(); ++level)
		{
			const auto & entry = town->creatures[level];
			if(entry.second.empty())
				continue;
			if(const CCreature * creature = entry.second.back().toCreature(); creature && payable(creature))
				gold += static_cast<double>(town->creatureGrowth(static_cast<int>(level))) * creature->getRecruitCost(GameResID::GOLD);
		}
	}
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.owner != me || object.type == Obj::TOWN)
			continue;
		const auto * dwelling = dynamic_cast<const CGDwelling *>(perception.visibleObject(id));
		if(!dwelling)
			continue;
		for(const auto & level : dwelling->creatures)
			if(!level.second.empty())
				if(const CCreature * creature = level.second.back().toCreature(); creature && payable(creature))
					gold += static_cast<double>(creature->getGrowth()) * creature->getRecruitCost(GameResID::GOLD);
	}
	return gold;
}

int64_t AdventureAI::tradableGold() const
{
	// (tradeRule) gold goes to the market only beyond what pays tradeGoldWeeks times every creature of a week
	const int64_t gold = cb->getResourceAmount()[GameResID::GOLD];
	return std::max<int64_t>(0, gold - static_cast<int64_t>(params.tradeGoldWeeks * weeklyCreatureGold()));
}

void AdventureAI::tradeSurplus()
{
	// (tradeRule) owner's rule of 6.12.2026 01:51: wood and ore beyond tradeWoodOre per town of ours, the rare
	// resources beyond tradeRare per town, go to the market - for the resource we need most now, or for gold
	// when none is lacking. Gold goes to the market only while it pays tradeGoldWeeks times every creature of a week.
	if(!params.tradeRule || surplusTradeDay == today)
		return;
	surplusTradeDay = today;
	const IMarket * market = resourceMarket();
	const int towns = static_cast<int>(perception.ownTowns().size());
	if(!market || towns == 0)
		return;
	const ResourceSet stock = cb->getResourceAmount();
	const ResourceSet unbound = spendable();
	// what we lack: what our best buildings lacked (yesterday's look, and today's once the towns were looked
	// at), and the creatures for sale in our towns and dwellings
	ResourceSet lack;
	for(const auto * need : {&resourceNeedLast, &resourceNeed})
		for(const auto & [res, amount] : *need)
			lack[GameResID(res)] = std::max(lack[GameResID(res)], amount);
	ResourceSet forSale;
	auto addSale = [&](const CGDwelling::TCreaturesSet & creatures)
	{
		for(const auto & entry : creatures)
		{
			if(entry.first == 0 || entry.second.empty())
				continue;
			if(const CCreature * creature = entry.second.back().toCreature())
				for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
					if(res != GameResID::GOLD)
						forSale[res] += static_cast<int>(entry.first) * creature->getRecruitCost(res);
		}
	};
	for(const auto * town : perception.ownTowns())
		addSale(town->creatures);
	for(const auto & [id, object] : perception.knownObjects())
		if(object.owner == me && object.type != Obj::TOWN)
			if(const auto * dwelling = dynamic_cast<const CGDwelling *>(perception.visibleObject(id)))
				addSale(dwelling->creatures);
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		if(res == GameResID::GOLD)
		{
			lack[res] = 0;
			continue;
		}
		lack[res] = std::max<TResource>(lack[res], forSale[res] - stock[res]);
	}
	// what a unit of each resource costs in gold at this market: the need is weighed by it
	auto goldPrice = [&](GameResID res)
	{
		int give = 0;
		int get = 0;
		return market->getOffer(GameResID::GOLD, res, give, get, EMarketMode::RESOURCE_RESOURCE) && give > 0 && get > 0
			? static_cast<double>(give) / get : 0.0;
	};
	auto mostLacking = [&](GameResID except, const std::set<GameResID> & tried)
	{
		GameResID best = GameResID::NONE;
		double most = 0;
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
		{
			if(res == GameResID::GOLD || res == except || lack[res] <= 0 || tried.count(res))
				continue;
			const double worth = lack[res] * goldPrice(res);
			if(worth > most)
			{
				most = worth;
				best = res;
			}
		}
		return best;
	};
	auto deal = [&](GameResID from, GameResID to, int amount)
	{
		cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, from, to, amount);
		gateway.waitTillFree();
	};
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		if(res == GameResID::GOLD)
			continue;
		const int kept = static_cast<int>(((res == GameResID::WOOD || res == GameResID::ORE) ? params.tradeWoodOre : params.tradeRare) * towns);
		// (what is put aside for a building stays where it is)
		int surplus = static_cast<int>(stock[res]) - std::max(kept, static_cast<int>(stock[res] - unbound[res]));
		if(surplus <= 0)
			continue;
		std::set<GameResID> tried; // (not to be had for this one, or too little of it for one lot: the next lacking resource, or gold)
		bool tooLittle = false;
		for(int round = 0; round < 8 && surplus > 0; ++round)
		{
			const GameResID want = mostLacking(res, tried);
			if(want == GameResID::NONE)
				break;
			int give = 0;
			int get = 0;
			if(!market->getOffer(res, want, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0 || surplus < give)
			{
				tooLittle = tooLittle || (give > 0 && surplus < give);
				tried.insert(want);
				continue;
			}
			const int lots = std::min(surplus / give, (static_cast<int>(lack[want]) + get - 1) / get);
			if(lots <= 0)
				break;
			logAi->info("FairAI %s day %d: trading %d %s for %d %s (we keep %d %s for %d towns; %s is lacking most)", me.toString(), today, lots * give,
				res.toResource()->getJsonKey(), lots * get, want.toResource()->getJsonKey(), kept, res.toResource()->getJsonKey(), towns, want.toResource()->getJsonKey());
			deal(res, want, lots * give);
			surplus -= lots * give;
			lack[want] -= lots * get;
		}
		int give = 0;
		int get = 0;
		// (too little of it today for one lot of what is lacking: it waits for tomorrow's, not sold for gold)
		if(tooLittle && mostLacking(res, {}) != GameResID::NONE)
			continue;
		if(surplus > 0 && market->getOffer(res, GameResID::GOLD, give, get, EMarketMode::RESOURCE_RESOURCE) && give > 0 && get > 0 && surplus >= give)
		{
			const int lots = surplus / give;
			logAi->info("FairAI %s day %d: selling %d %s for %d gold (we keep %d for %d towns%s)", me.toString(), today, lots * give,
				res.toResource()->getJsonKey(), lots * get, kept, towns, mostLacking(res, {}) == GameResID::NONE ? ", nothing else is lacking" : "; what is lacking is not to be had for it");
			deal(res, GameResID(GameResID::GOLD), lots * give);
			if(statsFile)
				stats[phaseOf(today)]["soldForGold"] += static_cast<double>(lots * get);
		}
	}
	// gold for what is still lacking - only what lies beyond the weeks of creatures
	int64_t spare = tradableGold();
	std::set<GameResID> tried;
	for(int round = 0; round < 8 && spare > 0; ++round)
	{
		const GameResID want = mostLacking(GameResID::NONE, tried);
		if(want == GameResID::NONE)
			break;
		int give = 0;
		int get = 0;
		if(!market->getOffer(GameResID::GOLD, want, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0 || spare < give)
		{
			tried.insert(want);
			continue;
		}
		const int64_t lots = std::min<int64_t>(spare / give, (static_cast<int64_t>(lack[want]) + get - 1) / get);
		if(lots <= 0)
			break;
		logAi->info("FairAI %s day %d: buying %lld %s for %lld gold (gold beyond %.0f weeks of creatures: %lld)", me.toString(), today,
			static_cast<long long>(lots * get), want.toResource()->getJsonKey(), static_cast<long long>(lots * give), params.tradeGoldWeeks,
			static_cast<long long>(spare));
		deal(GameResID(GameResID::GOLD), want, static_cast<int>(lots * give));
		spare -= lots * give;
		lack[want] -= static_cast<TResource>(lots * get);
	}
}

double AdventureAI::townThreat(const CGTownInstance * town, double * holdsOut) const
{
	// what the town holds today, behind its walls
	double holds = 0;
	for(const auto & slot : town->Slots())
		holds += stackValue(slot.second.get());
	if(const auto * guard = town->getGarrisonHero())
		holds += static_cast<double>(guard->getArmyStrength());
	if(const auto * visitor = town->getVisitingHero(); visitor && visitor->tempOwner == me)
		holds += static_cast<double>(visitor->getArmyStrength());
	holds *= defenceWalls(town);
	if(holdsOut)
		*holdsOut = holds;
	double worst = 0;
	const auto known = perception.knownObjects();
	for(const auto & [id, object] : known)
	{
		if(object.type != Obj::HERO || !isEnemy(object.owner) || today - object.lastSeenDay > 3)
			continue;
		const double strength = observedDanger(object) * heroFactor(object);
		// two days of march
		if(strength > holds && strength > worst && enemyDistance(id, object.visitablePos, strength, town->visitablePos(), 40) <= 40)
			worst = strength;
		else if(params.enemyMobility && strength > holds && strength > worst)
		{
			// (enemyMobility) a hero seen to use Town Portal: a day's march from any town of its owner
			if(auto mobile = mobileHeroes.find(object.subtype.getNum()); mobile != mobileHeroes.end() && mobile->second.second)
				for(const auto & [otherId, other] : known)
					if(other.type == Obj::TOWN && other.owner == object.owner && other.visitablePos.z == town->visitablePos().z
						&& enemyDistance(id, other.visitablePos, strength, town->visitablePos(), 20) <= 20)
					{
						worst = strength;
						break;
					}
		}
	}
	return worst;
}

bool AdventureAI::townInDanger(const CGTownInstance * town) const
{
	return townThreat(town) > 0;
}

// ======================================================================= (race) who is at our town first

const CGTownInstance * AdventureAI::ownTownById(ObjectInstanceID id) const
{
	for(const auto * town : perception.ownTowns())
		if(town->id == id)
			return town;
	return nullptr;
}

double AdventureAI::townLocal(const CGTownInstance * town) const
{
	// what the town puts up without the main hero (as townNeed counts it): its garrison, heroes of
	// ours standing there, the troops it sells for the gold at hand - behind its walls
	const CGHeroInstance * leader = ownHero(mainHero);
	double local = 0;
	for(const auto & slot : town->Slots())
		local += stackValue(slot.second.get());
	if(const auto * guard = town->getGarrisonHero(); guard && guard != leader)
		local += static_cast<double>(guard->getArmyStrength());
	if(const auto * visitor = town->getVisitingHero(); visitor && visitor != leader && visitor->tempOwner == me)
		local += static_cast<double>(visitor->getArmyStrength());
	local += static_cast<double>(recruitableValue(town, spendable()[GameResID::GOLD]));
	return local * defenceWalls(town);
}

double AdventureAI::raceAllowed(const TownRace & race) const
{
	// The enemy moves once between two of our turns: an army that needs up to a day can stand at the
	// gate before our next turn, so we have to end today's turn in the town; one that needs up to two
	// days leaves us tomorrow's turn as well.
	return std::max(1.0, std::ceil(race.arrival - 0.05)) - 0.1;
}

void AdventureAI::planRace()
{
	races.clear();
	if(!params.race)
		return;
	const CGHeroInstance * leader = ownHero(mainHero);
	const auto towns = perception.ownTowns();
	const auto known = perception.knownObjects();
	// the strongest enemy army seen in the last days, wherever it is (lastChance: which town it covers)
	raceMainId = ObjectInstanceID();
	raceMainStrength = 0;
	for(const auto & [id, object] : known)
	{
		if(object.type != Obj::HERO || !isEnemy(object.owner) || !object.army || today - object.lastSeenDay > 5)
			continue;
		if(auto beaten = defeatedDay.find(object.subtype.getNum()); beaten != defeatedDay.end() && beaten->second >= object.lastSeenDay && !object.visibleNow)
			continue;
		const double strength = observedDanger(object) * heroFactor(object);
		if(strength > raceMainStrength)
		{
			raceMainStrength = strength;
			raceMainId = id;
			raceMainPos = object.visitablePos;
			raceMainReach = reachEstimate(object, true);
			raceMainAge = today - object.lastSeenDay;
		}
	}
	if(towns.empty())
		return;
	// the armies that run: enemy heroes we have seen in the last days (on land we have explored a hero
	// is in sight every day - one we have not seen for longer is somewhere we do not know)
	struct Runner
	{
		ObjectInstanceID id;
		int type;
		int3 pos;
		double strength;
		double army;
		double reach;
		int age;
	};
	std::vector<Runner> runners;
	double biggest = 0;
	for(const auto & [type, seen] : enemySightings)
		if(today - seen.day <= 21)
			biggest = std::max(biggest, seen.army);
	for(const auto & [id, object] : known)
	{
		if(object.type != Obj::HERO || !isEnemy(object.owner) || !object.army)
			continue;
		const int age = today - object.lastSeenDay;
		if(age > params.raceMemory)
			continue;
		if(auto beaten = defeatedDay.find(object.subtype.getNum()); beaten != defeatedDay.end() && beaten->second >= object.lastSeenDay && !object.visibleNow)
			continue;
		const double army = observedDanger(object);
		runners.push_back({id, object.subtype.getNum(), object.visitablePos, army * heroFactor(object), army, reachEstimate(object, true), age});
		biggest = std::max(biggest, army);
	}
	// (raceTrack) an army we have lost sight of: from where we saw it last, at the pace it has shown
	if(params.raceTrack)
	{
		std::set<int> listed;
		for(const Runner & r : runners)
			listed.insert(r.type);
		for(const auto & [type, seen] : enemySightings)
		{
			const int age = today - seen.day;
			if(age <= 0 || age > params.raceMemory || listed.count(type) || seen.pos.x < 0 || seen.strength <= 0)
				continue;
			if(auto beaten = defeatedDay.find(type); beaten != defeatedDay.end() && beaten->second >= seen.day)
				continue;
			double reach = 28.0;
			if(auto learned = learnedReach.find(type); learned != learnedReach.end())
				reach = std::max(reach, learned->second);
			runners.push_back({ObjectInstanceID(-1000 - type), type, seen.pos, seen.strength, seen.army > 0 ? seen.army : seen.strength / 1.5, reach, age});
			biggest = std::max(biggest, seen.army);
		}
	}
	const double own = leader ? fieldStrength(leader) : 0.0;
	const double edge = heroEdgeNow();
	for(const auto * town : towns)
	{
		const double local = townLocal(town);
		TownRace race;
		race.town = town->id;
		race.local = local;
		for(const Runner & r : runners)
		{
			if(r.strength <= local || r.strength < 0.7 * race.threat)
				continue;
			const double tiles = enemyDistance(r.id, r.pos, r.strength, town->visitablePos(), (params.raceHorizon + r.age + 0.5) * r.reach);
			if(!std::isfinite(tiles))
				continue;
			const double days = std::max(0.0, tiles / std::max(8.0, r.reach) - r.age);
			if(days > params.raceHorizon)
				continue;
			if(r.strength > race.threat)
			{
				// the strongest that comes; of two of about the same strength the one that is here first
				if(race.threat < 0.7 * r.strength)
					race.arrival = days;
				race.threat = r.strength;
				race.enemy = r.id;
				race.enemyType = r.type;
				race.age = r.age;
				race.mainArmy = r.army >= params.raceMainShare * biggest || (own > 0 && r.strength >= 0.5 * own);
			}
			race.arrival = std::min(race.arrival, days);
		}
		if(race.threat <= 0)
			continue;
		for(const auto & [guard, post] : townGuards)
			race.guarded = race.guarded || (post.first == town->id && ownHero(guard) != nullptr);
		if(!race.mainArmy)
			race.plan = 1;
		else if(leader && own >= edge * race.threat)
			race.plan = 2;
		else if(leader && own * defenceWalls(town) >= race.threat)
			race.plan = 3;
		else
			race.plan = 4;
		races.push_back(race);
		if(raceLogged.insert({today, town->id.getNum()}).second)
		{
			static const char * plans[] = {"-", "the town's own means", "the main hero meets it", "the main hero behind the walls", "cannot be held"};
			const HeroTypeID type(race.enemyType);
			logAi->info("FairAI %s day %d: race for %s: %s (%.0f, %s%s) can be there in %.1f days; the town puts up %.0f, the main hero %.0f - %s%s",
				me.toString(), today, town->getNameTranslated(), type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?"),
				race.threat, race.mainArmy ? "main army" : "raider", race.age > 0 ? boost::str(boost::format(", out of sight for %d day(s)") % race.age) : std::string(),
				race.arrival, local, own, plans[race.plan], race.guarded ? " (a guard of ours in the town)" : "");
		}
	}
	// The last town: without it the game is over in seven days. While an army about as strong as our
	// main hero's (0.77 of it or more) has been seen in the last ten days - wherever - the main hero
	// keeps within a day of the town, behind whose walls it holds; it is in the town when that army
	// can be there by tomorrow (the race above). (Job 043, game 16: the main hero left its last town
	// for a few objects the day the rule for an outmatched hero let go of it, and the town fell.)
	if(params.raceLastTown && leader && towns.size() == 1 && townsPeak >= 2 && races.empty())
	{
		const CGTownInstance * town = towns.front();
		double worst = 0;
		int worstType = -1;
		for(const auto & [type, seen] : enemySightings)
		{
			if(today - seen.day > 10 || seen.strength < 0.77 * own || seen.strength <= worst)
				continue;
			if(auto beaten = defeatedDay.find(type); beaten != defeatedDay.end() && beaten->second >= seen.day)
				continue;
			worst = seen.strength;
			worstType = type;
		}
		if(worst > townLocal(town) && own * defenceWalls(town) >= worst)
		{
			TownRace race;
			race.town = town->id;
			race.enemyType = worstType;
			race.threat = worst;
			race.arrival = 2.0;
			race.local = townLocal(town);
			race.mainArmy = true;
			race.plan = 3;
			races.push_back(race);
			if(raceLogged.insert({today, town->id.getNum()}).second)
			{
				const HeroTypeID type(worstType);
				logAi->info("FairAI %s day %d: race for %s, our last town: %s (%.0f) was seen in the last ten days; the main hero %.0f keeps within a day of it",
					me.toString(), today, town->getNameTranslated(), type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?"), worst, own);
			}
		}
	}
	// (raceBind) The days a race has held the main hero at home in a row: behind the walls, or to meet
	// an army it does not outweigh by raceFree. After raceBindDays of them without the enemy coming it
	// goes out for raceBindRest days, then the count starts again. Not with one town left (lastStand).
	if(params.raceBind && leader)
	{
		const TownRace * holding = nullptr;
		for(const TownRace & race : races)
			if(race.plan == 3 || (race.plan == 2 && own < params.raceFree * race.threat))
				holding = &race;
		if(towns.size() < 2 && bindFreeUntil >= today)
		{
			bindFreeUntil = today - 1;
			logAi->info("FairAI %s day %d: %s is down to one town - the days out are over", me.toString(), today, leader->getNameTranslated());
		}
		if(holding)
		{
			if(bindLastDay < today - 1)
				bindSince = today;
			bindLastDay = today;
			if(today > bindFreeUntil)
			{
				// (the days out do not count: after them the hold starts anew)
				bindSince = std::max(bindSince, bindFreeUntil + 1);
				const int held = today - bindSince;
				if(held >= params.raceBindDays && towns.size() >= 2)
				{
					bindFreeUntil = today + static_cast<int>(std::lround(params.raceBindRest)) - 1;
					const auto * town = ownTownById(holding->town);
					const HeroTypeID type(holding->enemyType);
					logAi->info("FairAI %s day %d: the race for %s has held %s at home for %d days and %s (%.0f against our %.0f) has not come - it goes out until day %d",
						me.toString(), today, town ? town->getNameTranslated() : std::string("?"), leader->getNameTranslated(), held,
						type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("the enemy's army"), holding->threat, own, bindFreeUntil);
				}
			}
		}
	}
}

bool AdventureAI::bindFree() const
{
	return params.raceBind && today <= bindFreeUntil;
}

bool AdventureAI::nearHome(const int3 & tile)
{
	// (homeFirst) within a day's march of one of our towns, over the land we know
	if(homeNearDay != today)
	{
		homeNearDay = today;
		const int3 size = cb->getMapSize();
		homeNear.assign(static_cast<size_t>(size.x) * size.y * size.z, 0);
		const CGHeroInstance * leader = ownHero(mainHero);
		const double dayTiles = std::max(12.0, (leader ? leader->movementPointsLimit(true) : 1500) / 100.0);
		for(const auto * town : perception.ownTowns())
		{
			ReachMap reach;
			computeReach(reach, town->visitablePos(), 1e18, dayTiles);
			for(size_t i = 0; i < reach.tiles.size() && i < homeNear.size(); ++i)
				if(reach.tiles[i] >= 0 && reach.tiles[i] <= dayTiles)
					homeNear[i] = 1;
		}
	}
	const int3 size = cb->getMapSize();
	if(tile.x < 0 || tile.y < 0 || tile.z < 0 || tile.x >= size.x || tile.y >= size.y || tile.z >= size.z)
		return false;
	const size_t i = (static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x;
	return i < homeNear.size() && homeNear[i];
}

void AdventureAI::planHomeRing()
{
	// (homeRing) the land within homeRingDays of march of our towns, over the land we know (unseen
	// land counts as open: that is the land to look at), guards left out of the way
	homeTilesDay = today;
	const int3 size = cb->getMapSize();
	homeTiles.assign(static_cast<size_t>(size.x) * size.y * size.z, 0);
	homeUnseen = 0;
	const CGHeroInstance * leader = ownHero(mainHero);
	const double dayTiles = std::max(12.0, (leader ? leader->movementPointsLimit(true) : 1500) / 100.0);
	const double maxTiles = params.homeRingDays * dayTiles;
	for(const auto * town : perception.ownTowns())
	{
		ReachMap reach;
		computeReach(reach, town->visitablePos(), 1e18, maxTiles);
		for(size_t i = 0; i < reach.tiles.size() && i < homeTiles.size(); ++i)
			if(reach.tiles[i] >= 0 && reach.tiles[i] <= maxTiles)
				homeTiles[i] = 1;
	}
	int inside = 0;
	for(int z = 0; z < size.z; ++z)
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
			{
				const size_t i = (static_cast<size_t>(z) * size.y + y) * size.x + x;
				if(!homeTiles[i])
					continue;
				++inside;
				homeUnseen += cb->isVisible(int3(x, y, z)) ? 0 : 1;
			}
	if(today % 7 == 1 || today <= 2)
		logAi->info("FairAI %s day %d: home ring - %d tiles within %.0f days of our towns, %d of them unseen", me.toString(), today, inside, params.homeRingDays, homeUnseen);
}

bool AdventureAI::inHomeRing(const int3 & tile) const
{
	if(!params.homeRing || homeTilesDay != today || homeTiles.empty())
		return false;
	const int3 size = cb->getMapSize();
	if(!cb->isInTheMap(tile))
		return false;
	return homeTiles[(static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x] != 0;
}

bool AdventureAI::portalTo(const CGHeroInstance * hero, const CGTownInstance * town, const int3 & from, bool now) const
{
	// (townPortal) by the rules of the spell as the game holds them: spell points, movement points,
	// no hero of ours in the gate; without the choice of the town (below Advanced Earth Magic) it
	// leads to the town nearest to the hero, whatever level that is on
	if(!(params.townPortal || params.islandRule) || !hero || !town || !hero->hasSpellbook())
		return false;
	// aboard a boat the game refuses the spell (a town on land cannot be entered from the water): the owner's
	// game of 6.12.2026 - 151 casts that did not take the hero anywhere
	if(now && hero->inBoat())
		return false;
	const SpellID id = SpellID::TOWN_PORTAL;
	const CSpell * spell = id.toSpell();
	// (artSwap) cast from a scroll or a tome as well - one the hero wears, or one in its backpack it puts on to cast
	if(!spell)
		return false;
	const bool known = hero->spellbookContainsSpell(id) && hero->canCastThisSpell(spell);
	const bool byArtifact = params.artSwap && (hero->canCastThisSpell(spell) || backpackGrants(hero, id));
	if(!(known || byArtifact) || hero->mana < hero->getSpellCost(spell))
		return false;
	const auto * effect = spell->getAdventureMechanics().getEffectAs<TownPortalEffect>(hero);
	if(!effect)
		return false;
	// (islandRule) the owner's rule speaks of the spell with the choice of the town only
	if(!params.townPortal && !effect->townSelectionAllowed())
		return false;
	if((now ? static_cast<int>(hero->movementPointsRemaining()) : hero->movementPointsLimit(true)) < effect->getMovementPointsRequired())
		return false;
	if(now && town->getVisitingHero() && town->getVisitingHero() != hero)
		return false;
	if(!effect->townSelectionAllowed())
	{
		const CGTownInstance * nearest = nullptr;
		int best = std::numeric_limits<int>::max();
		for(const auto * other : perception.ownTowns())
		{
			const int d = other->visitablePos().dist2dSQ(from);
			if(d < best)
			{
				best = d;
				nearest = other;
			}
		}
		if(nearest != town)
			return false;
	}
	return true;
}

void AdventureAI::guardTowns()
{
	// (townGuards) A raider - an army that beats what a town holds, but not the enemy's main army - is
	// the town's own business: a hero of ours in the town leads its troops behind the walls (a hero's
	// attack and defence, its spells, the towers), what is for sale is bought, and it stays while the
	// raider is about. It goes out against the raider as soon as it is the stronger (collectTargets).
	// Only where that holds the town: gold thrown into a garrison that falls is lost twice.
	if(!params.townGuards)
		return;
	for(auto it = townGuards.begin(); it != townGuards.end();)
	{
		const auto * town = ownTownById(it->second.first);
		if(!ownHero(it->first) || !town || town->tempOwner != me || today - it->second.second > 2)
		{
			if(const auto * hero = ownHero(it->first))
				logAi->info("FairAI %s day %d: %s guards no longer", me.toString(), today, hero->getNameTranslated());
			it = townGuards.erase(it);
		}
		else
			++it;
	}
	const CGHeroInstance * leader = ownHero(mainHero);
	for(TownRace & race : races)
	{
		if(race.plan != 1)
			continue;
		const auto * town = ownTownById(race.town);
		if(!town || town->tempOwner != me)
			continue;
		const CGHeroInstance * guard = nullptr;
		for(auto & [id, post] : townGuards)
		{
			if(post.first == town->id)
			{
				post.second = today;
				guard = ownHero(id);
			}
		}
		const auto free = [&](const CGHeroInstance * h)
		{
			return h && h->tempOwner == me && h != leader && !townGuards.count(h->id) && !isWarden(h) && !chainLinkOf(h->id) && !secondLeaders.count(h->id);
		};
		double garrison = 0;
		for(const auto & slot : town->Slots())
			garrison += stackValue(slot.second.get());
		const double walls = defenceWalls(town);
		const int64_t gold = spendable()[GameResID::GOLD];
		bool hired = false;
		if(!guard)
		{
			// a hero of ours that stands in the town
			if(free(town->getGarrisonHero()))
				guard = town->getGarrisonHero();
			else if(free(town->getVisitingHero()))
				guard = town->getVisitingHero();
			// ... or is there today (the one that brings most)
			if(!guard && !town->getVisitingHero())
			{
				double bestWorth = -1;
				for(const auto * h : perception.ownHeroes())
				{
					if(!free(h) || h->visitablePos().z != town->visitablePos().z || h->visitablePos().dist2d(town->visitablePos()) > 24)
						continue;
					const CGTownInstance * inside = h->getVisitedTown();
					if(h->isGarrisoned() && inside && inside->getVisitingHero())
						continue;
					auto way = computePaths(h, false);
					const CGPathNode * node = way ? way->getPathInfo(town->visitablePos()) : nullptr;
					if(!node || !node->reachable() || node->turns > 0)
						continue;
					const double worth = static_cast<double>(h->getArmyStrength()) + 3000.0 * h->level;
					if(worth > bestWorth)
					{
						bestWorth = worth;
						guard = h;
					}
				}
			}
			// with what it leads and what the town sells: does the town stand, behind its walls?
			if(guard)
			{
				const double holds = (garrison + static_cast<double>(guard->getArmyStrength()) + static_cast<double>(recruitableValue(town, gold))) * walls * guard->getFightingStrength();
				if(holds < 0.8 * race.threat)
					guard = nullptr;
			}
			// ... or one hired in the tavern here
			if(!guard && !town->getVisitingHero() && town->hasBuilt(BuildingID::TAVERN) && static_cast<int>(perception.ownHeroes().size()) < params.maxHeroes
				&& gold >= GameConstants::HERO_GOLD_COST)
			{
				const CGHeroInstance * best = nullptr;
				for(const auto * candidate : cb->getAvailableHeroes(town))
				{
					if(!best || candidate->level > best->level || (candidate->level == best->level && candidate->getTotalStrength() > best->getTotalStrength()))
						best = candidate;
				}
				if(best)
				{
					const double holds = (garrison + static_cast<double>(best->getArmyStrength()) + static_cast<double>(recruitableValue(town, gold - GameConstants::HERO_GOLD_COST)))
						* walls * best->getFightingStrength();
					if(holds >= 0.8 * race.threat)
					{
						logAi->info("FairAI %s day %d: hiring %s (level %d) in %s to hold it against a raider", me.toString(), today,
							best->getNameTranslated(), static_cast<int>(best->level), town->getNameTranslated());
						cb->recruitHero(town, best);
						gateway.waitTillFree();
						perception.refresh();
						if(const auto * now = town->getVisitingHero(); now && now->tempOwner == me && now != leader)
						{
							guard = now;
							hired = true;
						}
					}
				}
			}
			if(!guard)
				continue; // nothing of ours holds it: the main hero, if its way is short (collectTargets)
			townGuards[guard->id] = {town->id, today};
			const HeroTypeID type(race.enemyType);
			logAi->info("FairAI %s day %d: guard for %s: %s (level %d, army %.0f%s) against %s (%.0f, there in %.1f days)", me.toString(), today, town->getNameTranslated(),
				guard->getNameTranslated(), static_cast<int>(guard->level), static_cast<double>(guard->getArmyStrength()), hired ? ", hired for it" : "",
				type.toHeroType() ? type.toHeroType()->getNameTranslated() : std::string("?"), race.threat, race.arrival);
		}
		race.guarded = true;
		// in the town: a spell book, the garrison under its command, what is for sale
		const ObjectInstanceID guardId = guard->id;
		if(guard->getVisitedTown() == town)
		{
			if(!guard->hasSpellbook() && town->hasBuilt(BuildingID::MAGES_GUILD_1) && spendable()[GameResID::GOLD] >= 500)
			{
				cb->buyArtifact(guard, ArtifactID::SPELLBOOK);
				gateway.waitTillFree();
			}
			guard = ownHero(guardId);
			if(guard && !guard->isGarrisoned() && !town->getGarrisonHero() && guard->canBeMergedWith(*town))
			{
				swapGarrison(town);
				gateway.waitTillFree();
			}
			recruitInTown(town, town->getUpperArmy(), 0);
			gateway.waitTillFree();
			perception.refresh();
		}
	}
}

bool AdventureAI::castPortal(const CGHeroInstance * hero, const CGTownInstance * town, const char * why)
{
	if(!portalTo(hero, town, hero->visitablePos(), true))
		return false;
	const ObjectInstanceID heroId = hero->id;
	const int3 gate = town->visitablePos();
	if(params.artSwap && !hero->canCastThisSpell(SpellID(SpellID::TOWN_PORTAL).toSpell()))
	{
		if(!wearSpellSource(hero, SpellID::TOWN_PORTAL))
			return false;
		hero = ownHero(heroId);
		if(!hero || !portalTo(hero, town, hero->visitablePos(), true))
			return false;
	}
	logAi->info("FairAI %s day %d: %s casts Town Portal to %s (%s)", me.toString(), today, hero->getNameTranslated(), town->getNameTranslated(), why);
	cb->castSpell(hero, SpellID::TOWN_PORTAL, gate);
	gateway.waitTillFree();
	perception.refresh();
	const CGHeroInstance * after = ownHero(heroId);
	const bool there = after && after->visitablePos() == gate;
	if(!there)
		logAi->warn("FairAI %s: the Town Portal did not take the hero to %s", me.toString(), town->getNameTranslated());
	return there;
}

int64_t AdventureAI::sellableGold(const ResourceSet & keep) const
{
	const IMarket * market = resourceMarket();
	if(!market)
		return 0;
	int64_t possible = 0;
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		const int surplus = res == GameResID::GOLD ? 0 : static_cast<int>(spendable()[res]) - keep[res];
		int give = 0;
		int get = 0;
		if(surplus > 0 && market->getOffer(res, GameResID::GOLD, give, get, EMarketMode::RESOURCE_RESOURCE) && give > 0 && get > 0)
			possible += static_cast<int64_t>(surplus / give) * get;
	}
	return possible;
}

int AdventureAI::threatPlan(const CGTownInstance * town) const
{
	if(!params.threatSpend)
		return 0;
	double holds = 0;
	const double threat = townThreat(town, &holds);
	if(threat <= 0)
		return 0;
	if(params.threatSpend < 2)
		return 2; // level 1: whenever a stronger hero is about - everything into the troops, resources sold for them
	// (threatSpend 2) Only where it can decide something. The enemy attacks towns it clearly outweighs:
	// a town that stands at threatSpendHold of what comes is mostly left alone by a computer player,
	// and costs a human dearly. Three cases:
	//  - the town stands there already: troops are bought from the gold at hand, nothing is sold
	//  - what waits here for sale lifts it there: every gold piece into those troops, and resources
	//    are sold if the gold at hand does not reach
	//  - not even that is enough: nothing special. Gold and resources thrown into a garrison that
	//    falls are lost twice (the troops die, and the town's buildings were not built); what is for
	//    sale is still bought when the enemy stands before the town (defendTowns).
	const double walls = defenceWalls(town);
	const double bar = params.threatSpendHold * threat;
	if(holds >= bar)
		return 1;
	ResourceSet keep;
	for(const auto & entry : town->creatures)
	{
		if(entry.first == 0 || entry.second.empty())
			continue;
		const CCreature * type = entry.second.back().toCreature();
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			if(res != GameResID::GOLD)
				keep[res] += static_cast<int>(entry.first) * type->getRecruitCost(res);
	}
	const int64_t gold = spendable()[GameResID::GOLD];
	if(holds + static_cast<double>(recruitableValue(town, gold)) * walls >= bar)
		return 1;
	if(holds + static_cast<double>(recruitableValue(town, gold + sellableGold(keep))) * walls >= bar)
		return 2;
	return 0;
}

bool AdventureAI::buyResourcesFor(const CGTownInstance * town, const ResourceSet & cost, bool forEarmark, const ResourceSet * keep)
{
	// any own town with a marketplace will do
	const IMarket * market = nullptr;
	for(const auto * t : perception.ownTowns())
	{
		if(t->hasBuiltResourceMarketplace())
		{
			market = cb->getMarket(t->id);
			if(market)
				break;
		}
	}
	if(!market)
		return false;

	ResourceSet have = forEarmark ? cb->getResourceAmount() : spendable();
	if(params.sellSurplus && keep)
	{
		// resources piling up beyond what our next buildings need pay for the ones that are missing
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
		{
			if(res == GameResID::GOLD)
				continue;
			int missing = cost[res] - have[res];
			for(GameResID source : LIBRARY->resourceTypeHandler->getAllObjects())
			{
				if(missing <= 0)
					break;
				if(source == GameResID::GOLD || source == res)
					continue;
				const int surplus = have[source] - (*keep)[source] - cost[source];
				int give = 0;
				int get = 0;
				if(surplus <= 0 || !market->getOffer(source, res, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0)
					continue;
				const int lots = std::min((missing + get - 1) / get, surplus / give);
				if(lots <= 0)
					continue;
				logAi->info("FairAI %s day %d: trading %d %s for %d %s", me.toString(), today, lots * give, source.toResource()->getJsonKey(),
					lots * get, res.toResource()->getJsonKey());
				cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, source, res, lots * give);
				gateway.waitTillFree();
				missing -= lots * get;
				// what is given away is gone for the next resource we lack (the same six gems were offered
				// for wood and again for ore; the server turned the second deal down)
				have[source] -= lots * give;
				have[res] += lots * get;
			}
		}
		have = forEarmark ? cb->getResourceAmount() : spendable();
		if(have.canAfford(cost))
			return true;
	}
	// plan the purchase first: everything must be affordable with gold alone
	int64_t goldNeeded = cost[GameResID::GOLD];
	std::vector<std::pair<GameResID, int>> purchases;
	for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		if(res == GameResID::GOLD)
			continue;
		int missing = cost[res] - have[res];
		if(missing <= 0)
			continue;
		int give = 0;
		int get = 0;
		if(!market->getOffer(GameResID::GOLD, res, give, get, EMarketMode::RESOURCE_RESOURCE) || give <= 0 || get <= 0)
			return false;
		int lots = (missing + get - 1) / get;
		goldNeeded += static_cast<int64_t>(lots) * give;
		purchases.emplace_back(res, lots * give);
	}
	const int64_t reserve = forEarmark ? 0 : 1000;
	if(purchases.empty() || goldNeeded + reserve > have[GameResID::GOLD])
		return false;
	if(params.tradeRule && goldNeeded - cost[GameResID::GOLD] > tradableGold())
		return false; // (tradeRule) gold is traded only beyond tradeGoldWeeks of every creature of a week
	for(const auto & [res, gold] : purchases)
	{
		logAi->info("FairAI %s day %d: buying %s for %d gold", me.toString(), today, res.toResource()->getJsonKey(), gold);
		cb->trade(market->getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, GameResID(GameResID::GOLD), res, gold);
	}
	return (forEarmark ? cb->getResourceAmount() : spendable()).canAfford(cost);
}

// ======================================================================= (capitalRule) capital and secondary towns

double AdventureAI::townDevelopment(const CGTownInstance * town) const
{
	double total = 0;
	const CTown * info = town->getTown();
	for(const auto & building : town->getBuildings())
	{
		auto it = info->buildings.find(building);
		if(it == info->buildings.end())
			continue;
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			total += it->second->resources[res] * resourceValue(res);
	}
	return total;
}

bool AdventureAI::seventhLevelPossible(const CGTownInstance * town) const
{
	const CTown * info = town->getTown();
	if(info->creatures.size() < 7)
		return false;
	const BuildingID dwelling = BuildingID::getDwellingFromLevel(6, 0);
	if(!info->buildings.count(dwelling))
		return false;
	if(town->hasBuilt(dwelling))
		return true;
	const EBuildingState state = cb->canBuildStructure(town, dwelling);
	return state != EBuildingState::FORBIDDEN && state != EBuildingState::BUILDING_ERROR && state != EBuildingState::TOWN_NOT_OWNED;
}

double AdventureAI::factionArmyWorth(const CGTownInstance * town) const
{
	// a week of the faction's creatures, the best form of each level
	double worth = 0;
	for(const auto & level : town->getTown()->creatures)
	{
		if(level.empty())
			continue;
		const CCreature * best = level.back().toCreature();
		worth += best->getGrowth() * best->getAIValue();
	}
	return worth;
}

bool AdventureAI::capitalComplete(const CGTownInstance * capital) const
{
	// the Capitol (or one of our other towns holds it, or the map forbids it) and a dwelling of the seventh level
	bool capitol = capital->hasBuilt(BuildingID::CAPITOL);
	if(!capitol)
	{
		const EBuildingState state = cb->canBuildStructure(capital, BuildingID::CAPITOL);
		capitol = state == EBuildingState::HAVE_CAPITAL || state == EBuildingState::FORBIDDEN || state == EBuildingState::BUILDING_ERROR
			|| !capital->getTown()->buildings.count(BuildingID::CAPITOL);
	}
	const bool seventh = !seventhLevelPossible(capital) || capital->hasBuilt(BuildingID::getDwellingFromLevel(6, 0));
	return capitol && seventh;
}

ResourceSet AdventureAI::capitalNeed(const CGTownInstance * capital) const
{
	const BuildingID dwelling = BuildingID::getDwellingFromLevel(6, 0);
	if(!seventhLevelPossible(capital) || capital->hasBuilt(dwelling))
		return ResourceSet();
	return missingChainCost(capital, dwelling);
}

void AdventureAI::chooseCapital()
{
	// (capitalRule) owner's rule of 7.12.2026: with more than one town one is the capital, the others are
	// secondary towns. The capital is the town we started with - unless it cannot have a dwelling of the
	// seventh level and another town can, another town is clearly further built, or we hold more towns of
	// another faction whose creatures are worth more. While the capital is the enemy's, the best of the
	// others stands in; once it is ours again the choice is made anew.
	const auto towns = perception.ownTowns();
	if(towns.empty())
	{
		capitalTown = ObjectInstanceID();
		return;
	}
	if(!startTown.hasValue())
	{
		// the first town: ours since the start (a game loaded later: the one built up most)
		const CGTownInstance * first = nullptr;
		for(const auto * town : towns)
		{
			const auto gained = townGainedDay.find(town->id);
			const bool original = gained != townGainedDay.end() && gained->second <= -1000;
			if(original && !first)
				first = town;
		}
		if(!first)
			for(const auto * town : towns)
				if(!first || townDevelopment(town) > townDevelopment(first))
					first = town;
		startTown = first->id;
	}
	std::map<FactionID, int> factions;
	for(const auto * town : towns)
		++factions[town->getFactionID()];
	const ObjectInstanceID before = capitalTown;
	const auto * start = ownTownById(startTown);
	const CGTownInstance * best = start;
	std::string why = "the town we started with";
	if(!start)
	{
		// the start town is lost: the best built of the others, the old stand-in first
		why = "stands in for the town we started with";
		const auto * old = ownTownById(capitalTown);
		best = old;
		for(const auto * town : towns)
			if(!best || townDevelopment(town) > 1.3 * townDevelopment(best))
				best = town;
	}
	else
	{
		const double startBuilt = townDevelopment(start);
		const bool startSeventh = seventhLevelPossible(start);
		const int startFaction = factions[start->getFactionID()];
		const double startArmy = factionArmyWorth(start);
		const CGTownInstance * other = nullptr;
		std::string otherWhy;
		for(const auto * town : towns)
		{
			if(town == start)
				continue;
			const double built = townDevelopment(town);
			std::string because;
			if(!startSeventh && seventhLevelPossible(town))
				because = "the town we started with cannot have a dwelling of the seventh level";
			else if(built > 1.5 * startBuilt + 5000)
				because = "it is clearly further built";
			else if(factions[town->getFactionID()] > startFaction && factionArmyWorth(town) > startArmy && seventhLevelPossible(town))
				because = "we hold more towns of its faction, and their creatures are worth more";
			if(because.empty())
				continue;
			if(!other || built > townDevelopment(other))
			{
				other = town;
				otherWhy = because;
			}
		}
		if(other)
		{
			// the capital changes for good reasons only: a stand-in chosen once keeps the place while they hold
			best = other;
			why = otherWhy;
			if(const auto * old = ownTownById(capitalTown); old && old != start && old != other)
			{
				const double oldBuilt = townDevelopment(old);
				if(oldBuilt * 1.3 >= townDevelopment(other))
					best = old;
			}
		}
	}
	capitalTown = best ? best->id : ObjectInstanceID();
	if(best && (capitalTown != before || capitalLogDay < 0))
	{
		capitalLogDay = today;
		logAi->info("FairAI %s day %d: the capital is %s (%s)%s", me.toString(), today, best->getNameTranslated(), why,
			towns.size() > 1 ? "" : " - no secondary towns yet");
	}
}

void AdventureAI::manageTowns(bool endOfTurn)
{
	tradeSurplus(); // (tradeRule) once a day, before anything is built or bought
	if(params.capitalRule)
		chooseCapital();

	// (firstShooter) the town nearest to its faction's first shooters (fewest buildings missing; the
	// first of our towns when equal) builds them first - until one of our towns has them
	firstShooterTown = ObjectInstanceID();
	if(params.firstShooter)
	{
		int fewest = 1000;
		bool done = false;
		for(const auto * town : perception.ownTowns())
		{
			const BuildingID goal = firstShooterGoal(town);
			if(goal == BuildingID::NONE)
				continue;
			if(town->hasBuilt(goal))
			{
				done = true;
				break;
			}
			const int steps = nextStepTo(town, goal).second;
			if(steps < fewest)
			{
				fewest = steps;
				firstShooterTown = town->id;
			}
		}
		if(done)
			firstShooterTown = ObjectInstanceID();
	}
	auto buildOrder = perception.ownTowns();
	if(params.capitalRule && capitalTown.hasValue())
	{
		// (capitalRule) secondary towns come after the capital
		std::stable_partition(buildOrder.begin(), buildOrder.end(), [this](const CGTownInstance * town) { return town->id == capitalTown; });
	}
	for(const auto * town : buildOrder)
	{
		gateway.checkInterruption();
		updateEconomy();
		buildInTown(town);
		// troops in the garrison defend the town and wait for the main hero
		int64_t reserve = economy.rho > 1.5 ? 0 : 1000;
		if(const int plan = threatPlan(town); plan > 0)
		{
			// (threatSpend) the enemy is coming: every gold piece into the troops that wait here, and
			// wood, ore and the rest are sold for them (they are no use to a town that falls).
			// (Level 2: only where that can make the town hold, and resources are sold only if the gold
			// at hand does not reach - see threatPlan)
			reserve = 0;
			int64_t waiting = 0;
			ResourceSet keep;
			for(const auto & entry : town->creatures)
			{
				if(entry.first == 0 || entry.second.empty())
					continue;
				const CCreature * type = entry.second.back().toCreature();
				waiting += static_cast<int64_t>(entry.first) * type->getRecruitCost(GameResID::GOLD);
				for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
					if(res != GameResID::GOLD)
						keep[res] += static_cast<int>(entry.first) * type->getRecruitCost(res);
			}
			const int64_t lack = waiting - static_cast<int64_t>(spendable()[GameResID::GOLD]);
			if(lack > 0 && plan >= 2)
				sellForGold(lack, keep, false);
		}
		recruitInTown(town, town->getUpperArmy(), reserve);
		if(params.towerGuard && endOfTurn && town->fortLevel() >= CGTownInstance::CITADEL && town->getUpperArmy()->stacksCount() == 0)
		{
			// (towerGuard) nothing stands in a town with towers: the cheapest creature for sale is bought,
			// whatever the gold is put aside for
			for(size_t level = 0; level < town->creatures.size(); ++level)
			{
				const auto & entry = town->creatures[level];
				if(entry.first == 0 || entry.second.empty())
					continue;
				const CreatureID creature = entry.second.back();
				if(!cb->getResourceAmount().canAfford(creature.toCreature()->getFullRecruitCost()))
					continue;
				logAi->info("FairAI %s day %d: one %s is bought for the towers of %s", me.toString(), today, creature.toCreature()->getJsonKey(), town->getNameTranslated());
				cb->recruitCreatures(town, town->getUpperArmy(), creature, 1, static_cast<int>(level));
				gateway.waitTillFree();
				if(statsFile)
					stats[phaseOf(today)]["towerGuard"] += 1;
				break;
			}
		}
		if(params.spareStock)
		{
			// (spareStock) what the garrison has no slot for: the hero in the gate buys it, or one is hired for it
			double blocked = 0;
			int64_t blockedGold = 0;
			for(const auto & entry : town->creatures)
			{
				if(entry.first == 0 || entry.second.empty())
					continue;
				const CCreature * type = entry.second.back().toCreature();
				if(type && !town->getUpperArmy()->getSlotFor(type->getId()).validSlot())
				{
					blocked += static_cast<double>(entry.first) * type->getAIValue();
					blockedGold += static_cast<int64_t>(entry.first) * type->getRecruitCost(GameResID::GOLD);
				}
			}
			const CGHeroInstance * visitor = town->getVisitingHero();
			if(blocked > 0 && visitor && visitor->tempOwner == me && visitor->id != mainHero && !(supply && supply->courier == visitor->id))
				recruitInTown(town, visitor, reserve);
			else if(!visitor && endOfTurn && blocked >= params.heavyPartValue && town->hasBuilt(BuildingID::TAVERN)
				&& static_cast<int>(perception.ownHeroes().size()) < params.maxHeroes
				&& spendable()[GameResID::GOLD] >= blockedGold + GameConstants::HERO_GOLD_COST + params.heroGoldReserve)
			{
				const CGHeroInstance * best = nullptr;
				for(const auto * candidate : cb->getAvailableHeroes(town))
				{
					if(!best || candidate->level > best->level || (candidate->level == best->level && candidate->getTotalStrength() > best->getTotalStrength()))
						best = candidate;
				}
				if(best)
				{
					logAi->info("FairAI %s day %d: hiring %s (level %d) in %s for the %.0f troops the garrison has no slot for", me.toString(), today,
						best->getNameTranslated(), static_cast<int>(best->level), town->getNameTranslated(), blocked);
					cb->recruitHero(town, best);
					gateway.waitTillFree();
					if(const auto * hired = town->getVisitingHero(); hired && hired->tempOwner == me)
						recruitInTown(town, hired, reserve);
				}
			}
		}
		if(params.garrisonRoom && endOfTurn && economy.rho > 1.5)
		{
			// gold to spare: the garrison's troops become what the town's dwellings sell now
			upgradeArmy(town->getUpperArmy());
			mergeDuplicates(town->getUpperArmy());
		}
		if(endOfTurn && (logAi->isDebugEnabled() || statsFile))
		{
			// what stays unbought at the end of the day, and what stands in the way
			std::string left;
			int64_t leftGold = 0;
			for(int level = static_cast<int>(town->creatures.size()) - 1; level >= 0; --level)
			{
				const auto & entry = town->creatures[level];
				if(entry.first == 0 || entry.second.empty())
					continue;
				const CCreature * type = entry.second.back().toCreature();
				leftGold += static_cast<int64_t>(entry.first) * type->getRecruitCost(GameResID::GOLD);
				std::string why;
				const ResourceSet available = spendable();
				for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
				{
					const int cost = type->getRecruitCost(res);
					if(cost > 0 && available[res] < cost)
						why += " no " + res.toResource()->getJsonKey();
				}
				const bool noSlot = !town->getUpperArmy()->getSlotFor(type->getId()).validSlot();
				if(statsFile)
					stats[phaseOf(today)][noSlot ? "unboughtNoSlot" : (why.empty() ? "unboughtOther" : "unboughtNoGold")] += static_cast<double>(entry.first) * type->getRecruitCost(GameResID::GOLD);
				if(noSlot)
					why += " no slot";
				left += boost::str(boost::format(" %d %s%s;") % entry.first % type->getJsonKey() % why);
			}
			if(!left.empty() && logAi->isDebugEnabled())
			{
				std::string holds;
				for(const auto & [slot, stack] : town->getUpperArmy()->Slots())
					if(stack && stack->getCreature())
						holds += boost::str(boost::format(" %d %s") % stack->getCount() % stack->getCreature()->getJsonKey());
				logAi->debug("FairAI %s day %d: unbought in %s (%lld gold):%s %s holds:%s", me.toString(), today, town->getNameTranslated(),
					static_cast<long long>(leftGold), left, town->getGarrisonHero() ? town->getGarrisonHero()->getNameTranslated() : std::string("garrison"), holds);
			}
		}
	}
}

void AdventureAI::hireHeroes()
{
	// (secondArmy) Troops enough for a second army wait in a town where no hero of ours stands: one is
	// hired there to lead them (the most experienced on offer) - gold that lies idle anyway.
	if(const double bar = secondArmyBar(); bar > 0 && static_cast<int>(perception.ownHeroes().size()) < params.maxHeroes)
	{
		for(const auto * town : perception.ownTowns())
		{
			if(!town->hasBuilt(BuildingID::TAVERN) || town->getVisitingHero() || town->getGarrisonHero())
				continue;
			if(spendable()[GameResID::GOLD] < GameConstants::HERO_GOLD_COST + params.heroGoldReserve)
				break;
			// the seven best stacks of what stands in the town and what is for sale there
			std::vector<double> stacks;
			for(const auto & slot : town->Slots())
				stacks.push_back(stackValue(slot.second.get()));
			std::sort(stacks.begin(), stacks.end(), std::greater<double>());
			double waiting = static_cast<double>(recruitableValue(town, spendable()[GameResID::GOLD] - GameConstants::HERO_GOLD_COST));
			for(size_t i = 0; i < stacks.size() && i < 7; ++i)
				waiting += stacks[i];
			if(waiting < bar)
				continue;
			const CGHeroInstance * best = nullptr;
			for(const auto * candidate : cb->getAvailableHeroes(town))
			{
				if(!best || candidate->level > best->level || (candidate->level == best->level && candidate->getTotalStrength() > best->getTotalStrength()))
					best = candidate;
			}
			if(!best)
				continue;
			logAi->info("FairAI %s day %d: hiring %s (level %d) in %s to lead the troops waiting there (%.0f; a second army needs %.0f)", me.toString(), today,
				best->getNameTranslated(), static_cast<int>(best->level), town->getNameTranslated(), waiting, bar);
			cb->recruitHero(town, best);
			gateway.waitTillFree();
			if(const auto * hired = town->getVisitingHero(); hired && hired->tempOwner == me)
			{
				// (veterans 2) an experienced hero hired for a second army leads the first if it is the better leader
				const ObjectInstanceID hiredId = hired->id;
				if(params.veterans >= 2 && hired->level >= 6)
					takeCommand(hired, town);
				if(const auto * now = ownHero(hiredId))
					manageTownVisit(now, town);
			}
			break; // one a day
		}
	}
	// (townHeroes) Troops stand in a town without a hero of ours: one is hired to lead them - into the
	// garrison at once, where the town's troops become its army.
	if(params.townHeroes && static_cast<int>(perception.ownHeroes().size()) < params.maxHeroes)
	{
		const CGHeroInstance * leader = ownHero(mainHero);
		const double real = std::max(params.heavyPartValue, params.heavyPartShare * (leader ? static_cast<double>(leader->getArmyStrength()) : 0.0));
		for(const auto * town : perception.ownTowns())
		{
			if(!town->hasBuilt(BuildingID::TAVERN) || town->getVisitingHero() || town->getGarrisonHero())
				continue;
			if(spendable()[GameResID::GOLD] < GameConstants::HERO_GOLD_COST + params.heroGoldReserve)
				break;
			double waiting = 0;
			for(const auto & slot : town->Slots())
				waiting += stackValue(slot.second.get());
			if(waiting < real)
				continue;
			const CGHeroInstance * best = nullptr;
			for(const auto * candidate : cb->getAvailableHeroes(town))
			{
				if(!best || candidate->level > best->level || (candidate->level == best->level && candidate->getTotalStrength() > best->getTotalStrength()))
					best = candidate;
			}
			if(!best)
				continue;
			logAi->info("FairAI %s day %d: hiring %s (level %d) in %s as the hero of the %.0f troops standing there", me.toString(), today,
				best->getNameTranslated(), static_cast<int>(best->level), town->getNameTranslated(), waiting);
			cb->recruitHero(town, best);
			gateway.waitTillFree();
			if(const auto * hired = town->getVisitingHero(); hired && hired->tempOwner == me)
			{
				// (veterans 2) an experienced hero does not sit in a garrison: it leads
				const ObjectInstanceID hiredId = hired->id;
				if(params.veterans >= 2 && hired->level >= 6)
					takeCommand(hired, town);
				hired = ownHero(hiredId);
				if(hired && isMain(hired))
					break;
				if(hired && hired->canBeMergedWith(*town))
				{
					swapGarrison(town);
					gateway.waitTillFree();
				}
				else if(hired)
					pickBestCreatures(hired, town);
			}
			break; // one a day
		}
	}
	// (islandRule) on an expedition one or two scouts for the other islands, by the map's size and what is unseen
	int wanted = (today <= 7 ? params.heroesWeek1 : (today <= 21 ? params.heroesWeek3 : params.heroesLater)) + std::max(params.scouts, expeditionScouts());
	if(economy.rho > 2 && spendable()[GameResID::GOLD] > 8000 && !(params.heroesByWork == 1 && today <= 14))
		wanted += 2;
	if(params.heroesByWork == 1)
	{
		// (heroesByWork) two heroes in the first week; one more only while every secondary hero has work
		// worth heroWorkValue (owner's game of 3.12.2026: five heroes in the first week, four of them
		// chasing things worth 150 to 400 gold from day 5 on)
		if(today <= 7)
			wanted = std::min(wanted, 2);
		int heroes = 0;
		bool busy = true;
		for(const auto * own : perception.ownHeroes())
		{
			++heroes;
			if(isMain(own))
				continue;
			const auto it = workValue.find(own->id);
			busy = busy && it != workValue.end() && it->second.first >= today - 1 && it->second.second >= params.heroWorkValue;
		}
		if(heroes >= 2 && !busy)
			wanted = std::min(wanted, heroes);
	}
	if(params.ownerPlan)
		wanted = 3; // (ownerPlan) the main hero, a scout and a supporting hero
	// (relayChain) the links of the chain come on top of the main hero and the scouts
	if(params.relayChain && chainActive && today > 14)
		wanted = std::max(wanted, 1 + chainNeeded + (today < 22 ? std::max(0, params.scouts) : 0));
	// every lost hero feeds the enemy experience: after a loss only replace the minimum
	if(today - lastHeroLossDay < 7 && (params.heroLossPause || spendable()[GameResID::GOLD] <= 15000))
		wanted = std::min(wanted, 2);
	// (wardens) their places stay free; a town whose second line waits for a hero gets one
	if(params.wardens > 0 && today >= params.wardenFromDay)
	{
		wanted = std::min(wanted, params.maxHeroes - std::max(0, params.wardens - static_cast<int>(wardenHeroes.size())));
		if(wardenCall.hasValue())
			wanted = std::max(wanted, static_cast<int>(perception.ownHeroes().size()) + 1);
	}
	// (sideHeroes) owner's rule of 7.12.2026: a secondary hero for every secondary town, up to four, before troops are
	// bought (in his long game the main hero went alone for hundreds of days); more than that by the rules above
	const int sideWanted = params.sideHeroes ? 1 + std::min(4, std::max(0, static_cast<int>(perception.ownTowns().size()) - 1)) : 0;
	wanted = std::max(wanted, sideWanted);
	wanted = std::min(wanted, params.maxHeroes);
	const int64_t reserve = today <= 2 ? 0 : params.heroGoldReserve;
	// a hero of ours that surrendered waits in the tavern with its whole army - until the week ends
	const int waiting = rehireHero.load();
	const bool rehire = waiting >= 0 && today - rehireDay.load() < 7 && (today - 1) / 7 == (rehireDay.load() - 1) / 7;
	if(waiting >= 0 && !rehire)
		rehireHero = -1;
	// (rehireLeader) our main hero that retreated waits in the tavern until the week ends
	const int fled = fledLeader.load();
	bool leaderWaits = params.rehireLeader && leaderWaitsInTavern();
	if(fled >= 0 && !leaderWaits)
		fledLeader = -1;
	if(leaderWaits)
	{
		// not offered in any tavern of ours from the day after its retreat on: it cannot be got back -
		// then a new main hero leads (owner's word of 4.12.2026)
		bool offered = false;
		for(const auto * town : perception.ownTowns())
			if(town->hasBuilt(BuildingID::TAVERN))
				for(const auto * candidate : cb->getAvailableHeroes(town))
					offered = offered || candidate->getHeroTypeID().getNum() == fled;
		if(!offered && today > fledDay.load())
		{
			logAi->info("FairAI %s day %d: our main hero is in no tavern of ours - a new main hero leads", me.toString(), today);
			fledLeader = -1;
			leaderWaits = false;
		}
	}

	std::vector<const CGTownInstance *> taverns;
	for(const auto * town : perception.ownTowns())
		if(town->hasBuilt(BuildingID::TAVERN))
			taverns.push_back(town);
	// (wardens) the hero for a town's second line is hired in that town, if it has a tavern
	if(wardenCall.hasValue())
		std::stable_sort(taverns.begin(), taverns.end(), [this](const CGTownInstance * a, const CGTownInstance * b) { return a->id == wardenCall && b->id != wardenCall; });
	if(rehire && params.surrender >= 2)
	{
		// (surrender 2) the army we bought free comes back where the enemy is least likely to strike
		// it again tomorrow (the first version hired it back next to the army it had surrendered to)
		std::stable_sort(taverns.begin(), taverns.end(), [this](const CGTownInstance * a, const CGTownInstance * b)
		{
			return threatAt(a->visitablePos()) < threatAt(b->visitablePos());
		});
	}
	else if(params.veterans >= 2 && !taverns.empty())
	{
		// (veterans 2) an experienced hero on offer is hired where most of our troops at home stand:
		// it will lead them
		bool offered = false;
		for(const auto * candidate : cb->getAvailableHeroes(taverns.front()))
			offered = offered || (candidate->level >= 6 && wouldLead(candidate)) || (leaderWaits && candidate->getHeroTypeID().getNum() == fled);
		if(offered)
		{
			auto force = [this](const CGTownInstance * town)
			{
				// (what the hero that leads now carries counts where it stands: the veteran takes it over there)
				double here = static_cast<double>(town->getUpperArmy()->getArmyStrength());
				if(const auto * visitor = town->getVisitingHero(); visitor && visitor->tempOwner == me)
					here += static_cast<double>(visitor->getArmyStrength()) * (isMain(visitor) ? 2.0 : 1.0);
				if(const auto * guard = town->getGarrisonHero(); guard && isMain(guard))
					here += static_cast<double>(guard->getArmyStrength());
				return here;
			};
			std::stable_sort(taverns.begin(), taverns.end(), [&force](const CGTownInstance * a, const CGTownInstance * b)
			{
				return force(a) > force(b);
			});
		}
	}
	for(const auto * town : taverns)
	{
		int heroes = static_cast<int>(perception.ownHeroes().size());
		if(params.townHeroes)
		{
			// (townHeroes) a town's hero is no collector or scout: it does not count against those we want
			for(const auto * own : perception.ownHeroes())
				heroes -= !isMain(own) && own->getVisitedTown() && heavy(own) ? 1 : 0;
		}

		// Who is on offer? Our hero that surrendered (with its army) comes first, then a veteran - a
		// hero of ours that fled, or anybody's fallen hero, with its levels and skills (parameter
		// veterans) -, else the one with the best starting army.
		const CGHeroInstance * best = nullptr;
		bool special = false;
		bool oneStack = false;
		bool leaderBack = false;
		for(const auto * candidate : cb->getAvailableHeroes(town))
		{
			if(rehire && candidate->getHeroTypeID().getNum() == waiting)
			{
				best = candidate;
				special = true;
				break;
			}
			if(leaderWaits && candidate->getHeroTypeID().getNum() == fled)
			{
				best = candidate;
				special = true;
				leaderBack = true;
				break;
			}
			if(params.veterans && candidate->level >= 6 && (params.veterans != 2 || wouldLead(candidate)))
			{
				if(!special || candidate->level > best->level)
					best = candidate;
				special = true;
			}
			else if(!special && params.heroesByWork >= 2 && today <= 7 && candidate->stacksCount() <= 1)
				oneStack = true; // (heroesByWork 2) in the first week a hero is hired for the army it brings (owner's word of 3.12.2026; the tavern shows it on a right click)
			else if(!special && params.heroChoice)
			{
				const bool fighter = !ownHero(mainHero);
				if(!best || tavernHeroValue(candidate, fighter) > tavernHeroValue(best, fighter))
					best = candidate;
			}
			else if(!special && (!best || candidate->getTotalStrength() > best->getTotalStrength()))
				best = candidate;
		}
		if(!best)
		{
			if(oneStack && hireLog != today && heroes < wanted)
				logAi->info("FairAI %s day %d: no hero hired in %s - those on offer bring one stack only", me.toString(), today, town->getNameTranslated());
			if(oneStack && heroes < wanted)
				hireLog = today;
			continue;
		}
		if(special ? heroes >= params.maxHeroes : heroes >= wanted)
			return;
		if(static_cast<int>(perception.ownHeroes().size()) >= params.maxHeroes)
			return; // (with town heroes left out of the count above: never more than the game allows)
		// (rehireLeader) our main hero comes back from all the gold there is
		if(leaderBack ? cb->getResourceAmount(EGameResID::GOLD) < GameConstants::HERO_GOLD_COST
			: spendable()[GameResID::GOLD] < GameConstants::HERO_GOLD_COST + (special || heroes < sideWanted ? 0 : reserve))
			return;

		// our hero stands in the gate: park him in the garrison while hiring, then swap back
		const CGHeroInstance * visitor = town->getVisitingHero();
		bool parked = false;
		if(visitor)
		{
			if(visitor->tempOwner != me || (today > 3 && !special))
				continue;
			if(!town->getGarrisonHero() && visitor->canBeMergedWith(*town))
			{
				swapGarrison(town);
				gateway.waitTillFree();
				if(town->getVisitingHero())
					continue; // swap refused
				parked = true;
			}
			else if((params.surrender >= 2 && rehire && best->getHeroTypeID().getNum() == waiting) || (params.veterans >= 2 && special && best->level >= 6) || leaderBack)
			{
				// (surrender 2) Gate and garrison are both taken (a town's hero and a visitor), or their
				// troops do not fit into one army: the visitor steps out of the gate. The army we paid
				// for waits in the tavern only until the week ends - in the first probe game 66,000
				// gold bought an army of 99,000 free and both our towns were full for the four days left.
				if(!leaveGate(town, int3(-1), best->getNameTranslated()))
					continue;
			}
			else
				continue;
		}

		logAi->info("FairAI %s day %d: hiring %s (level %d) in %s%s", me.toString(), today, best->getNameTranslated(), static_cast<int>(best->level), town->getNameTranslated(),
			leaderBack ? " (our main hero, back from its retreat)" : rehire && best->getHeroTypeID().getNum() == waiting ? " (back from its surrender, with its army)" : (special ? " (a veteran)" : ""));
		const bool back = rehire && best->getHeroTypeID().getNum() == waiting;
		const bool veteran = (params.veterans >= 2 && special && !back && best->level >= 6) || leaderBack;
		if(leaderBack)
			fledLeader = -1;
		const HeroTypeID hiredType = best->getHeroTypeID();
		if(back)
			rehireHero = -1;
		cb->recruitHero(town, best);
		gateway.waitTillFree();
		if(veteran)
		{
			const CGHeroInstance * hired = town->getVisitingHero();
			if(hired && hired->tempOwner == me && hired->getHeroTypeID() == hiredType)
				takeCommand(hired, town, leaderBack);
			if(parked)
			{
				// the hero we moved out of the gate stays in the garrison: the gate is the leader's
				parked = false;
			}
		}

		if(parked)
		{
			const CGHeroInstance * hired = town->getVisitingHero();
			const CGHeroInstance * parkedHero = town->getGarrisonHero();
			if(hired && parkedHero)
			{
				// the main hero takes the new hero's troops, then leaves the garrison again
				if(isMain(parkedHero))
					pickBestCreatures(parkedHero, hired);
				swapGarrison(town);
				gateway.waitTillFree();
			}
		}
	}
}

double AdventureAI::tavernHeroValue(const CGHeroInstance * candidate, bool fighter) const
{
	// All of this is what the tavern shows of a hero: its troops, skills and specialty.
	if(!candidate)
		return 0;
	double value = static_cast<double>(candidate->getArmyStrength()) * params.goldPerArmyValue;
	for(const auto & [skill, level] : candidate->secSkills)
		value += skillValueAs(candidate, skill, level, fighter);
	// what the specialty brings in day by day (350 gold, one of a rare resource), over three weeks
	if(const auto bonuses = candidate->getBonusesOfType(BonusType::GENERATE_RESOURCE))
	{
		for(const auto & bonus : *bonuses)
		{
			if(bonus->source != BonusSource::HERO_SPECIAL)
				continue;
			const GameResID res = bonus->subtype.as<GameResID>();
			value += bonus->val * (res == GameResID::GOLD ? 1.0 : resourceValue(res)) * 21.0;
		}
	}
	// a leader fights with its attack and defence
	if(fighter)
		value += 300.0 * (candidate->getPrimSkillLevel(PrimarySkill::ATTACK) + candidate->getPrimSkillLevel(PrimarySkill::DEFENSE));
	return value;
}

void AdventureAI::buyTavernArmies()
{
	// Gold that cannot buy creatures any more still buys the starting armies of tavern heroes:
	// hire, hand the troops to the garrison, dismiss. Never used while gold is the bottleneck.
	if(!params.tavernArmies || economy.rho < 2.0)
		return;
	const int64_t reserve = 4000 + GameConstants::HERO_GOLD_COST;
	for(const auto * town : perception.ownTowns())
	{
		for(int bought = 0; bought < 2; ++bought)
		{
			gateway.checkInterruption();
			if(spendable()[GameResID::GOLD] < reserve || !town->hasBuilt(BuildingID::TAVERN) || town->getVisitingHero())
				break;
			// the game allows only so many heroes on the map at a time (the server refused the hire: eight are out already)
			if(cb->howManyHeroes(false) >= cb->getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP))
				break;
			// never a veteran: a hero of ours that fled or surrendered waits in the tavern to be hired back, not to be dismissed
			const CGHeroInstance * pick = nullptr;
			for(const auto * candidate : cb->getAvailableHeroes(town))
			{
				if(candidate->level <= 3 && candidate->getHeroTypeID().getNum() != rehireHero.load())
				{
					pick = candidate;
					break;
				}
			}
			if(!pick)
				break;
			std::set<ObjectInstanceID> before;
			for(const auto * h : perception.ownHeroes())
				before.insert(h->id);
			cb->recruitHero(town, pick);
			gateway.waitTillFree();
			const CGHeroInstance * hired = town->getVisitingHero();
			if(!hired || hired->tempOwner != me || before.count(hired->id))
				break;
			pickBestCreatures(town->getUpperArmy(), hired);
			logAi->info("FairAI %s day %d: bought the army of %s in %s", me.toString(), today, hired->getNameTranslated(), town->getNameTranslated());
			cb->dismissHero(hired);
			gateway.waitTillFree();
		}
	}
}

void AdventureAI::defendTowns()
{
	auto known = perception.knownObjects();
	for(const auto * town : perception.ownTowns())
	{
		bool threatened = false;
		for(const auto & [id, object] : known)
		{
			if(object.type == Obj::HERO && object.visibleNow && isEnemy(object.owner)
				&& enemyDistance(id, object.visitablePos, observedDanger(object) * heroFactor(object), town->visitablePos(), 14) < 14)
			{
				threatened = true;
				break;
			}
		}
		if(threatened)
		{
			savingsDay = -100; // (saveFor) the enemy stands before a town: nothing is saved for a building now
			recruitInTown(town, town->getUpperArmy(), 0);
		}
	}
}

// ======================================================================= (islandRule) the work beyond the water

const AdventureAI::IslandView & AdventureAI::homeIsland() const
{
	if(islandView.day == today)
		return islandView;
	islandView.day = today;
	const int3 size = cb->getMapSize();
	// where we began: our first town (before any town, the main hero) - kept for the game
	if(!islandView.anchorTown)
	{
		const auto towns = perception.ownTowns();
		if(!towns.empty())
		{
			islandView.anchor = towns.front()->visitablePos();
			islandView.anchorTown = true;
		}
		else if(const auto * leader = ownHero(mainHero); leader && !leader->inBoat())
			islandView.anchor = leader->visitablePos();
	}
	islandView.island = false;
	islandView.explored = 0;
	islandView.land = 0;
	islandView.unseen = 0;
	islandView.coast = 0;
	islandView.home.assign(static_cast<size_t>(size.x) * size.y, 0);
	if(!islandView.anchor.isValid() || !cb->isInTheMap(islandView.anchor))
		return islandView;
	const int z = islandView.anchor.z;
	auto index = [&size](int x, int y) { return static_cast<size_t>(y) * size.x + x; };
	// what we know of a tile: 1 land, 0 water, -1 never seen (only what our side has seen)
	std::vector<int8_t> kind(static_cast<size_t>(size.x) * size.y, -2);
	auto kindOf = [&](int x, int y) -> int
	{
		int8_t & k = kind[index(x, y)];
		if(k == -2)
		{
			const TerrainTile * tile = cb->getTile(int3(x, y, z), false);
			k = !tile ? -1 : (tile->isWater() ? 0 : 1);
		}
		return k;
	};
	if(kindOf(islandView.anchor.x, islandView.anchor.y) != 1)
		return islandView;
	// the land we have seen that hangs together with the anchor
	std::vector<uint8_t> edge(static_cast<size_t>(size.x) * size.y, 0); // 2: seen water next to it
	std::deque<std::pair<int, int>> queue;
	islandView.home[index(islandView.anchor.x, islandView.anchor.y)] = 1;
	queue.emplace_back(islandView.anchor.x, islandView.anchor.y);
	while(!queue.empty())
	{
		const auto [x, y] = queue.front();
		queue.pop_front();
		++islandView.land;
		for(int dx = -1; dx <= 1; ++dx)
		{
			for(int dy = -1; dy <= 1; ++dy)
			{
				const int nx = x + dx;
				const int ny = y + dy;
				if((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= size.x || ny >= size.y)
					continue;
				const size_t i = index(nx, ny);
				const int k = kindOf(nx, ny);
				if(k == 1 && !islandView.home[i])
				{
					islandView.home[i] = 1;
					queue.emplace_back(nx, ny);
				}
				else if(k == 0 && !edge[i])
				{
					edge[i] = 2;
					++islandView.coast;
				}
			}
		}
	}
	// How much of it lies in the fog: every unseen tile takes after the nearest tile we have seen - land of our
	// island, or the sea (or other land) - up to ten steps into the fog. A strip of fog along a coast we have
	// seen counts as sea, a wide unseen part of the island as land. (A band of three steps counted 263 unseen
	// tiles against 1,207 seen on day 32 - "90 %" of an island of 2,663 tiles. Fourteen steps: 58 % for 57 %
	// on day 28, but 77 % for 84 % on day 69 - the fog off a coast not yet seen counted as land.)
	std::vector<int8_t> label(static_cast<size_t>(size.x) * size.y, -1);
	std::deque<std::tuple<int, int, int>> fog;
	for(int y = 0; y < size.y; ++y)
	{
		for(int x = 0; x < size.x; ++x)
		{
			if(kindOf(x, y) == -1)
				continue;
			bool border = false;
			for(int dx = -1; dx <= 1 && !border; ++dx)
				for(int dy = -1; dy <= 1 && !border; ++dy)
				{
					const int nx = x + dx;
					const int ny = y + dy;
					border = nx >= 0 && ny >= 0 && nx < size.x && ny < size.y && kindOf(nx, ny) == -1;
				}
			if(!border)
				continue;
			label[index(x, y)] = islandView.home[index(x, y)] ? 1 : 0;
			fog.emplace_back(x, y, 0);
		}
	}
	int unseen = 0;
	while(!fog.empty())
	{
		const auto [x, y, depth] = fog.front();
		fog.pop_front();
		if(depth >= 10)
			continue;
		const int8_t from = label[index(x, y)];
		for(int dx = -1; dx <= 1; ++dx)
		{
			for(int dy = -1; dy <= 1; ++dy)
			{
				const int nx = x + dx;
				const int ny = y + dy;
				if(nx < 0 || ny < 0 || nx >= size.x || ny >= size.y)
					continue;
				const size_t i = index(nx, ny);
				if(label[i] != -1 || kindOf(nx, ny) != -1)
					continue;
				label[i] = from;
				unseen += from == 1 ? 1 : 0;
				fog.emplace_back(nx, ny, depth + 1);
			}
		}
	}
	islandView.unseen = unseen;
	islandView.explored = islandView.land / static_cast<double>(islandView.land + unseen);
	islandView.island = islandView.coast >= 12;
	// Where a hero of ours can walk from the anchor - over every tile we have seen that is not sea, rock or
	// blocked by an object; a guard is fought, not a wall, and our own heroes give way; a building is visited,
	// not walked through. That is the home island of the rule: a town walled in by mountains, to be reached
	// by boat or Dimension Door only, lies beyond the water (owner's word of 5.12.2026 19:10 - the Inferno
	// castle at (67 27) on his map; the castle at (11 137) is only strongly guarded: it belongs to the island)
	islandView.walk.assign(static_cast<size_t>(size.x) * size.y, 0);
	{
		auto passable = [&](const TerrainTile * tile)
		{
			for(const ObjectInstanceID & id : tile->blockingObjects)
			{
				// a guard, a hero, a garrison (taken or fought), a border gate or guard, a quest guard: in the way, not walls
				const CGObjectInstance * object = perception.visibleObject(id);
				if(!object)
					return false;
				switch(object->ID.toEnum())
				{
				case Obj::MONSTER: case Obj::HERO: case Obj::GARRISON: case Obj::GARRISON2: case Obj::BORDER_GATE: case Obj::BORDERGUARD: case Obj::QUEST_GUARD:
					break;
				default:
					// (islandTowns) a pile of gold, an artifact, a chest: picked up on the way, then the way is open
					if(params.islandTowns && pickedUp(object))
						break;
					return false;
				}
			}
			return true;
		};
		std::deque<std::pair<int, int>> walkQueue;
		islandView.walk[index(islandView.anchor.x, islandView.anchor.y)] = 1;
		walkQueue.emplace_back(islandView.anchor.x, islandView.anchor.y);
		while(!walkQueue.empty())
		{
			const auto [x, y] = walkQueue.front();
			walkQueue.pop_front();
			for(int dx = -1; dx <= 1; ++dx)
			{
				for(int dy = -1; dy <= 1; ++dy)
				{
					const int nx = x + dx;
					const int ny = y + dy;
					if((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= size.x || ny >= size.y)
						continue;
					const size_t i = index(nx, ny);
					if(islandView.walk[i])
						continue;
					const int k = kindOf(nx, ny);
					if(k == -1 && params.islandTowns && label[i] == 1)
					{
						// (islandTowns) the fog that belongs to the island (it takes after the nearest tile we have
						// seen): land a hero may walk - a known town behind it counts as one on the island until
						// we see otherwise (owner's game of 6.12.2026: the castle at (11 137) lay behind unseen land)
						islandView.walk[i] = 1;
						walkQueue.emplace_back(nx, ny);
						continue;
					}
					if(k != 1)
						continue;
					const TerrainTile * tile = cb->getTile(int3(nx, ny, z), false);
					if(!tile || !tile->getTerrain()->isPassable())
						continue;
					if(passable(tile))
					{
						islandView.walk[i] = 1;
						walkQueue.emplace_back(nx, ny);
					}
					else if(tile->visitable())
						islandView.walk[i] = 1; // (visited from here, not walked through)
				}
			}
		}
	}
	return islandView;
}

bool AdventureAI::homeTile(const int3 & tile) const
{
	const IslandView & view = homeIsland();
	const int3 size = cb->getMapSize();
	if(!view.anchor.isValid() || tile.z != view.anchor.z || !cb->isInTheMap(tile) || view.walk.empty())
		return false;
	return view.walk[static_cast<size_t>(tile.y) * size.x + tile.x] != 0;
}

bool AdventureAI::oneWayOpen() const
{
	// (teleportCare) every one-way monolith we know of was scouted, and a way back from where it leads was found
	// (looked at once a day, and again when a way back was found)
	if(oneWayDay == today && oneWaySafeSeen == oneWaySafe.size())
		return oneWayCached;
	oneWayDay = today;
	oneWaySafeSeen = oneWaySafe.size();
	oneWayCached = true;
	for(const auto & [id, channel] : teleportChannels)
	{
		const CGObjectInstance * object = perception.visibleObject(id);
		if(object && object->ID == Obj::MONOLITH_ONE_WAY_ENTRANCE && !oneWaySafe.count(channel))
			oneWayCached = false;
	}
	return oneWayCached;
}

bool AdventureAI::mainWhirlpools() const
{
	// (teleportCare) the main hero takes whirlpools only when no other way leads to the enemy we know of, or
	// the rest of the map is explored (once open, open for good: the way through the water is then the way)
	if(whirlpoolOpen || whirlpoolDay == today)
		return whirlpoolOpen;
	whirlpoolDay = today;
	const auto known = perception.knownObjects();
	if(std::none_of(known.begin(), known.end(), [](const auto & entry) { return entry.second.type == Obj::WHIRLPOOL; }))
		return false;
	double unseenShare = 1;
	if(auto seen = seenTilesOn.find(today); seen != seenTilesOn.end() && mapTiles > 0)
		unseenShare = 1.0 - static_cast<double>(seen->second) / mapTiles;
	if(unseenShare < 0.05 || enemyOutOfReach)
	{
		whirlpoolOpen = true;
		logAi->info("FairAI %s day %d: the main hero may take whirlpools from now on - %s", me.toString(), today,
			unseenShare < 0.05 ? "the map is explored" : "no other way leads to the enemy we know of");
	}
	return whirlpoolOpen;
}

double AdventureAI::skillLoss(const CGHeroInstance * hero, const Bonus & bonus, double perPercent, double livingShare) const
{
	// (skillArtifacts) an artifact that caps morale, luck or magic resistance on every side takes from this hero
	// what its own skills give - Leadership, Luck, Resistance (owner's rule of 6.12.2026 01:51: the Spirit of
	// Oppression on a hero with Expert Leadership). What the enemy loses with it is not known beforehand.
	if(!hero || bonus.valType != BonusValueType::INDEPENDENT_MIN)
		return 0;
	auto own = [hero](BonusType type)
	{
		return hero->valOfBonuses(Selector::type()(type).And(Selector::sourceType()(BonusSource::SECONDARY_SKILL)));
	};
	switch(bonus.type)
	{
	case BonusType::MORALE:
		return -std::max(0, own(BonusType::MORALE) - bonus.val) * 4.2 * livingShare * perPercent;
	case BonusType::LUCK:
		return -std::max(0, own(BonusType::LUCK) - bonus.val) * 4.2 * perPercent;
	case BonusType::MAGIC_RESISTANCE:
		return -std::max(0, own(BonusType::MAGIC_RESISTANCE) - bonus.val) * 0.25 * perPercent;
	default:
		return 0;
	}
}

int AdventureAI::sellUselessArtifacts(const IMarket * market, const CGHeroInstance * visitor)
{
	// (skillArtifacts) where artifacts are bought (Artifact Merchants in a town of ours): what does harm to the main
	// hero and is of no use to its bearer is sold for gold
	if(!params.skillArtifacts || !market || !visitor || visitor->tempOwner != me || !market->allowsTrade(EMarketMode::ARTIFACT_RESOURCE))
		return 0;
	int sold = 0;
	for(int round = 0; round < 8; ++round)
	{
		const CGHeroInstance * hero = ownHero(visitor->id);
		if(!hero)
			break;
		const CGHeroInstance * leader = ownHero(mainHero);
		const CArtifactInstance * pick = nullptr;
		double harm = 0;
		auto consider = [&](const CArtifactInstance * art)
		{
			if(pick || !art || !art->getType()->isTradable() || art->isCombined())
				return;
			const double forLeader = artifactValue(leader ? leader : hero, art->getType(), true);
			if(forLeader < -1 && artifactValue(hero, art->getType(), isMain(hero)) <= 0)
			{
				pick = art;
				harm = forLeader;
			}
		};
		for(const auto & [slot, info] : hero->artifactsWorn)
			if(!info.locked)
				consider(info.getArt());
		for(const auto & slot : hero->artifactsInBackpack)
			consider(slot.getArt());
		if(!pick)
			break;
		int give = 0;
		int get = 0;
		market->getOffer(pick->getTypeId().getNum(), GameResID(GameResID::GOLD).getNum(), give, get, EMarketMode::ARTIFACT_RESOURCE);
		logAi->info("FairAI %s day %d: %s sells %s for %d gold - it takes from our heroes (worth %.0f to the main hero)", me.toString(), today,
			hero->getNameTranslated(), pick->getType()->getJsonKey(), get, harm);
		const int64_t before = cb->getResourceAmount()[GameResID::GOLD];
		cb->trade(market->getObjInstanceID(), EMarketMode::ARTIFACT_RESOURCE, pick->getId(), GameResID(GameResID::GOLD), 1, hero);
		if(cb->getResourceAmount()[GameResID::GOLD] <= before)
			break; // refused: not again
		++sold;
	}
	return sold;
}

bool AdventureAI::pickedUp(const CGObjectInstance * object) const
{
	// gone once visited: resources, artifacts, spell scrolls, Pandora's boxes, events, and every building of
	// the rewardable kind the rules remove after a visit (treasure chests, campfires, scholars...)
	if(!object)
		return false;
	switch(object->ID.toEnum())
	{
	case Obj::RESOURCE: case Obj::ARTIFACT: case Obj::SPELL_SCROLL: case Obj::PANDORAS_BOX: case Obj::EVENT:
		return true;
	default:
		break;
	}
	// (by the public table of its kind: what the rules say of such a building, nothing about this one)
	if(const auto table = perception.rewardTable(object))
		for(const auto & sample : table->samples)
			for(const auto & visit : sample.visits)
				if(visit.reward.removeObject)
					return true;
	return false;
}

double AdventureAI::richGateShare(const CGHeroInstance * leader, const ObservedObject & gate) const
{
	// (islandTowns) the share of its army the main hero loses taking a garrison that holds riches behind it;
	// -1 when it holds little, or the fight is not an easy one (owner's word: "locker freikaempfen")
	if(!leader || (gate.type != Obj::GARRISON && gate.type != Obj::GARRISON2) || gate.owner == me || isAlly(gate.owner))
		return -1;
	const auto harvest = gateHarvest.find(gate.id);
	if(harvest == gateHarvest.end() || harvest->second.value < params.richGateValue)
		return -1;
	const double loss = gate.army && !gate.army->units.empty() ? monsterLoss(leader, gate) : 0.0;
	if(loss < 0)
		return -1;
	const double scale = static_cast<double>(leader->getArmyStrength()) * params.goldPerArmyValue * params.lossAversion * std::sqrt(economy.armyPremium);
	const double share = scale > 0 ? loss / scale : 1.0;
	return share <= params.richGateLoss ? share : -1;
}

bool AdventureAI::seaWayKnown() const
{
	for(const auto & [id, object] : perception.knownObjects())
		if(object.type == Obj::SHIPYARD || object.type == Obj::BOAT)
			return true;
	for(const auto * town : perception.ownTowns())
	{
		if(town->hasBuilt(BuildingID::SHIPYARD))
			return true;
		const EBuildingState state = cb->canBuildStructure(town, BuildingID::SHIPYARD);
		if(state != EBuildingState::NO_WATER && state != EBuildingState::BUILDING_ERROR && state != EBuildingState::FORBIDDEN)
			return true;
	}
	return false;
}

bool AdventureAI::townGuardTooStrong(const ObservedObject & town, std::string * why) const
{
	// (islandTowns 2) the town's own guard, and the guards on the main hero's way to it (the way that leaves
	// guards aside: what stands on it has to be beaten), against the main hero and its army
	const CGHeroInstance * leader = ownHero(mainHero);
	if(!leader)
		return false;
	const double own = fieldStrength(leader);
	double strongest = observedDanger(town);
	std::string what = boost::str(boost::format("its garrison (%.0f)") % strongest);
	if(auto way = computePaths(leader, true))
	{
		const CGPathNode * node = way->getPathInfo(town.visitablePos);
		const auto known = perception.knownObjects();
		for(int steps = 0; node && node->reachable() && node->theNodeBefore && steps < 400; node = node->theNodeBefore, ++steps)
		{
			for(const auto * guard : cb->getGuardingCreatures(node->coord))
			{
				const auto it = known.find(guard->id);
				const double danger = it != known.end() ? observedDanger(it->second) : 0.0;
				if(danger > strongest)
				{
					strongest = danger;
					what = boost::str(boost::format("the guards at %s (%.0f)") % guard->visitablePos().toString() % danger);
				}
			}
			if(const auto * top = cb->getTopObj(node->coord); top && (top->ID == Obj::GARRISON || top->ID == Obj::GARRISON2) && top->tempOwner != me)
			{
				const auto it = known.find(top->id);
				const double danger = it != known.end() ? observedDanger(it->second) : 0.0;
				if(danger > strongest)
				{
					strongest = danger;
					what = boost::str(boost::format("the garrison at %s (%.0f)") % top->visitablePos().toString() % danger);
				}
			}
		}
	}
	if(why)
		*why = boost::str(boost::format("%s is stronger than the main hero (%.0f)") % what % own);
	return strongest > own;
}

bool AdventureAI::expedition() const
{
	if(!params.islandRule)
		return false;
	if(expeditionDay == today)
		return expeditionOn;
	expeditionDay = today;
	expeditionOn = false;
	const IslandView & view = homeIsland();
	if(!view.island)
		return false;
	if(!islandReached && view.explored >= params.islandExplored)
	{
		islandReached = true;
		logAi->info("FairAI %s day %d: our home island is explored (%d tiles seen, %d unseen at its edge: %.0f %%) - the main hero's work lies over the water",
			me.toString(), today, view.land, view.unseen, 100 * view.explored);
	}
	if(!islandReached)
		return false;
	// the home island first: a town on it that is not ours (nor an ally's) is taken before the voyage - one
	// our main hero can get to at all (the map has towns walled in by mountains: on the owner's map a neutral
	// castle that nobody took in 300 days kept the main hero at home)
	const auto known = perception.knownObjects();
	bool awayTown = false;
	expeditionBlockers.clear();
	for(const auto & [id, object] : known)
	{
		if(object.type != Obj::TOWN || object.owner == me || isAlly(object.owner))
			continue;
		if(homeTile(object.visitablePos) && !townLookedFor.count(id))
		{
			// (islandTowns 2) owner's rule of 7.12.2026: a town whose guards - its own or those on the only way to it -
			// are stronger than the main hero's army need not be taken before the voyage
			std::string guard;
			if(params.islandTowns >= 2 && townGuardTooStrong(object, &guard))
			{
				if(strongTownLog.insert({today, id.getNum()}).second && today % 7 == 1)
					logAi->info("FairAI %s day %d: the town at %s does not hold back the voyage - %s", me.toString(), today, object.visitablePos.toString(), guard);
				continue;
			}
			expeditionBlockers.emplace_back(id, object.visitablePos);
		}
		else
			awayTown = true;
	}
	const size_t townBlockers = expeditionBlockers.size();
	std::string gateWhy;
	if(params.islandTowns)
	{
		// (islandTowns) a garrison on the island with riches behind it that the main hero beats easily: those
		// riches come before the voyage (owner's word of 6.12.2026 01:51: gold, a strong artifact and a
		// keymaster's tent lay behind the garrison at (17 114) - never fought, by an army many times its own)
		const CGHeroInstance * leader = ownHero(mainHero);
		for(const auto & [id, object] : known)
		{
			if((object.type != Obj::GARRISON && object.type != Obj::GARRISON2) || !homeTile(object.visitablePos))
				continue;
			const double share = richGateShare(leader, object);
			if(share < 0)
				continue;
			expeditionBlockers.emplace_back(id, object.visitablePos);
			if(gateWhy.empty())
				gateWhy = boost::str(boost::format("the garrison at %s holds %.0f behind it, the main hero takes it losing %.0f %% of its army")
					% object.visitablePos.toString() % gateHarvest.at(id).value % (100 * share));
		}
		// ... and what lay behind a garrison taken in the last two weeks, while it is there to pick up
		for(const auto & [gid, harvest] : gateHarvest)
		{
			const auto gate = known.find(gid);
			if(gate == known.end() || gate->second.owner != me || today - harvest.day > 14 || harvest.value < params.richGateValue)
				continue;
			for(const ObjectInstanceID & oid : harvest.objects)
			{
				const auto it = known.find(oid);
				// (what lies right behind it: the reach from the far side runs on into the rest of the island - a test
				// game waited for a pile 25 tiles off)
				if(it == known.end() || !homeTile(it->second.visitablePos) || it->second.visitablePos.dist2d(gate->second.visitablePos) > 10)
					continue;
				const CGObjectInstance * instance = perception.visibleObject(oid);
				const bool keymaster = it->second.type == Obj::KEYMASTER && instance
					&& !(dynamic_cast<const CGKeys *>(instance) && dynamic_cast<const CGKeys *>(instance)->wasMyColorVisited(me));
				if(!keymaster && !pickedUp(instance))
					continue;
				expeditionBlockers.emplace_back(oid, it->second.visitablePos);
				if(gateWhy.empty())
					gateWhy = boost::str(boost::format("what lay behind the garrison at %s is not picked up yet (%s)") % gate->second.visitablePos.toString()
						% it->second.visitablePos.toString());
			}
		}
	}
	if(!expeditionBlockers.empty())
	{
		if(expeditionLog != today)
		{
			if(townBlockers > 0)
				logAi->info("FairAI %s day %d: no voyage yet - the town at %s on our island is not ours", me.toString(), today,
					expeditionBlockers.front().second.toString());
			else
				logAi->info("FairAI %s day %d: no voyage yet - %s", me.toString(), today, gateWhy);
		}
		expeditionLog = today;
		return false;
	}
	// something left beyond the water: land never seen, or a town not ours there
	double unseenShare = 0;
	if(auto seen = seenTilesOn.find(today); seen != seenTilesOn.end() && mapTiles > 0)
		unseenShare = 1.0 - static_cast<double>(seen->second) / mapTiles;
	if(unseenShare < 0.05 && !awayTown)
		return false;
	if(!seaWayKnown())
		return false;
	expeditionOn = true;
	return true;
}

int AdventureAI::expeditionScouts() const
{
	if(!expedition())
		return 0;
	const int3 size = cb->getMapSize();
	double unseenShare = 0;
	if(auto seen = seenTilesOn.find(today); seen != seenTilesOn.end() && mapTiles > 0)
		unseenShare = 1.0 - static_cast<double>(seen->second) / mapTiles;
	if(unseenShare < 0.1)
		return 0;
	// a large map (L and up) with half of it or more unseen: two; else one
	return size.x * size.y >= 108 * 108 && unseenShare >= 0.4 ? 2 : 1;
}

AdventureAI::HomeCall AdventureAI::homeCallFor(const CGHeroInstance * leader) const
{
	HomeCall call;
	if(!leader)
		return call;
	// (a) an enemy hero on the home island that none of our secondary heroes there can beat (a fifth more needed)
	double guard = 0;
	for(const auto * own : perception.ownHeroes())
	{
		if(own != leader && homeTile(own->visitablePos()))
			guard = std::max(guard, fieldStrength(own));
	}
	for(const Threat & t : threats)
	{
		if(t.age > 2 || !homeTile(t.pos) || t.strength <= guard / 1.2 || t.strength <= call.enemy)
			continue;
		call.threat = true;
		call.enemy = t.strength;
		int best = std::numeric_limits<int>::max();
		for(const auto * town : perception.ownTowns())
		{
			if(!homeTile(town->visitablePos()))
				continue;
			const int d = town->visitablePos().dist2dSQ(t.pos);
			if(d < best)
			{
				best = d;
				call.threatTown = town->id;
			}
		}
	}
	// (c) troops for it at home - in our towns, and with our secondary heroes there: half its army or more
	double most = 0;
	for(const auto * town : perception.ownTowns())
	{
		if(!homeTile(town->visitablePos()))
			continue;
		const double troops = townTroops(town, leader);
		call.reinforce += troops;
		if(troops > most)
		{
			most = troops;
			call.troopsTown = town->id;
		}
	}
	for(const auto * own : perception.ownHeroes())
	{
		if(own != leader && homeTile(own->visitablePos()) && !scoutsToday.count(own->id))
			call.reinforce += transferGain(leader, own);
	}
	call.fetch = call.reinforce >= 0.5 * static_cast<double>(leader->getArmyStrength());
	return call;
}

double AdventureAI::expeditionTownFactor(const CGHeroInstance * hero, const int3 & tile) const
{
	if(!params.islandRule || !hero || !isMain(hero) || !expedition() || homeTile(tile))
		return 1.0;
	// a town over the water is a base there - and with Town Portal the way back to it
	const SpellID id = SpellID::TOWN_PORTAL;
	const bool portal = hero->hasSpellbook() && hero->spellbookContainsSpell(id) && hero->canCastThisSpell(id.toSpell())
		&& hero->getSpellSchoolLevel(id.toSpell()) >= 2;
	return portal ? 2.0 : 1.5;
}

bool AdventureAI::expeditionFilter(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets)
{
	if(!params.islandRule || !hero || !isMain(hero) || !expedition())
		return false;
	const HomeCall call = homeCallFor(hero);
	// (c) Troops at home worth half its army or more: it goes for them - by Town Portal if it can (see
	// expeditionPortal), else over the water - unless it is in danger. Allowed only, they lay there: on a test
	// game 893,000 waited at home for a main hero of 466,000 over the water, and 422,000 while it fell with
	// 238,000 to an army of 818,000.
	const bool danger = std::any_of(targets.begin(), targets.end(), [](const Target & t)
	{
		return t.description == "retreat" || t.description == "flee" || t.description == "evacuate";
	});
	if(call.troopsTown.hasValue() && hero->getVisitedTown() && hero->getVisitedTown()->id == call.troopsTown)
		fetchedAt[call.troopsTown] = today; // (been there: what it could take it has taken - no going to and fro)
	const auto fetched = call.troopsTown.hasValue() ? fetchedAt.find(call.troopsTown) : fetchedAt.end();
	if(call.fetch && call.troopsTown.hasValue() && !danger && (fetched == fetchedAt.end() || today - fetched->second >= 3))
	{
		const auto * town = ownTownById(call.troopsTown);
		const CGPathNode * node = town ? paths.getPathInfo(town->visitablePos()) : nullptr;
		if(town && hero->visitablePos() != town->visitablePos() && node && node->reachable() && !failedToday.count({hero->id.getNum(), town->visitablePos()}))
		{
			vstd::erase_if(targets, [](const Target & t) { return t.description != "duel"; });
			Target t;
			t.tile = town->visitablePos();
			t.object = town->id;
			t.value = call.reinforce * params.goldPerArmyValue;
			t.travel = node->cost;
			t.score = 1e6;
			t.description = "fetch";
			targets.push_back(t);
			if(expeditionFetchLog != today)
				logAi->info("FairAI %s day %d: %s goes home to %s for the troops waiting there (%.0f for an army of %llu), %.1f days", me.toString(), today,
					hero->getNameTranslated(), town->getNameTranslated(), call.reinforce, static_cast<unsigned long long>(hero->getArmyStrength()), node->cost);
			expeditionFetchLog = today;
			return false;
		}
	}
	const auto known = perception.knownObjects();
	const size_t before = targets.size();
	vstd::erase_if(targets, [&](const Target & t)
	{
		const std::string & d = t.description;
		// (b) away from a much stronger enemy hero, and other ways out of danger: always
		if(d == "retreat" || d == "flee" || d == "evacuate" || d == "way out" || d == "fortress" || d == "relocate" || d == "aside" || d == "duel")
			return false;
		if(!homeTile(t.tile))
			return false; // over the water
		if(call.threat)
			return false; // (a) an enemy there our secondary heroes cannot beat
		if(t.object.hasValue())
		{
			const auto it = known.find(t.object);
			if(it != known.end())
			{
				// the enemy on our island: its heroes and towns
				if((it->second.type == Obj::HERO || it->second.type == Obj::TOWN) && isEnemy(it->second.owner))
					return false;
				// (c) troops that make the army half again as strong: our towns and heroes there
				if(call.fetch && (it->second.type == Obj::TOWN || it->second.type == Obj::HERO) && it->second.owner == me)
					return false;
			}
		}
		return true;
	});
	const bool beyond = std::any_of(targets.begin(), targets.end(), [this](const Target & t) { return !homeTile(t.tile); });
	if(expeditionFilterLog != today && before != targets.size())
	{
		expeditionFilterLog = today;
		logAi->info("FairAI %s day %d: %s is on an expedition - %d targets on the home island left alone (troops at home %.0f of %llu, enemy there %.0f)%s",
			me.toString(), today, hero->getNameTranslated(), static_cast<int>(before - targets.size()), call.reinforce,
			static_cast<unsigned long long>(hero->getArmyStrength()), call.enemy, beyond ? "" : " - the sea is the way on");
	}
	return !beyond && !hero->inBoat() && homeTile(hero->visitablePos());
}

bool AdventureAI::expeditionPortal(const CGHeroInstance * hero)
{
	// (the owner's words: with the spell and Advanced or Expert Earth Magic the main hero may always use it
	// to defend a town or to attack a strong enemy hero within reach of a town - home for troops and back
	// over the water belong to the expedition)
	if(!params.islandRule || !hero || !isMain(hero) || !hero->hasSpellbook())
		return false;
	if(portalDay != today)
	{
		portalDay = today;
		portalsToday = 0;
	}
	if(portalsToday >= 3)
		return false;
	const SpellID id = SpellID::TOWN_PORTAL;
	const bool source = hero->spellbookContainsSpell(id) || (params.artSwap && (hero->canCastThisSpell(id.toSpell()) || backpackGrants(hero, id)));
	if(!source || hero->getSpellSchoolLevel(id.toSpell()) < 2)
		return false; // the town to go to is chosen from Advanced Earth Magic on
	const ObjectInstanceID heroId = hero->id;
	auto paths = computePaths(hero, false);
	auto onFootToday = [&paths](const int3 & tile)
	{
		const CGPathNode * node = paths->getPathInfo(tile);
		return node && node->reachable() && node->turns == 0;
	};
	auto go = [&](const CGTownInstance * town, const char * why)
	{
		if(!town || hero->visitablePos() == town->visitablePos() || !portalTo(hero, town, hero->visitablePos(), true))
			return false;
		if(!castPortal(hero, town, why))
			return false;
		++portalsToday;
		if(const auto * now = ownHero(heroId))
			if(const auto * there = now->getVisitedTown())
				manageTownVisit(now, there);
		return true;
	};
	const double own = fieldStrength(hero);
	// (0) (portalRule) owner's word of 7.12.2026: away from a stronger enemy hero that can catch the main hero tonight - to
	// the town of ours where it is safest (none of its threats beats what stands there with the main hero)
	if(params.portalRule && !hero->getVisitedTown() && escapePortalDay != today && threatAt(hero->visitablePos()) > own)
	{
		const CGTownInstance * refuge = nullptr;
		double safest = 0;
		for(const auto * town : perception.ownTowns())
		{
			double holds = 0;
			const double threat = townThreat(town, &holds);
			if(threat > 0 && threat > own + holds)
				continue;
			const double margin = own + holds - threat;
			if(!refuge || margin > safest)
			{
				refuge = town;
				safest = margin;
			}
		}
		if(refuge && go(refuge, "a stronger enemy hero can catch it tonight"))
		{
			escapePortalDay = today;
			return true;
		}
	}
	// (1) a town of ours an enemy hero can take, which our main hero beats - not to be reached on foot today
	if(params.portalRule)
	{
		// (portalRule) owner's word of 7.12.2026: the spell is for defending towns, for heroes within a short
		// march of a town, for fleeing and for fetching troops - not for hopping from one threatened town to
		// the next all day (Gladeroot, Ceiliedgh, Gladeroot: 217 casts in his game). Once a day, the town worth
		// most, only where an enemy hero can be at the gate tonight - and a hero that stands in a threatened
		// town stays there.
		const CGTownInstance * here = hero->getVisitedTown();
		const bool hereThreatened = here && here->tempOwner == me && townThreat(here) > 0;
		const CGTownInstance * best = nullptr;
		double bestWorth = 0;
		for(const auto * town : perception.ownTowns())
		{
			if(defendPortalDay == today || hereThreatened)
				break;
			double holds = 0;
			const double threat = townThreat(town, &holds);
			if(threat <= 0 || own + holds < 1.2 * threat || onFootToday(town->visitablePos()) || !threatTonight(town, holds))
				continue;
			const double worth = ownTownWorth(town);
			if(!best || worth > bestWorth)
			{
				best = town;
				bestWorth = worth;
			}
		}
		if(best && go(best, "an enemy hero can be at its gate tonight, ours beats it"))
		{
			defendPortalDay = today;
			return true;
		}
	}
	else
	{
		for(const auto * town : perception.ownTowns())
		{
			double holds = 0;
			const double threat = townThreat(town, &holds);
			if(threat <= 0 || own + holds < 1.2 * threat || onFootToday(town->visitablePos()))
				continue;
			if(go(town, "an enemy hero can take it, ours beats it"))
				return true;
		}
	}
	// (2) an enemy hero seen today that ours beats (rule 1: below 95 % of its army), out of reach on foot
	// today but within the day's march left after the spell from a town of ours
	const auto known = perception.knownObjects();
	for(const Threat & t : threats)
	{
		// a strong one: a quarter of our army or more
		if(t.age > 0 || t.strength < 0.25 * static_cast<double>(hero->getArmyStrength()) || onFootToday(t.pos))
			continue;
		const auto it = known.find(t.hero);
		if(it == known.end())
			continue;
		double share = -1;
		heroFightLoss(hero, it->second, &share);
		if(share < 0 || share >= 0.95)
			continue;
		const double reach = 0.8 * std::max(0, static_cast<int>(hero->movementPointsRemaining()) - 300) / 100.0;
		const CGTownInstance * nearest = nullptr;
		double best = reach;
		for(const auto * town : perception.ownTowns())
		{
			if(town->visitablePos().z != t.pos.z)
				continue;
			const double d = town->visitablePos().dist2d(t.pos);
			if(d <= best)
			{
				best = d;
				nearest = town;
			}
		}
		if(nearest && go(nearest, "an enemy hero it beats is a short march from there"))
			return true;
	}
	// (portalRule) owner's word of 7.12.2026: a town just taken - the spell fetches the troops that wait in a town of
	// ours and takes the army back to the new town, from where the next goal is nearest
	if(params.portalRule && portalFetchBack(hero, onFootToday))
		return true;
	if(!expedition())
		return false;
	const HomeCall call = homeCallFor(hero);
	// (3) troops at home that make the army half again as strong (not again within three days: what it could
	// not take stays there)
	const auto fetched = call.troopsTown.hasValue() ? fetchedAt.find(call.troopsTown) : fetchedAt.end();
	if(call.fetch && call.troopsTown.hasValue() && (fetched == fetchedAt.end() || today - fetched->second >= 3))
	{
		const auto * town = ownTownById(call.troopsTown);
		if(town && !onFootToday(town->visitablePos()) && go(town, "half again its army waits there"))
		{
			fetchedAt[call.troopsTown] = today;
			return true;
		}
	}
	// (4) back over the water: on the home island with nothing to do there, and a town of ours beyond it
	if(homeTile(hero->visitablePos()) && !hero->inBoat() && !call.threat && !call.fetch && threatAt(hero->visitablePos()) <= 0)
	{
		const CGTownInstance * front = nullptr;
		int gained = -1;
		for(const auto * town : perception.ownTowns())
		{
			if(homeTile(town->visitablePos()))
				continue;
			const auto g = townGainedDay.find(town->id);
			const int day = g != townGainedDay.end() ? g->second : 0;
			if(!front || day > gained)
			{
				front = town;
				gained = day;
			}
		}
		if(front && go(front, "back over the water, nothing calls it home"))
			return true;
	}
	return false;
}

bool AdventureAI::threatTonight(const CGTownInstance * town, double holds) const
{
	// (portalRule) an enemy hero stronger than what the town holds, seen today or yesterday, a day's march
	// from the gate: it can stand there before our next turn
	for(const auto & [id, object] : perception.knownObjects())
	{
		if(object.type != Obj::HERO || !isEnemy(object.owner) || today - object.lastSeenDay > 1)
			continue;
		const double strength = observedDanger(object) * heroFactor(object);
		if(strength > holds && enemyDistance(id, object.visitablePos, strength, town->visitablePos(), 20) <= 20)
			return true;
	}
	return false;
}

double AdventureAI::ownTownWorth(const CGTownInstance * town) const
{
	// (portalRule) what losing a town of ours would cost: its buildings, its dwellings, the capital most
	double worth = 0;
	const CTown * info = town->getTown();
	for(const auto & building : town->getBuildings())
	{
		auto it = info->buildings.find(building);
		if(it == info->buildings.end())
			continue;
		for(GameResID res : LIBRARY->resourceTypeHandler->getAllObjects())
			worth += it->second->resources[res] * resourceValue(res);
	}
	if(params.capitalRule && town->id == capitalTown)
		worth *= 2;
	return worth;
}

bool AdventureAI::portalFetchBack(const CGHeroInstance * hero, const std::function<bool(const int3 &)> & onFootToday)
{
	// (portalRule) the main hero stands in a town it took today or yesterday; troops that make its army a
	// quarter stronger wait in another town of ours that it cannot walk to today. Two casts: there and back -
	// spell points and movement for both, the gate of the far town free (portalTo), and not twice in three days.
	const CGTownInstance * front = hero->getVisitedTown();
	if(!front || front->tempOwner != me)
		return false;
	const auto gained = townGainedDay.find(front->id);
	if(gained == townGainedDay.end() || today - gained->second > 1)
		return false;
	const SpellID id = SpellID::TOWN_PORTAL;
	const CSpell * spell = id.toSpell();
	const auto * effect = spell ? spell->getAdventureMechanics().getEffectAs<TownPortalEffect>(hero) : nullptr;
	if(!effect || !effect->townSelectionAllowed() || hero->mana < 2 * hero->getSpellCost(spell))
		return false;
	// (what a cast takes equals what it requires in the game's rules for the spell)
	if(static_cast<int>(hero->movementPointsRemaining()) < 2 * effect->getMovementPointsRequired())
		return false;
	const double army = std::max(1.0, static_cast<double>(hero->getArmyStrength()));
	const CGTownInstance * best = nullptr;
	double bestTroops = 0.25 * army;
	for(const auto * town : perception.ownTowns())
	{
		if(town == front || onFootToday(town->visitablePos()) || !portalTo(hero, town, hero->visitablePos(), true))
			continue;
		const auto fetched = fetchedAt.find(town->id);
		if(fetched != fetchedAt.end() && today - fetched->second < 3)
			continue;
		const double troops = townTroops(town, hero);
		if(troops > bestTroops)
		{
			best = town;
			bestTroops = troops;
		}
	}
	if(!best)
		return false;
	const ObjectInstanceID heroId = hero->id;
	const ObjectInstanceID frontId = front->id;
	if(!castPortal(hero, best, "troops for a quarter more wait there - and back to the town just taken"))
		return false;
	fetchedAt[best->id] = today;
	++portalsToday;
	if(const auto * now = ownHero(heroId))
		if(const auto * there = now->getVisitedTown())
			manageTownVisit(now, there);
	const auto * now = ownHero(heroId);
	const auto * back = ownTownById(frontId);
	if(now && back && portalTo(now, back, now->visitablePos(), true) && castPortal(now, back, "back to the town just taken"))
		++portalsToday;
	return true;
}

void AdventureAI::islandGateTargets(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets)
{
	// (islandRule) The home island is explored, but a town on it is not ours: the voyage waits for it. To the
	// main hero it is worth what a town is worth on campaign, on top of its own worth - and so is the guard on
	// the way to it (owner's word of 5.12.2026 19:10: the castle at (11 137) on his map is strongly guarded -
	// 250 to 499 arch devils, "not worth it" for 300 days to a main hero of four million: they "opened" 500 gold,
	// the town lay beyond what the hero looks ahead)
	const double worth = 2.0 * params.enemyTownValue * (1.0 + std::min(today, 140) / 28.0);
	std::shared_ptr<CPathsInfo> far;
	const auto known = perception.knownObjects();
	for(const auto & [id, pos] : expeditionBlockers)
	{
		if(failedToday.count({hero->id.getNum(), pos}))
			continue;
		const auto what = known.find(id);
		const bool town = what != known.end() && what->second.type == Obj::TOWN;
		bool listed = false;
		for(Target & t : targets)
		{
			if(t.object != id)
				continue;
			// (islandTowns) a garrison with riches behind it holds the voyage back as a town does; what lay behind
			// it, a little (in a test game the main hero walked past the garrison for twenty days: an easy fight,
			// but the voyage waited)
			t.value += town || what == known.end() || what->second.type == Obj::GARRISON || what->second.type == Obj::GARRISON2 ? worth : 0.1 * worth;
			t.score = (t.value - t.loss) / (t.travel + params.travelOffset);
			listed = true;
		}
		if(!town && !listed && what != known.end() && (what->second.type == Obj::GARRISON || what->second.type == Obj::GARRISON2))
		{
			// (islandTowns) a garrison that holds the voyage back is the main hero's work even beyond the four days
			// it looks ahead (a test game: held at home for 31 days by a garrison it never went for - from where it
			// was, the garrison lay further than its targets reach)
			const CGPathNode * node = paths.getPathInfo(pos);
			const double loss = node && node->reachable() ? siteLoss(hero, what->second) : -1;
			if(loss >= 0)
			{
				Target t;
				t.tile = pos;
				t.object = id;
				t.value = worth;
				t.loss = loss;
				t.travel = node->cost;
				t.score = (t.value - t.loss) / (t.travel + params.travelOffset);
				t.description = "object " + std::to_string(what->second.type.getNum());
				targets.push_back(t);
			}
			continue;
		}
		if(listed || !town)
			continue;
		const CGPathNode * node = paths.getPathInfo(pos);
		if(node && node->reachable())
			continue; // (in reach and still no target: its garrison is too strong for now)
		if(!far)
			far = computePaths(hero, true, 30);
		const CGPathNode * free = far->getPathInfo(pos);
		if(!free || !free->reachable())
		{
			// (islandTowns) no way the pathfinder knows of, even past the guards. The way over the island as we know it
			// (guards fought, things picked up, the island's fog walked) is followed from the town back to where our
			// main hero gets: what stands first in the way is its work - a guard on the way itself (a monster in a
			// passage blocks even the way past the guards: the castle at (11 137) on the owner's map), or the fog,
			// where the hero walks up and looks (a way shows, or the water does)
			if(!params.islandTowns)
				continue;
			const IslandView & view = homeIsland();
			const int3 size = cb->getMapSize();
			if(view.walk.empty() || pos.z != view.anchor.z)
				continue;
			auto indexOf = [&size](const int3 & t) { return static_cast<size_t>(t.y) * size.x + t.x; };
			auto reachedNode = [&paths, this](const int3 & t)
			{
				const CGPathNode * n = paths.getPathInfo(t);
				return n && n->reachable() && n->turns <= params.maxTravelTurns && n->layer == EPathfindingLayer::LAND ? n : nullptr;
			};
			std::vector<int> toward(view.walk.size(), -1); // tile -> the next tile on the way to the town
			std::deque<int3> queue;
			toward[indexOf(pos)] = static_cast<int>(indexOf(pos));
			queue.push_back(pos);
			int3 start(-1, -1, -1);
			while(!queue.empty() && !start.isValid())
			{
				const int3 t = queue.front();
				queue.pop_front();
				for(int dx = -1; dx <= 1 && !start.isValid(); ++dx)
					for(int dy = -1; dy <= 1; ++dy)
					{
						const int3 n = t + int3(dx, dy, 0);
						if((dx == 0 && dy == 0) || !cb->isInTheMap(n) || toward[indexOf(n)] >= 0 || !view.walk[indexOf(n)])
							continue;
						toward[indexOf(n)] = static_cast<int>(indexOf(t));
						if(reachedNode(n))
						{
							start = n;
							break;
						}
						queue.push_back(n);
					}
			}
			if(!start.isValid())
				continue;
			// From there on to the town: the first monster that stands on the way or guards it is the guard in the
			// passage - a monster's own tile is reached (the fight is the step onto it), so the walk does not stop
			// there by itself (owner's game of 6.12.2026: the main hero went for the arch devils at (12 140) only
			// while they lay beyond four days, and turned back each time it got nearer - up and down at (25 121)
			// for weeks). Where the hero's reach ends without one: the fog, or nothing to do here.
			int3 block = start;
			const ObservedObject * guard = nullptr;
			while(true)
			{
				if(cb->isVisible(block))
				{
					std::vector<ObjectInstanceID> standing;
					if(const TerrainTile * here = cb->getTile(block, false))
						standing = here->blockingObjects;
					for(const auto * creature : cb->getGuardingCreatures(block))
						standing.push_back(creature->id);
					for(const ObjectInstanceID & oid : standing)
					{
						const auto blocker = known.find(oid);
						if(blocker != known.end() && blocker->second.type == Obj::MONSTER)
						{
							guard = &blocker->second;
							break;
						}
					}
				}
				if(guard || block == pos || !reachedNode(block))
					break;
				const int next = toward[indexOf(block)];
				block = int3(next % size.x, next / size.x, pos.z);
			}
			if(guard)
			{
				const CGPathNode * at = paths.getPathInfo(guard->visitablePos);
				if(!at || !at->reachable() || failedToday.count({hero->id.getNum(), guard->visitablePos}))
					continue;
				const double loss = monsterLoss(hero, *guard, true);
				if(gateLog != today)
					logAi->info("FairAI %s day %d: the town at %s holds back the voyage - the guard at %s stands in the passage (%s)", me.toString(), today,
						pos.toString(), guard->visitablePos.toString(),
						loss < 0 ? std::string("too strong for now") : boost::str(boost::format("forecast loss %.0f: %s goes for it") % loss % hero->getNameTranslated()));
				gateLog = today;
				if(loss < 0)
					continue;
				Target t;
				t.tile = guard->visitablePos;
				t.object = guard->id;
				t.value = std::max(worth, 2.0 * loss);
				t.loss = loss;
				t.travel = at->cost;
				t.score = (t.value - t.loss) / (t.travel + params.travelOffset);
				t.description = "monster";
				targets.push_back(t);
				continue;
			}
			if(cb->getTile(block, false))
				continue; // seen, no guard: a garrison, a gate - the usual targets
			// the fog: the hero looks from the last tile it reaches
			const CGPathNode * look = reachedNode(start);
			if(start == hero->visitablePos())
			{
				if(!townLookedFor.count(id))
				{
					// (standing there, the fog next to it should have lifted: what keeps it is beyond our island)
					townLookedFor.insert(id);
					logAi->info("FairAI %s day %d: %s looked for a way to the town at %s from %s - none: it lies beyond our island", me.toString(), today,
						hero->getNameTranslated(), pos.toString(), start.toString());
				}
				continue;
			}
			if(lookForTownLog != today)
				logAi->info("FairAI %s day %d: the town at %s holds back the voyage - no way to it is known: %s looks from %s (%.1f days)", me.toString(), today,
					pos.toString(), hero->getNameTranslated(), start.toString(), look ? look->cost : 0.0);
			lookForTownLog = today;
			Target t;
			t.tile = start;
			t.value = 0.5 * worth;
			t.travel = look ? look->cost : 1.0;
			t.score = t.value / (t.travel + params.travelOffset);
			t.description = "explore";
			targets.push_back(t);
			continue;
		}
		// the guard nearest to us on the way there (the way is walked back from the town)
		ObjectInstanceID guard;
		for(const CGPathNode * n = free; n; n = n->theNodeBefore)
		{
			if(n->coord == hero->visitablePos() || !cb->isVisible(n->coord))
				continue;
			const auto guards = cb->getGuardingCreatures(n->coord);
			if(!guards.empty())
				guard = guards.front()->id;
		}
		const auto it = guard.hasValue() ? known.find(guard) : known.end();
		if(it == known.end() || it->second.type != Obj::MONSTER)
			continue;
		const CGPathNode * at = paths.getPathInfo(it->second.visitablePos);
		if(!at || !at->reachable() || failedToday.count({hero->id.getNum(), it->second.visitablePos}))
			continue;
		const double loss = monsterLoss(hero, it->second, true);
		if(gateLog != today)
			logAi->info("FairAI %s day %d: the town at %s holds back the voyage - the guard at %s stands on the way (%s)", me.toString(), today,
				pos.toString(), it->second.visitablePos.toString(),
				loss < 0 ? std::string("too strong for now") : boost::str(boost::format("forecast loss %.0f: %s goes for it") % loss % hero->getNameTranslated()));
		gateLog = today;
		if(loss < 0)
			continue;
		Target t;
		t.tile = it->second.visitablePos;
		t.object = it->first;
		t.value = std::max(worth, 2.0 * loss);
		t.loss = loss;
		t.travel = at->cost;
		t.score = (t.value - t.loss) / (t.travel + params.travelOffset);
		t.description = "monster";
		targets.push_back(t);
	}
}

}
