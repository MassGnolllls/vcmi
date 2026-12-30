/*
 * FairBattleAI.h, part of VCMI engine - Claude AI (branched from FairAI's lab state V170)
 *
 * Claude AI's combat AI. The file and class names are FairAI's on purpose: a diff against AI/FairAI
 * shows exactly what differs.
 *
 * Decision per unit:
 *  1. special units (catapult, first aid tent, berserk, creature spell casters), the hero's
 *     spells and a siege against standing walls are still handled by components of VCMI's BattleAI
 *     (compiled into the plugin). A battle in a town without walls is a field battle (fieldTowns).
 *  2. all regular unit actions are chosen by look-ahead search: every legal attack, shot, a few
 *     move targets, wait and defend are played forward in CombatSim.
 *     Against guards: under each of our plans (hold, advance, lie in wait, close ranks, stalk,
 *     drain, kite) for eight rounds, the guards by GuardModel; the best plan counts.
 *     Against heroes: to the end of this round, with battleNextPct per cent weight for one more
 *     (the header said "this round and two more" until 24.12.2026, which the code does not do).
 *  3. (deepSearch, off by default) against guards the best candidates of step 2 are searched
 *     further: our next decisions are tried too, the plans only finish the fight (DeepSearch.h).
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../../lib/callback/CBattleGameInterface.h"
#include "../../../lib/battle/AutocombatPreferences.h"
#include "../../../lib/battle/BattleSide.h"
#include "../../../lib/battle/BattleAction.h"
#include "CombatSim.h"

VCMI_LIB_NAMESPACE_BEGIN
class CBattleCallback;
class CBattleInfoCallback;
class CBattleInfoEssentials;
class CStack;
class BattleAction;
class Environment;
VCMI_LIB_NAMESPACE_END

VCMI_LIB_NAMESPACE_BEGIN
struct BattleStackAttacked;
VCMI_LIB_NAMESPACE_END

class CBattleAI;
class HypotheticBattle;

namespace CAI::Combat
{

class SimState;
struct SimAction;

class FairBattleAI : public CBattleGameInterface
{
public:
	FairBattleAI();
	~FairBattleAI() override;

	void initBattleInterface(std::shared_ptr<Environment> ENV, std::shared_ptr<CBattleCallback> CB) override;
	void initBattleInterface(std::shared_ptr<Environment> ENV, std::shared_ptr<CBattleCallback> CB, AutocombatPreferences preferences) override;

	void activeStack(const BattleID & battleID, const CStack * stack) override;
	void yourTacticPhase(const BattleID & battleID, int distance) override;
	void battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed) override;
	/// Unit lab (FAI_SIMCHECK=1): before every action of any unit the simulator predicts its result,
	/// afterwards the prediction is compared with what the game did. One log line per action;
	/// arena/unit_lab.py turns them into a list of what the simulator gets wrong, per creature.
	void actionStarted(const BattleID & battleID, const BattleAction & action) override;
	void actionFinished(const BattleID & battleID, const BattleAction & action) override;
	void battleStacksAttacked(const BattleID & battleID, const std::vector<BattleStackAttacked> & bsa, bool ranged) override;
	void battleSpellCast(const BattleID & battleID, const BattleSpellCast * sc) override;

private:
	struct SimCheck;
	std::unique_ptr<SimCheck> pendingCheck;
	/// Policy check (FAI_POLICYCHECK=1): before every action of an enemy unit, what would the
	/// simulator's default policy have done in its place? One log line per action; arena/policy_check.py
	/// counts how often the simulator's enemy does what the real one does.
	void policyCheck(const BattleID & battleID, const BattleAction & action);
	/// The enemy's oracle: what VCMI's BattleAI - the combat AI of the map's guards - does with unit
	/// \p unit in the simulator's state \p sim. The state is mirrored into a hypothetical battle of
	/// the engine and BattleAI's own evaluation is run on it. Slow (about a millisecond), exact.
	/// \p baseRound: the simulator's round in which the real battle stands. False: no answer.
	long oracleCallsMade = 0; ///< oracle calls of this battle AI (statistics)
	std::array<double, 6> oracleProfile{}; ///< calls, and milliseconds spent on: the mirror, the damage cache, the targets, the move target, the best target
	bool oracleAction(const std::shared_ptr<CBattleInfoCallback> & real, const SimState & sim, int unit, int baseRound, SimAction & out, std::string * trace = nullptr);
	std::map<uint32_t, int64_t> lastHealth; ///< unit -> health after the previous action (changes in between: regeneration, poison...)
	bool lastActionWasSpell = false;
	int actionsSeen = 0; ///< actions of this battle so far, whoever made them (numbers them for the test bench's listener)
	std::map<uint32_t, EActionType> enemyOpenings; ///< first visible action of each opposing stack in round one
	int quietDecisions = 0; ///< our decisions since anybody was hurt (the attacker must not let a battle stand still)
	/// A battle that stands still. Troops that regenerate or drain life can trade blows for ever
	/// without anybody getting weaker, and the game knows no draw: the battle - and with it the whole
	/// game - would never end. So we watch for it: no round has begun with either side weaker than
	/// ever before, and no hero has cast, for DEADLOCK_ROUNDS rounds. From then on our units must
	/// attack (the search may no longer wait, defend or step aside). If that does not wear the enemy
	/// down within DEADLOCK_PATIENCE rounds either, the battle is given up: see considerRetreat().
	/// Not against a human: whoever attacks us and then waits must not be rewarded for it.
	static constexpr int DEADLOCK_ROUNDS = 10;
	static constexpr int DEADLOCK_PATIENCE = 10;
	int seenRound = -1;           ///< the round in which our units were last asked for an action
	int64_t leastOwnHealth = 0;   ///< the lowest total health of our troops at the start of our part of a round
	int64_t leastEnemyHealth = 0; ///< ... and of the enemy's
	int lastChangeRound = 0;      ///< the last round in which one of the two was lower than ever before, or a hero cast
	int lastGainRound = 0;        ///< ... in which the enemy's was, or a hero cast
	/// (fieldSearch) the turns of the enemy's units that do not shoot (every round counts half of the next), and those on which they did not come for us
	double foeTurns = 0;
	double foeStayed = 0;
	int foeWatchRound = 0;
	double foeShooters = -1; ///< (fieldShooters) share of shooters in the army of the enemy, by value, when they were first looked at
	double foeCost = 0; ///< (fieldSearch) what standing still cost us more than them when it was last looked at, as a share of our army
	double foeStays() const; ///< the share of the second in the first
	bool standingCosts(SimState stand); ///< (fieldSearch) is it on us to go for an enemy that lets us come?
	void watchFoe(const BattleID & battleID, const BattleAction & action);
	int firstFireRound = -1;     ///< start of the current run of rounds taking unanswered ranged hits
	int lastFireRound = -1;
	int deadlockSince = -1;       ///< the round in which the battle was found to stand still (-1: it moves)
	bool deadlockStaged = false;  ///< (test, FAI_TEST_DEADLOCK) the battle counts as standing still for good
	/// (siegeStall) what either side was worth as the rounds of a siege we lead began, and whether our troops go in for good
	struct SiegeRound
	{
		double own = 0;
		double foe = 0;
	};
	std::vector<SiegeRound> siegeRoundsSeen;
	bool siegeStorming = false;
	void watchDeadlock(const BattleID & battleID);
	bool deadlockLost(const BattleID & battleID) const; ///< standing still, and attacking has not helped: give the battle up
	bool forecastLogged = false;
	bool closeInLogged = false; ///< (closeIn) written down once per battle
	bool spellCheckDone = false; ///< FAI_SPELLCHECK: the spell rules were compared with the game's in this battle
	/// (test) FairAI's own rules of what a spell does to a unit - used by forecasts outside a battle - against the game's
	void spellCheck(const BattleID & battleID);

	std::shared_ptr<Environment> env;
	std::shared_ptr<CBattleCallback> cb;
	std::shared_ptr<CBattleAI> fallback;
	AutocombatPreferences preferences;
	BattleSide side = BattleSide::NONE;
	bool wasWaitingForRealize = false;
	bool spellSearch = false; ///< from the player's FairAI parameters (or FAI_SPELL_SEARCH)
	int spellMode = 0;        ///< 2: a spell is cast when it changes how the fight ends by more than its spell points are worth
	double manaShare = 0.15;  ///< what a full store of spell points is worth, as a share of the army
	bool spellForecast = false; ///< the forecast logged at the start of a battle plays our hero's damage spells (as the adventure AI's does)
	bool simAbilities = true; ///< from the player's FairAI parameters: the look-ahead knows special abilities
	bool battlePlan = false;  ///< from the player's FairAI parameters: candidates are judged by playing several rounds ahead, holding or advancing
	int tacticAdvance = 0;
	bool useTactics = false;  ///< (useTactics) shooters to the corners in the tactics phase, singles beside them
	bool areaAim = false;     ///< (areaAim) area shots aimed at the best hex, an empty one too where the rules allow
	int guardOracle = 0;      ///< from the player's FairAI parameters: rounds the guards are played by the oracle (0 = off)
	bool ambushPlan = false;  ///< battlePlan 2: lying in wait is a third plan besides holding and advancing
	bool guardPlan = false;   ///< battlePlan 3: closing ranks around our shooter is a fourth
	bool cornerMove = false;  ///< battlePlan 4: a move into the nearer corner of our side is among the candidates
	int guardOracleUntil = 3; ///< ... in the first rounds of a battle only
	int guardModel = 0;       ///< from the player's FairAI parameters: the play-outs of the battle plan play guards by GuardModel
	bool ownCasters = false;  ///< from the player's FairAI parameters: our units that can cast are played by our own search
	bool modelSearch = false; ///< from the player's FairAI parameters: the plain search plays the enemy by GuardModel too
	int latePlan = 0;         ///< from the player's FairAI parameters: "wait, then advance" is one more plan (1: against troops that shoot, 2: always)
	int kitePlan = 0;         ///< from the player's FairAI parameters: "shoot and stay out of reach" is a fifth plan against guards
	int freeKite = 1;         ///< ... and so is "strike and stay out of reach" with troops nothing strikes back at
	static constexpr int KITE_ROUNDS = 40; ///< ... played this many rounds ahead (to the end of the battle, as a rule)
	static constexpr int KITE_TURNS = 6;   ///< ... and turning to fight is tried after each of this many rounds
	int shooterStayLevel = 0;  ///< 2: no keeping distance or corner either for a shooter that can shoot
	bool shooterStay = false;  ///< from the player's FairAI parameters: a unit that can shoot does not walk towards the enemy
	bool spellCharge = false;  ///< from the player's FairAI parameters: spells against guards are weighed with the guards coming at us
	int raiseDead = 0;         ///< (raiseDead) owner's rule 7 of 4.12.2026: Animate Dead and Resurrection undo losses (Resurrection only with Earth Magic advanced or expert)
	bool drainPlan = false;    ///< (drainPlan) owner's rule 5 of 4.12.2026: one more plan - only our life drainers go for the enemy, the others hold back
	bool skeletonCare = false; ///< (skeletonCare) owner's rule 8 of 4.12.2026: skeletons count more in a necromancer's army, less among living troops
	bool ourNecromancer = false; ///< our hero of this battle raises the dead afterwards (Necromancy)
	int raiseHold = 0;            ///< (raiseHold) owner's rule 4 of 5.12.2026: no last blow while the hero can still raise our dead
	int raiseNeutral = 0;         ///< (raiseNeutral) owner's word of 7.12.2026 19:10: against neutral troops bringing the dead back comes first
	int blowFirst = 0;            ///< (blowFirst) owner's word of 7.12.2026 19:10: a blow that is there is taken unless a step, wait or defence is clearly better
	bool holdLogged = false;      ///< (raiseHold) said once per battle
	int tacticalTempo = 0;
	int spellLead = 0;
	int wolfTactics = 0;
	int breathCare = 0;
	bool alliedBreath = false;
	int shotCare = 0;
	int replySearch = 0;
	bool replySpent = false;
	int chanceWeight = 0;
	int chanceKinds = 3;
	int battleNextPct = -1;
	int kiteReview = 0;
	// --- Claude AI
	int deepSearch = 0;       ///< from the player's parameters: our next decisions are searched (DeepSearch.h)
	int deepBeam = 3;
	int deepTop = 4;
	int deepBudget = 1500;
	int deepMargin = 0;
	int rollDamage = 0;       ///< ... play-outs with rolled damage per judged line
	int casterTargets = 1;    ///< a creature's blessing goes to a unit it helps
	int fieldTowns = 1;       ///< a battle in a town without walls is played by our own search
	int siegeShots = 0;       ///< a siege we lead: our cyclops shoot at the gate until it is down
	double siegeWalkers = 0.2;
	int siegeSearch = 0;      ///< a siege we lead: whose turns our own search plays (bits, see Params.h)
	int siegeDefence = 0;     ///< behind our own walls our own search plays our troops
	int siegeFire = 0;        ///< a siege: the simulator knows the towers' fire and the moat's damage (see Params.h)
	int siegeApproach = 0;    ///< a siege we lead: before there is a way in our walkers go up to the moat (see Params.h)
	int siegePath = 0;        ///< a siege we lead: our walkers go round the walls, in the simulator and among the moves we look at (see Params.h)
	int siegeStorm = 0;       ///< a siege we lead: go in now or stay out one more round, by playing both to the end (see Params.h)
	double siegeStall = 0;    ///< a siege we lead: when the towers wear us down faster than we the defenders, our troops go in (see Params.h)
	int siegeFinish = 0;      ///< a siege we lead: the duel search plays every line on for so many rounds (see Params.h)
	int siegeFinishPct = 100; ///< see siegeFinish
	int siegeCommit = 0;      ///< a siege we lead: once there is a way in nobody hangs back (see Params.h)
	double siegeFlee = 0;     ///< a siege we lead: below this outlook the hero leaves the battle (see Params.h)
	double siegeOverrun = 0;  ///< a siege we lead: weak defenders are stormed at once, played by BattleAI (see Params.h)
	bool overrunJudged = false; ///< (siegeOverrun) the decision of this battle is made ...
	bool overrunning = false; ///< ... and the storm is on
	int siegeRounds = 0;      ///< a siege: rounds the search over both sides' rules looks beyond the current one, 0 = duelRounds
	int siegeNextPct = 0;     ///< ... and the weight of each of them, 0 = duelNextPct
	std::array<double, 3> towerHealth{}; ///< (siegeFire) health the keep and the two side towers took from the besieger's troops in this battle ...
	std::array<int, 3> towerShots{};     ///< ... in so many shots
	void readSiegeFire(const BattleID & battleID); ///< (siegeFire) what the towers that stand shoot, for the simulator
	void setArtillery(BattleSide which, int mastery); ///< (machines) what the ballista of this side does, for the simulator
	int ballistaRound = -1; ///< (machines) the round of the last shot of the enemy's ballista ...
	int ballistaSeen = 0;   ///< ... and its shots in that round
	/// A battle behind walls. A town without a fort has none - neither moat nor towers.
	bool walled(const CBattleInfoEssentials & battle) const;
	Combat::SimSwitches simSwitches; ///< what this player's simulator knows beyond plain damage (simMultiHex, simAfterHit, wholeCreatures) - its own, not the process's
	int planSamples = 0;      ///< against map guards: play-outs with rolled damage per action and plan
	int guardSearch = 0;      ///< against map guards: every unit of ours gets a rule of its own after the best actions (Params.h)
	int guardSearchTop = 5;
	int guardSamples = 0;
	int guardSearchBudget = 800;
	int duelSearch = 0;       ///< against the army of a hero: the rules of all units are searched (DuelSearch.h)
	int duelRules = 0;
	int duelRounds = 1;
	int duelNextPct = 50;
	int duelPasses = 1;
	int duelTop = 5;
	int duelMix = 0;
	int duelBudget = 2000;
	int duelSweeps = 1;
	int duelSpells = 8;
	int spellForce = 0;
	int duelFoe = 0;
	int playRule = 0;
	bool ruleBesieges = false; ///< (playRule 16)
	int fieldSearch = 0;
	int fieldDoubt = 60;
	int fieldSweeps = 3;
	int fieldTop = 12;
	int fieldBudget = 20000;
	int fieldRules = 79;
	int fieldLeast = 15;
	int fieldShooters = 45;
	int duelEarly = 0;
	int duelThink = 0;
	int duelSamples = 0;
	int duelThinkTop = 5;
	int duelThinkRounds = 1;
	int duelThinkPct = 100;
	int duelStrike = 0;
	int duelConfirm = 0;
	int counterOrder = 0;
	const CGHeroInstance * ourHero = nullptr; ///< our hero in this battle (the game's object: its mana is current)
	struct RaiseChance
	{
		const CSpell * spell = nullptr;
		double lostHealth = 0; ///< what of our troops it could bring back
		double power = 0;      ///< health one cast brings back at most
	};
	/// (raiseHold) a raising spell our hero has the mana for, and dead or hurt troops of ours it can bring back
	std::optional<RaiseChance> raiseChance(const CBattleInfoCallback & battle) const;
	/// (raiseHold) the enemy's last stack, when only one is left (war machines aside)
	const battle::Unit * lastEnemyStack(const CBattleInfoCallback & battle) const;
	/// (raiseHold) the last blow waits: the enemy's last stack could fall this round and the hero can still raise our dead
	bool holdLastBlow(const CBattleInfoCallback & battle) const;
	/// (raiseHold) cast the raising spell where it brings back most
	bool castRaiseFirst(const BattleID & battleID);
	void careForSkeletons(SimState & state, const CBattleInfoCallback & battle) const;
	bool closeIn = false;      ///< from the player's FairAI parameters: troops that cannot shoot close in when the enemy outshoots us
	bool planVsPlayers = false; ///< from the player's FairAI parameters: the battle plan is also used against the army of a player

	bool needsFallback(const CStack * stack) const;
	bool tryHeroSpell(const BattleID & battleID, const CStack * stack);
	/// Siege attack, walkers only: while walls and gate still stand, attack defenders who came out
	/// (never from a moat hex) or wait outside instead of wading through the moat (VCMI's BattleAI
	/// lost whole armies that way). nullopt: there is a way in, let BattleAI lead the assault.
	bool overrunsTown(const BattleID & battleID); ///< (siegeOverrun) a siege we lead against defenders too weak to hold: storm
	double siegeOutlook(const BattleID & battleID) const; ///< a siege we lead: our army as a share of what it still takes to win it (towers, moat, defenders), 99 where nothing is asked
	bool wayIn(const CBattleInfoEssentials & battle) const; ///< a wall of the town is down, or its gate
	std::optional<BattleAction> siegeWalkerAction(const BattleID & battleID, const CStack * stack) const;
	/// (siegeShots) a cyclops' shot at the gate, where that is the thing to do
	std::optional<BattleAction> siegeWallShot(const BattleID & battleID, const CStack * stack) const;
	std::optional<BattleAction> considerRetreat(const BattleID & battleID);
	/// The enemy shoots and we have nothing that reaches it from afar - no shot, no caster, no hero with
	/// spell points: standing back only costs troops. (Not where the battle plan weighs holding against
	/// advancing by playing both out.)
	bool outranged(const BattleID & battleID) const;
	/// (closeIn) the enemy's troops that shoot outshoot ours: what they shoot in a round against what ours shoot
	bool shotDuelLost(const BattleID & battleID) const;
	void logForecast(const BattleID & battleID);
	/// urgency: 0 = free choice, 1 = waiting and defending are no option, 2 = the unit must strike (or, with nobody in reach, advance)
	BattleAction searchUnitAction(const BattleID & battleID, const CStack * stack, int urgency = 0, bool breakPass = false);
	/// The engine has the last word on where a unit gets to: an order it would turn down is replaced.
	BattleAction withinReach(const BattleID & battleID, const CStack * stack, const BattleAction & order) const;
	BattleAction keepApart(const BattleID & battleID, const CStack * stack, const BattleAction & order) const;

	struct UnitChoice
	{
		BattleAction action;
		double score = 0;
		std::string description;
	};
	/// Best action of `stack` in a (possibly hypothetical) battle state, with its look-ahead score
	/// roundsAhead < 0: the search setting; spells look further ahead (their effect lasts for rounds)
	/// urgency 1: waiting and defending are not an option (we attack and nothing has happened for rounds);
	/// 2: the battle stands still - only blows are, and where none is in reach the way to the enemy
	UnitChoice bestUnitAction(const std::shared_ptr<HypotheticBattle> & state, const CStack * stack, int roundsAhead = -1, int urgency = 0, bool breakPass = false);
	/// Hero spells judged by the same look-ahead: every castable spell and target is applied to a
	/// hypothetical copy of the battle (the game's own spell mechanics) and the active unit's best
	/// continuation is compared with not casting; mana is priced by how scarce it is
	bool trySpellSearch(const BattleID & battleID, const CStack * stack);
	bool trySpellByOutcome(const BattleID & battleID, const CStack * stack);
	double outcomeScore(const std::shared_ptr<HypotheticBattle> & battle, uint32_t current, int & reordered, double manaLeft) const;
	bool spellSearchEnabled() const;
	/// A unit of ours that can cast: the cast it makes instead of what the search chose, if any
	std::optional<BattleAction> creatureSpell(const BattleID & battleID, const CStack * stack, const BattleAction & chosen);
};

}
