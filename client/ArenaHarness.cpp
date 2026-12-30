/*
 * ArenaHarness.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "ArenaHarness.h"

#include "Client.h"
#include "CServerHandler.h"

#include "../lib/CConfigHandler.h"
#include "../lib/CPlayerState.h"
#include "../lib/ExtraOptionsInfo.h"
#include "../lib/GameLibrary.h"
#include "../lib/entities/hero/CHeroClassHandler.h"
#include "../lib/entities/hero/CHeroClass.h"
#include "../lib/StartInfo.h"
#include "../lib/callback/EditorCallback.h"
#include "../lib/entities/artifact/ArtifactUtils.h"
#include "../lib/CStack.h"
#include "../lib/constants/StringConstants.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/gameState/EVictoryLossCheckResult.h"
#include "../lib/gameState/GameStatistics.h"
#include "../lib/json/JsonNode.h"
#include "../lib/mapping/CMap.h"
#include "../lib/mapping/CMapHeader.h"
#include "../lib/mapping/CMapService.h"
#include "../lib/rmg/CMapGenOptions.h"
#include "../lib/rmg/CMapGenerator.h"
#include "../lib/rmg/CRmgTemplate.h"
#include "../lib/rmg/CRmgTemplateStorage.h"
#include "../lib/CCreatureHandler.h"
#include "../lib/bonuses/BonusEnum.h"
#include "../lib/bonuses/BonusCustomTypes.h"
#include "../lib/bonuses/BonusSelector.h"
#include "../lib/bonuses/BonusList.h"
#include "../lib/bonuses/Bonus.h"
#include "../lib/CBonusTypeHandler.h"
#include "../lib/CRandomGenerator.h"
#include "../lib/RoadHandler.h"
#include "../lib/CSkillHandler.h"
#include "../lib/battle/BattleInfo.h"
#include "../lib/entities/artifact/CArtifact.h"
#include "../lib/entities/hero/CHero.h"
#include "../lib/entities/hero/CHeroClass.h"
#include "../lib/entities/hero/CHeroHandler.h"
#include "../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../lib/mapObjectConstructors/CObjectClassesHandler.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGCreature.h"
#include "../lib/mapObjects/army/CStackInstance.h"
#include "../lib/mapping/CMapEditManager.h"
#include "../lib/modding/IdentifierStorage.h"
#include "../lib/modding/ModScope.h"
#include "../lib/networkPacks/PacksForClientBattle.h"
#include "../lib/spells/CSpellHandler.h"
#include "../lib/mapping/MapFormat.h"
#include "../lib/serializer/CLoadFile.h"
#include <vcmi/Faction.h>

#include <boost/program_options.hpp>

namespace po = boost::program_options;

namespace Arena
{

namespace
{
std::mutex arenaMutex;
std::map<PlayerColor, std::string> installedAI;
std::vector<JsonNode> endEvents;
std::vector<JsonNode> timeline; ///< one entry per game day: key figures of every player
struct BattleTally
{
	int guardFights = 0;      ///< battles against neutral armies (map guards, banks)
	int guardFightsLost = 0;
	int64_t guardLosses = 0;  ///< own army value lost in them
	int64_t guardKills = 0;   ///< neutral army value destroyed
	int playerFights = 0;     ///< battles against other players
	int playerFightsWon = 0;
	int64_t playerLosses = 0;
	int64_t playerKills = 0;
};
std::map<PlayerColor, BattleTally> battleTally;
/// every battle between players: [day, attacker, defender, attacker's army value, defender's, attacker's loss,
/// defender's loss, winner (0 attacker, 1 defender), fought at a town (0/1), defender led by a hero (0/1),
/// attacker's hero level, defender's hero level, how it ended (0 normal, 1 escape, 2 surrender)]
std::vector<JsonNode> playerBattles;
bool finished = false;
const auto startTime = std::chrono::steady_clock::now();

// watchdog: detects matches that stopped making progress (e.g. an AI deadlock)
std::atomic<int64_t> lastActivityMs{0};
/// ... and matches in which things keep happening but no day passes (an AI repeating one order for
/// ever, a battle without end): such a game ran into the one-hour limit while five slots waited for it
std::atomic<int64_t> lastDayMs{0};
std::atomic<int> lastTurnPlayer{-1};
std::atomic<bool> watchdogStarted{false};

int64_t nowMs()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime).count();
}

const JsonNode & arenaSettings()
{
	return settings["session"]["arena"];
}

/// (--arena-stop) Is it clear who wins? The file holds, for every day, the weights of a logistic model fitted on the results
/// of earlier matches ("days"), and the log-odds from which on a match counts as decided ("clear").
bool clearlyDecided(const JsonNode & day)
{
	static const JsonNode model = []
	{
		const std::string path = arenaSettings()["stopModel"].String();
		std::ifstream in(path);
		const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		return text.empty() ? JsonNode() : JsonNode(reinterpret_cast<const std::byte *>(text.data()), text.size(), path);
	}();
	const JsonVector & weights = model["days"][std::to_string(day["day"].Integer())].Vector();
	const JsonVector & red = day["players"]["red"].Vector();
	const JsonVector & blue = day["players"]["blue"].Vector();
	if(weights.empty() || red.empty() || blue.empty())
		return false;

	// the differences between the two sides, from the key figures of the day (see onNewTurn)
	const auto sum = [](const JsonVector & row, int first, int second)
	{
		return row[first].Float() + (second < 0 ? 0.0 : row[second].Float());
	};
	const auto ratio = [&](int first, int second, double offset)
	{
		return std::log((std::max(sum(red, first, second), 0.0) + offset) / (std::max(sum(blue, first, second), 0.0) + offset));
	};
	const auto lead = [&](int first, int second, double limit, double scale)
	{
		return std::clamp(sum(red, first, second) - sum(blue, first, second), -limit, limit) / scale;
	};
	const std::array<double, 16> features = {
		ratio(11, -1, 2000), ratio(0, 12, 2000), ratio(3, -1, 1000), // the strongest hero's army, all troops, income
		lead(1, -1, 3, 1), lead(6, -1, 6, 3), lead(5, -1, 50, 20), lead(7, -1, 8000, 4000), // towns, level, explored, gold
		lead(4, -1, 4, 2), lead(8, -1, 4, 2), lead(2, -1, 3, 2), // mines, dwellings, heroes
		lead(13, 14, 10, 4), lead(19, -1, 30, 10), lead(20, -1, 15, 5), lead(17, -1, 6, 3), // the strongest hero: attack and defence, Offence, Armorer, artifacts
		lead(10, -1, 8000, 3000), lead(15, 16, 10, 4)}; // lost to guards, power and knowledge
	double odds = 0;
	for(size_t i = 0; i < std::min(features.size(), weights.size()); ++i)
		odds += weights[i].Float() * features[i];
	return std::abs(odds) >= model["clear"].Float();
}

JsonNode playerStats(const CGameState & gs, const PlayerState & ps)
{
	StatisticDataSetEntry e = StatisticDataSet::createEntry(&ps, &gs, StatisticDataSet());

	JsonNode node;
	node["ai"].String() = installedAI.count(ps.color) ? installedAI.at(ps.color) : std::string("?");
	node["status"].String() = ps.status == EPlayerStatus::WINNER ? "winner" : (ps.status == EPlayerStatus::LOSER ? "loser" : "ingame");
	node["team"].Integer() = ps.team.getNum();
	{
		// the faction chosen (or rolled) for this seat at game start
		const auto & infos = gs.getStartInfo()->playerInfos;
		auto info = infos.find(ps.color);
		const bool known = info != infos.end() && info->second.castle.hasValue() && info->second.castle.getNum() >= 0;
		node["faction"].String() = known ? info->second.castle.toEntity(LIBRARY)->getJsonKey() : std::string("?");
	}
	node["cheated"].Bool() = ps.cheated;
	node["towns"].Integer() = e.numberTowns;
	node["heroes"].Integer() = e.numberHeroes;
	node["armyStrength"].Integer() = e.armyStrength;
	node["totalExperience"].Integer() = e.totalExperience;
	node["maxHeroLevel"].Integer() = e.maxHeroLevel;
	node["income"].Integer() = e.income;
	node["mapExploredRatio"].Float() = e.mapExploredRatio;
	node["townBuiltRatio"].Float() = e.townBuiltRatio;
	node["numberArtifacts"].Integer() = e.numberArtifacts;
	node["numberDwellings"].Integer() = e.numberDwellings;
	node["score"].Integer() = e.score;
	node["gold"].Integer() = ps.resources[EGameResID::GOLD];

	int mines = 0;
	for(const auto & m : e.numMines)
		mines += m.second;
	node["mines"].Integer() = mines;
	return node;
}

[[noreturn]] void finishMatch(CClient & client, const std::string & outcome, const std::optional<PlayerColor> & winner, const JsonNode & extra = JsonNode())
{
	const CGameState & gs = client.gameState();

	JsonNode result = extra;
	if(lastTurnPlayer.load() >= 0)
	{
		PlayerColor turnOf(lastTurnPlayer.load());
		result["lastTurnOf"].String() = turnOf.toString();
		result["lastTurnOfAI"].String() = installedAI.count(turnOf) ? installedAI.at(turnOf) : std::string("?");
	}
	result["outcome"].String() = outcome; // "victory", "timeout"
	result["winner"].String() = winner ? winner->toString() : std::string();
	result["day"].Integer() = gs.getDate(Date::DAY);
	result["map"].String() = gs.getStartInfo()->mapname;
	result["seed"].Integer() = arenaSettings()["seed"].Integer();
	result["difficulty"].String() = GameConstants::DIFFICULTY_NAMES[gs.getStartInfo()->difficulty];
	result["cheatsAllowed"].Bool() = gs.getStartInfo()->extraOptionsInfo.cheatsAllowed;
	result["wallTimeSec"].Float() = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();

	for(const auto & player : gs.players)
	{
		if(player.first.isValidPlayer())
			result["players"][player.first.toString()] = playerStats(gs, player.second);
	}
	for(const auto & ev : endEvents)
		result["endEvents"].Vector().push_back(ev);
	for(const auto & day : timeline)
		result["timeline"].Vector().push_back(day);
	for(const auto & fight : playerBattles)
		result["playerBattles"].Vector().push_back(fight);
	for(const auto & [color, tally] : battleTally)
	{
		JsonNode & node = result["battles"][color.toString()];
		node["guardFights"].Integer() = tally.guardFights;
		node["guardFightsLost"].Integer() = tally.guardFightsLost;
		node["guardLosses"].Integer() = tally.guardLosses;
		node["guardKills"].Integer() = tally.guardKills;
		node["playerFights"].Integer() = tally.playerFights;
		node["playerFightsWon"].Integer() = tally.playerFightsWon;
		node["playerLosses"].Integer() = tally.playerLosses;
		node["playerKills"].Integer() = tally.playerKills;
	}

	const std::string path = arenaSettings()["resultFile"].String();
	{
		std::ofstream out(path, std::ios::trunc);
		out << result.toString();
	}

	logGlobal->info("ARENA: match finished (%s), result written to %s", outcome, path);
	std::cout << "ARENA_RESULT " << result.toCompactString() << std::endl;
	std::fflush(nullptr);
	// The in-process server and all AI threads die with us - this is intended for test runs
	std::_Exit(0);
}
}

bool isActive()
{
	return !arenaSettings()["resultFile"].isNull() && !arenaSettings()["resultFile"].String().empty();
}

void storeOptions(const po::variables_map & vm)
{
	Settings arena = settings.write["session"]["arena"];

	if(vm.count("arena-result"))
		arena["resultFile"].String() = vm["arena-result"].as<std::string>();
	if(vm.count("arena-max-days"))
		arena["maxDays"].Integer() = vm["arena-max-days"].as<int>();
	if(vm.count("arena-stop"))
		arena["stopModel"].String() = vm["arena-stop"].as<std::string>();
	if(vm.count("arena-seed"))
		arena["seed"].Integer() = vm["arena-seed"].as<int>();
	if(vm.count("arena-difficulty"))
		arena["difficulty"].Integer() = vm["arena-difficulty"].as<int>();
	if(vm.count("arena-handicap"))
		for(const auto & text : vm["arena-handicap"].as<std::vector<std::string>>())
			arena["handicap"].Vector().emplace_back(text);
	if(vm.count("arena-stall-seconds"))
		arena["stallSeconds"].Integer() = vm["arena-stall-seconds"].as<int>();
	arena["cheatsAllowed"].Bool() = vm.count("arena-allow-cheats") > 0;

	if(vm.count("arena-fairai-params"))
	{
		JsonNode list;
		for(const auto & text : vm["arena-fairai-params"].as<std::vector<std::string>>())
		{
			try
			{
				list.Vector().push_back(JsonNode(reinterpret_cast<const std::byte *>(text.data()), text.size(), "arena-fairai-params"));
			}
			catch(const std::exception & e)
			{
				logGlobal->error("ARENA: cannot parse FairAI parameters '%s': %s", text, e.what());
				list.Vector().emplace_back();
			}
		}
		arena["fairaiParams"] = list;
	}

	if(vm.count("arena-battle-ai"))
	{
		JsonNode list;
		for(const auto & name : vm["arena-battle-ai"].as<std::vector<std::string>>())
			list.Vector().emplace_back(name);
		arena["battleAI"] = list;
	}

	if(vm.count("ai"))
	{
		JsonNode list;
		for(const auto & name : vm["ai"].as<std::vector<std::string>>())
			list.Vector().emplace_back(name);
		arena["ai"] = list;
	}

	// The owner's start files (5.12.2026): the AIs of the colours without a command line - the launcher
	// starts the game. FAI_SEATS lists "Adventure+Combat" per colour from red on, separated by commas;
	// the last entry stands for every colour after it ("FairAI+FairAI,Nullkiller2+BattleAI": red FairAI,
	// blue to pink Nullkiller2 with BattleAI). The guards' combat AI: ARENA_NEUTRAL_AI.
	const char * seats = std::getenv("FAI_SEATS");
	if(seats && *seats && !vm.count("ai") && !vm.count("arena-battle-ai"))
	{
		std::vector<std::string> labels;
		const std::string text = seats;
		boost::split(labels, text, boost::is_any_of(","));
		vstd::erase_if(labels, [](const std::string & label) { return boost::trim_copy(label).empty(); });
		if(!labels.empty())
		{
			JsonNode adventure;
			JsonNode combat;
			for(int i = 0; i < PlayerColor::PLAYER_LIMIT_I; ++i)
			{
				const std::string label = boost::trim_copy(labels[std::min<size_t>(i, labels.size() - 1)]);
				const auto plus = label.find('+');
				adventure.Vector().emplace_back(boost::trim_copy(label.substr(0, plus)));
				combat.Vector().emplace_back(plus == std::string::npos ? std::string() : boost::trim_copy(label.substr(plus + 1)));
			}
			arena["ai"] = adventure;
			arena["battleAI"] = combat;
			logGlobal->info("FAI_SEATS: the colours are played by %s", text);
		}
	}
}

std::string aiForPlayer(const PlayerColor & color)
{
	const JsonNode & list = arenaSettings()["ai"];
	if(!color.isValidPlayer() || list.isNull())
		return {};
	const auto & vec = list.Vector();
	if(color.getNum() < static_cast<int>(vec.size()))
		return vec[color.getNum()].String();
	return {};
}

void noteInstalledAI(const PlayerColor & color, const std::string & aiName)
{
	std::lock_guard lock(arenaMutex);
	installedAI[color] = aiName;
}

void configureLobby(CServerHandler & handler)
{
	if(!isActive())
		return;

	const JsonNode & arena = arenaSettings();
	if(!arena["difficulty"].isNull())
		handler.setDifficulty(static_cast<int>(arena["difficulty"].Integer()));

	int player = 0;
	for(const auto & text : arena["handicap"].Vector())
	{
		Handicap handicap;
		if(std::sscanf(text.String().c_str(), "%d,%d", &handicap.percentIncome, &handicap.percentGrowth) != 2)
			throw std::runtime_error("--arena-handicap wants INCOME,GROWTH, not " + text.String());
		handler.setPlayerHandicap(PlayerColor(player++), handicap);
	}

	ExtraOptionsInfo options = handler.si->extraOptionsInfo;
	options.cheatsAllowed = arena["cheatsAllowed"].Bool();
	handler.setExtraOptionsInfo(options);
}

void onPackApplied(CClient & client)
{
	if(!isActive())
		return;

	lastActivityMs.store(nowMs());

	if(watchdogStarted.exchange(true))
		return;

	const int stallSeconds = arenaSettings()["stallSeconds"].isNull() ? 120 : static_cast<int>(arenaSettings()["stallSeconds"].Integer());
	CClient * clientPtr = &client;
	std::thread([clientPtr, stallSeconds]()
	{
		while(true)
		{
			std::this_thread::sleep_for(std::chrono::seconds(1));
			// (no day for twice the stall limit, ten minutes at least: a day of a long game takes seconds)
			const int64_t dayLimitMs = std::max(600, 2 * stallSeconds) * 1000LL;
			const bool noDay = lastDayMs.load() > 0 && nowMs() - lastDayMs.load() >= dayLimitMs;
			if(nowMs() - lastActivityMs.load() < stallSeconds * 1000LL && !noDay)
				continue;

			// Nothing happened for too long. Try to read the game state for statistics;
			// if the state is locked by a stuck thread, report without waiting forever.
			std::shared_lock gsLock(CGameState::mutex, std::defer_lock);
			for(int i = 0; i < 50 && !gsLock.try_lock(); ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(100));

			std::lock_guard lock(arenaMutex);
			if(finished)
				return;
			finished = true;
			finishMatch(*clientPtr, "stalled", std::nullopt);
		}
	}).detach();
}

void onPlayerStartsTurn(CClient & client, const PlayerColor & player)
{
	if(!isActive())
		return;
	lastTurnPlayer.store(player.getNum());
}

void onNewTurn(CClient & client)
{
	if(!isActive())
		return;

	lastDayMs.store(nowMs());

	const int maxDays = static_cast<int>(arenaSettings()["maxDays"].Integer());
	if(maxDays <= 0)
		return;

	std::lock_guard lock(arenaMutex);
	if(finished)
		return;

	const CGameState & gs = client.gameState();
	if(!gs.getMap().battleOnly)
	{
		// key figures per day, compact: [army, towns, heroes, income, mines, explored %, best hero level, gold, dwellings, guard fights, guard losses,
		// army of the strongest hero, army standing in town garrisons (without a hero),
		// that hero's attack, defence, spell power, knowledge, artifacts worn, fighting strength factor in per cent,
		// its melee damage bonus in per cent (Offence), its damage reduction in per cent (Armorer), spells in its book, spell points it can hold,
		// towns of the enemy and towns without an owner on land the player has uncovered]
		JsonNode day;
		day["day"].Integer() = gs.getDate(Date::DAY);
		for(const auto & player : gs.players)
		{
			if(!player.first.isValidPlayer() || player.second.status != EPlayerStatus::INGAME)
				continue;
			StatisticDataSetEntry e = StatisticDataSet::createEntry(&player.second, &gs, StatisticDataSet());
			int mines = 0;
			for(const auto & m : e.numMines)
				mines += m.second;
			const BattleTally & tally = battleTally[player.first];
			// how the army is spread: the strongest single hero, and what stands in towns without a hero
			int64_t mainArmy = 0;
			int64_t garrisons = 0;
			const CGHeroInstance * mainHero = nullptr;
			for(const auto * hero : player.second.getHeroes())
			{
				if(!mainHero || static_cast<int64_t>(hero->getArmyStrength()) > mainArmy)
					mainHero = hero;
				mainArmy = std::max<int64_t>(mainArmy, static_cast<int64_t>(hero->getArmyStrength()));
			}
			// what the hero itself adds to that army: its four skills (artifacts and visited places counted
			// in), the artifacts it wears, and the game's own measure of a hero's worth in a fight, in per cent
			int64_t mainSkills[4] = {0, 0, 0, 0};
			int64_t mainWorn = 0;
			int64_t mainFactor = 0;
			int64_t mainMelee = 0;
			int64_t mainArmour = 0;
			int64_t mainSpells = 0;
			int64_t mainMana = 0;
			if(mainHero)
			{
				for(int i = 0; i < 4; ++i)
					mainSkills[i] = mainHero->getPrimSkillLevel(PrimarySkill(i));
				for(const auto & worn : mainHero->artifactsWorn)
					mainWorn += worn.first < ArtifactPosition::MACH1 || worn.first > ArtifactPosition::MACH4 ? (worn.first == ArtifactPosition::SPELLBOOK ? 0 : 1) : 0;
				mainFactor = std::lround(mainHero->getFightingStrength() * 100);
				mainMelee = mainHero->valOfBonuses(Selector::typeSubtype(BonusType::PERCENTAGE_DAMAGE_BOOST, BonusSubtypeID(BonusCustomSubtype::damageTypeMelee)));
				mainArmour = mainHero->valOfBonuses(BonusType::GENERAL_DAMAGE_REDUCTION);
				mainSpells = static_cast<int64_t>(mainHero->getSpellsInSpellbook().size());
				mainMana = mainHero->manaLimit();
			}
			for(const auto * town : player.second.getTowns())
				if(!town->getGarrisonHero())
					garrisons += static_cast<int64_t>(town->getArmyStrength());
			// how far the search for the enemy has come: towns of the enemy and towns without an owner on land this player has uncovered
			int64_t enemyTownsSeen = 0;
			int64_t neutralTownsSeen = 0;
			for(const auto * town : gs.getMap().getObjects<CGTownInstance>())
			{
				if(!town || town->tempOwner == player.first || !gs.isVisibleFor(town->visitablePos(), player.first))
					continue;
				if(!town->tempOwner.isValidPlayer())
					++neutralTownsSeen;
				else if(gs.getPlayerRelations(player.first, town->tempOwner) == PlayerRelations::ENEMIES)
					++enemyTownsSeen;
			}
			JsonNode & row = day["players"][player.first.toString()];
			for(int64_t value : {static_cast<int64_t>(e.armyStrength), static_cast<int64_t>(e.numberTowns), static_cast<int64_t>(e.numberHeroes), static_cast<int64_t>(e.income),
				static_cast<int64_t>(mines), static_cast<int64_t>(std::lround(e.mapExploredRatio * 100)), static_cast<int64_t>(e.maxHeroLevel),
				static_cast<int64_t>(player.second.resources[EGameResID::GOLD]), static_cast<int64_t>(e.numberDwellings),
				static_cast<int64_t>(tally.guardFights), tally.guardLosses, mainArmy, garrisons,
				mainSkills[0], mainSkills[1], mainSkills[2], mainSkills[3], mainWorn, mainFactor, mainMelee, mainArmour, mainSpells, mainMana, enemyTownsSeen, neutralTownsSeen})
			{
				row.Vector().emplace_back(value);
			}
		}
		timeline.push_back(day);
	}

	if(gs.getDate(Date::DAY) > maxDays || (!timeline.empty() && clearlyDecided(timeline.back())))
	{
		finished = true;
		finishMatch(client, "timeout", std::nullopt);
	}
}

void onPlayerEndsGame(CClient & client, const PlayerColor & player, const EVictoryLossCheckResult & result)
{
	if(!isActive())
		return;

	std::lock_guard lock(arenaMutex);
	if(finished)
		return;

	JsonNode ev;
	ev["player"].String() = player.toString();
	ev["victory"].Bool() = result.victory();
	ev["day"].Integer() = client.gameState().getDate(Date::DAY);
	endEvents.push_back(ev);

	const CGameState & gs = client.gameState();

	if(result.victory())
	{
		finished = true;
		finishMatch(client, "victory", player);
	}

	// A loss decides the match once at most one player is still in the game
	std::vector<PlayerColor> stillPlaying;
	for(const auto & p : gs.players)
	{
		if(p.first.isValidPlayer() && p.first != player && p.second.status == EPlayerStatus::INGAME)
			stillPlaying.push_back(p.first);
	}

	if(stillPlaying.size() <= 1)
	{
		finished = true;
		finishMatch(client, "victory", stillPlaying.empty() ? std::nullopt : std::optional<PlayerColor>(stillPlaying.front()));
	}
}

int generateMap(const po::variables_map & vm)
{
	const std::string outFile = vm["arena-genmap"].as<std::string>();
	const std::string templateName = vm.count("arena-template") ? vm["arena-template"].as<std::string>() : std::string("2SM4d");
	const std::string size = vm.count("arena-size") ? vm["arena-size"].as<std::string>() : std::string("s");
	const int levels = vm.count("arena-levels") ? vm["arena-levels"].as<int>() : 1;
	const int seed = vm.count("arena-seed") ? vm["arena-seed"].as<int>() : 1;
	const std::string water = vm.count("arena-water") ? vm["arena-water"].as<std::string>() : std::string("none");
	const std::string monsters = vm.count("arena-monsters") ? vm["arena-monsters"].as<std::string>() : std::string("normal");
	const int players = vm.count("arena-players") ? vm["arena-players"].as<int>() : 2;

	static const std::map<std::string, int> sizes = {
		{"s", CMapHeader::MAP_SIZE_SMALL}, {"m", CMapHeader::MAP_SIZE_MIDDLE}, {"l", CMapHeader::MAP_SIZE_LARGE}, {"xl", CMapHeader::MAP_SIZE_XLARGE},
		{"h", CMapHeader::MAP_SIZE_HUGE}, {"xh", CMapHeader::MAP_SIZE_XHUGE}, {"g", CMapHeader::MAP_SIZE_GIANT}
	};
	// optional per-player lists (red, blue, ...): "0,0,1,1" teams, "castle,hota.cove:cove" starting towns
	auto splitList = [](const std::string & text)
	{
		std::vector<std::string> parts;
		if(!text.empty())
			boost::split(parts, text, boost::is_any_of(","));
		return parts;
	};
	const auto teams = splitList(vm.count("arena-teams") ? vm["arena-teams"].as<std::string>() : std::string());
	const auto towns = splitList(vm.count("arena-towns") ? vm["arena-towns"].as<std::string>() : std::string());
	static const std::map<std::string, EWaterContent::EWaterContent> waters = {
		{"random", EWaterContent::RANDOM}, {"none", EWaterContent::NONE}, {"normal", EWaterContent::NORMAL}, {"islands", EWaterContent::ISLANDS}
	};
	static const std::map<std::string, EMonsterStrength::EMonsterStrength> strengths = {
		{"random", EMonsterStrength::RANDOM}, {"weak", EMonsterStrength::GLOBAL_WEAK}, {"normal", EMonsterStrength::GLOBAL_NORMAL}, {"strong", EMonsterStrength::GLOBAL_STRONG}
	};

	try
	{
		CMapGenOptions options;
		options.setWidth(sizes.at(size));
		options.setHeight(sizes.at(size));
		options.setLevels(levels);
		// templates are stored as "<mod>:<name>" - accept the plain display name as well
		const CRmgTemplate * chosen = nullptr;
		for(const CRmgTemplate * tmpl : LIBRARY->tplh->getTemplates())
		{
			if(boost::iequals(tmpl->getId(), templateName) || boost::iequals(tmpl->getName(), templateName))
			{
				chosen = tmpl;
				break;
			}
		}
		if(!chosen)
			throw std::runtime_error("unknown RMG template: " + templateName);
		options.setMapTemplate(chosen);
		options.setHumanOrCpuPlayerCount(players);
		options.setCompOnlyPlayerCount(0);
		options.setWaterContent(waters.at(water));
		options.setMonsterStrength(strengths.at(monsters));
		if(vm.count("arena-roads"))
			for(const auto & road : LIBRARY->roadTypeHandler->objects)
				options.setRoadEnabled(road->getId(), true);
		for(int i = 0; i < players; ++i)
			options.setPlayerTypeForStandardPlayer(PlayerColor(i), EPlayerType::HUMAN); // human or AI may take the seat
		for(int i = 0; i < players && i < static_cast<int>(teams.size()); ++i)
			if(!teams[i].empty())
				options.setPlayerTeam(PlayerColor(i), TeamID(std::stoi(teams[i])));
		for(int i = 0; i < players && i < static_cast<int>(towns.size()); ++i)
		{
			if(towns[i].empty() || towns[i] == "random")
				continue;
			std::string scope = ModScope::scopeGame();
			std::string id = towns[i];
			if(auto colon = id.find(':'); colon != std::string::npos)
			{
				scope = id.substr(0, colon);
				id = id.substr(colon + 1);
			}
			auto faction = LIBRARY->identifiers()->getIdentifier(scope, "faction", id, true);
			if(!faction)
				throw std::runtime_error("unknown faction: " + towns[i]);
			options.setStartingTownForPlayer(PlayerColor(i), FactionID(*faction));
		}

		EditorCallback callback(nullptr);
		CMapGenerator generator(options, &callback, seed);
		std::unique_ptr<CMap> map = generator.generate();
		callback.setMap(map.get());

		map->name.appendRawString(boost::str(boost::format("Arena %s %s seed %d") % templateName % size % seed));

		CMapService mapService;
		mapService.saveMap(map, outFile);
		std::cout << "ARENA_MAP " << outFile << std::endl;
		return 0;
	}
	catch(const std::exception & e)
	{
		std::cerr << "ARENA_MAP_FAILED " << e.what() << std::endl;
		return 1;
	}
}


namespace
{
std::optional<si32> resolveId(const std::string & type, const std::string & name)
{
	std::string scope = ModScope::scopeGame();
	std::string id = name;
	auto colon = name.find(':');
	if(colon != std::string::npos)
	{
		scope = name.substr(0, colon);
		id = name.substr(colon + 1);
	}
	return LIBRARY->identifiers()->getIdentifier(scope, type, id, true);
}

template<typename T>
T requireId(const std::string & type, const std::string & name)
{
	auto id = resolveId(type, name);
	if(!id)
		throw std::runtime_error("unknown " + type + ": " + name);
	return T(*id);
}

std::string sideName(BattleSide side)
{
	return side == BattleSide::ATTACKER ? "attacker" : (side == BattleSide::DEFENDER ? "defender" : "none");
}
}

/// the name of a kind of bonus: the built-in ones by the engine's own list, those of the game's files by their identifier
static std::string bonusName(BonusType type)
{
#define BONUS_NAME(x) #x,
	static const std::vector<std::string> builtin = { BONUS_LIST };
#undef BONUS_NAME
	const auto index = static_cast<size_t>(type);
	if(index < builtin.size())
		return builtin[index];
	return LIBRARY->bth->bonusToString(type);
}

int dumpLibrary(const po::variables_map & vm)
{
	JsonNode out;

	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature)
			continue;
		JsonNode c;
		c["id"].String() = creature->getJsonKey();
		c["name"].String() = creature->getNameSingularTranslated();
		c["level"].Integer() = creature->getLevel();
		c["faction"].String() = creature->getFactionID().hasValue() ? creature->getFactionID().toEntity(LIBRARY)->getJsonKey() : std::string();
		c["aiValue"].Integer() = creature->getAIValue();
		c["fightValue"].Integer() = creature->getFightValue();
		c["hp"].Integer() = creature->getBaseHitPoints();
		c["speed"].Integer() = creature->getBaseSpeed();
		c["attack"].Integer() = creature->getBaseAttack();
		c["defense"].Integer() = creature->getBaseDefense();
		c["damageMin"].Integer() = creature->getBaseDamageMin();
		c["damageMax"].Integer() = creature->getBaseDamageMax();
		c["shots"].Integer() = creature->getBaseShots();
		c["doubleWide"].Bool() = creature->isDoubleWide();
		c["growth"].Integer() = creature->getGrowth();
		c["gold"].Integer() = creature->getRecruitCost(EGameResID::GOLD);
		c["hasUpgrades"].Bool() = creature->hasUpgrades();
		c["special"].Bool() = creature->special;
		// every ability, as the game holds it after all mods: kind of bonus, what it refers to, value
		// (for the catalogue of abilities, arena/ability_catalog.py)
		for(const auto & bonus : creature->getExportedBonusList())
		{
			if(!bonus)
				continue;
			JsonNode b;
			b["type"].String() = bonusName(bonus->type);
			try
			{
				if(bonus->subtype.hasValue())
					b["subtype"].String() = bonus->subtype.toString();
			}
			catch(const std::exception &)
			{
				b["subtype"].String() = "?";
			}
			b["val"].Integer() = bonus->val;
			if(bonus->type == BonusType::SPELL_AFTER_ATTACK || bonus->type == BonusType::SPELL_BEFORE_ATTACK || bonus->type == BonusType::SPELLCASTER
				|| bonus->type == BonusType::SPELL_LIKE_ATTACK || bonus->type == BonusType::ENCHANTER || bonus->type == BonusType::SPECIFIC_SPELL_POWER)
			{
				const SpellID spell = bonus->subtype.as<SpellID>();
				if(spell.hasValue() && spell.toSpell())
					b["spell"].String() = spell.toSpell()->getJsonKey();
			}
			c["bonuses"].Vector().push_back(b);
		}
		out["creatures"].Vector().push_back(c);
	}

	for(const auto & hero : LIBRARY->heroh->objects)
	{
		if(!hero)
			continue;
		JsonNode h;
		h["id"].String() = hero->getJsonKey();
		h["name"].String() = hero->getNameTranslated();
		h["class"].String() = hero->heroClass ? hero->heroClass->getJsonKey() : std::string();
		h["faction"].String() = hero->heroClass ? hero->heroClass->faction.toEntity(LIBRARY)->getJsonKey() : std::string();
		h["magicClass"].Bool() = hero->heroClass && hero->heroClass->affinity == CHeroClass::MAGIC;
		h["special"].Bool() = hero->special;
		for(const auto & [skill, level] : hero->secSkillsInit)
			if(skill.hasValue())
				h["secondary"][skill.toSkill()->getJsonKey()].Integer() = level;
		out["heroes"].Vector().push_back(h);
	}

	// the classes: what a level brings (chances of the four primary skills on levels 2 to 9 and from 10 on, in per
	// cent), how often the game offers each secondary skill (weights), the two start skills and the tavern weights
	for(const auto & heroClass : LIBRARY->heroclassesh->objects)
	{
		if(!heroClass)
			continue;
		JsonNode c;
		c["id"].String() = heroClass->getJsonKey();
		c["faction"].String() = heroClass->faction.hasValue() ? heroClass->faction.toEntity(LIBRARY)->getJsonKey() : std::string();
		c["magicClass"].Bool() = heroClass->affinity == CHeroClass::MAGIC;
		for(int value : heroClass->primarySkillInitial)
			c["primaryInitial"].Vector().emplace_back(value);
		for(int value : heroClass->primarySkillLowLevel)
			c["primaryLow"].Vector().emplace_back(value);
		for(int value : heroClass->primarySkillHighLevel)
			c["primaryHigh"].Vector().emplace_back(value);
		for(const auto & [skill, weight] : heroClass->secSkillProbability)
			if(skill.hasValue() && weight > 0)
				c["secondary"][skill.toSkill()->getJsonKey()].Integer() = weight;
		for(const auto & [faction, weight] : heroClass->selectionProbability)
			if(faction.hasValue() && weight > 0)
				c["tavern"][faction.toEntity(LIBRARY)->getJsonKey()].Integer() = weight;
		out["classes"].Vector().push_back(c);
	}

	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell)
			continue;
		JsonNode sp;
		sp["id"].String() = spell->getJsonKey();
		sp["level"].Integer() = spell->getLevel();
		sp["combat"].Bool() = spell->isCombat();
		sp["adventure"].Bool() = spell->isAdventure();
		sp["special"].Bool() = spell->isSpecial();
		sp["creatureAbility"].Bool() = spell->isCreatureAbility();
		sp["name"].String() = spell->getNameTranslated();
		for(int mastery = 0; mastery < 4; ++mastery)
			sp["cost"].Vector().emplace_back(spell->getCost(mastery));
		spell->forEachSchool([&sp](const SpellSchool & school, bool &)
		{
			sp["schools"].Vector().emplace_back(SpellSchool::encode(school.getNum()));
		});
		out["spells"].Vector().push_back(sp);
	}

	for(const auto & skill : LIBRARY->skillh->objects)
	{
		if(skill)
			out["skills"].Vector().emplace_back(skill->getJsonKey());
	}

	const std::string path = vm["arena-dump-library"].as<std::string>();
	std::ofstream file(path, std::ios::trunc);
	file << out.toString();
	std::cout << "ARENA_LIBRARY " << path << std::endl;
	return 0;
}

// every object of a map with its position, owner and army; heroes with skills, spells and artifacts (a scroll
// with its spell); towns with their buildings and mage guild
static void writeObjects(const CMap & map, JsonNode & out)
{
	for(const auto * obj : map.getObjects<CGObjectInstance>())
	{
		JsonNode o;
		o["id"].Integer() = obj->id.getNum();
		o["type"].String() = obj->getTypeName();
		o["subtype"].String() = obj->getSubtypeName();
		o["objectID"].Integer() = obj->ID.getNum();
		for(int v : {obj->anchorPos().x, obj->anchorPos().y, obj->anchorPos().z})
			o["pos"].Vector().emplace_back(v);
		for(int v : {obj->visitablePos().x, obj->visitablePos().y, obj->visitablePos().z})
			o["visitable"].Vector().emplace_back(v);
		o["owner"].String() = obj->tempOwner.isValidPlayer() ? obj->tempOwner.toString() : std::string("neutral");
		if(const auto * armed = dynamic_cast<const CArmedInstance *>(obj))
		{
			for(const auto & slot : armed->Slots())
			{
				JsonNode st;
				st.Vector().emplace_back(slot.first.getNum());
				st.Vector().emplace_back(slot.second && slot.second->getCreature() ? slot.second->getCreature()->getJsonKey() : std::string("?"));
				st.Vector().emplace_back(slot.second ? slot.second->getCount() : 0);
				o["army"].Vector().push_back(st);
			}
		}
		if(const auto * monster = dynamic_cast<const CGCreature *>(obj))
		{
			o["creature"].String() = monster->getCreatureID().hasValue() ? monster->getCreatureID().toCreature()->getJsonKey() : std::string("?");
			o["character"].Integer() = static_cast<int>(monster->initialCharacter);
			o["stacksCount"].Integer() = monster->stacksCount;
			o["upgradedStack"].Integer() = static_cast<int>(monster->upgradedStackPresence);
			o["neverFlees"].Bool() = monster->neverFlees;
		}
		if(const auto * hero = dynamic_cast<const CGHeroInstance *>(obj))
		{
			o["hero"].String() = hero->getHeroTypeID().hasValue() ? hero->getHeroType()->getJsonKey() : std::string("?");
			o["experience"].Integer() = hero->exp;
			o["level"].Integer() = hero->level;
			o["mana"].Integer() = hero->mana;
			for(auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE, PrimarySkill::SPELL_POWER, PrimarySkill::KNOWLEDGE})
				o["primary"].Vector().emplace_back(hero->getPrimSkillLevel(skill));
			o["class"].String() = hero->getHeroClass() ? hero->getHeroClass()->getJsonKey() : std::string("?");
			for(const auto & spell : hero->getSpellsInSpellbook())
				if(spell.getNum() >= 0)
					o["spells"].Vector().emplace_back(spell.toSpell()->getJsonKey());
			for(const auto & skill : hero->secSkills)
			{
				if(!skill.first.hasValue())
					continue;
				JsonNode sk;
				sk.Vector().emplace_back(LIBRARY->skillh->objects.at(skill.first.getNum())->getJsonKey());
				sk.Vector().emplace_back(static_cast<int>(skill.second));
				o["secondary"].Vector().push_back(sk);
			}
			for(const auto & worn : hero->artifactsWorn)
			{
				const auto * art = worn.second.getID().hasValue() ? map.getArtifactInstance(worn.second.getID()) : nullptr;
				JsonNode a;
				a.Vector().emplace_back(static_cast<int>(worn.first.getNum()));
				a.Vector().emplace_back(art ? art->getType()->getJsonKey() : std::string("?"));
				if(art && art->getScrollSpellID().hasValue())
					a.Vector().emplace_back(art->getScrollSpellID().toSpell()->getJsonKey());
				o["artifacts"].Vector().push_back(a);
			}
			for(const auto & pack : hero->artifactsInBackpack)
			{
				const auto * art = pack.getID().hasValue() ? map.getArtifactInstance(pack.getID()) : nullptr;
				std::string name = art ? art->getType()->getJsonKey() : std::string("?");
				if(art && art->getScrollSpellID().hasValue())
					name += " " + art->getScrollSpellID().toSpell()->getJsonKey();
				o["backpack"].Vector().emplace_back(name);
			}
		}
		if(const auto * town = dynamic_cast<const CGTownInstance *>(obj))
		{
			o["faction"].String() = town->getFactionID().hasValue() ? town->getFactionID().toFaction()->getJsonKey() : std::string("?");
			o["name"].String() = town->getNameTranslated();
			for(const auto & building : town->getBuildings())
				o["buildings"].Vector().emplace_back(building.getNum());
			for(const auto & level : town->spells)
			{
				JsonNode spells;
				for(const auto & spell : level)
					if(spell.hasValue())
						spells.Vector().emplace_back(spell.toSpell()->getJsonKey());
				o["guild"].Vector().push_back(spells);
			}
		}
		out["objects"].Vector().push_back(o);
	}
}

int dumpMap(const po::variables_map & vm)
{
	// what stands where on a map somebody made: every object with its position, owner and army, the
	// heroes with their skills, and the terrain of every tile (to stage the map's fights again on the
	// same tiles - the obstacles of a battlefield follow from the tile)
	const std::string name = vm["arena-dump-map"].as<std::string>();
	const std::string outFile = vm.count("arena-out") ? vm["arena-out"].as<std::string>() : std::string("map.json");
	try
	{
		CMapService mapService;
		EditorCallback callback(nullptr);
		auto map = mapService.loadMap(ResourcePath(name, EResType::MAP), &callback);
		callback.setMap(map.get());
		JsonNode out;
		out["width"].Integer() = map->width;
		out["height"].Integer() = map->height;
		out["levels"].Integer() = map->levels();
		writeObjects(*map, out);
		for(int z = 0; z < map->levels(); ++z)
		{
			JsonNode level;
			for(int y = 0; y < map->height; ++y)
			{
				std::string row;
				for(int x = 0; x < map->width; ++x)
				{
					const auto & t = map->getTile(int3(x, y, z));
					// one letter per tile: the terrain's first letter, water as '~', rock as '#'
					const std::string key = t.getTerrain()->getJsonKey();
					const char letter = t.isWater() ? '~' : (t.getTerrain()->isPassable() ? key.at(key.find(':') == std::string::npos ? 0 : key.find(':') + 1) : '#');
					row += letter;
					out["legend"][std::string(1, letter)].String() = key;
				}
				level.Vector().emplace_back(row);
			}
			out["terrain"].Vector().push_back(level);
		}
		std::ofstream file(outFile, std::ios::trunc);
		file << out.toString();
		// ... and the whole map in the game's own format next to it (a zip of JSON files): quests,
		// rewards, events, victory conditions - everything the map's author set
		mapService.saveMap(map, boost::filesystem::path(outFile + ".vmap"));
		std::cout << "ARENA_MAP_DUMP " << outFile << std::endl;
		return 0;
	}
	catch(const std::exception & e)
	{
		std::cerr << "ARENA_MAP_DUMP_FAILED " << e.what() << std::endl;
		return 1;
	}
}

int dumpSave(const po::variables_map & vm)
{
	// what a saved game holds, as the game itself reads it: the day, the players with their resources,
	// every object with its army (heroes with skills, spells and artifacts, towns with buildings and
	// guild, monsters with their numbers) and how much of each level every team has seen
	const std::string name = vm["arena-dump-save"].as<std::string>();
	const std::string outFile = vm.count("arena-out") ? vm["arena-out"].as<std::string>() : std::string("save.json");
	try
	{
		auto gs = std::make_shared<CGameState>();
		CLoadFile file(boost::filesystem::path(name), gs.get());
		gs->loadGame(file);
		const CMap & map = gs->getMap();
		JsonNode out;
		out["day"].Integer() = gs->getDate(Date::DAY);
		out["width"].Integer() = map.width;
		out["height"].Integer() = map.height;
		out["levels"].Integer() = map.levels();
		for(const auto & [color, state] : gs->players)
		{
			JsonNode p;
			p["team"].Integer() = state.team.getNum();
			p["human"].Bool() = state.isHuman();
			for(int res = 0; res < 7; ++res) // wood, mercury, ore, sulfur, crystal, gems, gold
				p["resources"].Vector().emplace_back(static_cast<int64_t>(state.resources[GameResID(res)]));
			out["players"][color.toString()] = p;
		}
		for(const auto & [id, team] : gs->teams)
		{
			JsonNode t;
			for(int z = 0; z < map.levels(); ++z)
			{
				int seen = 0;
				int land = 0;
				int seenLand = 0;
				for(int y = 0; y < map.height; ++y)
					for(int x = 0; x < map.width; ++x)
					{
						const int3 tile(x, y, z);
						const bool visible = team.fogOfWarMap[tile] != 0;
						const bool passable = map.getTile(tile).getTerrain()->isPassable();
						seen += visible;
						land += passable;
						seenLand += visible && passable;
					}
				JsonNode level;
				level["seen"].Integer() = seen;
				level["passable"].Integer() = land;
				level["seenPassable"].Integer() = seenLand;
				t["levels"].Vector().push_back(level);
			}
			for(const auto & color : team.players)
				t["players"].Vector().emplace_back(color.toString());
			out["teams"].Vector().push_back(t);
		}
		writeObjects(map, out);
		std::ofstream result(outFile, std::ios::trunc);
		result << out.toString();
		std::cout << "ARENA_SAVE_DUMP " << outFile << std::endl;
		return 0;
	}
	catch(const std::exception & e)
	{
		std::cerr << "ARENA_SAVE_DUMP_FAILED " << e.what() << std::endl;
		return 1;
	}
}

int generateBattleMap(const po::variables_map & vm)
{
	const std::string scenarioFile = vm["arena-genbattle"].as<std::string>();
	const std::string outFile = vm.count("arena-out") ? vm["arena-out"].as<std::string>() : std::string("battle.vmap");

	try
	{
		std::ifstream in(scenarioFile);
		std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		JsonNode scenario(reinterpret_cast<const std::byte *>(text.data()), text.size(), scenarioFile);

		auto rng = &CRandomGenerator::getDefault();
		auto map = std::make_unique<CMap>(nullptr);
		map->version = EMapFormat::VCMI;
		map->creationDateTime = std::time(nullptr);
		// "mapSize": [width, height] and "tile": [x, y] - the place of the battle. The obstacles of a
		// battlefield follow from the tile alone, the terrain from the tile and its neighbours (a tile next
		// to water is fought on a beach): a battle of a real map is rebuilt on the same tile.
		const bool placed = !scenario["tile"].isNull();
		map->width = scenario["mapSize"].isNull() ? 10 : static_cast<int>(scenario["mapSize"].Vector().at(0).Integer());
		map->height = scenario["mapSize"].isNull() ? 10 : static_cast<int>(scenario["mapSize"].Vector().at(1).Integer());
		const int3 tile = placed ? int3(static_cast<int>(scenario["tile"].Vector().at(0).Integer()), static_cast<int>(scenario["tile"].Vector().at(1).Integer()), 0) : int3(4, 5, 0);
		map->mapLayers = {MapLayerId::SURFACE};
		map->battleOnly = true;
		map->name.appendRawString(scenario["name"].isNull() ? std::string("Arena battle") : scenario["name"].String());

		EditorCallback callback(map.get());
		map->cb = &callback;

		map->initTerrain();
		map->getEditManager()->clearTerrain(rng);
		map->getEditManager()->getTerrainSelection().selectAll();
		const std::string terrain = scenario["terrain"].isNull() ? std::string("dirt") : scenario["terrain"].String();
		map->getEditManager()->drawTerrain(requireId<TerrainId>("terrain", terrain), 0, rng);
		// "rows": [[firstRow, lastRow, terrain], ...] - bands of another terrain across the map (water north of a beach)
		for(const auto & band : scenario["rows"].Vector())
		{
			const int first = static_cast<int>(band.Vector().at(0).Integer());
			const int last = static_cast<int>(band.Vector().at(1).Integer());
			auto & selection = map->getEditManager()->getTerrainSelection();
			selection.clearSelection();
			selection.selectRange(MapRect(int3(0, first, 0), map->width, last - first + 1));
			map->getEditManager()->drawTerrain(requireId<TerrainId>("terrain", band.Vector().at(2).String()), 0, rng);
		}
		map->getEditManager()->getTerrainSelection().clearSelection();
		// "grid" + "legend": the terrain of every tile as a map somebody made has it - one string per row
		// of the map, one letter per tile, the legend naming each letter's terrain (--arena-dump-map
		// writes both). What lies around a battle's tile decides its field: a tile by the water is a beach.
		for(size_t y = 0; y < scenario["grid"].Vector().size() && static_cast<int>(y) < map->height; ++y)
		{
			const std::string & row = scenario["grid"].Vector()[y].String();
			for(size_t x = 0; x < row.size() && static_cast<int>(x) < map->width; ++x)
				map->getTile(int3(static_cast<int>(x), static_cast<int>(y), 0)).terrainType = requireId<TerrainId>("terrain", scenario["legend"][std::string(1, row[x])].String());
		}

		map->players[0].canComputerPlay = true;
		map->players[0].canHumanPlay = true;
		map->players[1] = map->players[0];

		const auto & sides = scenario["sides"].Vector();
		if(sides.size() != 2)
			throw std::runtime_error("scenario needs exactly 2 sides");

		for(int sel = 0; sel < 2; ++sel)
		{
			const JsonNode & side = sides[sel];
			// "town": {"faction": "core:castle", "fort": 0..3, "buildings": "all" | N} - the second side holds a
			// town and the first side's hero attacks it: a siege (0 no walls, 1 Fort, 2 Citadel, 3 Castle; default 3).
			// "buildings": how many of the town's other buildings stand - the arrows of its towers grow with
			// them; "all" (default) is a town built to the end. With "hero" the side's hero stands in the town,
			// without it the side's "army" is the town's garrison. The game itself starts the battle
			// (TurnOrderProcessor::onGameStarted: the first hero visits the town), as in its battle-only mode.
			std::shared_ptr<CGTownInstance> town;
			if(!side["town"].isNull())
			{
				if(sel != 1)
					throw std::runtime_error("only the second side can hold a town");
				const JsonNode & spec = side["town"];
				const auto faction = requireId<FactionID>("faction", spec["faction"].String());
				auto townFactory = LIBRARY->objtypeh->getHandlerFor(Obj::TOWN, faction);
				town = std::dynamic_pointer_cast<CGTownInstance>(townFactory->create(&callback, townFactory->getTemplates().front()));
				static_cast<CGObjectInstance &>(*town).setOwner(PlayerColor(1));
				town->pos = int3(5, 5, 0);
				const int fort = spec["fort"].isNull() ? 3 : static_cast<int>(spec["fort"].Integer());
				const int limit = spec["buildings"].isNumber() ? static_cast<int>(spec["buildings"].Integer()) : 1000;
				int others = 0;
				for(const auto & number : town->getTown()->getAllBuildings())
				{
					const BuildingID building(number);
					if(building == BuildingID::FORT || building == BuildingID::CITADEL || building == BuildingID::CASTLE)
					{
						if(fort >= 1 + (building == BuildingID::CITADEL) + 2 * (building == BuildingID::CASTLE))
							town->addBuilding(building);
					}
					else if(others++ < limit)
						town->addBuilding(building);
				}
				if(side["hero"].isNull())
				{
					const auto & garrison = side["army"].Vector();
					for(size_t slot = 0; slot < garrison.size() && slot < GameConstants::ARMY_SIZE; ++slot)
					{
						const auto creature = requireId<CreatureID>("creature", garrison[slot].Vector().at(0).String());
						const int count = static_cast<int>(garrison[slot].Vector().at(1).Integer());
						if(count > 0)
							town->getArmy()->setCreature(SlotID(slot), creature, count);
					}
					map->getEditManager()->insertObject(town);
					continue;
				}
			}
			if(!side["guard"].isNull())
			{
				// map guards instead of a hero: a wandering monster the first side's hero attacks; the game
				// splits it into stacks by its own rules (hero strength, position, chance of an upgraded stack)
				if(sel != 1)
					throw std::runtime_error("only the second side can be a guard");
				auto creature = requireId<CreatureID>("creature", side["guard"].Vector().at(0).String());
				int count = static_cast<int>(side["guard"].Vector().at(1).Integer());
				auto guardFactory = LIBRARY->objtypeh->getHandlerFor(Obj::MONSTER, creature);
				auto guard = std::dynamic_pointer_cast<CGCreature>(guardFactory->create(&callback, guardFactory->getTemplates().front()));
				guard->initialCharacter = CGCreature::Character::SAVAGE;
				guard->neverFlees = true;
				guard->notGrowingTeam = true;
				guard->putStack(SlotID(0), std::make_unique<CStackInstance>(&callback, creature, std::max(1, count)));
				// "stacks" / "upgraded": the map's own settings of the monster (number of stacks; an upgraded stack
				// among them: 1 always, 0 never, -1 by the game's rule for the place)
				if(!side["stacks"].isNull())
					guard->stacksCount = static_cast<int>(side["stacks"].Integer());
				if(!side["upgraded"].isNull())
					guard->upgradedStackPresence = static_cast<CGCreature::UpgradedStackPresence>(side["upgraded"].Integer());
				guard->pos = placed ? tile + guard->getVisitableOffset() : int3(5, 5, 0);
				map->getEditManager()->insertObject(guard);
				map->players[1].canComputerPlay = false; // nobody owns the guards
				map->players[1].canHumanPlay = false;
				continue;
			}
			auto heroType = requireId<HeroTypeID>("hero", side["hero"].String());
			auto factory = LIBRARY->objtypeh->getHandlerFor(Obj::HERO, heroType.toHeroType()->heroClass->getId());
			auto templates = factory->getTemplates();
			auto hero = std::dynamic_pointer_cast<CGHeroInstance>(factory->create(&callback, templates.front()));
			hero->setHeroType(heroType);
			hero->setOwner(PlayerColor(sel));
			hero->pos = sel == 0 ? int3(5, 6, 0) : int3(5, 5, 0);
			if(placed && sel == 0)
				hero->pos = tile + int3(0, 1, 0) + hero->getVisitableOffset();

			const auto & primary = side["primary"].Vector();
			for(size_t i = 0; i < GameConstants::PRIMARY_SKILLS; i++)
				hero->pushPrimSkill(PrimarySkill(i), i < primary.size() ? primary[i].Integer() : 0);
			// the hero's level (what a specialty adds grows with it): stored as experience - a map's hero
			// stands at the level of its experience, with the skills the map names and none rolled on top
			if(side["level"].Integer() > 1)
				hero->setExperience(LIBRARY->heroh->reqExp(static_cast<ui32>(side["level"].Integer())), ChangeValueMode::ABSOLUTE);
			// spell points it goes into the battle with (a hero of a new map starts with a full store): the
			// map format has no place for them, so the map's description carries them to the server, which
			// sets them before the battle begins (TurnOrderProcessor::onGameStarted)
			if(sel == 0 && !side["mana"].isNull())
				map->description.appendRawString("arena-mana=" + std::to_string(std::max<int64_t>(0, side["mana"].Integer())));

			hero->clearSlots();
			const auto & army = side["army"].Vector();
			for(size_t slot = 0; slot < army.size() && slot < GameConstants::ARMY_SIZE; ++slot)
			{
				auto creature = requireId<CreatureID>("creature", army[slot].Vector().at(0).String());
				int count = static_cast<int>(army[slot].Vector().at(1).Integer());
				if(count > 0)
					hero->setCreature(SlotID(slot), creature, count);
			}

			bool spellBook = side["spellBook"].isNull() ? !side["spells"].Vector().empty() : side["spellBook"].Bool();
			if(!hero->getArt(ArtifactPosition::SPELLBOOK) && spellBook)
				hero->putArtifact(ArtifactPosition::SPELLBOOK, map->createArtifact(ArtifactID::SPELLBOOK));
			else if(hero->getArt(ArtifactPosition::SPELLBOOK) && !spellBook)
				hero->removeArtifact(ArtifactPosition::SPELLBOOK);

			if(side["warMachines"].Bool())
			{
				hero->putArtifact(ArtifactPosition::MACH1, map->createArtifact(ArtifactID::BALLISTA));
				hero->putArtifact(ArtifactPosition::MACH2, map->createArtifact(ArtifactID::AMMO_CART));
				hero->putArtifact(ArtifactPosition::MACH3, map->createArtifact(ArtifactID::FIRST_AID_TENT));
			}
			// ... or the machines one by one, as the hero of a logged game had them
			for(const auto & machine : side["machines"].Vector())
			{
				if(machine.String() == "ballista" && !hero->getArt(ArtifactPosition::MACH1))
					hero->putArtifact(ArtifactPosition::MACH1, map->createArtifact(ArtifactID::BALLISTA));
				else if(machine.String() == "ammoCart" && !hero->getArt(ArtifactPosition::MACH2))
					hero->putArtifact(ArtifactPosition::MACH2, map->createArtifact(ArtifactID::AMMO_CART));
				else if(machine.String() == "firstAidTent" && !hero->getArt(ArtifactPosition::MACH3))
					hero->putArtifact(ArtifactPosition::MACH3, map->createArtifact(ArtifactID::FIRST_AID_TENT));
			}

			for(const auto & spell : side["spells"].Vector())
				hero->addSpellToSpellbook(requireId<SpellID>("spell", spell.String()));
			// "artifacts": what the hero wears, each in the first slot that takes it
			for(const auto & name : side["artifacts"].Vector())
			{
				const auto id = requireId<ArtifactID>("artifact", name.String());
				const auto slot = ArtifactUtils::getArtAnyPosition(hero.get(), id);
				if(slot == ArtifactPosition::PRE_FIRST)
					throw std::runtime_error("no slot for artifact " + name.String());
				hero->putArtifact(slot, map->createArtifact(id));
			}

			// A new hero object carries the mark "skills of its class" - with it the map is saved without any
			// skills and the game hands the hero its class's two starting skills (and drops the ones named here).
			// The scenario names all the skills there are: none, unless it lists them.
			hero->secSkills.clear();
			for(const auto & skill : LIBRARY->skillh->objects)
				hero->setSecSkillLevel(SecondarySkill(skill->getId()), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
			static const std::map<std::string, MasteryLevel::Type> levels = {
				{"basic", MasteryLevel::BASIC}, {"advanced", MasteryLevel::ADVANCED}, {"expert", MasteryLevel::EXPERT}
			};
			for(const auto & skill : side["secondary"].Vector())
				hero->setSecSkillLevel(requireId<SecondarySkill>("skill", skill.Vector().at(0).String()), levels.at(skill.Vector().at(1).String()), ChangeValueMode::ABSOLUTE);

			map->getEditManager()->insertObject(hero);
			if(town)
				map->getEditManager()->insertObject(town);
		}

		CMapService mapService;
		mapService.saveMap(map, outFile);
		std::cout << "ARENA_BATTLE_MAP " << outFile << std::endl;
		return 0;
	}
	catch(const std::exception & e)
	{
		std::cerr << "ARENA_BATTLE_MAP_FAILED " << e.what() << std::endl;
		return 1;
	}
}

void onBattleResult(CClient & client, const BattleResult & result)
{
	if(!isActive())
		return;

	const CGameState & gs = client.gameState();
	const auto * battle = gs.getBattle(result.battleID);
	if(!battle)
		return;

	JsonNode info;
	info["winnerSide"].String() = sideName(result.winner);
	info["result"].String() = result.result == EBattleResult::NORMAL ? "normal" : (result.result == EBattleResult::ESCAPE ? "escape" : "surrender");

	const JsonNode & battleAIs = arenaSettings()["battleAI"];
	for(BattleSide side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		JsonNode s;
		PlayerColor player = battle->getSidePlayer(side);
		s["player"].String() = player.isValidPlayer() ? player.toString() : std::string("neutral");
		std::string battleAI = "?";
		if(battleAIs.isVector() && player.isValidPlayer() && player.getNum() < static_cast<int>(battleAIs.Vector().size()))
			battleAI = battleAIs.Vector()[player.getNum()].String();
		s["battleAI"].String() = battleAI;

		const CArmedInstance * army = battle->getSideArmy(side);
		uint64_t initial = army ? army->getArmyStrength() : 0;
		uint64_t lost = 0;
		for(const auto & casualty : result.casualties[side])
		{
			lost += static_cast<uint64_t>(casualty.first.toCreature()->getAIValue()) * casualty.second;
			s["lost"][casualty.first.toCreature()->getJsonKey()].Integer() = casualty.second; // creatures lost, by kind
		}
		s["initialStrength"].Integer() = initial;
		s["lostStrength"].Integer() = lost;
		// spell points the side's hero has left (what a fight costs besides troops)
		if(const auto * sideHero = battle->getSideHero(side))
			s["heroMana"].Integer() = sideHero->mana;
		s["remainingFraction"].Float() = initial ? std::max(0.0, 1.0 - static_cast<double>(lost) / initial) : 0.0;
		// battles between players: what each side brought - the hero with his skills and every stack, at the
		// start and at the end (to tell afterwards why a battle of equals went one way)
		if(battle->getSidePlayer(BattleSide::ATTACKER).isValidPlayer() && battle->getSidePlayer(BattleSide::DEFENDER).isValidPlayer())
		{
			if(const auto * sideHero = battle->getSideHero(side))
			{
				JsonNode & h = s["hero"];
				h["type"].String() = sideHero->getHeroTypeID().hasValue() ? sideHero->getHeroType()->getJsonKey() : std::string("?");
				h["level"].Integer() = sideHero->level;
				for(auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE, PrimarySkill::SPELL_POWER, PrimarySkill::KNOWLEDGE})
					h["primary"].Vector().emplace_back(sideHero->getPrimSkillLevel(skill));
				for(const auto & skill : sideHero->secSkills)
					if(skill.first.hasValue())
						h["secondary"][skill.first.toSkill()->getJsonKey()].Integer() = skill.second;
				h["manaMax"].Integer() = sideHero->manaLimit();
				h["morale"].Integer() = sideHero->moraleVal(); // (what the hero gives his army; spells in battle not counted)
				h["luck"].Integer() = sideHero->luckVal();
				// what the hero could have cast, what he did cast, and so the spell points he came with
				for(const auto & spell : sideHero->getSpellsInSpellbook())
					if(spell.hasValue() && !spell.toSpell()->isSpecial() && spell.toSpell()->isCombat())
						h["spellbook"].Vector().emplace_back(spell.toSpell()->getJsonKey());
				int spent = 0;
				for(const auto & spell : battle->getSide(side).usedSpellsHistory)
				{
					if(!spell.hasValue())
						continue;
					h["cast"].Vector().emplace_back(spell.toSpell()->getJsonKey());
					spent += sideHero->getSpellCost(spell.toSpell());
				}
				h["manaStart"].Integer() = sideHero->mana + spent;
				for(const auto & worn : sideHero->artifactsWorn)
					if(const auto * art = worn.second.getArt())
						h["artifacts"].Vector().emplace_back(art->getType()->getJsonKey());
			}
			for(const auto & stack : battle->stacks)
			{
				if(stack->unitSide() != side || stack->isClone() || !stack->unitType())
					continue;
				JsonNode st;
				st.Vector().emplace_back(stack->unitType()->getJsonKey());
				st.Vector().emplace_back(stack->unitBaseAmount());
				st.Vector().emplace_back(stack->alive() ? stack->getCount() : 0);
				s["stacks"].Vector().push_back(st);
			}
		}
		info["sides"].Vector().push_back(s);
	}
	info["rounds"].Integer() = battle->getRound();

	if(!gs.getMap().battleOnly)
	{
		logGlobal->info("ARENA_BATTLE %s", info.toCompactString());
		std::lock_guard lock(arenaMutex);
		if(battle->getSidePlayer(BattleSide::ATTACKER).isValidPlayer() && battle->getSidePlayer(BattleSide::DEFENDER).isValidPlayer())
		{
			const auto * attackerHero = battle->getSideHero(BattleSide::ATTACKER);
			const auto * defenderHero = battle->getSideHero(BattleSide::DEFENDER);
			JsonNode fight;
			auto add = [&fight](int64_t value)
			{
				JsonNode n;
				n.Integer() = value;
				fight.Vector().push_back(n);
			};
			add(gs.getDate(Date::DAY));
			add(battle->getSidePlayer(BattleSide::ATTACKER).getNum());
			add(battle->getSidePlayer(BattleSide::DEFENDER).getNum());
			add(info["sides"].Vector().at(0)["initialStrength"].Integer());
			add(info["sides"].Vector().at(1)["initialStrength"].Integer());
			add(info["sides"].Vector().at(0)["lostStrength"].Integer());
			add(info["sides"].Vector().at(1)["lostStrength"].Integer());
			add(result.winner == BattleSide::ATTACKER ? 0 : 1);
			add(battle->getDefendedTown() ? 1 : 0);
			add(defenderHero ? 1 : 0);
			add(attackerHero ? attackerHero->level : 0);
			add(defenderHero ? defenderHero->level : 0);
			add(result.result == EBattleResult::NORMAL ? 0 : (result.result == EBattleResult::ESCAPE ? 1 : 2));
			// the defender stood in the gate of a town whose garrison held another hero: fought outside the walls, alone
			add(defenderHero && defenderHero->getVisitedTown() && !battle->getDefendedTown() ? 1 : 0);
			playerBattles.push_back(fight);
		}
		for(BattleSide side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		{
			const BattleSide otherSide = side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
			const PlayerColor player = battle->getSidePlayer(side);
			if(!player.isValidPlayer())
				continue;
			const int64_t lost = info["sides"].Vector().at(static_cast<int>(side))["lostStrength"].Integer();
			const int64_t killed = info["sides"].Vector().at(static_cast<int>(otherSide))["lostStrength"].Integer();
			BattleTally & tally = battleTally[player];
			if(battle->getSidePlayer(otherSide).isValidPlayer())
			{
				tally.playerFights++;
				tally.playerFightsWon += result.winner == side ? 1 : 0;
				tally.playerLosses += lost;
				tally.playerKills += killed;
			}
			else
			{
				tally.guardFights++;
				tally.guardFightsLost += result.winner == side ? 0 : 1;
				tally.guardLosses += lost;
				tally.guardKills += killed;
			}
		}
		return;
	}

	std::lock_guard lock(arenaMutex);
	if(finished)
		return;
	finished = true;

	std::optional<PlayerColor> winner;
	if(result.winner == BattleSide::ATTACKER || result.winner == BattleSide::DEFENDER)
		winner = battle->getSidePlayer(result.winner);

	JsonNode extra;
	extra["battle"] = info;
	finishMatch(client, "battle", winner, extra);
}

}
