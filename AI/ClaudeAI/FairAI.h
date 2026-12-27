/*
 * FairAI.h, part of VCMI engine - FairAI
 *
 * FairAI: an adventure + combat AI for VCMI that plays without cheats.
 * No map reveal, no resource bonuses beyond what the difficulty gives humans,
 * no knowledge a human player in the same seat would not have (see Perception/).
 *
 * Phase 0 skeleton: correct event/query handling and turn thread; the turn itself
 * only refreshes the perception memory and ends the turn. Combat is delegated to
 * VCMI's BattleAI until FairAI's own combat module lands (Phase 1).
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <atomic>
#include "../../lib/callback/CAdventureAI.h"
#include "Status.h"
#include "../../lib/battle/BattleSide.h"

VCMI_LIB_NAMESPACE_BEGIN
class AsyncRunner;
VCMI_LIB_NAMESPACE_END

namespace CAI
{

class Perception;
class AdventureAI;

class DLL_EXPORT FairAIGateway : public CAdventureAI
{
public:
	FairAIGateway();
	~FairAIGateway() override;

	// ---- CAdventureAI / CGameInterface ----
	std::string getBattleAIName() const override;
	void initGameInterface(std::shared_ptr<Environment> env, std::shared_ptr<CCallback> CB) override;
	void yourTurn(QueryID queryID) override;
	void finish() override;

	void heroGotLevel(const CGHeroInstance * hero, PrimarySkill pskill, std::vector<SecondarySkill> & skills, QueryID queryID) override;
	void commanderGotLevel(const CCommanderInstance * commander, std::vector<ui32> skills, QueryID queryID) override;
	void showBlockingDialog(const std::string & text, const std::vector<Component> & components, QueryID askID, const int soundID, bool selection, bool cancel, bool safeToAutoaccept) override;
	void showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removableUnits, QueryID queryID, const MetaString & customTitle) override;
	void showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID askID) override;
	void showMapObjectSelectDialog(QueryID askID, const Component & icon, const MetaString & title, const MetaString & description, const std::vector<ObjectInstanceID> & objects) override;
	std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState) override;

	// ---- events that carry a query and must be answered ----
	void showTavernWindow(const CGObjectInstance * object, const CGHeroInstance * visitor, QueryID queryID) override;
	void showMarketWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID) override;
	void showUniversityWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID) override;
	void showRecruitmentDialog(const CGDwelling * dwelling, const CArmedInstance * dst, int level, QueryID queryID) override;
	void heroExchangeStarted(ObjectInstanceID hero1, ObjectInstanceID hero2, QueryID queryID) override;

	// ---- bookkeeping events ----
	void invalidatePaths() override { ++worldEpoch; }
	void requestSent(const CPackForServer * pack, int requestID) override;
	void requestRealized(PackageApplied * pa) override;
	void heroVisit(const CGHeroInstance * visitor, const CGObjectInstance * visitedObj, bool start) override;
	void tileRevealed(const FowTilesType & pos) override;
	void tileHidden(const FowTilesType & pos) override;
	void objectRemoved(const CGObjectInstance * obj, const PlayerColor & initiator) override;
	void gameOver(PlayerColor player, const EVictoryLossCheckResult & victoryLossCheckResult) override;

	// ---- battle bookkeeping (combat itself is forwarded by CAdventureAI) ----
	void battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed) override;
	void battleEnd(const BattleID & battleID, const BattleResult * br, QueryID queryID) override;
	// battle diagnostics (debug log) and the spells the enemy has shown us
	void actionStarted(const BattleID & battleID, const BattleAction & action) override;
	void battleStacksAttacked(const BattleID & battleID, const std::vector<BattleStackAttacked> & bsa, bool ranged) override;
	void battleSpellCast(const BattleID & battleID, const BattleSpellCast * sc) override;
	void battleEnded() override;

	// ---- used by the adventure module
	/// Waits until no dialog, battle, visit or movement is pending (releases the gamestate lock meanwhile)
	void waitTillFree();
	/// (battleSettle) a quiet time after every battle before the next request
	void setBattleSettle(int ms) { status.setSettle(ms); }
	/// (moveWait) wait for the server's notice that a hero's movement is done
	void setMoveWait(bool on) { moveWait = on; }
	void playerBlocked(int reason, bool start) override;
	/// Counts everything that can change the world: as long as it stands still, nothing we asked for is under way or has
	/// come in, and what was computed from the map holds (AdventureAI::computePaths)
	uint64_t epoch() const { return worldEpoch.load(); }
	/// how often land we had not seen has come into view
	uint64_t discoveries() const { return newLand.load(); }
	int attacksBegun() const { return attacks.load(); }
	/// Throws if the turn was interrupted (game over, shutdown)
	void checkInterruption();

private:
	std::shared_ptr<CCallback> cb;
	std::unique_ptr<AsyncRunner> asyncTasks;
	std::unique_ptr<Perception> perception;
	std::unique_ptr<AdventureAI> adventure; // after perception: destroyed first
	Status status;
	std::atomic<bool> moveWait{false};
	std::atomic<uint64_t> worldEpoch{0};
	std::atomic<uint64_t> newLand{0};
	BattleSide battleSide = BattleSide::NONE;
	std::atomic<int> attacks{0};                 ///< battles our heroes began so far (fightCounts)
	uint64_t battleOwnStrength = 0; ///< our army strength when the battle started (loss calibration log)
	uint64_t battleEnemyStrength = 0;
	int battleEnemyHero = -1; ///< hero type of the enemy hero in the running battle (-1: none)
	int3 battleTile = int3(-1, -1, -1); ///< where the running battle is fought
	int battleOwnHero = -1;  ///< our hero in the running battle (object id, -1: none) - for the calibration record
	bool battleSiege = false; ///< the running battle is fought at the walls of a town
	int battleDay = 0;

	void makeTurn(int serial);
	void endTurn(int serial);
	/// counts the calls to move: a turn thread that is late must not end a turn that began after its own
	std::atomic<int> turnSerial{0};
	void answerQuery(QueryID queryID, int selection);
	/// Runs on a worker thread with a shared gamestate lock. Needed because requests
	/// may not be sent from the thread that delivers game events.
	void executeActionAsync(const std::string & description, const std::function<void()> & whatToDo);
};

}
