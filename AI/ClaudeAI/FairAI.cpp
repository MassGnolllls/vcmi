/*
 * FairAI.cpp, part of VCMI engine - FairAI
 *
 * Turn-thread and query handling patterns follow the Nullkiller AI gateway (GPL v2+).
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include <atomic>
#include "FairAI.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGTownInstance.h"

#include "Perception/Perception.h"
#include "Adventure/AdventureAI.h"

#include "../../lib/AsyncRunner.h"
#include "../../lib/StartInfo.h"
#include "../../lib/VCMIDirs.h"
#include "../../lib/logging/CLogger.h"
#include <vstd/DateUtils.h>
#include <fstream>
#include <mutex>
#include "../../lib/UnlockGuard.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/CThreadHelper.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/BattleStateInfoForRetreat.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGObjectInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/serializer/CTypeList.h"

namespace CAI
{

FairAIGateway::FairAIGateway()
	: asyncTasks(std::make_unique<AsyncRunner>())
{
}

FairAIGateway::~FairAIGateway()
{
	finish();
}

std::string FairAIGateway::getBattleAIName() const
{
	// Arena runs may assign a combat AI per player (harness configuration, not game information)
	const JsonNode & list = settings["session"]["arena"]["battleAI"];
	if(list.isVector() && playerID.isValidPlayer() && playerID.getNum() < static_cast<int>(list.Vector().size()))
	{
		const std::string & name = list.Vector()[playerID.getNum()].String();
		if(!name.empty())
			return name;
	}

	// FairAI's own combat module (same library)
	return "ClaudeAI";
}

namespace
{

/// A protocol of our own for every game a human takes part in. The client's log is overwritten
/// with every start of the game; this file is kept (the newest 40 games), so a game can still be
/// looked at days later. Only what FairAI writes itself, from the debug level up.
class GameProtocol : public ILogTarget
{
	std::mutex mutex;
	std::ofstream file;
	time_t game = 0;

public:
	void open(time_t startTime, const std::string & mapName)
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(file.is_open() && game == startTime)
			return;
		if(file.is_open())
			file.close();
		game = startTime;
		try
		{
			namespace fs = boost::filesystem;
			const fs::path folder = VCMIDirs::get().userLogsPath() / "ClaudeAI";
			fs::create_directories(folder);
			// the oldest protocols make room
			std::vector<fs::path> old;
			for(fs::directory_iterator it(folder), end; it != end; ++it)
			{
				if(fs::is_regular_file(it->path()) && it->path().filename().string().rfind("FairAI_", 0) == 0)
					old.push_back(it->path());
			}
			std::sort(old.begin(), old.end());
			for(size_t i = 0; i + 39 < old.size(); ++i)
			{
				boost::system::error_code ignored;
				fs::remove(old[i], ignored);
			}
			const std::string stamp = vstd::getFormattedDateTime(startTime, "%Y-%m-%d_%H-%M-%S");
			std::string map;
			for(char c : mapName)
			{
				if(map.size() >= 30)
					break;
				map += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
			}
			const fs::path path = folder / (std::string("FairAI_") + stamp + (map.empty() ? "" : "_" + map) + ".txt");
			file.open(path.string(), std::ios::out | std::ios::app);
			if(file.is_open())
				file << "=== FairAI game protocol, " << GameConstants::VCMI_VERSION << ", game started " << stamp << " ===" << std::endl;
		}
		catch(const std::exception &)
		{
			// no protocol then: the game goes on
		}
	}

	void write(const LogRecord & record) override
	{
		if(record.level < ELogLevel::DEBUG || record.message.compare(0, 6, "FairAI") != 0)
			return;
		std::lock_guard<std::mutex> lock(mutex);
		if(!file.is_open())
			return;
		static const char * const names[] = {"-", "TRACE", "DEBUG", "INFO", "WARN", "ERROR"};
		const auto time = record.timeStamp.time_of_day();
		char clock[16];
		std::snprintf(clock, sizeof(clock), "%02d:%02d:%02d", static_cast<int>(time.hours()), static_cast<int>(time.minutes()), static_cast<int>(time.seconds()));
		const int level = static_cast<int>(record.level);
		file << clock << ' ' << (level >= 0 && level < 6 ? names[level] : "?") << ' ' << record.message << '\n';
		if(record.level >= ELogLevel::INFO)
			file.flush();
	}
};

/// One protocol for all FairAI players of this process; the logger owns it (the library stays
/// loaded until the game is closed).
GameProtocol * gameProtocol = nullptr;
std::mutex gameProtocolMutex;

void openGameProtocol(const CCallback & cb)
{
	if(std::getenv("FAI_NO_PROTOCOL"))
		return;
	const StartInfo * start = cb.getStartInfo();
	if(!start)
		return;
	bool humanPlays = std::getenv("FAI_PROTOCOL") != nullptr; // (the test bench can ask for one)
	for(const auto & entry : start->playerInfos)
		humanPlays = humanPlays || entry.second.isControlledByHuman();
	if(!humanPlays)
		return; // AI against AI (test bench): the client's own log is kept by whoever runs it
	std::lock_guard<std::mutex> lock(gameProtocolMutex);
	if(!gameProtocol)
	{
		auto target = std::make_unique<GameProtocol>();
		gameProtocol = target.get();
		CLogger::getLogger(CLoggerDomain("ai"))->addTarget(std::move(target));
	}
	gameProtocol->open(start->startTime, start->mapname);
}

}

void FairAIGateway::initGameInterface(std::shared_ptr<Environment> ENV, std::shared_ptr<CCallback> CB)
{
	cb = CB;
	cbc = CB;
	env = ENV;
	human = false;
	playerID = *cb->getPlayerID();
	cb->waitTillRealize = true;

	openGameProtocol(*cb);
	perception = std::make_unique<Perception>(cb, playerID);
	adventure = std::make_unique<AdventureAI>(*this, cb, *perception, playerID);
	logAi->info("FairAI initialised for player %s", playerID.toString());
}

// ------------------------------------------------------------------ turn

void FairAIGateway::yourTurn(QueryID queryID)
{
	++worldEpoch;
	status.addQuery(queryID, "YourTurn");
	executeActionAsync("yourTurn", [this, queryID]() { answerQuery(queryID, 0); });
	const bool hadTurn = status.haveTurn();
	const int serial = ++turnSerial;
	status.startedTurn();
	status.turnInterruption.reset();
	if(hadTurn)
		logAi->warn("FairAI %s: called to move (call %d) while the turn before still counts as running", playerID.toString(), serial);

	asyncTasks->run([this, serial]()
	{
		ScopedThreadName guard("FairAI::makingTurn");
		try
		{
			status.waitTillFree();
			makeTurn(serial);
		}
		catch(const InterruptionRequestedException &)
		{
			logAi->debug("FairAI: turn thread interrupted");
		}
		catch(const TerminationRequestedException &)
		{
			logAi->debug("FairAI: turn thread terminated");
		}
		catch(const std::exception & e)
		{
			logAi->error("FairAI: turn failed with exception: %s", e.what());
			// Never leave the game hanging: end the turn even after an internal error. (A request gives the
			// lock up while it waits for its answer, so this thread must hold it: without it the game stood still.)
			std::shared_lock gsLock(CGameState::mutex);
			endTurn(serial);
		}
	});
}

void FairAIGateway::makeTurn(int serial)
{
	std::shared_lock gsLock(CGameState::mutex);

	const int day = cb->getDate(Date::DAY);
	// In about one long game in twenty a day of ours was lost: the server had ended our turn before
	// this thread came to move (the day had already changed), and the thread then "played" during the
	// enemy's turn - every order refused - beside the thread of our real turn. Whose turn it is, is
	// public: when it is not ours (any more), there is nothing to do and nothing to end.
	if(!cb->isPlayerMakingTurn(playerID))
	{
		bool ours = false;
		{
			auto unlock = vstd::makeUnlockSharedGuard(CGameState::mutex);
			for(int i = 0; i < 20 && !ours; ++i)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
				ours = cb->isPlayerMakingTurn(playerID);
			}
		}
		if(!ours)
		{
			logAi->warn("FairAI %s day %d: called to move (call %d), but the turn is not ours (any more) - nothing done", playerID.toString(), day, serial);
			if(turnSerial.load() == serial)
				status.madeTurn();
			return;
		}
	}
	perception->refresh();
	logAi->info("FairAI %s day %d: %s", playerID.toString(), day, perception->summary());

	adventure->playTurn();

	endTurn(serial);
}

void FairAIGateway::waitTillFree()
{
	auto unlock = vstd::makeUnlockSharedGuard(CGameState::mutex);
	status.waitTillFree();
}

void FairAIGateway::checkInterruption()
{
	status.turnInterruption.interruptionPoint();
}

void FairAIGateway::endTurn(int serial)
{
	if(cb->getPlayerStatus(playerID) != EPlayerStatus::INGAME)
		return;

	int attempts = 0;
	do
	{
		// a turn that began after the one this thread played is not this thread's to end
		if(turnSerial.load() != serial)
		{
			logAi->warn("FairAI %s: the thread of call %d does not end the turn of call %d (after %d request(s))", playerID.toString(), serial, turnSerial.load(), attempts);
			return;
		}
		cb->endTurn();
		++attempts;
		status.turnInterruption.interruptionPoint();
	}
	while(status.haveTurn()); // a request may fail: keep asking until the server confirms
	if(attempts > 1)
		logAi->debug("FairAI %s: the turn of call %d ended at request %d", playerID.toString(), serial, attempts);
}

// ------------------------------------------------------------------ queries

void FairAIGateway::heroGotLevel(const CGHeroInstance * hero, PrimarySkill pskill, std::vector<SecondarySkill> & skills, QueryID queryID)
{
	status.addQuery(queryID, "HeroGotLevel");
	int choice = adventure ? adventure->chooseSkill(hero, skills) : 0;
	{
		std::string offered;
		for(const auto & skill : skills)
			offered += (offered.empty() ? "" : ", ") + (skill.hasValue() ? skill.toSkill()->getJsonKey() : std::string("?"));
		const std::string taken = choice >= 0 && choice < static_cast<int>(skills.size()) && skills[choice].hasValue() ? skills[choice].toSkill()->getJsonKey() : std::string("-");
		logAi->info("FairAI %s: %s reaches level %d (+%s), offered [%s], takes %s", playerID.toString(), hero->getNameTranslated(),
			hero->level, pskill.hasValue() ? PrimarySkill::encode(pskill.getNum()) : std::string("?"), offered, taken);
	}
	executeActionAsync("heroGotLevel", [this, queryID, choice]() { answerQuery(queryID, choice); });
}

void FairAIGateway::commanderGotLevel(const CCommanderInstance * commander, std::vector<ui32> skills, QueryID queryID)
{
	status.addQuery(queryID, "CommanderGotLevel");
	executeActionAsync("commanderGotLevel", [this, queryID]() { answerQuery(queryID, 0); });
}

void FairAIGateway::showBlockingDialog(const std::string & text, const std::vector<Component> & components, QueryID askID, const int soundID, bool selection, bool cancel, bool safeToAutoaccept)
{
	status.addQuery(askID, "BlockingDialog");

	// Yes/no questions are answered "yes" (1) - FairAI only walks into objects it wants to visit.
	// Selections pick the last option (components are indexed 1..n).
	int answer = 0;
	if(selection)
		answer = adventure ? adventure->chooseSelection(components) : static_cast<int>(components.size());
	else if(cancel)
		answer = !adventure || adventure->confirmVisit(components, text) ? 1 : 0;

	executeActionAsync("showBlockingDialog", [this, askID, answer]() { answerQuery(askID, answer); });
}

void FairAIGateway::showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removableUnits, QueryID queryID, const MetaString & customTitle)
{
	status.addQuery(queryID, "GarrisonDialog");
	executeActionAsync("showGarrisonDialog", [this, queryID, up, down, removableUnits]()
	{
		if(adventure && removableUnits)
			adventure->onGarrisonDialog(up, down);
		answerQuery(queryID, 0);
	});
}

void FairAIGateway::showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID askID)
{
	status.addQuery(askID, "TeleportDialog");
	executeActionAsync("showTeleportDialog", [this, askID]() { answerQuery(askID, -1); });
}

void FairAIGateway::showMapObjectSelectDialog(QueryID askID, const Component & icon, const MetaString & title, const MetaString & description, const std::vector<ObjectInstanceID> & objects)
{
	status.addQuery(askID, "MapObjectSelectDialog");
	int choice = objects.empty() ? -1 : objects.front().getNum();
	executeActionAsync("showMapObjectSelectDialog", [this, askID, choice]() { answerQuery(askID, choice); });
}

std::optional<BattleAction> FairAIGateway::makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState)
{
	// A battle that stands still for good (the battle AI has tried attacking with everything): it
	// must end, or the whole game stands still with it. Buying the army free if that is worth its
	// price, else fleeing, else buying it free at any price we can pay.
	const BattleVerdict standing = battleVerdict(playerID);
	if(standing.deadlock && battleState.ourHero)
	{
		auto battle = cb->getBattle(battleID);
		const int cost = battleState.canSurrender && battle ? battle->battleGetSurrenderCost() : -1;
		const bool worth = cost >= 0 && adventure && adventure->surrenderWorth(cost, standing.ownValue, 0);
		if(worth || (!battleState.canFlee && cost >= 0 && cost <= cb->getResourceAmount(GameResID::GOLD)))
		{
			logAi->info("FairAI %s: %s buys its army free for %d gold - the battle stands still and our attacks change nothing", playerID.toString(),
				battleState.ourHero->getNameTranslated(), cost);
			if(adventure)
				adventure->noteSurrender(battleState.ourHero->getHeroTypeID());
			return BattleAction::makeSurrender(battleState.ourSide);
		}
		if(battleState.canFlee)
		{
			logAi->info("FairAI %s: %s leaves a battle that stands still - our attacks change nothing", playerID.toString(),
				battleState.ourHero->getNameTranslated());
			return BattleAction::makeRetreat(battleState.ourSide);
		}
		return std::nullopt;
	}
	// A lost battle costs the army either way; fleeing keeps the hero (level, skills, artifacts),
	// who can be hired again. Without a town there is nothing to flee to.
	if(!battleState.canFlee || !battleState.ourHero || cb->getTownsInfo().empty())
		return std::nullopt;
	// Test hook for the arena (FAI_TEST_FLEE=<day>): from that day on our most experienced hero flees
	// from the first battle against an enemy hero in which it may - once. What happens to a main hero
	// that fled (hired back? leading again?) cannot be counted in wins; it is staged and read in the log.
	if(const char * test = std::getenv("FAI_TEST_FLEE"))
	{
		static std::atomic<bool> fled{false};
		bool best = battleState.ourHero->level >= 6;
		for(const auto * hero : cb->getHeroesInfo())
			best = best && hero->level <= battleState.ourHero->level;
		if(best && cb->getDate(Date::DAY) >= std::atoi(test) && battleState.enemyHero && !fled.exchange(true))
		{
			logAi->info("FairAI %s: %s (level %d) flees from a battle - staged by FAI_TEST_FLEE", playerID.toString(),
				battleState.ourHero->getNameTranslated(), static_cast<int>(battleState.ourHero->level));
			if(adventure)
				adventure->noteRetreat(battleState.ourHero);
			return BattleAction::makeRetreat(battleState.ourSide);
		}
	}
	// A battle our simulator sees as lost: buying the army free keeps all of it - if we have the gold
	// and the army is worth more to us than that gold (and than what it would still kill).
	const BattleVerdict verdict = battleVerdict(playerID);
	if(verdict.lost && battleState.canSurrender && adventure)
	{
		auto battle = cb->getBattle(battleID);
		const int cost = battle ? battle->battleGetSurrenderCost() : -1;
		if(cost >= 0 && adventure->surrenderWorth(cost, verdict.ownValue, verdict.enemyLoss))
		{
			logAi->info("FairAI %s: %s surrenders a lost battle for %d gold (army value %.0f, would still kill %.0f)", playerID.toString(),
				battleState.ourHero->getNameTranslated(), cost, verdict.ownValue, verdict.enemyLoss);
			adventure->noteSurrender(battleState.ourHero->getHeroTypeID());
			// Our main hero that bought its army free leads again when it is back, as after a retreat (rehireLeader). In a logged
			// game the lead went to a collector of level 5 for that one day, stayed there - and the army of 303,000 with it.
			if(adventure->parameters().surrender >= 2)
				adventure->noteRetreat(battleState.ourHero);
			return BattleAction::makeSurrender(battleState.ourSide);
		}
	}
	if(verdict.siegeLost && battleState.ourHero->level >= 4)
	{
		// (siegeFlee) the army is lost before these walls, the hero need not be
		logAi->info("FairAI %s: %s (level %d) leaves a siege that is lost", playerID.toString(), battleState.ourHero->getNameTranslated(), static_cast<int>(battleState.ourHero->level));
		if(adventure)
			adventure->noteRetreat(battleState.ourHero);
		return BattleAction::makeRetreat(battleState.ourSide);
	}
	const double ours = static_cast<double>(battleState.getOurStrength());
	const double theirs = std::max<double>(1.0, static_cast<double>(battleState.getEnemyStrength()));
	// (fleeAll) a hero of any level flees from a battle against an enemy hero: what it would still kill is
	// little, and the enemy hero does not get the 500 for our hero nor anything for the army it did not kill
	const bool anyLevel = adventure && adventure->parameters().fleeAll && battleState.enemyHero;
	if(ours / theirs < 0.25 && (battleState.ourHero->level >= 4 || anyLevel))
	{
		logAi->info("FairAI %s: %s retreats from a lost battle (%.0f vs %.0f)", playerID.toString(), battleState.ourHero->getNameTranslated(), ours, theirs);
		if(adventure)
			adventure->noteRetreat(battleState.ourHero);
		return BattleAction::makeRetreat(battleState.ourSide);
	}
	return std::nullopt;
}

void FairAIGateway::showTavernWindow(const CGObjectInstance * object, const CGHeroInstance * visitor, QueryID queryID)
{
	status.addQuery(queryID, "TavernWindow");
	executeActionAsync("showTavernWindow", [this, queryID]() { answerQuery(queryID, 0); });
}

void FairAIGateway::showMarketWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID)
{
	status.addQuery(queryID, "MarketWindow");
	executeActionAsync("showMarketWindow", [this, queryID, market, visitor]()
	{
		if(adventure)
			adventure->onMarket(market, visitor);
		answerQuery(queryID, 0);
	});
}

void FairAIGateway::showUniversityWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID)
{
	status.addQuery(queryID, "UniversityWindow");
	executeActionAsync("showUniversityWindow", [this, queryID, market, visitor]()
	{
		if(adventure)
			adventure->onUniversity(market, visitor);
		answerQuery(queryID, 0);
	});
}

void FairAIGateway::showRecruitmentDialog(const CGDwelling * dwelling, const CArmedInstance * dst, int level, QueryID queryID)
{
	status.addQuery(queryID, "RecruitmentDialog");
	executeActionAsync("showRecruitmentDialog", [this, queryID, dwelling, dst]()
	{
		if(adventure)
			adventure->recruitAtDwelling(dwelling, dst);
		answerQuery(queryID, 0);
	});
}

void FairAIGateway::heroExchangeStarted(ObjectInstanceID hero1, ObjectInstanceID hero2, QueryID queryID)
{
	status.addQuery(queryID, "HeroExchange");
	executeActionAsync("heroExchangeStarted", [this, queryID, hero1, hero2]()
	{
		if(adventure)
			adventure->onHeroExchange(hero1, hero2);
		answerQuery(queryID, 0);
	});
}

void FairAIGateway::answerQuery(QueryID queryID, int selection)
{
	if(queryID != QueryID(-1))
		cb->selectionMade(selection, queryID);
}

void FairAIGateway::executeActionAsync(const std::string & description, const std::function<void()> & whatToDo)
{
	if(!asyncTasks)
		throw std::runtime_error("FairAI: attempt to execute task on shut down AI");

	asyncTasks->run([description, whatToDo]() noexcept
	{
		ScopedThreadName guard("FairAI::" + description);
		std::shared_lock gsLock(CGameState::mutex);
		try
		{
			whatToDo();
		}
		catch(const TerminationRequestedException &)
		{
			logAi->debug("FairAI: %s terminated", description);
		}
		catch(const std::exception & e)
		{
			logAi->error("FairAI: %s failed: %s", description, e.what());
		}
	});
}

// ------------------------------------------------------------------ bookkeeping

void FairAIGateway::requestSent(const CPackForServer * pack, int requestID)
{
	++worldEpoch;
	if(auto reply = dynamic_cast<const QueryReply *>(pack))
		status.attemptedAnsweringQuery(reply->qid, requestID);
}

void FairAIGateway::requestRealized(PackageApplied * pa)
{
	++worldEpoch;
	if(status.haveTurn() && pa->packType == CTypeList::getInstance().getTypeID<EndTurn>(nullptr) && pa->result)
		status.madeTurn();

	if(pa->packType == CTypeList::getInstance().getTypeID<QueryReply>(nullptr))
		status.receivedAnswerConfirmation(pa->requestID, pa->result);
}

void FairAIGateway::playerBlocked(int reason, bool start)
{
	// (moveWait) The server tells the player when the movement of one of its heroes begins and when
	// all of it is done - the battle against the guards, the visit of what lies behind them, every
	// question on the way. The turn thread waits for that (Status::waitTillFree).
	if(moveWait && reason == PlayerBlocked::ONGOING_MOVEMENT)
		status.setMove(start);
}

void FairAIGateway::heroVisit(const CGHeroInstance * visitor, const CGObjectInstance * visitedObj, bool start)
{
	++worldEpoch;
	status.heroVisit(visitedObj, start);
}

void FairAIGateway::tileRevealed(const FowTilesType & pos)
{
	++worldEpoch;
	if(!pos.empty())
		++newLand;
	if(perception)
		perception->onTilesRevealed(pos);
}

void FairAIGateway::tileHidden(const FowTilesType & pos)
{
	++worldEpoch;
	if(perception)
		perception->onTilesHidden(pos);
}

void FairAIGateway::objectRemoved(const CGObjectInstance * obj, const PlayerColor & initiator)
{
	++worldEpoch;
	if(adventure && obj && initiator == playerID)
		adventure->notePickup(obj); // (weekly report) what our heroes picked up
	if(perception && obj)
		perception->onObjectRemoved(obj->id);
}

void FairAIGateway::gameOver(PlayerColor player, const EVictoryLossCheckResult & victoryLossCheckResult)
{
	if(player == playerID)
	{
		logAi->info("FairAI %s: game over, %s", playerID.toString(), victoryLossCheckResult.victory() ? "victory" : "defeat");
		status.turnInterruption.interruptThread();
	}
}

void FairAIGateway::battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed)
{
	status.setBattle(BattleState::ONGOING_BATTLE);
	// diagnostics: who fights whom, with which (own, exact) strength
	{
		auto describe = [](const CCreatureSet * army, const CGHeroInstance * hero)
		{
			std::string who = hero ? hero->getNameTranslated() : std::string("army");
			return who + " (" + std::to_string(army ? army->getArmyStrength() : 0) + ")";
		};
		const bool weAttack = side == BattleSide::ATTACKER;
		logAi->info("FairAI %s battle at %s: %s %s %s", playerID.toString(), tile.toString(),
			describe(weAttack ? army1 : army2, weAttack ? hero1 : hero2), weAttack ? "attacks" : "is attacked by",
			weAttack ? (hero2 ? hero2->getNameTranslated() : std::string("guards")) : (hero1 ? hero1->getNameTranslated() : std::string("monsters")));
		battleSide = side;
		battleTile = tile;
		if(weAttack)
			++attacks;
		battleOwnStrength = weAttack ? (army1 ? army1->getArmyStrength() : 0) : (army2 ? army2->getArmyStrength() : 0);
		battleEnemyStrength = weAttack ? (army2 ? army2->getArmyStrength() : 0) : (army1 ? army1->getArmyStrength() : 0);

		// calibration (log only, never used for decisions): what the UI showed vs. the real enemy
		const CCreatureSet * enemyArmy = weAttack ? army2 : army1;
		const CGHeroInstance * enemyHero = weAttack ? hero2 : hero1;
		const auto * enemyArmed = dynamic_cast<const CArmedInstance *>(enemyArmy);
		if(enemyArmed && perception)
		{
			ObservedArmy seen = perception->observeArmy(enemyArmed);
			logAi->info("FairAI %s calibration: enemy %s observed %llu..%llu (expected %llu), actual %llu, hero factor %.2f",
				playerID.toString(), enemyHero ? "hero" : "army", (unsigned long long)seen.minStrength(), (unsigned long long)seen.maxStrength(),
				(unsigned long long)seen.expectedStrength(), (unsigned long long)enemyArmy->getArmyStrength(), enemyHero ? enemyHero->getFightingStrength() : 1.0);
		}
	}
	if(const CGHeroInstance * own = side == BattleSide::ATTACKER ? hero1 : hero2; own && logAi->isDebugEnabled())
	{
		// diagnostics: our own hero as it goes into the battle - arena/game_fights.py stages the fights of
		// logged games again with the hero as it was (skills with artifacts counted in, spell points, spells)
		std::string skills;
		for(const auto & skill : own->secSkills)
		{
			if(skill.first.hasValue() && skill.second > 0)
				skills += (skills.empty() ? "" : ",") + LIBRARY->skillh->objects.at(skill.first.getNum())->getJsonKey() + "=" + std::to_string(static_cast<int>(skill.second));
		}
		std::string spells;
		for(const auto & spell : LIBRARY->spellh->objects)
		{
			if(spell && spell->isCombat() && !spell->isCreatureAbility() && own->canCastThisSpell(spell.get()))
				spells += (spells.empty() ? "" : ",") + spell->getJsonKey();
		}
		std::string machines;
		for(const auto & machine : {std::make_pair(ArtifactID(ArtifactID::BALLISTA), "ballista"), std::make_pair(ArtifactID(ArtifactID::AMMO_CART), "ammoCart"), std::make_pair(ArtifactID(ArtifactID::FIRST_AID_TENT), "firstAidTent")})
		{
			if(own->hasArt(machine.first, true))
				machines += (machines.empty() ? "" : ",") + std::string(machine.second);
		}
		logAi->debug("FairAI %s battle hero|%s|%d|%d|%d|%d|%d|%d|%d|%s|%s|%s", playerID.toString(), own->getHeroType()->getJsonKey(), static_cast<int>(own->level),
			own->getPrimSkillLevel(PrimarySkill::ATTACK), own->getPrimSkillLevel(PrimarySkill::DEFENSE), own->getPrimSkillLevel(PrimarySkill::SPELL_POWER),
			own->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), static_cast<int>(own->mana), static_cast<int>(own->manaLimit()), skills, spells, machines);
	}
	CAdventureAI::battleStart(battleID, army1, army2, tile, hero1, hero2, side, replayAllowed);
	if(adventure)
	{
		// (fightForecast 2) our hero attacks wandering monsters: the battle shows how many there are.
		// The simulator's forecast for that number is set against the real loss when the fight ends.
		const auto * monsters = side == BattleSide::ATTACKER && hero1 && !hero2 ? dynamic_cast<const CGCreature *>(army2) : nullptr;
		int count = 0;
		if(monsters)
		{
			for(const auto & slot : monsters->Slots())
				count += slot.second ? slot.second->getCount() : 0;
		}
		adventure->noteGuardFightStart(monsters ? hero1 : nullptr, monsters ? monsters->getCreatureID() : CreatureID(), count, monsters);
	}
	if(auto battle = cb->getBattle(battleID))
	{
		// In battle the game shows the enemy hero's primary skills (its window on the battlefield):
		// remembered for the next time we judge a fight against that hero.
		const CGHeroInstance * enemyHero = side == BattleSide::ATTACKER ? hero2 : hero1;
		battleEnemyHero = enemyHero ? enemyHero->getHeroTypeID().getNum() : -1;
		const CGHeroInstance * ownHero = side == BattleSide::ATTACKER ? hero1 : hero2;
		battleOwnHero = ownHero ? ownHero->id.getNum() : -1;
		battleSiege = battle->battleGetDefendedTown() != nullptr;
		battleDay = cb->getDate(Date::DAY);
		if(enemyHero && adventure)
		{
			// What the battle window shows of either hero - primary skills, morale, luck, spell points -
			// built the way the game's own interface builds it (client/battle/BattleHero.cpp). The
			// callback's battleGetHeroInfo hands out the bare name for the enemy's hero, so until
			// 17.11.2026 nothing was ever remembered here.
			InfoAboutHero shown;
			shown.initFromHero(enemyHero, InfoAboutHero::EInfoLevel::INBATTLE);
			if(shown.details && shown.details->primskills.size() >= 4)
			{
				// calibration (log only): what we took this hero for, against what the battle shows of it
				logAi->info("FairAI %s calibration: enemy hero %s shows attack %d defence %d power %d knowledge %d, army %llu; we had: %s", playerID.toString(),
					enemyHero->getNameTranslated(), shown.details->primskills[0], shown.details->primskills[1], shown.details->primskills[2], shown.details->primskills[3],
					static_cast<unsigned long long>(battleEnemyStrength), adventure->describeEstimate(enemyHero->getHeroTypeID()));
				adventure->noteHeroSkills(enemyHero->getHeroTypeID(), {shown.details->primskills[0], shown.details->primskills[1], shown.details->primskills[2], shown.details->primskills[3]});
			}
		}
		if(const auto * town = battle->battleGetDefendedTown(); town && town->fortLevel() > CGTownInstance::NONE)
			logAi->info("FairAI %s battle is a siege of %s (fort level %d)", playerID.toString(), town->getNameTranslated(), static_cast<int>(town->fortLevel()));
	}
}

void FairAIGateway::actionStarted(const BattleID & battleID, const BattleAction & action)
{
	if(logAi->isDebugEnabled())
	{
		if(auto battle = cb->getBattle(battleID))
		{
			const auto * unit = battle->battleGetStackByID(action.stackNumber, false);
			logAi->debug("FairAI %s battle action: %s %s", playerID.toString(),
				unit ? unit->getDescription() : std::string("hero/other"), action.toString());
		}
	}
	CAdventureAI::actionStarted(battleID, action);
}

void FairAIGateway::battleStacksAttacked(const BattleID & battleID, const std::vector<BattleStackAttacked> & bsa, bool ranged)
{
	if(logAi->isDebugEnabled())
	{
		if(auto battle = cb->getBattle(battleID))
		{
			for(const auto & hit : bsa)
			{
				const auto * target = battle->battleGetStackByID(hit.stackAttacked, false);
				const auto * attacker = battle->battleGetStackByID(hit.attackerID, false);
				logAi->debug("FairAI %s battle hit: %s -> %s, damage %lld, killed %u%s", playerID.toString(),
					attacker ? attacker->getDescription() : std::string("?"), target ? target->getDescription() : std::string("?"),
					static_cast<long long>(hit.damageAmount), hit.killedAmount, ranged ? " (ranged)" : "");
			}
		}
	}
	CAdventureAI::battleStacksAttacked(battleID, bsa, ranged);
}

void FairAIGateway::battleSpellCast(const BattleID & battleID, const BattleSpellCast * sc)
{
	if(sc)
	{
		logAi->info("FairAI %s battle spell: %s %s casts %s on %d units", playerID.toString(), sc->side == battleSide ? "our" : "enemy",
			sc->castByHero ? "hero" : "creature", sc->spellID.toSpell()->getNameTranslated(), static_cast<int>(sc->affectedCres.size()));
		// what an enemy hero casts in front of us is remembered: a hero that slows a whole army is
		// worth far more than its army and its attack and defence say
		if(sc->castByHero && sc->side != battleSide && battleEnemyHero >= 0 && adventure)
			adventure->noteHeroSpell(HeroTypeID(battleEnemyHero), sc->spellID, static_cast<int>(sc->affectedCres.size()));
	}
	CAdventureAI::battleSpellCast(battleID, sc);
}

void FairAIGateway::battleEnd(const BattleID & battleID, const BattleResult * br, QueryID queryID)
{
	status.setBattle(BattleState::ENDING_BATTLE);
	if(br)
	{
		int lost = 0;
		uint64_t lostValue = 0;
		for(const auto & entry : br->casualties[battleSide])
		{
			lost += entry.second;
			lostValue += static_cast<uint64_t>(entry.second) * entry.first.toCreature()->getAIValue();
		}
		logAi->info("FairAI %s battle result: %s, %d of our creatures died (value %llu of %llu, enemy %llu)", playerID.toString(),
			br->winner == battleSide ? "won" : "lost", lost, (unsigned long long)lostValue, (unsigned long long)battleOwnStrength,
			(unsigned long long)battleEnemyStrength);
		if(adventure)
			adventure->noteGuardFightEnd(br->winner == battleSide, battleOwnStrength > 0 ? std::min(1.0, static_cast<double>(lostValue) / static_cast<double>(battleOwnStrength)) : 0.0);
		if(battleEnemyHero >= 0 && adventure)
		{
			// the result window shows both sides' casualties: what is left of that hero's army is known
			const BattleSide other = battleSide == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
			uint64_t enemyLost = 0;
			for(const auto & entry : br->casualties[other])
				enemyLost += static_cast<uint64_t>(entry.second) * entry.first.toCreature()->getAIValue();
			const double remaining = battleEnemyStrength > 0 ? 1.0 - std::min(1.0, static_cast<double>(enemyLost) / static_cast<double>(battleEnemyStrength)) : 0.0;
			const double ownLostShare = battleOwnStrength > 0 ? std::min(1.0, static_cast<double>(lostValue) / static_cast<double>(battleOwnStrength)) : 0.0;
			adventure->noteBattleOutcome(HeroTypeID(battleEnemyHero), br->winner == battleSide, remaining,
				static_cast<double>(battleOwnStrength), static_cast<double>(battleEnemyStrength), battleTile,
				battleOwnHero, battleSide == BattleSide::ATTACKER, battleSiege, ownLostShare, battleDay);
		}
	}
	CAdventureAI::battleEnd(battleID, br, queryID);
	// the battle AI shares our callback (another one than FairAI's, e.g. MMAI with its fallback, may leave
	// waitTillRealize switched off): our requests are answered before we go on
	cb->waitTillRealize = true;

	if(queryID != QueryID::NONE && cb->getPlayerState(playerID)->isHuman())
	{
		// only happens when FairAI auto-plays for a human player
		status.addQuery(queryID, "ConfirmBattleResult");
		executeActionAsync("battleEnd", [this, queryID]() { answerQuery(queryID, 0); });
	}
}

void FairAIGateway::battleEnded()
{
	status.setBattle(BattleState::NO_BATTLE);
}

void FairAIGateway::finish()
{
	status.turnInterruption.interruptThread();
	if(asyncTasks)
	{
		asyncTasks->wait();
		asyncTasks.reset();
	}
}

}
