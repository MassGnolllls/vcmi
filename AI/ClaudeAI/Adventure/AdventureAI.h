/*
 * AdventureAI.h, part of VCMI engine - FairAI
 *
 * FairAI's adventure-map logic (Phase 2: economy and exploration).
 *
 * Every hero repeatedly
 *   1. asks the engine's pathfinder (only revealed tiles) where it can go - once normally and
 *      once ignoring guards, to see what a guard is blocking,
 *   2. rates every known target - pickups, mines, dwellings, skill objects, weaker monsters
 *      (plus what they block), enemy towns and heroes, own towns with reinforcements,
 *      unexplored areas - by (value - expected losses) / (travel days + overhead),
 *   3. moves ONE tile towards the best target and starts over, so new information
 *      (revealed tiles, battles, enemy movement) is used immediately.
 * A small bonus for the target of the previous step prevents oscillation.
 *
 * Towns build by expected value per cost (prerequisites resolved automatically), recruit
 * for visiting main heroes, hire additional heroes as collectors that ferry their armies
 * to the main hero.
 *
 * All knowledge about foreign objects comes from Perception (fairness boundary). Object
 * values depend only on what a human sees: the object type, never hidden contents. What a
 * building can hold comes from the public table of its kind (Perception::rewardTable).
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "Params.h"
#include "BuildPlan.h"
#include <array>
#include "../../../lib/ResourceSet.h"

#include "../../../lib/int3.h"
#include "../../../lib/constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN
class CArtifact;
struct Bonus;
class CCallback;
class ResourceSet;
class CGHeroInstance;
class CGTownInstance;
class CGObjectInstance;
class CGDwelling;
class CArmedInstance;
class CCreatureSet;
class IMarket;
struct CPathsInfo;
struct CGPath;
struct CGPathNode;
struct Component;
class CStackBasicDescriptor;
namespace Rewardable
{
struct Reward;
struct RewardRevealTiles;
}
VCMI_LIB_NAMESPACE_END

namespace CAI
{

namespace Combat
{
struct StackSpec;
struct HeroSpec;
struct ForecastOptions;
struct SimSwitches;
}

class Perception;
class KnownObjects;
class FairAIGateway;
struct ObservedObject;
struct ObservedStack;
struct RewardTable;

/// A visible (or recently seen) enemy hero and how far it may move until our next turn
struct Threat
{
	int3 pos;
	double strength = 0;
	double radius = 0;
	double reach = 0; ///< tiles it may cover in a day (radius when seen today)
	double reachFull = 0; ///< (wardens) the same by the reach model, whatever threatReach says
	int age = 0; ///< days since we saw it
	ObjectInstanceID hero;
	std::vector<int3> portalFrom; ///< (enemyMobility) it was seen to use Town Portal: the gates of its owner's towns it may start from
	bool jumps = false;           ///< (enemyMobility) it was seen to cross more than a march: Dimension Door or Fly
	double spent = 0;             ///< (foeWeek) tiles it has walked before it starts from pos
	bool gathered = false;        ///< (foeWeek, foeJoin) with troops it does not lead yet
	double friends = 0;           ///< (foeJoin) what other heroes bring of its strength
	int3 through{-1, -1, -1};     ///< (foeWeek) the town of ours it takes first: no danger to who stands in it
	bool shutIn = false;          ///< (shutIn) it sits in a town of its own with our stronger main hero before the gate: its radius is halved
};

/// Walking distances of one enemy hero, judged from our map knowledge (see AdventureAI::enemyDistance)
struct ReachMap
{
	int3 origin{-1, -1, -1};
	int day = -1;
	double maxTiles = 0;
	double strength = 0;
	std::vector<float> tiles; ///< tile units (100 movement points) per tile, all levels; < 0: not reached
	std::vector<int> next;    ///< (with guards' tolls only) the next tile on the way to the origin, -1: none
};

/// Where the economy stands: is gold or creature supply the bottleneck?
struct Economy
{
	double weeklyIncome = 0;      ///< gold
	double weeklyRecruitCost = 0; ///< gold to buy one week of growth in all towns
	double rho = 1;               ///< (income + half the stock) / recruit cost; > 1: gold piles up
	double armyPremium = 1;       ///< army value multiplier when creatures, not gold, are scarce
	double goldWeight = 1;        ///< gold value multiplier (1 / armyPremium)
};

struct Target
{
	int3 tile;
	ObjectInstanceID object;  ///< invalid for exploration targets
	double value = 0;          ///< gold equivalent (before losses)
	double loss = 0;           ///< expected losses (gold equivalent)
	double travel = 0;         ///< days
	double score = 0;
	std::string description;
	bool backInTime = false;   ///< (dayTrip) it leaves the main hero the time to be back in the town that needs it
	bool backTonight = false;  ///< (dayTrip) the main hero can be back today in a town of ours that holds
};

class AdventureAI
{
public:
	/// (weekly report) what our heroes picked up (called from the network thread)
	void notePickup(const CGObjectInstance * obj);
	void noteTaken(ObjectInstanceID id, MapObjectID type, bool byMain); ///< (weekly report) counted once, whichever way we learn of it
	AdventureAI(FairAIGateway & gateway, std::shared_ptr<CCallback> cb, Perception & perception, PlayerColor me);
	~AdventureAI();

	/// Plays the adventure part of a turn. Called from the turn thread with the gamestate lock held.
	void playTurn();

	// ---- answers to queries (called from worker threads with the gamestate lock held)
	/// Hero level-up: index of the preferred skill in `skills` (0 if none)
	int chooseSkill(const CGHeroInstance * hero, const std::vector<SecondarySkill> & skills) const;
	/// (skillOrder) the place of a skill in the owner's list for this hero (0 first; the rest last)
	int skillPlace(const CGHeroInstance * hero, SecondarySkill skill, int asMain = -1) const;
	/// (skillOrder 2) a hero whose class comes to spell power and knowledge of two by level ten
	bool castingClass(const CGHeroInstance * hero) const;
	/// (skillOrder) the place of the skills not on the owner's lists (the lowest)
	int lastSkillPlace(const CGHeroInstance * hero, int asMain = -1) const;
	/// the faction of most of our towns (the hero's own when we have none)
	FactionID ownFaction(const CGHeroInstance * hero) const;
	/// (leaderChoice) how good a leader the hero is: level, primary skills, its secondary skills by the owner's lists
	double heroQuality(const CGHeroInstance * hero) const;
	/// (scrollValue) what a scroll of this spell is worth to the hero
	double scrollSpellValue(const CGHeroInstance * hero, SpellID spell, bool fighter) const;
	/// (smallMap) a map of the size S
	bool smallMapNow() const;
	/// what holding a secondary skill at a level is worth to this hero in its role (parameter skillChoice)
	double skillValue(const CGHeroInstance * hero, SecondarySkill skill, int level) const;
	double skillValueAs(const CGHeroInstance * hero, SecondarySkill skill, int level, bool fighter) const;
	/// 0: a pure warrior ... 1: a hero whose fighting rests on spells
	double magicReliance(const CGHeroInstance * hero) const;
	/// what carrying an artifact is worth to this hero (negative: harmful), as leader of the army or as one of the others
	double artifactValue(const CGHeroInstance * hero, const CArtifact * art, bool fighter) const;
	/// the same for a piece in hand: an assembled set (Titan's Thunder) carries its parts' bonuses besides its own
	double instanceValue(const CGHeroInstance * hero, const CArtifactInstance * art, bool fighter) const;
	/// wear the best per slot, take off what harms, assemble sets (parameter artifactCare)
	void arrangeArtifacts(const CGHeroInstance * hero);
	/// two of our heroes meet: artifacts go where they do more good
	void exchangeArtifacts(const CGHeroInstance * leader, const CGHeroInstance * other);
	/// Selection dialog (e.g. treasure chest gold vs experience): 1-based index
	int chooseSelection(const std::vector<Component> & components) const;
	/// Two of our heroes met: move troops to the main hero
	void onHeroExchange(ObjectInstanceID first, ObjectInstanceID second);
	/// A hero visits a dwelling and may recruit
	void recruitAtDwelling(const CGDwelling * dwelling, const CArmedInstance * destination);
	/// The game asks whether to go on - at a guarded building it shows the guards: true = yes (parameter tables)
	bool confirmVisit(const std::vector<Component> & components, const std::string & text = std::string());
	/// A building hands over creatures and the army has no free slot: the exchange window is open
	void onGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down);
	/// A hero stands in a university: buy the skill that is worth its price (parameter sites)
	void onUniversity(const IMarket * market, const CGHeroInstance * visitor);
	/// A hero stands at a market on the map (a black market sells artifacts): parameter sites
	void onMarket(const IMarket * market, const CGHeroInstance * visitor);

	const Params & parameters() const { return params; }

	/// The game showed us a hero's primary skills (attack, defence, spell power, knowledge): in a
	/// battle against it or in our thieves' guild. Remembered with the day.
	void noteHeroSkills(HeroTypeID hero, const std::array<int, 4> & skills);
	/// (log only) what we took an enemy hero for before a battle shows it: army and hero factor as estimated
	std::string describeEstimate(HeroTypeID hero) const;
	/// a battle against an enemy hero is over: what we know of its army is what the battle left of it
	void noteBattleOutcome(HeroTypeID hero, bool gone, double remainingShare, double ownStrength, double enemyStrength, const int3 & pos,
		int ownHero = -1, bool weAttack = false, bool siege = false, double ownLostShare = 0, int day = 0);
	/// (fortress) the strength of an enemy army seen near us lately that outmatches this hero (0: none)
	double outmatchedBy(const CGHeroInstance * hero) const;
	int fortressLog = -1;
	int townsPeak = 0; ///< (lastStand) the most towns we have held at the start of a turn (since the game was started or loaded)
	int lastTownMorning = -1; ///< Last own turn started with a town. Unknown after load until observed.
	void noteHeroSpell(HeroTypeID hero, SpellID spell, int affected);
	/// (fightForecast 2) A fight of ours against wandering monsters begins: the battle shows how many really stand
	/// there. The simulator's forecast for that number is kept and set against the real loss when the fight ends.
	void noteGuardFightStart(const CGHeroInstance * hero, CreatureID creature, int count, const CArmedInstance * guards = nullptr);
	void noteGuardFightEnd(bool won, double lostShare);
	/// A battle is lost: is buying our army free for `cost` gold the better end? ownValue: AI value we
	/// still have on the field, enemyLoss: what it would still kill (parameter surrender)
	bool surrenderWorth(int cost, double ownValue, double enemyLoss) const;
	/// Our hero surrendered and waits in the tavern with its army: hire it back before the week ends
	void noteSurrender(HeroTypeID hero);
	/// (rehireLeader) our hero retreated from a lost battle (called from the network thread)
	void noteRetreat(const CGHeroInstance * hero);
	/// (rehireLeader) our main hero retreated this week and can still be hired back
	bool leaderWaitsInTavern() const;
	/// (mustPick) what lies so near that it must be taken now (owner's rules 2 and 3 of 4.12.2026)
	std::optional<Target> mustPickTarget(const CGHeroInstance * hero, const CPathsInfo & paths, bool preview = false);
	const CGHeroInstance * collectorForDetour(const Target & stop);
	/// (firstShooter 2) first week: the main hero goes home himself for the first shooters
	std::optional<Target> shooterFetchTarget(const CGHeroInstance * hero, const CPathsInfo & paths);
	int fetchLog = -1;    ///< (firstShooter 2) the last day of the first week a trip home for the first shooters was under way
	int fetchLogged = -1; ///< ... the day it was last logged
	bool mustPickKind(const CGHeroInstance * hero, const ObservedObject & object, const CGObjectInstance * instance) const;
	std::set<std::pair<int, int>> mustPickTried; ///< (mustPick) hero, object - been there today (not forced again)
	std::set<std::pair<int, int>> mustPickLogged; ///< (mustPick) hero, object - logged today
	std::set<ObjectInstanceID> fetchDone; ///< (firstShooter 2) towns the main hero fetched its first shooters from in week 1
	int mustPickDay = -1;

private:
	FairAIGateway & gateway;
	std::shared_ptr<CCallback> cb;
	Perception & perception;
	PlayerColor me;
	Params params;

	ObjectInstanceID mainHero;
	/// (weekly report) owner's question of 2.12.2026: what was picked up each week, what the main hero has
	/// visited of the places that teach, what is still lying about - written down each new week
	void weeklyReport();
	std::mutex reportMutex;
	std::map<std::string, std::array<int, 2>> weekPickups; ///< kind -> {main hero, other heroes}
	int reportWeek = 0;
	int reportFrom = -1; ///< (weekly report) the first day this FairAI played the seat
	int hireLog = -1; ///< (heroesByWork 2) the day a hire was left out, written down
	mutable ResourceSet shooterReserve; ///< (firstShooter) what upgrading the main hero's first shooters costs: kept back from everything else
	mutable int shooterReserveDay = -1;
	ObjectInstanceID firstShooterTown; ///< (firstShooter) the town that builds the first shooters of its faction first (none once they are built)
	ObjectInstanceID capitalTown; ///< (capitalRule) the capital: built up first; the other towns are secondary towns
	ObjectInstanceID startTown;   ///< (capitalRule) the town we started with
	int capitalLogDay = -1;       ///< (capitalRule) diagnostics, once a day
	void chooseCapital();         ///< (capitalRule) the capital of the day
	bool capitalComplete(const CGTownInstance * capital) const; ///< (capitalRule) Capitol and the dwelling of the seventh level stand (or cannot be built)
	ResourceSet capitalNeed(const CGTownInstance * capital) const; ///< (capitalRule) what the capital's buildings up to its seventh-level dwelling still cost
	double townDevelopment(const CGTownInstance * town) const;   ///< (capitalRule) what the town's buildings cost, in gold
	bool seventhLevelPossible(const CGTownInstance * town) const;  ///< (capitalRule) its seventh-level dwelling stands or can be built
	double factionArmyWorth(const CGTownInstance * town) const;   ///< (capitalRule) what a week of the faction's best creatures is worth
	std::set<ObjectInstanceID> pickupsCounted; ///< (weekly report) what was counted already
	std::vector<uint8_t> homeNear; ///< (homeFirst) tiles within a day of our towns
	int homeNearDay = -1;
	bool nearHome(const int3 & tile); ///< (homeFirst)
	std::map<ObjectInstanceID, std::pair<int, double>> workValue; ///< (heroesByWork) the day and the worth of the target each hero went for last
	std::vector<std::array<int, 17>> weekNotes; ///< (test bench) the weekly reports: week, taken main/others by kind, lessons, still lying, unseen %
	std::atomic<int> activeHero{-1};                         ///< hero currently moving (for dialogs)
	std::atomic<int> exchanges{0};                           ///< meetings of two of our heroes so far (to tell a meeting from standing next to each other)
	std::map<ObjectInstanceID, ObjectInstanceID> reservedBy; ///< target object -> hero (this turn)
	struct ExploreClaim
	{
		int3 tile;
		double travel = 0; ///< days still to go when the claim was made
		int day = 0;
	};
	int3 firstHome{-1, -1, -1}; ///< (wayMass) where our first town stands
	std::map<ObjectInstanceID, int3> exitsUnseen; ///< (exitLook) guards the main hero takes for ways out though nobody has looked past them
	std::map<ObjectInstanceID, ExploreClaim> exploreClaims; ///< (scoutSpread) the unseen land each hero is on its way to
	std::map<ObjectInstanceID, int3> currentGoal;            ///< hero -> tile (stickiness)
	std::set<std::pair<int, int3>> failedToday;              ///< hero, tile
	std::set<std::pair<int, ObjectInstanceID>> gateSated;    ///< (noPingPong 2) hero, town of ours whose stock and guard are no reason to come back today
	std::set<std::pair<int, ObjectInstanceID>> visitedFromSide; ///< paid interactions that leave the hero next to the object
	std::map<std::pair<int, ObjectInstanceID>, int> fruitless; ///< hero, object -> day of a visit that changed nothing (not again this week)
	std::map<std::pair<int, int>, std::pair<uint64_t, uint64_t>> fruitlessMeetings; ///< two of our heroes met and nothing changed hands: their army values then
	std::map<ObjectInstanceID, std::set<int3>> trail;        ///< tiles each hero stood on today
	std::map<ObjectInstanceID, std::set<int3>> abandonedToday; ///< goals a hero gave up unreached today (no A-B-A oscillation)
	struct RoundTrip
	{
		ObjectInstanceID town; ///< needy own town the main hero left for a short trip
		int3 goal;             ///< the trip's target: the town does not call the hero back before it is reached
	};
	std::map<ObjectInstanceID, RoundTrip> roundTrip;
	ObjectInstanceID defendedGate;
	int defendedDay = -100;
	ResourceSet earmark;                                     ///< resources put aside for a planned purchase (a boat)
	int earmarkDay = -100;                                   ///< day the earmark was (re)confirmed; it lapses after a few days
	/// What towns and heroes may spend: our resources minus the earmark and minus what a town saves for its best building
	ResourceSet spendable(bool useUpgradeFund = false, bool useBuildingFund = false) const;
	int flightPurchaseDay = -100;
	ResourceSet savings;                                     ///< (saveFor) price of the building a town saves for
	int savingsDay = -100;                                   ///< day the savings were (re)confirmed; they lapse the day after next
	ObjectInstanceID savingsTown;                            ///< the town that saves
	BuildingID savingsBuilding = BuildingID::NONE;           ///< what it saves for
	double savingsScore = 0;                                 ///< score of that building: a better building elsewhere may take the gold
	int savingsLog = -100;                                   ///< day the savings were last logged
	/// (town id, building) -> day the server turned the build down: not asked again for a week (each refusal is
	/// shown to every player as "Server encountered a problem")
	std::map<std::pair<int, int>, int> buildRefused;
	int ruleBuildDay = -1;   ///< (guildRule 2) the day ruleBuildsToday counts
	int ruleBuildsToday = 0; ///< (guildRule 2) buildings raised to the floor score built today
	int saveCheckLog = -100;                                 ///< day the last "cannot be paid" line was logged
	/// (saveFor, threatSpend) Sell resources beyond \p keep at a marketplace until \p goldWanted more gold is in the chest. Returns the gold gained
	/// (\p onlyIfEnough: nothing is sold unless the surplus brings all of it)
	int64_t sellForGold(int64_t goldWanted, const ResourceSet & keep, bool onlyIfEnough);
	/// (threatSpend) An enemy hero that beats what the town holds was seen near it in the last days
	bool townInDanger(const CGTownInstance * town) const;
	bool atWar() const; ///< (warPlan) an enemy hero that is a match for our main hero is about, near one of our towns
	mutable int warDay = -1; ///< (warPlan) the day warNow was looked up
	mutable bool warNow = false;
	mutable int warSince = -1000; ///< (warFade) the first day of the war that goes on, days without one of up to three bridged
	mutable int warLast = -1000; ///< (warFade) the last day at war
	/// The strongest enemy hero seen in the last three days within two days of march that beats what the
	/// town holds behind its walls today (0: none). \p holds: what the town holds, walls counted
	double townThreat(const CGTownInstance * town, double * holds = nullptr) const;
	/// What our surplus resources would bring at the market (nothing is sold)
	int64_t sellableGold(const ResourceSet & keep) const;
	/// (threatSpend) A town in danger: 0 = nothing special, 1 = every gold piece into the troops waiting
	/// there, 2 = and resources are sold for them
	int threatPlan(const CGTownInstance * town) const;
	/// A marketplace of ours that trades resources (nullptr: none)
	const IMarket * resourceMarket() const;
	int threatSpendLog = -100;                               ///< day the last "troops come first" line was logged
	int lastBoatDay = -100;                                  ///< day we last bought a boat
	bool seaWanted = false;                                  ///< a hero ran out of land: a town shipyard is worth building
	/// A hero with nothing left to do on its landmass: buy a boat (own town with a shipyard, or the
	/// shipyard the hero stands at - where a human could do the same) or head for a shipyard.
	/// Returns true if a boat was bought (paths must be recomputed).
	bool seekBoat(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets, const CPathsInfo * freePaths = nullptr, bool enemyOverSea = false);
	int boatGuardLog = -1;
	int seaLog = -1; ///< (seaAccess) the day the reason was written down
	int supplyStayLog = -1; ///< (supplyWeek) the day the home keeper's stay in town was written down
	std::map<ObjectInstanceID, int> scoutSeaLog; ///< (seaScouts) the day a scout took to the sea, written down
	std::map<ObjectInstanceID, int> seaGuardWanted; ///< (seaScouts 2) guards before a shipyard a scout cannot beat, and the day it asked
	int seaGuardLog = -1;
	ObjectInstanceID homeKeeper() const; ///< (collectorRing 2) the secondary hero that stays near home
	bool ownerPlanNow() const { return params.ownerPlan == 1 || (params.ownerPlan > 1 && today <= params.ownerPlan); }
	/// (ownerPlan) the owner's order of things for the main hero
	void applyOwnerPlan(const CGHeroInstance * hero, std::vector<Target> & targets, const CPathsInfo & paths);
	void applyNearFights(const CGHeroInstance * hero, std::vector<Target> & targets) const; ///< (nearFights)
	void applyEarlyLeash(const CGHeroInstance * hero, std::vector<Target> & targets); ///< (earlyLeash) the first weeks belong to the land around our capital
	ReachMap leashReach;
	int leashReachDay = -1;
	/// (heroShare) each hero's own view of every target: beside it now, lessons on the way, who is there first
	void applyHeroShare(const CGHeroInstance * hero, std::vector<Target> & targets);
	int shareDay = -1;
	ObjectInstanceID shareHero;
	std::vector<std::pair<ObjectInstanceID, std::shared_ptr<CPathsInfo>>> sharePaths;
	double townLearningValue(const CGHeroInstance * hero, const CGTownInstance * town) const;
	int townSignature(const CGTownInstance * town) const; ///< guild level and buildings: what a town can teach changes with them
	std::map<std::pair<ObjectInstanceID, ObjectInstanceID>, int> townLearnSeen; ///< (hero, town) -> the town's signature when the hero was last inside
	ReachMap castleReach;
	int castleReachDay = -1;
	ObjectInstanceID castleReachTown;
	int frontierLog = -1;
	std::set<ObjectInstanceID> ownerVisited; ///< (ownerPlan) what the main hero has been at
	mutable int keeperDay = -1;
	mutable std::map<ObjectInstanceID, double> garrisonUnlock; ///< (garrisonBehind) garrison -> what its far side holds
	/// (garrisonBehind) what lay behind a garrison when last looked at - kept when it is ours (islandTowns: picked up before the voyage)
	struct GateHarvest
	{
		std::set<ObjectInstanceID> objects;
		double value = 0;
		int day = -100;
	};
	std::map<ObjectInstanceID, GateHarvest> gateHarvest;
	std::map<int3, int> coverDay;                              ///< (coverDark) Cover of Darkness -> the day we were there
	mutable ObjectInstanceID keeperId;
	std::map<ObjectInstanceID, double> townLeftover;         ///< own town -> troop value the main hero left behind on its last visit (not a reason to come back)
	/// Troops the main hero could pick up in an own town: garrison, a garrison hero's army, creatures for sale
	double townTroops(const CGTownInstance * town, const CGHeroInstance * hero) const;
	/// (uniteWeek) army value of what the town grows at the start of the next week, as far as the gold will buy it
	double nextGrowth(const CGTownInstance * town) const;
	int today = 0;

	// ---- turn parts
	void recruitAtFront();
	void manageTowns(bool endOfTurn);
	void hireHeroes();
	bool supplyBeforeFight(const CGHeroInstance * leader, const Target & goal, const CPathsInfo & leaderPaths);
	void playHero(ObjectInstanceID heroId);
	void defendTowns();
	void buyTavernArmies();
	const CGHeroInstance * leastUsefulHero(const CGTownInstance * town) const; ///< (courierSwap) the hero whose place on the map is worth least, nullptr: none
	void letGo(const CGHeroInstance * hero); ///< dismisses a hero of ours and forgets what it was to do

	Economy economy;
	void updateEconomy();

	// ---- threats (fair: only enemy heroes we saw today or yesterday)
	std::vector<Threat> threats;
	void updateThreats();
	double battleWorth(const CCreature * creature) const; ///< what a creature is worth in battle: the game's table value, corrected by what logged battles show (worthShoot, worthLevel, worthHealth)
	double armyWorth(const CCreatureSet & army) const;    ///< battleWorth of all troops of an army
	double troopStrength(const CCreatureSet & army) const; ///< (worthFoe) armyWorth, else the table value
	double lossWeight() const { return today <= 7 ? params.lossAversion * params.lossWeek1 : params.lossAversion; }
	bool clashNear(const CGHeroInstance * hero) const; ///< (clashLoss) whether an enemy army that is a match for this hero may be near
	bool cautionFor(PlayerColor owner) const; ///< (foeHumans) whether foeWeek, foeJoin and vanished count for this enemy
	void gatherThreats(); ///< (foeWeek, foeJoin) enemy heroes with what they can take along before they reach us
	std::string gatheredNote; ///< what gatherThreats() last wrote to the log
	/// Strongest enemy hero that might attack this tile before our next turn
	/// Cautious: weak heroes also fear enemies seen up to three days ago, in a wider radius
	double threatAt(const int3 & tile, ObjectInstanceID ignoreHero = ObjectInstanceID(), bool cautious = false) const;
	/// (threatReach) How far an enemy hero may come until our next turn, in tiles
	double reachEstimate(const ObservedObject & hero, bool force = false, bool boots = true) const;
	struct MarchRecord
	{
		int day = -1;
		int3 pos = int3(-1);
		std::map<int, double> distances;
	};
	std::map<ObjectInstanceID, MarchRecord> observedMarches;
	std::map<int, double> learnedReach; ///< hero type -> the furthest it has been seen to come in a day (tiles, plus half a tile)
	void learnReach(int heroType, double tiles, const char * how);
	/// Tiles a collector may work on: close to one of our towns
	bool inTerritory(const int3 & tile) const;
	std::vector<uint16_t> fogDistances(const int3 & from) const;
	bool inPass(const int3 & tile, const CPathsInfo & paths, const int3 * alsoOpen = nullptr) const;
	mutable std::set<int> courierLog; ///< diagnostics: day and hero already reported
	std::set<std::pair<int, int3>> pocketExits; ///< hero, tile: stepped onto to leave a pocket (this turn)
	void dumpKnowledge() const;
	int lastHeroLossDay = -100;
	int idleDays = 0; ///< consecutive days the main hero achieved nothing (no visit, fight or exploration)
	bool mainProductive = false; ///< the main hero visited, fought or explored today
	std::map<int, int> resourceNeed; ///< resource -> amount our best blocked buildings lack
	std::map<int, double> resourceScarcity; ///< resource -> what our towns will need / (stock + four weeks of income), see updateResourcePlan
	void updateResourcePlan();
	double scarcity(GameResID res) const;
	std::set<ObjectInstanceID> heroesLastTurn;
	std::set<std::pair<int, ObjectInstanceID>> siegeAfterLog; ///< (siegeAfter) once a day and town
	std::map<ObjectInstanceID, int> townGainedDay;        ///< (townHeroes) town of ours -> the day it became ours (the first towns: long ago)
	std::map<ObjectInstanceID, ObjectInstanceID> postOf;  ///< (townHeroes) hero -> the town of ours it is moving to
	std::map<ObjectInstanceID, int> postSince;            ///< (townHeroes) hero -> the day it reached the town it moved to
	/// (townHeroes) a town of ours that changed hands lately or has enemy heroes about: where a garrison is needed
	bool contested(const CGTownInstance * town) const;
	bool hasNoTask(ObjectInstanceID id) const; ///< a secondary hero without a task of its own: it collects or scouts
	std::set<ObjectInstanceID> usedTeleporters;
	std::set<ObjectInstanceID> crossedGates; ///< Observed subterranean gate endpoints, independent of breakout planning.
	std::map<std::pair<ObjectInstanceID, ObjectInstanceID>, int> lastCrossing; ///< Last personal use of either end of a visible gate.
	struct GateHistory
	{
		int previous = 0;
		int latest = 0;
		int resume = 0;
	};
	std::map<std::pair<ObjectInstanceID, ObjectInstanceID>, GateHistory> gateHistory;
	bool gateSearched(const CGHeroInstance * hero, ObjectInstanceID gate) const;
	std::set<ObjectInstanceID> morningObjects; ///< Unique objects in the lab's daily samples of our own observations.
	ObjectInstanceID activeCollector;
	/// An enemy hero was seen within `radius` tiles of `tile` during the last `days` days
	bool enemySeenNear(const int3 & tile, int days, double radius) const;
	/// How much a town needs the main hero now (0..1): the strongest enemy that can reach it before our
	/// next turn against what the town fields without the main hero (garrison, other heroes, troops we
	/// can still buy, walls)
	double townNeed(const CGTownInstance * town, const CGHeroInstance * mainHero) const;
	/// Our other hero stands in the gate the main hero wants to enter: move it into the garrison
	void clearGate(const CGTownInstance * town, const CGHeroInstance * mainHero);
	bool swapGarrison(const CGTownInstance * town); ///< the garrison swap, only when the server allows it (no "Server encountered a problem")
	bool leaveGate(const CGTownInstance * town, const int3 & keepFree, const std::string & forWhom); ///< our hero in the gate steps onto a free tile next to it; true when the gate is free now
	void arrangeTowns();                ///< (nightWatch) end of a turn: in a threatened town with two heroes of ours the better commander goes inside with the best troops of both
	void restoreNightWatch();           ///< (nightWatch) start of a turn: the troops pooled for the night go back to whom they belong
	double commanderFactor(const CGHeroInstance * hero) const; ///< what the hero adds to an army it leads (field strength per army value)
	double levelWorth(const CGHeroInstance * hero) const; ///< (expPlaces) one more level: the point its class brings (as statPlaces counts it) and, for a leader, the skill learnt with it
	double experienceWorth(const CGHeroInstance * hero, TExpType exp) const; ///< (expPlaces) the levels the experience brings by the game's table, Learning counted
	bool pricePayable(const ResourceSet & price, bool leader = false) const; ///< (payEval) gold no town waits for; a rare resource only while every town's best dwelling and its upgrade stay affordable and a mine of ours brings more
	double priceWorth(const ResourceSet & price) const; ///< (payEval) a price in gold
	ResourceSet offerPrice(const std::vector<Component> & components) const; ///< (payEval) the resources a question or a place takes (shown as negative amounts)
	double offerGain(const CGHeroInstance * hero, const std::vector<Component> & components) const; ///< (payEval) what the rest of the components give this hero, in gold
	double treeWorth(const CGHeroInstance * hero, const ObservedObject & object) const; ///< (expPlaces/payEval) a Tree of Knowledge for this hero, its price taken off
	double artifactsFor(const CGHeroInstance * leader, const CGHeroInstance * carrier) const; ///< (artCarry) what the carrier's artifacts would add to the leader
	double pieceGain(const CGHeroInstance * leader, const CArtifactInstance * art) const; ///< (artRun) one artifact of another hero, scrolls by their spell
	double equipGain(const CGHeroInstance * hero, const CArtifactInstance * art, bool fighter) const;
	double usableOffer(const CGHeroInstance * leader, const CGHeroInstance * carrier) const;
	double primaryPointValue(const CGHeroInstance * hero, int which, bool leader) const; ///< gold a point of attack (0), defence (1), power (2) or knowledge (3) is worth to this hero
	// (scoutAll) unseen land: a summed-area table of the tiles we cannot see, made once a step
	mutable std::vector<float> unseenSums;
	void refreshUnseen() const;
	double unseenBox(const int3 & centre, int radius, double * share = nullptr) const; ///< unseen tiles in the square of side 2r+1 around a tile, and their share of it
	/// (roadSigns) the roads in sight
	struct Roads
	{
		int tiles = 0;
		std::vector<int3> ends;        ///< where a road runs on into land we have not seen
		std::set<ObjectInstanceID> on; ///< guards, gates and monoliths on a road or beside one
	};
	Roads readRoads() const;
	double teleporterWorth(const CGHeroInstance * hero, const ObservedObject & object, double * shareOut = nullptr) const; ///< (scoutAll) what going through a gate or monolith we have not used shows us
	bool doorToUnseen(const ObservedObject & object) const; ///< (scoutAll) a gate or monolith with unseen land behind it
	bool statPlace(const CGHeroInstance * hero, const ObservedObject & object) const; ///< (statPlaces) a place whose visit raises attack, defence, spell power or knowledge for good
	// (race) an enemy army and our main hero, and which of them is at a town of ours first
	struct TownRace
	{
		ObjectInstanceID town;
		ObjectInstanceID enemy;      ///< the army that comes
		int enemyType = -1;          ///< its hero
		double threat = 0;           ///< its strength in the field
		double arrival = 1e9;        ///< days until it can stand at the gate
		double local = 0;            ///< what the town puts up without the main hero, walls counted
		bool mainArmy = false;       ///< the enemy's main army (a raider otherwise)
		bool guarded = false;        ///< (townGuards) a hero of ours holds the town against the raider
		int age = 0;                 ///< (raceTrack) days since we saw that army
		double prize = 0;            ///< (foeHomeless) what an enemy without a town would find for sale here within a week
		int plan = 0;                ///< 1 the town's own means (a raider), 2 the main hero meets it, 3 the main hero behind the walls, 4 the town cannot be held
	};
	std::vector<TownRace> races;
	std::set<std::pair<int, int>> raceLogged;   ///< (day, town): the plan was written down
	mutable int raceBoundDay = -1;              ///< the day the main hero last left a target aside for a race
	mutable int raceBoundCount = 0;
	std::map<ObjectInstanceID, int> takenDay; ///< (enterTown) the day we last took this town from an enemy
	std::map<ObjectInstanceID, PlayerColor> takenFrom; ///< (foeHomeless) ... and from whom
	bool foeHomeless = false; ///< (foeHomeless) an enemy we took a town from in the last seven days is not known to have another
	bool raceHolds = false;                                            ///< (dayTrip) a race sets the main hero a time to be back
	struct RaceTime
	{
		ObjectInstanceID enemy;  ///< the army that comes
		int3 gate;
		double allowed = 1e9;    ///< days until the main hero has to be there
		double own = 0;          ///< its way there
	};
	std::optional<RaceTime> raceTime; ///< (raceDuel) that race, as of the main hero's last look for targets
	int bindSince = -1;          ///< (raceBind) the first day of the main hero's present spell of being held at home by a race
	int bindLastDay = -1;        ///< (raceBind) the last day of it
	int bindFreeUntil = -1;      ///< (raceBind) the main hero goes out until this day
	bool bindFree() const;       ///< (raceBind) today the main hero is not held at home by a race
	mutable std::map<int, int> tradeDay;          ///< (trade) enemy town -> the last day it was the town to take in trade
	mutable std::set<std::pair<int, int>> tradeLogged; ///< (trade) (day, town): the reasons were written down
	void planRace();
	// (homeRing) the land within homeRingDays of our towns
	std::vector<uint8_t> homeTiles;
	int homeTilesDay = -1;
	int homeUnseen = 0;
	int homeGuardDay = -1;       ///< the last day a guard of the ring stood to be beaten
	int ringOpenBefore = 0;      ///< (homeRing) accessible unseen tiles in the ring the main hero found on its last step
	void planHomeRing();
	std::vector<char> watchTiles; ///< (watchRing) the land from which the main hero can be attacked tonight
	void planWatch();
	bool inHomeRing(const int3 & tile) const;
	const CGTownInstance * ownTownById(ObjectInstanceID id) const; ///< a town of ours by its id (nullptr once it is not ours)
	// the strongest enemy army we have seen in the last days, wherever it stands (lastChance)
	ObjectInstanceID raceMainId;
	int3 raceMainPos{-1, -1, -1};
	double raceMainStrength = 0;
	double raceMainReach = 24;
	int raceMainAge = 0;
	// (townGuards) heroes that hold a town against a raider: hero -> (town, the last day a raider was in the race for it)
	std::map<ObjectInstanceID, std::pair<ObjectInstanceID, int>> townGuards;
	void guardTowns();
	// (lastChance) without a town: the town the main hero has set out for, and the day the reasons were written down
	ObjectInstanceID lastChanceTown;
	ObjectInstanceID escapeTown;
	int escapeDay = -2; ///< first day of a one-night attempt to escape a siege
	int lastChanceLogDay = -1;
	double townLocal(const CGTownInstance * town) const;                ///< what a town puts up without the main hero: garrison, heroes there, troops for sale - walls counted
	double raceAllowed(const TownRace & race) const;                    ///< days our main hero has to be in the town
	bool portalTo(const CGHeroInstance * hero, const CGTownInstance * town, const int3 & from, bool now) const; ///< (townPortal) the spell would take this hero into that town - cast now where it stands, or tomorrow morning from that tile
	bool castPortal(const CGHeroInstance * hero, const CGTownInstance * town, const char * why);
	double ownMagicWorth(const CGHeroInstance * hero) const; ///< (magicWorth 2) what our hero's spells add to its army, by the measured values used for enemy heroes
	double heroEdgeNow() const;         ///< (boldBehind) the edge the main hero asks for before it attacks an enemy hero
	double fightClass(const CGHeroInstance * hero, bool permanent = false) const; ///< (leadClass) attack and defence of a hero at level ten, by what it has and what its class adds on the levels to come
	void playClassHeir(ObjectInstanceID heroId); ///< (leadClass 3) today's march of the hero hired to lead towards the hero that leads; the hand-over in a town
	void classTakesLead(const CGHeroInstance * heir, const CGHeroInstance * old); ///< (leadClass 3) the lead changes hands
	bool wouldLead(const CGHeroInstance * candidate) const; ///< (veterans 2) clearly the more experienced leader than the hero that leads now
	void takeCommand(const CGHeroInstance * veteran, const CGTownInstance * town, bool returning = false); ///< (veterans 2) an experienced hero hired back leads our troops again; returning: our main hero back from its retreat (rehireLeader)
	/// (manaCare) what one spell point of this hero is worth in gold: the price the battle AI pays for it
	double manaPointGold(const CGHeroInstance * hero) const;
	/// supply runs (parameter supplyRuns): a hero standing in a town brings what has grown there to the main hero
	struct SupplyRun
	{
		ObjectInstanceID courier;
		ObjectInstanceID town;
		int startDay = 0;
		bool returning = false;
		bool waiting = false; ///< no way to the leader, or the road is not safe: it waits in a town
		bool loading = false; ///< (supplyRuns 2) called to the town: still on its way to the troops
		bool extended = false; ///< (frontSupply) the leader was over supplyDays away at departure
		int progressDay = -1;
		double departureCost = 0;
		double lastCost = 0;
		int extraThrough = -1;
		bool fortified = false; ///< Revalidate a planned handoff under the town walls on every step.
		std::optional<int3> deliveryStage; ///< A safe overnight stop off the direct route, never a permission to enter the gate.
		int holdDay = -1;     ///< (courierHolds) the last day it stayed on the road because there was no way ...
		int holds = 0;        ///< ... and how many days in a row
		int metDay = -1;      ///< (courierDone) the last day it met the leader
		bool upgrading = false; ///< (supplyUpgrade) `town` is where its troops are upgraded; it goes there once in a run
		bool arts = false;    ///< (artRun) it brings artifacts
		ObjectInstanceID breach; ///< (openRoad) the guard it beats first, to get out
	};
	std::optional<SupplyRun> supply;
	std::vector<SupplyRun> supplyOthers;                        ///< (supplyMax) further runs under way: `supply` is the one being looked at
	bool carriesSupply(ObjectInstanceID id) const;              ///< is this hero the courier of a run?
	bool courierCan(const CGTownInstance * town, const CGPathNode * node, double load, double army) const; ///< (uniteCourier) can somebody else bring what waits there to the main hero?
	int baseHuntPause = -1;                                     ///< (baseHuntBar) no hunt before this day: there was no way on
	int strikeLog = -1;                                         ///< (strike) told once a day
	int foePriorLog = -1;                                       ///< (foePrior) told once a day
	int baseHuntDay = -100;                                     ///< (baseHunt) the last day on which the main hero had the enemy's home among its goals
	int uniteCourierLog = -1;                                   ///< (uniteCourier) the day it was last logged
	bool bringsSupply(ObjectInstanceID id) const;               ///< ... and still on its way to the main hero?
	bool supplyComesFrom(ObjectInstanceID town) const;          ///< is a run from this town on the road?
	bool supplyUnderWay() const;                                ///< is any run on the road?
	void focusSupply(ObjectInstanceID courier);                 ///< makes the run of this courier the one being looked at
	void planSupplyRuns();
	void callAhead();                                           ///< (courierAhead) couriers for the troops of the coming week
	bool freeCourier(const CGHeroInstance * hero) const;        ///< a light hero of ours without a task: it can be called to a town
	void logWaitingTroops() const;                              ///< what waits in our towns for the main hero, and why no courier takes it
	struct Comer
	{
		ObjectInstanceID id;
		int type = -1;
		int3 pos = int3(-1, -1, -1);
		double strength = 0; ///< in the field, grown by three per cent for every day since we saw it
		double army = 0;
		double days = 99;    ///< that it needs to the tile, less the days since we saw it
		int age = 0;
	};
	Comer comer(const int3 & tile, double horizon, int memory) const; ///< the strongest enemy hero seen in the last days that can be at the tile within the horizon
	bool keepsHome(const CGTownInstance * town, double load, double leaderDays) const; ///< (keepHome) the load stays: without it an enemy about takes the town, with it not
	bool giveLead(const CGHeroInstance * carrier, const std::string & why); ///< (leadSwitch, massLead) this hero leads from now on; the better former leader comes to take command there
	void planMeeting();     ///< (meetFoe) once a day: does the main hero go for an enemy hero on its way to a town of ours
	int meetPlanned = -1;
	int townlessLog = -1;
	int3 townlessGoal{-1, -1, -1}; ///< (townless 3) the town the main hero has set out for
	ObjectInstanceID meetEnemy; ///< (meetFoe) the hero it goes for ...
	ObjectInstanceID meetTown;  ///< ... and the town that hero threatens
	int meetType = -1;          ///< ... and its hero type
	bool meetInTown = false;    ///< (meetFoe) the troops in that town come first
	int meetSince = -100;       ///< the first of the days in a row on which it did
	int meetLast = -100;
	int meetFreeUntil = -1;
	std::map<ObjectInstanceID, int> keptHome; ///< (keepHome) heroes that stay in a town with its troops: the day of the decision
	std::map<int, std::map<int, int3>> foeTracks; ///< (baseHunt) enemy hero type -> day -> where it stood at the start of our turn
	struct FoeTown
	{
		int3 pos;
		int day = -1;     ///< the last day we saw it in their hands
		int faction = -1;
	};
	std::map<ObjectInstanceID, FoeTown> theirTowns; ///< (signTowns) the towns we have known in an enemy's hands
	bool foeHomeFound() const; ///< (signTowns) ... among them the one it began with
	void noteFoeTracks();   ///< (baseHunt) once a day
	struct BaseGuess
	{
		int3 tile = int3(-1, -1, -1);
		double mass = 0;  ///< how much of what the signs say lies within four tiles of it
		double total = 0;
		double prior = 0; ///< (homePrior) the part of the total that needs no sign
		int signs = 0;
		bool valid() const { return tile.x >= 0; }
	};
	BaseGuess baseGuess;    ///< (baseHunt) ... as of baseGuessDay
	int baseGuessDay = -1;
	int3 baseHuntPlace = int3(-1, -1, -1); ///< (baseHunt) the place the main hero is on its way to ...
	double baseHuntDays = 1e9;  ///< (huntTolls) days that were left to it at the last look
	int baseHuntLand = 0;       ///< (huntTolls) tiles of the map we had seen when it last got nearer
	std::map<int3, int> huntWalls; ///< (huntTolls) tiles on the way to it that the hero could not enter: until which day they count as rock
	double baseHuntLeft = 1e9;  ///< ... the fewest days that were left to it
	int baseHuntGain = -100;    ///< ... and the day on which that was so
	size_t baseHuntDoors = 0;   ///< (huntDoors) ... and how many gates and monoliths we had used by then
	std::vector<std::pair<int3, int>> baseGivenUp; ///< (baseHunt) places it does not get to: until which day they do not count
	int strikePause = -1;                   ///< (strike) no strike before this day: there was no way that could be paid
	ObjectInstanceID strikeTown;            ///< (strike) the town the main hero goes for ...
	double strikeLeft = 1e9;                ///< ... the fewest days that were left to it
	int strikeGain = -100;                  ///< ... and the day on which that was so
	double reachShare(const CGHeroInstance * hero, const int3 & tile) const; ///< (leaveTown) how much of a day's march the nearest of the armies that beat ours needs to that tile (1: just as far as it comes)
	void leaveLostTown(); ///< (leaveTown) the purchases are made: when the town still does not hold, the main hero takes its army out of the enemy's way
	int strikeDay = -100;                   ///< (strikeFresh) the last day on which the main hero went for the enemy's town
	int strikeWhy = -1;                     ///< told once a day what puts a strike off
	bool strikeHome(const CGHeroInstance * hero, const CPathsInfo & paths, Target & target); ///< (strike) straight to the enemy's town, through the guards that can be paid for
	bool huntBase(const CGHeroInstance * hero, const CPathsInfo & paths, Target & target, bool homeless = false); ///< (baseHunt) the next stretch of the way to that place, or the guard that bars it
	std::map<ObjectInstanceID, double> huntPrices(const CGHeroInstance * hero, double own, std::map<ObjectInstanceID, double> * losses = nullptr) const; ///< (huntTolls) what each guard costs on the way, in tiles, < 0: a wall
	void nearGuess(const CGHeroInstance * hero, double own, const std::vector<double> & mass); ///< (huntTolls) of the likely places the one that is worth the way first
	double huntWay(const CGHeroInstance * hero, const CPathsInfo & paths, const int3 & place, double own, Target & next); ///< (huntTolls) days to that place with every guard at its price, and the next thing to do on the way (next.score 0: nothing)
	BaseGuess guessBase(std::vector<double> * likely = nullptr) const; ///< (baseHunt) where in the land we have not seen the enemy's home most likely lies (likely: ... for every tile)
	bool randomMap() const;    ///< (guessPrior) does the map's description say that the random map generator made it?
	int foeHomeLevel() const;  ///< (guessPrior) the level the enemy's home lies on, -1: not known
	std::vector<double> foeHomePrior() const; ///< (homePrior) for every tile how likely the enemy's home is there, before any sign of it
	void updateFoeHome();
	bool oneTownLeft = false; ///< (raceLast) one town left: races bind the main hero as long as the army that comes is no smaller than a raceLast-th of its own
	int meetWayDay = -1;      ///< (meetDetour) the day and goal meetArrival belongs to
	ObjectInstanceID meetWayGoal;
	double meetArrival = 0;   ///< when it would have been there without a stop
	double meetSpare = 0;     ///< the time left for stops
	double foeHomeAt(const int3 & tile) const; ///< (homePrior) how likely the enemy's home is to be seen from there, 1: from the best place
	std::vector<float> foeHomeNear; ///< (homePrior) ... for every tile, as of foeHomeDay
	int foeHomeDay = -1;
	double raidersNear(const CGTownInstance * town) const; ///< (raiderGuard) what holds that town against the small enemy heroes about, in troops behind its walls
	double leaveCheapest(ObjectInstanceID heroId, const CGTownInstance * town, double need); ///< the hero leaves its cheapest creatures until the town holds so much; returns what it holds
	void guardAgainstRaiders(ObjectInstanceID courier, const CGTownInstance * town); ///< (raiderGuard) a loaded courier leaves a small garrison
	bool supplyRests() const;                                   ///< (restSupply) no new couriers and rallies: the troops stay in the towns
	double strongestFoe() const; ///< the strongest enemy hero seen in the last three weeks and not beaten since, grown by three per cent a day
	void logCapitalWatch(); ///< (log) once a day: what our capital holds, how far the leader is, which enemy heroes we know of and how far they are
	ObjectInstanceID firstBarrier(const CGHeroInstance * hero, const int3 & goal, const CPathsInfo & paths) const; ///< (openRoad) the monsters that bar the way
	bool breaksThrough(const CGHeroInstance * hero, ObjectInstanceID guard, const CPathsInfo & paths) const;       ///< (openRoad) near enough and cheap enough for this army
	void planArtifactRun();                                     ///< (artRun) the hero with the best artifacts for the main hero sets out to it
	/// (rally) one hero collects what waits in our towns and brings all of it to the main hero
	struct Rally
	{
		ObjectInstanceID hero;
		int startDay = 0;
		bool called = false;  ///< a light hero still on its way to the first town
		double peak = 0;      ///< the largest army it has led so far
		int waitLog = -1;
		std::map<ObjectInstanceID, int> tried; ///< heroes a meeting brought nothing from, and the day of that meeting
		std::set<ObjectInstanceID> visited;    ///< towns loaded on this round (every town once; a new round after a week of waiting)
		int roundDay = 0;
		ObjectInstanceID waitTown;               ///< the town of ours it waits in because the road to the main hero is not safe for it: the main hero comes for the troops if its own road is
		bool waiting = false;                    ///< (rallyMeet) it could not go on towards the main hero today: the main hero comes for it
		bool direct = false;                     ///< (reunite) an army that is already out: straight to the main hero, only towns within today's march on the way
		int waitDay = -1;                        ///< (leadSwitch) the last day it waited ...
		int waitDays = 0;                        ///< ... and how many days in a row
	};
	std::optional<Rally> rally;
	int rallyLog = -1;
	int shutInLog = -1;
	int leadClassDay = -1; ///< (leadClass) the day the lead changed by class (once a game)
	ObjectInstanceID classHeir; ///< (leadClass 3) the hero hired to lead while the leader was away, until the two meet
	int classHeirDay = -1; ///< (leadClass 3) the day it was hired
	ObjectInstanceID formerLeader; ///< (leadSwitch) the better hero that gave the lead to the hero with the army
	int rallyDoneDay = -100; ///< the day the last rally reached the main hero (no new one for a week)
	void planRally();
	bool reuniteArmies();                       ///< (reunite) the largest army without the lead goes to the main hero; true: a rally has begun
	bool rallyStands() const;                   ///< (rallyFree) its hero has waited so long that couriers take what the towns hold
	void switchLead();                          ///< (leadSwitch) the lead goes to the hero whose army waits in vain for the main hero
	void playRally(ObjectInstanceID heroId);
	double rallyLoad(ObjectInstanceID heroId, const CGTownInstance * town);
	bool rallyRoadSafe(const CGHeroInstance * hero, const CGPathNode * node, double together = 0) const;
	double rallyMeetGain(const CGHeroInstance * leader) const; ///< (rallyMeet) what a meeting with the rally's hero would bring the main hero now (0: none worth the way)
	int supplyLog = -1;
	int armyFirstLog = -1;
	bool supplyPossible = false; ///< some town of ours has a hero that could carry (the main hero need not walk home)
	/// hero chain (parameter relayChain): light heroes on posts between the hub and the main hero hand the towns' troops on within a day
	struct ChainLink
	{
		ObjectInstanceID hero;
		int3 post;               ///< where it stands when its day ends
		ObjectInstanceID town;   ///< the town it stands in (the hub, a side town); none for a post on the road
		double fromMain = 0;     ///< days of the main hero's march to the post
		bool road = false;       ///< the hub or a post on the road (not a side town)
	};
	std::vector<ChainLink> chainLinks;
	ObjectInstanceID chainHub;                  ///< the town the chain starts from
	bool chainActive = false;                   ///< the main hero is more than one post's distance from the hub
	ObjectInstanceID blockedFront;              ///< owned town holding a stalled leader after a rejected delivery
	int clearedLaneDay = -1;
	int blockedFrontDay = -100;
	int chainNeeded = 0;                        ///< links the chain asks for (hiring)
	int chainShort = 0;                         ///< ... of which no hero holds
	int chainLastRun = -100;                    ///< day of the last loading
	int chainLastDelivery = -100;               ///< day the main hero last got troops by the chain
	int chainLogDay = -1;
	std::set<ObjectInstanceID> chainUsedToday;  ///< links that have carried today
	ObjectInstanceID relayTo;                   ///< the hero that takes the troops at the meeting under way
	std::map<ObjectInstanceID, int> dwellingWeek; ///< own dwellings: the week we last bought there
	const ChainLink * chainLinkOf(ObjectInstanceID hero) const;
	double chainLoad(const CGHeroInstance * hero) const; ///< what the main hero would take from this hero
	void planChain(bool morning);
	void runRelay();
	std::vector<ObjectInstanceID> chainRoute(ObjectInstanceID start) const; ///< from this hero to the main hero over links, every hop within today's reach
	void relayRun(const std::vector<ObjectInstanceID> & route);
	bool relayApproach(const CPathsInfo & paths, const CGHeroInstance * receiver, int3 & via) const;
	bool relayMeeting(const CGHeroInstance * leader, const CGPathNode * visit, bool occupied) const;
	std::map<ObjectInstanceID, int> chainTownRun; ///< town: day of its last loading
	int strideOn(ObjectInstanceID heroId, const CPathsInfo & paths, const int3 & tile, uint64_t seenBefore); ///< (stride) goes on along the way just begun; how many tiles
	bool walkTo(ObjectInstanceID hero, const int3 & tile);
	SlotID keeperSlot(const CArmedInstance * source, unsigned leave = 0) const; ///< the stack one creature of which stays with a hero that hands its army on
	bool keepsKeeper(const CArmedInstance * source) const;
	std::set<SlotID> usefulSlots(const CArmedInstance * army) const; ///< the stacks of an army the main hero could take
	void relayTransfer(ObjectInstanceID receiver, ObjectInstanceID giver); ///< a hand-over of the chain: all that is for the main hero goes on
	void loadChain(ObjectInstanceID hero, const CGTownInstance * town);
	void leaveTroops(ObjectInstanceID hero, const CGTownInstance * town); ///< all but one creature into the garrison
	void relayReturn(ObjectInstanceID receiver, ObjectInstanceID giver);   ///< ... and what is not goes back with the giver
	bool chainComplete = false;                 ///< the hub and every post on the road has its hero
	/// wardens (parameter wardens): heroes that lead the troops the main hero cannot use and hold our towns with them
	std::set<ObjectInstanceID> wardenHeroes;
	std::map<ObjectInstanceID, int> wardenModeDay; ///< the day a warden last changed between hunting and keeping
	std::set<ObjectInstanceID> wardenHunting;   ///< ... of them those that beat the strongest enemy hero seen lately: they are played as leaders
	std::map<ObjectInstanceID, int> townLostDay; ///< towns that were ours and are not: the day the enemy took them
	ObjectInstanceID wardenCall;                ///< a town whose second line waits for a hero to be hired
	mutable bool reachView = false;             ///< threats are judged by the reach model (set while a warden picks its targets)
	int recruitOnly = 0;                        ///< recruitInTown: 1 only what the main hero can use, 2 only what it cannot
	std::map<ObjectInstanceID, double> wardenBar; ///< what its army was to be worth when it took over (it stays a warden down to half of that)
	bool isWarden(const CGHeroInstance * hero) const;
	bool mainCanUse(CreatureID type, double value) const;
	double secondLine(const CGTownInstance * town) const; ///< troops there the main hero cannot use (standing and for sale)
	void takeSecondLine(ObjectInstanceID hero, const CGTownInstance * town);
	void formWardens();
	void planSupplyRun();
	void trySupplyTown(const CGHeroInstance * leader, std::set<ObjectInstanceID> & rejected);
	void packForFront(const CGHeroInstance * courier, const CGTownInstance * town);
	void packLoad(ObjectInstanceID courierId, const CGTownInstance * town); ///< (supplyPack) what the main hero has no use for stays in the town
	double supplyRoadThreat(const CGPathNode * node, bool handoff = false) const;
	const CGPathNode * supplyStop(const CGPathNode * node, double cargo, bool nearGate = false) const;
	const CGPathNode * alternativeStage(const CPathsInfo & paths, const CGHeroInstance * leader, double cargo) const;
	bool safeStageRoute(const CGPathNode * node, double cargo) const;
	bool canSupplyGate(const CGHeroInstance * hero, const CGHeroInstance * leader, const CGPathNode * node) const;
	bool defendedArrival(const CGHeroInstance * leader, const CGPathNode * node, const CGHeroInstance ** blocker = nullptr) const;
	bool clearSupplyLane(const CGHeroInstance * carrier, const CGHeroInstance * leader, const CPathsInfo & paths, const CGPathNode * dest, double cargo);
	std::vector<Target> supplyTargets(const CGHeroInstance * hero, const CPathsInfo & paths, std::shared_ptr<CPathsInfo> & stagePaths);
	/// Relations to the owner of an object: a valid player we are at war with / a team mate (never ourselves)
	bool isEnemy(PlayerColor owner) const;
	bool isAlly(PlayerColor owner) const;
	/// Multiplier for defenders behind the walls of our own town
	double defenceWalls(const CGTownInstance * town) const;
	double defenceWalls(const CGTownInstance * town, int level) const;
	/// (wallsNow) the level its walls can have tonight, with what can still be built today
	int wallsTonight(const CGTownInstance * town) const;
	/// (wallsNow) the citadel or castle that lets the main hero hold a town the enemy's main army can reach by tomorrow
	void raiseWalls();
	/// Threat this hero accepts relative to its defence (main hero / others)
	double tolerance(const CGHeroInstance * hero) const;
	/// Strength the hero would defend with on this tile (own town: garrison and walls help)
	double defenceAt(const CGHeroInstance * hero, const int3 & tile) const;
	double defenceWith(const CGHeroInstance * hero, double load) const; ///< (together) where it stands, with troops worth load added to its army
	/// Walking distance (tiles of normal terrain) an enemy hero at `from` needs to reach `tile`, judged
	/// from what we know of the map: unexplored land counts as open, obstacles and water block, and so
	/// do tiles guarded by known monsters stronger than the hero. Our towns end the walk, roads speed
	/// it up, terrain penalties are ignored (the enemy may be native). Teleporters and subterranean gates
	/// count when we know where they lead (exits we have seen). Buildings that can only be entered
	/// from some sides are entered and left only there.
	/// Infinity if the tile is further than maxTiles. Cached per day.
	double enemyDistance(ObjectInstanceID enemy, const int3 & from, double strength, const int3 & tile, double maxTiles) const;
	/// days from a tile that is `travel` days away back to a home of ours that is `own` days away now
	double wayBack(const CGHeroInstance * hero, const int3 & tile, double travel, const int3 & home, double own) const;
	/// validation mode (FAI_CHECK_REACH): unexplored land blocks and our towns do not stop the walk,
	/// so that the result can be compared with the game's pathfinder for one of our own heroes
	/// \p tolls (strike): what passing a known monster costs, in tiles, < 0: it cannot be passed - instead of \p strength; the way back is kept as well
	void computeReach(ReachMap & reach, const int3 & from, double strength, double maxTiles, bool validation = false, const std::map<ObjectInstanceID, double> * tolls = nullptr, bool doors = false) const;
	bool endUnknown(ObjectInstanceID id, const KnownObjects & known) const; ///< a gate or a two-way monolith of which we have seen no other end
	/// (farGuard) what the fight at the other end of the door costs that `guard` stands before; below zero: not to be won
	double farGuardLoss(const CGHeroInstance * hero, ObjectInstanceID guard, ObjectInstanceID door, const KnownObjects & known) const;
	void checkReachAgainstEngine(const CGHeroInstance * hero);
	mutable std::map<std::pair<int, int3>, ReachMap> reachCache;
	/// teleporter -> its channel, remembered while we see it (static, so it stays valid)
	std::map<ObjectInstanceID, TeleportChannelID> teleportChannels;
	/// objects that can be entered (and left) only from some sides, as the game's pathfinder rules
	/// say: object -> mask of allowed directions (bit (dy+1)*3+(dx+1)), remembered while we see it
	std::map<ObjectInstanceID, uint16_t> entryMasks;
	/// fortification level of towns (visible on the map), remembered while we see them
	std::map<ObjectInstanceID, int> townFortLevel;
	// statistics for the test bench (environment variable FAI_STATS = path prefix): what the main hero
	// spends its days on and what lies idle, by four-week phase. Never read by the AI itself.
	const char * statsFile = nullptr;
	std::map<std::string, int> mainStepsToday;
	std::map<int, std::map<std::string, double>> stats;
	static int phaseOf(int day);
	void noteStep(const Target & best);
	void closeStatsDay();
	int breakoutLogDay = -1;
	int lookBehindLogDay = -1;
	std::set<ObjectInstanceID> fledToday;       ///< heroes that fled from a threat today: they do not turn round for home the same day
	int safeNightLog = -1;                      ///< (safeNights) one line a day
	std::set<ObjectInstanceID> marchingHome;    ///< (homeSteady) heroes that set out for home today because nothing in reach is safe
	int mainSlackDays = 0;                   ///< (breakout 3) days in a row on which the main hero found nothing worth its army to do
	int barredDays = 0;                      ///< (breakoutPress) days of searching on which every likely way out was too dear
	int barredLast = -1;                     ///< (breakoutPress) the last of them
	std::set<ObjectInstanceID> pressedExits; ///< (breakoutPress) the guards the main hero may pay for beyond the usual limits, as of its last look
	double pressedShare() const;             ///< (breakoutPress) the share of its army one of them may cost by now, 0: none
	double mainBestValueToday = 0;           ///< (breakout 3) the most valuable target the main hero went for today (ways out not counted)
	int breakoutPauseUntil = 0;              ///< (breakout 2) no ways out are forced before this day: one has just been opened
	std::map<ObjectInstanceID, int3> exitGuards; ///< (lookBehind) guards with unseen land behind them at the last look of a leader, and where they stand
	std::vector<std::pair<int3, int>> openedExits; ///< (lookBehind) places where the way into unseen land was opened, and the day
	struct ErrandWalk
	{
		int day = -1;
		double used = 0;   ///< days walked for errands today
		int movement = -1; ///< movement left when the hero set out for an errand, -1: its last step was none
	};
	ErrandWalk errandWalk;    ///< (focusShare) of the main hero
	int errandLogDay = -1;    ///< (focusShare) said in the log today
	int underwayLogDay = -1;  ///< (uniteStay) said in the log today
	std::set<ObjectInstanceID> breakoutExits; ///< (breakout 2) the guards counted as ways out at the last look
	std::map<ObjectInstanceID, double> exitChance; ///< (wayChance) guard -> how likely it leads on, as a leader last saw it
	int exitChanceLog = -1;
	std::map<int, int> seenTilesOn; ///< (breakout) tiles of the map uncovered at the start of each of our days
	int mapTiles = 0;
	bool exploringStalled() const;
	int breakoutDebugDay = -1;
	int reserveLogDay = -1; ///< Separate from the first frontier review. A release can occur later in the turn.
	int trappedLog = -1; ///< day of the last "marching home" line (log only)
	std::set<ObjectInstanceID> scoutsToday; ///< secondary heroes exploring without the territory limit
	std::set<ObjectInstanceID> pendingCollectors; ///< secondary heroes not yet given their turn today
	/// Strength our hero is expected to lose to moat and arrow towers before the walls fall
	double siegeOverhead(const CGHeroInstance * hero, int fortLevel) const;
	bool townsHold(const CGHeroInstance * hero) const;                  ///< (uniteEnoughDays) no known town of theirs falls to this hero
	double siegeDanger(const CGHeroInstance * hero, double defenders, int fortLevel, double most) const; ///< (siegeModel) what the defenders of a town with these walls are worth against this hero's army, in field strength
	double siegeHold(int fortLevel) const; ///< (siegeModel) what the walls add to the defenders
	double siegeEdgeAt(int fortLevel) const; ///< (siegeEdge, siegeEdgeCastle) how many times what siegeDanger asks our field strength must be before these walls
	double siegeRest(double own, double defenders, int fortLevel, double danger) const; ///< (siegeModel 2) the share of our army left after a siege of a town that asks for `danger`
	double threatOutside(const int3 & town) const; ///< (siegeAfter) the strongest enemy hero who can be at that town the next day, whoever stands in it now left out
	void rememberStaticObjects();

	// ---- what we know about enemy heroes (fair: battles we fought, the thieves' guild, their class)
	struct HeroIntel
	{
		int day = -1;
		std::array<double, 4> skills{}; ///< attack, defence, spell power, knowledge
		double magic = 1.0; ///< what the spells we saw it cast add to its strength (noteHeroSpell)
		std::set<int> damageSpells; ///< the damage spells we saw it cast: a forecast plays them against us (spellForecast)
		// what else we saw it cast (magicWorth): spells on a whole army, blinding, raising the dead
		bool massSpeed = false;
		bool massOther = false;
		bool blinds = false;
		bool raises = false;
	};
	/// (magicWorth) what the magic we saw of an enemy hero adds to its army, by measurement
	double magicWorthOf(const HeroIntel & intel, const std::array<double, 4> & skills) const;
	std::map<int, HeroIntel> heroIntel; ///< hero type -> primary skills the game showed us, and when
	mutable std::mutex intelMutex;
	struct Sighting
	{
		int day = -1;
		double strength = 0; ///< army as shown, times the hero factor
		int3 pos = int3(-1, -1, -1); ///< where
		double army = 0;     ///< (for the log) the army as shown ...
		double factor = 0;   ///< ... and the hero factor we gave it
		double reach = 0;    ///< (vanished) tiles it may cover in a day
		ObjectInstanceID id; ///< (vanished) its object
		PlayerColor owner = PlayerColor::NEUTRAL; ///< (vanished)
	};
	int oppositionHero = -1; ///< the hero type behind oppositionHeroes (for the log)
	mutable std::set<int> heavyPartLog; ///< (safeParts) day and hero already logged
	std::map<int, Sighting> enemySightings; ///< hero type -> last time we saw it on the map
	std::map<int, Sighting> recentVictors; ///< enemy troops seen in our own lost defensive battles, until seen again
	std::set<int> lastAttackers; ///< types of heroes that beat us between turns, including those still visible
	std::set<ObjectInstanceID> secondLeaders; ///< (secondArmy) heroes beside the main hero that lead an army of their own
	bool oppositionKnown = false;             ///< the enemies' best heroes have been seen lately (what the campaign asks for, too)
	std::map<int, int> heroFirstSeen;       ///< hero type -> the day we first saw it on the map (guarded by intelMutex)
	std::map<int, int> playerContact;       ///< player colour -> the day we first saw one of its heroes or towns (guarded by intelMutex)
	/// what a battle against an enemy hero left of it (reported by the battle thread, applied in updateThreats)
	struct BattleOutcome
	{
		int hero = -1;
		bool gone = false;         ///< we won: the hero fell, fled or surrendered
		double remainingShare = 1; ///< else: the share of its army that survived
		double ownStrength = 0;    ///< our army in that battle
		double enemyStrength = 0;  ///< its army in that battle
		int3 pos = int3(-1, -1, -1); ///< where the battle was fought
		int ownHero = -1;          ///< (calibration) our hero in it (object id)
		bool weAttack = false;
		bool siege = false;        ///< fought at the walls of a town
		double ownLostShare = 0;
		int day = 0;
	};
	std::vector<BattleOutcome> pendingOutcomes; ///< guarded by intelMutex
	/// (calibration) What the hero model said about every battle against an enemy hero before it was
	/// fought, and how it ended - for the test bench (statistics file, key "fights") and the log; never
	/// used for a decision. One entry: day, we attack, siege, our army, our hero's factor x 100, their
	/// army, the factor we gave their hero x 100 (-1: never seen before), won, our loss in per cent, theirs.
	/// And for attacks on us: how far away our reach model had that hero when our last turn ended, in
	/// tenths of a tile (-1: not among the threats we knew, 9999: further than 60 tiles), and the age
	/// of the sighting in days - what the model said the night before the enemy proved it could reach us.
	/// Last: the army we had seen that hero with at its last sighting (-1: none) - against the army it
	/// came with: Nullkiller2 hands troops along a chain of heroes before it strikes.
	std::vector<std::array<int64_t, 13>> fightNotes;
	std::map<int, std::map<int, std::pair<int, int>>> threatDistanceSeen; ///< (calibration) own hero (object id) -> enemy hero type -> (model distance x 10 at our last turn end, age of the sighting)
	std::map<int, double> ownFactorSeen; ///< (calibration) own hero (object id) -> its commander factor when last looked at
	std::map<int, int> defeatedDay;             ///< hero type -> day we beat it
	int decisiveVictoryDay = -1;                ///< the day we beat what was the strongest enemy army we knew of
	double foeArmyBeaten = 0; ///< (foeBeaten) what the enemy main armies we beat were worth
	int foeBeatenDay = 0; ///< (foeBeaten 3) the day of the last such battle
	double usualFoeArmy(bool startRich) const; ///< (foePrior) what the enemy's main army usually has by today, less foeArmyBeaten
	double usualFoeArmy() const { return usualFoeArmy(params.foePriorTable > 0); }
	double oppositionHeroes = 0; ///< strongest enemy hero seen in the last three weeks (0: none)
	double seenHeroes = 0; ///< the same without what foePrior reckons with
	double hiddenMain = 0;        ///< strongest of those we cannot see today: it may sit in a town (parameter townAmbush)
	std::vector<int3> ambushTowns; ///< enemy towns we know of
	bool ambushCounts = true;     ///< (townAmbush) false while targets are collected for a hero with next to nothing to lose
	double oppositionGuards = 0; ///< strongest guard we know of on the map
	int guildDay = -1;           ///< day we last looked into the thieves' guild
	int contactDay = -1;         ///< day we first saw an enemy hero or town (-1: not yet)
	std::atomic<int> rehireHero{-1}; ///< hero type that surrendered and waits in our tavern with its army
	std::atomic<int> fledLeader{-1}; ///< (rehireLeader) hero type of our main hero that retreated from a lost battle
	std::atomic<int> fledDay{-100};
	int refillNight = -1; ///< (manaCare) the day the main hero sleeps in a town with a mage guild
	std::atomic<int> rehireDay{-100};
	ObjectInstanceID veteranMain;       ///< (veterans 2) the leader that came back from the tavern ...
	int veteranUntil = 0;               ///< ... keeps the lead until this day, whatever army the others hold
	int townDeficit = 0;                ///< towns the enemy holds more than we do (thieves' guild, and what we have seen)
	int nearMissToday = 0;              ///< (statistics) 2: an enemy hero no weaker than our main hero was in reach today and not attacked; 1: one at 0.8 to 1.0
	struct NightLoan
	{
		ObjectInstanceID inside;
		ObjectInstanceID outside;
		std::map<CreatureID, int> insideHad;  ///< what the hero inside owned before the troops were pooled
		std::map<CreatureID, int> outsideHad;
	};
	std::vector<NightLoan> nightLoans;  ///< (nightWatch) pooled last night, to be undone this morning
	std::atomic<int> lastSurrenderDay{-100};
	std::atomic<double> waitingTroopGold{0}; ///< gold the creatures waiting in our dwellings cost (updated every turn; read by the battle thread)
	std::map<PlayerColor, int> guildTownPlace; ///< thieves' guild: place of each player by number of towns (0 = most)
	std::map<PlayerColor, int> guildBestHero;  ///< thieves' guild: each player's best hero (hero type)
	bool huntWanted = false;     ///< some enemy still has towns we have not found (updateThreats)
	bool campaignMode = false;   ///< the main hero is clearly the strongest force we know of (updateThreats; parameter leaderFocus)
	bool refillMode = false; ///< campaign interrupted: the main hero fetches the troops that wait in our towns
	ObjectInstanceID musterTown; ///< (muster) the town of ours whose troops the main hero is to fetch, however far it is
	ObjectInstanceID uniteTown;  ///< (unite) the town the main hero goes to for the troops that wait there
	double uniteAway = 0;        ///< (uniteNear) ... and how many days it was from there this morning
	double uniteGrowth = 0;      ///< (uniteWeek) ... what will have grown there when it arrives ...
	int uniteWeekOf = -1;        ///< ... and at the start of which week
	int uniteDay = -100;         ///< (unite) the last day on which troops enough for it waited ...
	ObjectInstanceID uniteGoal;  ///< (unite) the town or hero the main hero was last on its way to ...
	int uniteGoalDay = -100;     ///< ... and the last day on which it had a way there
	int uniteDays = 0;           ///< ... and how many days in a row
	bool musterUrgent = false;   ///< (muster) more waits there than the main hero leads: nothing else is worth days now
	struct UniteCall
	{
		ObjectInstanceID town;
		int day = -100;       ///< the last day of the call
		double arrival = 0;   ///< when it would have been there, had it gone straight away
		std::set<int3> begun; ///< places it may see to first
	};
	UniteCall uniteCall;         ///< (uniteBudget)
	struct FarGoal
	{
		ObjectInstanceID object;
		int3 tile{-1, -1, -1};
		double left = 0; ///< days to it when the main hero last chose it ...
		int day = -100;  ///< ... and that day
	};
	FarGoal farGoal;             ///< (uniteStay) what the main hero was last on its way to, worth as much as a town
	int musterLog = -1;
	/// this hero is the main hero on campaign: long marches, the enemy's towns first, no errands
	bool campaign(const CGHeroInstance * hero) const;
	/// attack, defence, spell power and knowledge of an enemy hero: as shown to us, else as its class and the day suggest
	std::array<double, 4> heroSkillsEstimate(const ObservedObject & hero) const;
	/// expected loss (gold) of attacking an enemy hero in the open field, by simulating the battle with
	/// the hero's estimated attack and defence on its troops; -1: leave it alone (parameter heroForecast)
	double heroFightLoss(const CGHeroInstance * hero, const ObservedObject & enemy, double * shareOut = nullptr) const;
	/// (safeNights) the way to the refuge ends today where an enemy that beats this hero can reach it: a better place for the night, or `wait` where it stands
	std::optional<Target> nightPlace(const CGHeroInstance * hero, const CPathsInfo & paths, const int3 & refuge, bool & wait);
	/// (awaitTroops) what couriers and the rally's hero within that many days bring to this hero; `source`: the one to go and meet
	double loadUnderWay(const CGHeroInstance * hero, const CPathsInfo & paths, ObjectInstanceID * source = nullptr) const;
	/// the share of its army an attack on this enemy hero or town is likely to cost the hero; negative: not known or nobody there
	double battleBill(const CGHeroInstance * hero, const ObservedObject & object) const;
	/// (massFirst) puts off costly battles until the troops on their way are here, and sends the main hero to meet them
	void massBeforeBattle(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets);
	std::set<ObjectInstanceID> putOff; ///< (massFirst) whom the main hero does not attack today
	int massSince = -1;                ///< (massFirst) the day it began to wait ...
	int massDay = -1;                  ///< ... and the last day it did
	/// (heroDuel) owner's rule 1 of 5.12.2026: the enemy hero to attack today, or the town to go home to
	std::optional<Target> duelTarget(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets, bool & stay);
	std::optional<Target> shelterDetour(const CGHeroInstance * hero, const CPathsInfo & paths, const int3 & home, bool & stay) const;
	std::optional<Target> saferNight(const CGHeroInstance * hero, const CPathsInfo & paths, const int3 & home, const std::vector<Target> & targets, bool & stay) const;
	bool shelterOnApproach(const CGHeroInstance * hero, const CPathsInfo & paths, const Target & goal) const;
	/// (courierCare) owner's rule 3 of 5.12.2026: a courier keeps out of a stronger enemy's reach
	void courierCareFor(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets, bool & stay, const int3 & lastWalkFrom);
	/// (upgradeRun) owner's rule 2 of 5.12.2026: plain shooters to have upgraded and brought back
	std::set<std::tuple<int, int, int>> upgradedHere; ///< (supplyUpgrade) day, courier, town: sent for an upgrade in the town it stands in
	bool sendForUpgrade(const CGHeroInstance * courier, const CGHeroInstance * leader, const CPathsInfo & paths); ///< (supplyUpgrade) the run goes by a town that upgrades its load; true: it does
	double upgradeWorth(const CGHeroInstance * leader, const CArmedInstance * load, const CGTownInstance * town, ResourceSet * bill = nullptr) const; ///< (supplyUpgrade) what the leader could use of a load once it is upgraded there
	const CGHeroInstance * upgradeErrandHere(const CGHeroInstance * hero, const CGTownInstance * town, const std::set<CreatureID> & plain);
	std::optional<Target> errandTarget(const CGHeroInstance * hero, const CPathsInfo & paths);
	void handOverForUpgrade(const CGHeroInstance * main, const CGHeroInstance * other);
	bool upgradesHere(const CGTownInstance * town, CreatureID creature) const;
	std::map<ObjectInstanceID, std::set<CreatureID>> upgradeErrands; ///< (upgradeRun) hero -> the plain shooters it carries for the main hero
	ObjectInstanceID upgradeCarrier;
	ObjectInstanceID upgradeTown;
	int upgradeDay = -100;
	int64_t upgradeGold = 0;
	int duelLogDay = -1;
	std::map<ObjectInstanceID, int> duelHome; ///< (heroDuel) hero -> the day it turned for home before a stronger enemy hero
	std::set<std::pair<int, int>> courierCareLog; ///< (courierCare) day, hero - said once a day

	// ---- (islandRule) owner's rule of 5.12.2026 16:29 for maps of islands
	/// Our home island as far as we have seen it: the land around the town we began with
	struct IslandView
	{
		int day = -100;
		int3 anchor{-1, -1, -1};      ///< the town we began with (before any town: the main hero)
		bool anchorTown = false;
		bool island = false;          ///< water we have seen lies along its coast
		double explored = 0;          ///< estimated share of it uncovered
		int land = 0;                 ///< tiles of it we have seen
		int unseen = 0;               ///< unseen tiles at its edge and a little behind
		int coast = 0;                ///< seen water next to it
		std::vector<uint8_t> home;    ///< tiles of its level (y * width + x): 1 = seen land of the home island
		std::vector<uint8_t> walk;    ///< ... 1 = a hero of ours can walk there from the anchor (guards are fought): the island of the rule
	};
	mutable IslandView islandView;
	mutable bool islandReached = false; ///< the share was reached once: it stays reached (hidden land does not undo it)
	const IslandView & homeIsland() const;
	/// a tile of our home island (land we have seen)
	bool homeTile(const int3 & tile) const;
	/// the home island is explored and taken, and a way to sea is known: the main hero's work lies over the water
	bool expedition() const;
	mutable int expeditionDay = -100;
	mutable std::vector<std::pair<ObjectInstanceID, int3>> expeditionBlockers; ///< towns on the home island not ours: taken before the voyage
	/// (islandRule) the towns on the home island that hold back the voyage: the main hero goes for them and for the guard on its way
	void islandGateTargets(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets);
	int gateLog = -1;
	mutable bool expeditionOn = false;
	mutable int expeditionLog = -100;
	/// scouts to explore the other islands and pick up treasure: by the map's size and how much of it is unseen
	int expeditionScouts() const;
	/// how many secondary heroes look at unseen land today
	/// a shipyard or boat we know of, or a town of ours that has or can have a Shipyard
	bool seaWayKnown() const;
	/// What calls the main hero back to the home island: an enemy there that our secondary heroes cannot
	/// beat, or troops that make its army half again as strong
	struct HomeCall
	{
		bool threat = false;
		bool fetch = false;
		double reinforce = 0;
		double enemy = 0;
		ObjectInstanceID threatTown;  ///< the town of ours nearest to that enemy
		ObjectInstanceID troopsTown;  ///< the town of ours where most troops wait
	};
	HomeCall homeCallFor(const CGHeroInstance * leader) const;
	/// the main hero's targets on an expedition: on the home island only what the rule allows; true: nothing
	/// beyond the water is among them - the sea is the way on
	bool expeditionFilter(const CGHeroInstance * hero, const CPathsInfo & paths, std::vector<Target> & targets);
	int expeditionFetchLog = -1;
	/// (islandTowns) a garrison on the home island with riches behind it that the main hero beats easily (loss share, -1: not easily)
	double richGateShare(const CGHeroInstance * leader, const ObservedObject & gate) const;
	/// (islandTowns) a thing that is picked up (and gone): it does not wall the way
	bool pickedUp(const CGObjectInstance * object) const;
	int lookForTownLog = -1;
	std::set<ObjectInstanceID> townLookedFor; ///< (islandTowns) towns the main hero looked for a way to from as near as it got - none found
	// ---- (tradeRule) owner's rule of 6.12.2026 01:51 for the market
	void tradeSurplus();
	/// gold for every creature of a week in our towns and dwellings
	double weeklyCreatureGold() const;
	/// (tradeRule) what a trade of gold may spend now: beyond tradeGoldWeeks of the week's creatures
	int64_t tradableGold() const;
	int surplusTradeDay = -1;
	std::map<int, double> guardLosses;                          ///< (breakoutWeek) by week: army value our leader lost to guards
	std::map<ObjectInstanceID, int> weekFree;                   ///< (guardWeekFree) guards the week's share does not hold back, and the day it is so
	int weekIdleDay = -1;                                       ///< (guardWeekIdle) the day on which the main hero found nothing else to do
	std::map<std::pair<int, int>, int3> foeSightings; ///< (foeSigns) day, enemy hero -> where we first saw it on that day
	std::map<int, int> resourceNeedLast; ///< resourceNeed of the day before (tradeRule: what to trade for, before today's buildings are looked at)
	std::map<std::pair<int, int>, double> blockedBuildings;     ///< (tradeRule 3) town, building -> its score: our best buildings that lacked resources at today's look
	std::map<std::pair<int, int>, double> blockedBuildingsLast; ///< (tradeRule 3) those of the day before
	// ---- (buildPlanner) the build orders of all our towns as one problem, see BuildPlan.h and TownPlan.cpp
	void updateBuildPlan();                                     ///< fills the planner with what we know and looks for the best orders
	bool buildByPlan(const CGTownInstance * town);              ///< builds what the plan says for this town today; false: it has nothing to say
	plan::Planner townPlanner;
	std::map<ObjectInstanceID, std::vector<std::pair<int, int>>> planItems; ///< by town: the buildings still missing, best first; 1 their price is kept back, 2 gold may buy what is missing, 4 adds to growth or income
	std::vector<ObjectInstanceID> planTowns;                    ///< which town chooses first
	std::map<ObjectInstanceID, BuildingID> planToday;           ///< what goes up today
	ResourceSet planHeld;                                       ///< what is kept back for the buildings of the next days
	int planHeldDay = -100;
	std::vector<float> planArmy;                                ///< (uniteWeek 2) all our troops as the plan has them grow, by days from its day on
	int planArmyDay = -100;
	double weekGrowth = 0; ///< (foeWeek) what the last plan before the first day of a week buys on that day
	std::map<GameResID, int> planBought;                        ///< wood, ore ... that today's buildings lack and the plan pays for in gold
	int planLogDay = -1;
	int planThoroughDay = -1;
	FactionID armyFaction() const;                               ///< the faction most of the main hero's army comes from
	void sellByPlan();                                           ///< (planSell) sells what the plan of today sells
	std::map<GameResID, int> planSold;                          ///< (planSell) what the plan sells today
	std::array<uint8_t, plan::GOLD> planKeep{};                 ///< (planSell) what the plan of the last look keeps of each resource
	int planKeepDay = -1;                                       ///< (planSell) the day of that look
	std::map<int, plan::Res> findsByDay;                        ///< by day: what our heroes brought home from the map
	std::map<int, float> findOpenByDay;                         ///< (planReach) by day: the share of the finds our army could get at
	void tradeGoldForBlocked(const IMarket * market, int64_t spare); ///< (tradeRule 3) gold for the resources that our best blocked buildings and creatures lack
	ResourceSet resourcesStillNeeded() const;                   ///< (tradeRule 3) what the buildings missing in our towns and two weeks of creatures cost, without gold
	// ---- (skillArtifacts) owner's rule of 6.12.2026 01:51
	/// what the hero's own skills give that an artifact for all sides takes (morale, luck, magic resistance), as a negative value
	double skillLoss(const CGHeroInstance * hero, const Bonus & bonus, double perPercent, double livingShare) const;
	/// sells, where this town buys artifacts, what our heroes would not wear
	int sellUselessArtifacts(const IMarket * market, const CGHeroInstance * hero);
	// ---- (teleportCare) owner's rule of 6.12.2026 01:51
	std::map<ObjectInstanceID, ObjectInstanceID> oneWayTrips; ///< one-way entrance a scout came through -> the scout (the way back is looked for)
	std::set<TeleportChannelID> oneWaySafe; ///< one-way channels a scout came through and found the way back from
	mutable int whirlpoolDay = -1;
	mutable bool whirlpoolOpen = false; ///< the main hero may take whirlpools today
	/// the main hero may take one-way monoliths: every one we know of was scouted and has a way back
	bool oneWayOpen() const;
	mutable int oneWayDay = -1;
	mutable size_t oneWaySafeSeen = 0;
	mutable bool oneWayCached = true;
	/// the main hero may take whirlpools: no other way to the enemy, or the rest of the map explored
	bool mainWhirlpools() const;
	bool enemyOutOfReach = false; ///< (teleportCare) the main hero's ways reached no known enemy town or hero on the last look
	std::map<ObjectInstanceID, int> fetchedAt; ///< (islandRule) town -> the day the main hero was there for its troops
	std::map<std::pair<int, int>, std::pair<int, int>> townMeetTries; ///< hero, own hero in a town -> day, meetings tried that day
	/// Town Portal on an expedition (Advanced or Expert Earth Magic): to a town to defend, to a town next to an
	/// enemy hero to beat, home for troops, and back. True if it took the hero somewhere
	bool expeditionPortal(const CGHeroInstance * hero);
	int portalDay = -1;
	int portalsToday = 0;
	bool townGuardTooStrong(const ObservedObject & town, std::string * why) const; ///< (islandTowns 2) its guards beat the main hero
	mutable std::set<std::pair<int, int>> strongTownLog; ///< diagnostics: day, town
	bool castSummonBoat(const CGHeroInstance * hero);      ///< (boatSpells) Summon Boat at the shore
	bool doorJump(const CGHeroInstance * hero, const Target & best); ///< (portalRule) Dimension Door beside a goal a day or more away
	int doorDay = -1; ///< (portalRule) the day the main hero last cast Dimension Door
	std::map<int, std::pair<int, bool>> mobileHeroes; ///< (enemyMobility) enemy hero type -> (day seen, true: by Town Portal / false: a jump)
	// ---- (artSwap) artifacts for the moment: Shackles of War against heroes, a warrior's spell blockers, travel spells by artifact
	bool grantsSpell(const CArtifactInstance * art, SpellID spell) const;
	bool putOnFromBackpack(const CGHeroInstance * hero, size_t index, const char * why);
	bool wearSpellSource(const CGHeroInstance * hero, SpellID spell); ///< a backpack artifact that grants the spell is put on (true: castable now)
	bool backpackGrants(const CGHeroInstance * hero, SpellID spell) const;
	void wearForHeroBattle(const CGHeroInstance * hero);
	void wearForNight(const CGHeroInstance * hero);
	bool isWarrior(const CGHeroInstance * hero) const;
	std::map<ObjectInstanceID, ObjectInstanceID> battleWear; ///< (artSwap) our hero -> the enemy hero it put on artifacts against (back to the best once it is gone)
	std::set<std::pair<int, int>> setsApart; ///< (artSwap) hero, day it took a set apart for a better piece
	void scuttleEnemyBoats(const CGHeroInstance * hero);  ///< (boatSpells) Scuttle Boat on an empty boat beside an enemy hero
	int noBoatDay = -1; ///< (boatSpells) the day Summon Boat met "There are no boats to summon" (not again that day)
	std::set<ObjectInstanceID> scuttled; ///< (boatSpells) boats we cast Scuttle Boat on
	std::set<std::pair<int, int>> summonedFor; ///< (boatSpells) hero, day a boat was summoned for it
	mutable int ownMineKindsDay = -1;     ///< (mineWeek) the day ownMineKinds was taken
	mutable std::set<int> ownMineKinds;    ///< (mineWeek) the kinds of mine we hold
	int escapePortalDay = -1; ///< (portalRule) the day the main hero fled by the spell
	int defendPortalDay = -1; ///< (portalRule) the day the main hero went to defend a town by the spell (once a day)
	bool threatTonight(const CGTownInstance * town, double holds) const; ///< (portalRule) an enemy hero can be at the gate before our next turn
	double ownTownWorth(const CGTownInstance * town) const; ///< (portalRule) what losing a town of ours costs
	bool portalFetchBack(const CGHeroInstance * hero, const std::function<bool(const int3 &)> & onFootToday); ///< (portalRule) a town just taken: troops by the spell, and back
	int3 reservedBoat{-1, -1, -1}; ///< (islandRule) where the boat bought for the main hero lies
	int boatDay = -1;
	int boatsToday = 0;
	std::set<std::pair<int, int3>> yardTried; ///< hero, shipyard it stood at today without buying
	int yardDay = -1;
	int reservedBoatDay = -100;
	int expeditionFilterLog = -1;
	/// (islandRule) towns beyond the home island count this much more to the main hero on an expedition
	double expeditionTownFactor(const CGHeroInstance * hero, const int3 & tile) const;
	/// our hero's strength as it counts against another hero: army times what its attack and defence
	/// add (parameter heroModel; else the game's total strength, which also counts spell power and knowledge)
	double lossPrice(bool inTroops = false) const; ///< gold per point of army value a limit on a fight's loss is measured in (inTroops: as with lossInTroops)
	double fieldStrength(const CGHeroInstance * hero) const;
	/// What an enemy hero adds to its army (multiplier): attack and defence, spell power and knowledge,
	/// as shown to us or as its class and the day suggest (parameter heroModel; else a flat factor)
	double heroFactor(const ObservedObject & hero) const;
	int enemyArtillery(const ObservedObject & hero) const; ///< (machines) its skill in Artillery as far as its type tells, -1: it starts without a ballista
	double ballistaWorth(double attack, int artillery) const; ///< (machines) army value a hero's ballista stands for
	void addBallistas(std::vector<Combat::StackSpec> & stacks, const JsonNode & layout, const CGHeroInstance * hero, const ObservedObject * enemy) const; ///< (machines) for a forecast
	/// what walking back for troops is worth to the main hero, as a share of the troops' value (parameter leaderFocus)
	double fetchFactor(const CGHeroInstance * hero) const;
	/// the hero's strength over the strongest enemy hero seen lately; 0 if we have seen none
	double superiority(const CGHeroInstance * hero) const;
	/// planning horizon in days: the main hero may march on a far town (parameter leaderFocus)
	int travelHorizon(const CGHeroInstance * hero) const;

	// ---- helpers
	const CGHeroInstance * ownHero(ObjectInstanceID id) const;
	void chooseMainHero();
	int leaderKeptLog = -1;
	int courierFundDay = -100; ///< (courierFund) the last day troops waited for a courier we could not pay
	bool isMain(const CGHeroInstance * hero) const;
	/// (uniteStay) leads on - unseen land, a door, a guard, a town that is not ours - and is worth as much as an enemy town
	bool worthATown(const Target & target) const;
	/// (focusShare) a goal that neither leads to land we do not know nor is worth a town, nor brings troops
	bool isErrand(const Target & target) const;
	/// (focusShare) drops the main hero's errands beyond their share of the day while the enemy's home is unknown
	void focusSearch(const CGHeroInstance * hero, std::vector<Target> & targets);
	/// the main hero, or (secondArmy) another hero strong enough to lead an army of its own
	bool leads(const CGHeroInstance * hero) const;
	/// a hero that is no leader and carries a real army (heavyPartValue, heavyPartShare of the main hero's)
	bool heavy(const CGHeroInstance * hero) const;
	/// (secondArmy) the field strength a second leader needs; below zero: no second army now
	double secondArmyBar() const;
	bool enemyMainNear(double days) const; ///< (secondArmy 2) an enemy hero worth fearing, seen in the last week within so many days' march of a town of ours
	void updateSecondLeaders();
	std::shared_ptr<CPathsInfo> computePaths(const CGHeroInstance * hero, bool ignoreGuards, int horizon = 0, double avoidAbove = -1) const;
	/// the ways computed last, for the same question while nothing has changed (FairAIGateway::epoch)
	struct KnownPaths
	{
		std::array<int64_t, 12> key{};
		std::shared_ptr<CPathsInfo> paths;
	};
	mutable std::mutex pathsMutex;
	mutable std::vector<KnownPaths> pathsCache;
	mutable std::shared_ptr<CPathsInfo> sparePaths; ///< the ways dropped from pathsCache last
	mutable int pathsComputed = 0;
	mutable int pathsRemembered = 0;
	/// (debugging aid) where the ways of `paths` come nearest to `to`, and what stands around that tile
	std::string stuckAt(const CPathsInfo & paths, const int3 & to, const CPathsInfo * freeWay = nullptr) const;

	struct Sortie
	{
		ObjectInstanceID town;
		ObjectInstanceID guard;
	};
	std::vector<Target> collectTargets(const CGHeroInstance * hero, const CPathsInfo & paths, const CPathsInfo & freePaths, const Sortie & trip);
	struct JourneyIntent
	{
		ObjectInstanceID goal;
		int cost = 0;
	};
	// A comparison remains relevant only while the normal planner still
	// selects the same pickup and every actual step shortens its approach.
	struct KeptVisit
	{
		ObjectInstanceID goal;
		int3 expected = int3(-1);
		int nextStep = -1;
		int cost = 0;
		std::vector<ObjectInstanceID> compared;
	};
	// No paths or object pointers survive a server move. This only records
	// the original task displaced by a detour in the current playHero call.
	struct JourneyDue
	{
		ObjectInstanceID goal;
		ObjectInstanceID detour;
		int3 tile = int3(-1);
		int offered = -1;
		int lastStep = -1;
		int previousCost = 0;
		bool guard = false;
		bool collected = false;
	};
	const Target * resumeJourney(const CGHeroInstance * hero, const CPathsInfo & paths, const Target & first,
		const std::vector<Target> & targets, int step, JourneyDue & due);
	/// Select only a legal first target. Rebuild the remaining itinerary after every step.
	std::optional<Target> planJourney(const CGHeroInstance * hero, const CPathsInfo & paths,
		const Target & first, const Target & objective, const std::vector<Target> & alternatives, const int3 & previous,
		int step, const JourneyIntent & intent, KeptVisit & kept);
	double objectValue(const CGHeroInstance * hero, const ObservedObject & object, const CGObjectInstance * instance) const;
	double resourceValue(GameResID resource) const;
	double expValue(const CGHeroInstance * hero) const;

	double observedDanger(const ObservedObject & object) const;
	double troopsOf(const ObservedObject & object) const;
	double guardDanger(const int3 & tile) const;
	/// Expected losses in gold equivalents, or a negative value if the fight is too risky
	double expectedLoss(const CGHeroInstance * hero, double danger, bool desperate = false, bool versusHero = false) const;
	/// A fight against map guards as the battle simulator expects it to go (parameter fightForecast)
	struct FightForecast
	{
		bool win = false;
		double lossShare = 1.0; ///< of our army value
		double breathRisk = 0;   ///< optional allowance for variation across plans in guarded buildings
		double lossValue = 0;
		int mana = 0;           ///< spell points our hero uses in the plan
		double manaShare = 0;   ///< ... and what they are worth, as a share of our army value (spellForecast)
	};
	/// our hero's spells for a forecast (nullptr while spellForecast is off)
	const Combat::HeroSpec * ownSpells(const CGHeroInstance * hero, Combat::HeroSpec & spec) const;
	/// what a spell point of this hero is worth right now, as a share of the value of its army
	double manaPointShare(const CGHeroInstance * hero) const;
	/// army and (with spellForecast) spell points and spells of a hero: the same hash, the same forecast
	uint64_t fightSignature(const CGHeroInstance * hero) const;
	FightForecast forecastMonsterFight(const CGHeroInstance * hero, CreatureID creature, int count, int guardSpread = 0) const;
	/// the same without the cache (also called from the battle callbacks, on another thread)
	FightForecast simulateMonsterFight(const CGHeroInstance * hero, CreatureID creature, int count,
		SlotID source = SlotID(), int singles = 0, int guardSpread = 0, bool allowUpgrade = true, int order = 0) const;
	/// (fightForecast 2) How a stack of wandering monsters is judged: two simulated fights over the range the map shows
	struct MonsterJudgement
	{
		double cost = -1;        ///< expected loss in gold; -1: leave it alone
		double share = 1.0;      ///< expected share of the army lost (scaled by calibration)
		int lowCount = 0;        ///< the two numbers simulated ...
		int highCount = 0;
		FightForecast low;       ///< ... and how those fights go
		FightForecast high;
		double calibration = 1.0;
		const char * verdict = "";
	};
	/// pressed: (breakoutPress) the share of the army this fight may cost, whatever the usual limits say; 0: the usual limits
	MonsterJudgement judgeMonster(const CGHeroInstance * hero, const ObservedStack & seen, bool belowWorstCase, bool useCache = true, double pressed = 0, bool weekly = true) const;
	/// (fightForecast 2) what this hero's fights against guards really cost, as a share of the forecast
	double forecastCalibration(const CGHeroInstance * hero) const;
	struct ForecastRecord
	{
		double forecast = 0; ///< summed forecast loss (shares of the army) of the fights so far ...
		double real = 0;     ///< ... and what they really cost
		int fights = 0;
	};
	struct PendingFight
	{
		int hero = -1;
		double forecast = 0;
		bool win = false;
		bool set = false;
		bool count = false;  ///< the fight goes into the record (fightForecast 2)
		bool leads = true;   ///< (calibLeaders) a hero that leads fought it
		double judged = -2;  ///< (diagnostics) share of the army the rule expected over the range the map showed; -1: it would not fight
		double old = -2;     ///< (diagnostics) the same by the old rule (army values)
	};
	mutable std::mutex calibMutex; ///< the records below are written from the battle callbacks
	ForecastRecord calibAll;
	std::map<int, ForecastRecord> calibHero;
	PendingFight pendingFight;
	/// expected loss (gold) of attacking this stack of wandering monsters; -1: leave it alone
	double monsterLoss(const CGHeroInstance * hero, const ObservedObject & monster, bool simulate = false, bool weekly = true) const;
	/// How a fight against guards is forecast (parameter forecastPlans): as the combat AI will play it
	Combat::SimSwitches simSwitches() const;
	/// (screens) set while formations are compared: the forecasts made meanwhile are the detailed ones (four plans, guards by the model), whatever forecastPlans says
	mutable bool forecastDetail = false;
	Combat::ForecastOptions guardForecastOptions(bool detailed = false) const;
	/// same for whatever guards a tile
	double guardLoss(const CGHeroInstance * hero, const int3 & tile) const;
	mutable std::map<std::tuple<int, uint64_t, int, int, int>, FightForecast> forecastCache;
	/// the same for fights against enemy heroes: likely and worst case, by everything that enters the forecast
	mutable std::map<std::vector<int>, std::pair<FightForecast, FightForecast>> duelForecasts;
	/// (fieldStrength) the last answer for each hero and all it depends on: bonuses, spell points, spells and army
	mutable std::map<int, std::pair<std::vector<int>, double>> strengthCache;
	mutable std::mutex strengthMutex;

	// ---- buildings valued by the public table of their kind (parameter tables)
	/// what one reward of a table is worth to this hero, in gold; what the building takes is subtracted
	double rewardValue(const CGHeroInstance * hero, const Rewardable::Reward & reward, const int3 & where) const;
	/// what luck or morale for the next battle is worth to this hero's army
	double battleEdgeValue(const CGHeroInstance * hero, bool luck, int points) const;
	mutable std::set<std::tuple<int, int, int>> moveLossLog; ///< diagnostics: day, hero, building
	std::set<std::pair<int, int>> swapLog; ///< diagnostics: day, town of a garrison swap the server would refuse
	std::set<int3> sanctuaries; ///< where the Sanctuaries we know stand
	/// the share of the movement a hero has left that a visit to such a building takes
	double moveLossShare(const CGHeroInstance * hero, const RewardTable & table) const;
	/// what a visit brings on average over the buildings the table can produce (`only`: these samples)
	double tableValue(const CGHeroInstance * hero, const RewardTable & table, const std::vector<int> * only, const int3 & where) const;
	/// an artifact to pick up: by its class, or by what it does for our heroes (parameter artifactCare)
	double artifactPickupValue(const CGHeroInstance * hero, ArtifactID art) const;
	/// army value the hero really gains from creatures handed to it: a stack of the same kind, a free
	/// slot, or a weaker stack to send away
	double armyGain(const CGHeroInstance * hero, const std::vector<CStackBasicDescriptor> & creatures) const;
	// ---- armies as they fight (parameter armyFit)
	struct FitStack
	{
		CreatureID kind;
		double value = 0;
		int slot = -1;
	};
	struct FitMove
	{
		int take = -1;   ///< index into the offered stacks
		int drop = -1;   ///< index into the army's stacks that leaves for it (-1: a free slot)
		double gain = 0; ///< what the army gains in worth
	};
	/// expected turns of a troop with this morale against one without (the game's dice)
	double turnShare(int morale) const;
	mutable std::array<double, 13> turnTable{};
	mutable bool turnTableReady = false;
	/// morale every troop of this hero has from the hero itself - all but the part that follows from the mix of its army
	int sharedMorale(const CGHeroInstance * hero) const;
	/// an army's worth as it fights: AI value of each kind times the turns its morale gives it; the
	/// mix sets the morale all share (one faction +1, each further one -1, undead among them -1)
	double armyWorth(int shared, const std::vector<std::pair<CreatureID, double>> & kinds) const;
	/// share of its face value that a troop of this kind really adds to the hero's army (1 without armyFit; can be negative)
	double fitShare(const CGHeroInstance * hero, CreatureID kind, double value) const;
	/// the next stack worth taking over, and which one leaves for it when the army is full; false: none
	bool fitMove(int shared, const std::vector<FitStack> & have, const std::vector<FitStack> & offer, bool full, FitMove & move) const;
	/// tiles we have not seen that a building would reveal
	double unexploredAround(const int3 & where, const Rewardable::RewardRevealTiles & reveal) const;
	/// a creature bank or another guarded building (and tables = 2)
	bool guardedTable(const ObservedObject & object) const;
	struct GuardedPlan
	{
		double chance = 0;    ///< share of the states the building can be in whose guards we would fight
		double value = 0;     ///< what the visit brings on average, in gold (a state we turn away from brings nothing)
		double loss = 0;      ///< what those fights cost on average, in gold
		double lossShare = 0; ///< ... as a share of our army (diagnostics)
		bool known = false;   ///< the game lists the guards
	};
	GuardedPlan guardedPlan(const CGHeroInstance * hero, const ObservedObject & object, bool useCache = true) const;
	/// the fight against these guards in this battle layout as the battle simulator expects it to go
	FightForecast forecastGuards(const CGHeroInstance * hero, const std::vector<std::pair<CreatureID, int>> & guards, const std::string & layout, bool useCache) const;
	// ---- buildings with rules of their own (parameter sites)
	/// what a visit to such a building is worth to this hero now; 0: nothing, or not such a building
	double siteValue(const CGHeroInstance * hero, const ObservedObject & object, const CGObjectInstance * instance) const;
	/// the fight a visit means (a garrison of somebody else, the troglodytes of an abandoned mine):
	/// expected loss in gold, 0 without a fight, -1 if it is too risky
	double siteLoss(const CGHeroInstance * hero, const ObservedObject & object) const;
	/// the guards of a dwelling that is not ours, by the rule of the game (nothing read from the building itself)
	std::vector<std::pair<CreatureID, int>> dwellingGuards(const ObservedObject & object, const CGObjectInstance * instance) const;
	std::map<ObjectInstanceID, std::vector<CreatureID>> dwellingKinds; ///< what each dwelling we have seen breeds (first kind of every row)
	/// what beating them would cost this hero, in gold; -1: not to be won, or too dear
	double dwellingLoss(const CGHeroInstance * hero, const std::vector<std::pair<CreatureID, int>> & guards) const;
	/// the hero stands on the building it went for: what there is to do there
	void useSite(const CGHeroInstance * hero, ObjectInstanceID site);
	/// what a skill bought at a university is worth to this hero, in gold
	double universitySkillValue(const CGHeroInstance * hero, SecondarySkill skill) const;
	/// A wish from our quest log (seer huts, quest guards) that is still open
	struct KnownQuest
	{
		std::vector<ArtifactID> artifacts; ///< artifacts it asks for
		double cost = 0;                   ///< what granting it takes from us, in gold (artifacts, resources, creatures)
	};
	std::map<ObjectInstanceID, KnownQuest> quests;        ///< hut or guard -> its wish
	std::map<ArtifactID, ObjectInstanceID> questArtifacts; ///< artifact somebody in our quest log asks for -> who
	/// reads our quest log: what a player sees there (the wish - not the reward, which shows only when it is granted)
	void updateQuests();
	/// gold nothing waits for: what is left when our towns could spend two more weeks' worth (0 while gold is short)
	double idleGold() const;
	/// what buying this artifact adds to the hero: its worth there against what it would replace
	double artifactGain(const CGHeroInstance * hero, ArtifactID art) const;
	/// the main hero at an artifact merchant (town building or black market): gold that lies idle
	/// buys what makes it stronger. Returns the number of artifacts bought
	int buyArtifacts(const IMarket * market, const CGHeroInstance * hero);
	std::map<ObjectInstanceID, std::vector<ArtifactID>> marketOffers; ///< black market -> what it had on offer when we stood there (guarded by intelMutex)
	std::map<ObjectInstanceID, int> siteWeek;  ///< building -> week we last used it (a refugee camp has new guests every week)
	std::set<ObjectInstanceID> sitesDone;      ///< buildings that have nothing more for us (a hut of the magi shows the same again)
	std::atomic<int> monsterTarget{-1};   ///< (armyFit) wandering monster the moving hero is heading for (for an offer to join)
	std::atomic<int> guardedTarget{-1};   ///< guarded building the moving hero is heading for (for the game's question at its door)
	std::atomic<int> guardAnswer{-1};     ///< what we answered there: 1 fight, 0 turn back, -1 not asked
	std::atomic<int> guardForecast{0};    ///< loss forecast for that fight, in thousandths of our army
	int tableLogDay = -1;                 ///< diagnostics: the main hero's judgement of the guarded buildings in reach, once a day
	mutable std::string * tableDebug = nullptr; ///< diagnostics: objectValue notes the buildings it values by their table here
	int forecastLogDay = -1; ///< diagnostics: the forecasts of the main hero are logged once a day
	int guardLogDay = -1;    ///< diagnostics: the main hero's judgement of the guards in reach, once a day

	/// Moves the hero one step towards `tile`. Returns false if no step could be made.
	bool stepTowards(const CGHeroInstance * hero, const int3 & tile, const CPathsInfo & paths);
	/// (passOwn) `blocker`, a hero of ours standing on the way of `mover`, steps off that way; true if it moved
	bool makeWay(const CGHeroInstance * blocker, const CGHeroInstance * mover, const CGPath & way, int laneSteps = 0, int behind = 0);
	/// (clearDoors) heroes of ours that ended their day on a monolith or a gate step off it before anybody plans the day
	void clearDoors();
	bool makingWay = false; ///< a hero is being moved aside: its steps do not ask others to make way in turn
	std::set<int3> wedgedToday; ///< (passOwn) tiles where a hero of ours stands that could not step aside today: no way past it today
	bool madeWay = false;   ///< the last step moved another hero out of the way (progress, though the hero itself stands where it stood)

	// ---- towns and armies
	void buildInTown(const CGTownInstance * town);
	/// (firstShooter) the level (0-based) of the first creature of the town's faction that shoots, -1 if none
	int firstShooterLevel(const CGTownInstance * town) const;
	/// (firstShooter) they wait in the town's garrison and the main hero has none of them
	bool firstShootersWaiting(const CGTownInstance * town, const CGHeroInstance * leader) const;
	/// (firstShooter) the main hero has them in their upgraded form
	bool leaderHasFirstShooters(const CGTownInstance * town, const CGHeroInstance * leader) const;
	/// (firstShooter) the first shooters of all our towns' factions, in every form
	std::set<CreatureID> firstShooterKinds() const;
	/// (firstShooter) a hero that is neither the main hero nor the courier of a supply run leaves them in the town
	void leaveFirstShooters(const CGHeroInstance * hero, const CGTownInstance * town);
	/// a place whose visit starts a fight (a bank, guards that are listed or likely, an army that is not ours)
	bool fightsAtVisit(const int3 & tile) const;
	/// (firstShooter) the cost of upgrading the main hero's first shooters where one of our towns can do it
	ResourceSet firstShooterReserve() const;
	/// (firstShooter) the dwelling of that creature in its upgraded form
	BuildingID firstShooterGoal(const CGTownInstance * town) const;
	/// what the buildings still missing up to (and with) the goal cost together
	ResourceSet missingChainCost(const CGTownInstance * town, BuildingID goal) const;
	int shooterChainLogDay = -1; ///< (firstShooter 2) the day "not affordable yet" was last logged
	/// (firstShooter) the next building on the way to a goal, and how many steps the way has
	std::pair<BuildingID, int> nextStepTo(const CGTownInstance * town, BuildingID goal) const;
	double buildingValue(const CGTownInstance * town, BuildingID building) const;
	/// Buys the resources missing for `cost` with gold at a marketplace. True if `cost` is affordable now.
	bool buyResourcesFor(const CGTownInstance * town, const ResourceSet & cost, bool forEarmark = false, const ResourceSet * keep = nullptr);
	void recruitInTown(const CGTownInstance * town, const CArmedInstance * destination, int64_t goldReserve);
	int64_t recruitableValue(const CGTownInstance * town, int64_t gold) const;
	void manageTownVisit(const CGHeroInstance * hero, const CGTownInstance * town);
	/// Upgrades the hero's creatures in the town it visits
	void upgradeArmy(const CArmedInstance * army);
	/// (heroChoice) what a hero on offer in the tavern is worth to us, in gold
	/// (heroSpecialty) what its specialty is worth to a hero that leads our army, in gold
	double specialtyValue(const CGHeroInstance * hero) const;
	double tavernHeroValue(const CGHeroInstance * candidate, bool fighter) const;
	/// (magicFocus) guild levels of this town the hero can learn that were built since its last visit
	int unlearnedGuildLevels(const CGHeroInstance * hero, const CGTownInstance * town) const;
	std::map<std::pair<ObjectInstanceID, ObjectInstanceID>, int> guildSeen; ///< (hero, town) -> guild levels learned there
	/// (garrisonRoom) frees a slot for `creature` in the army if the troops to buy are worth it
	bool makeRoom(const CGTownInstance * town, const CArmedInstance * army, CreatureID creature, double batchValue);
	/// stacks of one kind in one army become one stack
	void mergeDuplicates(const CArmedInstance * army);
	/// (fillSlots) single creatures of the weakest kind in every free slot before a fight; merged back after it
	void fillSingles(const CGHeroInstance * hero, ObjectInstanceID target);
	struct ScreenForecast
	{
		std::array<double, 3> cost{}, downside{};
		std::array<bool, 3> unsafe{};
	};
	ScreenForecast estimateScreens(const CGHeroInstance * hero, const ObservedStack & guard, SlotID source, int available, int order) const;
	using ScreenSlots = std::map<SlotID, CreatureID>;
	struct GoblinScreen
	{
		SlotID source;
		CreatureID kind = CreatureID::NONE;
		std::vector<SlotID> singles;
		ScreenSlots original;
	};
	bool placeScreenArmy(ObjectInstanceID heroId, const ScreenSlots & wanted, bool restoring);
	int planDeployment(const CGHeroInstance * hero, const ObservedStack & guard, GoblinScreen & screen);
	GoblinScreen prepareGoblinScreen(const CGHeroInstance * hero, const ObservedObject * guard);
	int chooseGoblinScreen(const CGHeroInstance * hero, const ObservedStack & guard, SlotID source, int available) const;
	/// plain: the choice of the simulation alone, without the fitted model of screenPolicy (which knows goblins and wolf riders only)
	int compareGoblinScreens(const CGHeroInstance * hero, const ObservedStack & guard, SlotID source, int available, bool plain = false) const;
	/// (siegeSingles) single wall shooters split off before a siege; regroupGoblins puts them back
	GoblinScreen prepareSiegeSingles(const CGHeroInstance * hero);
	void regroupGoblins(ObjectInstanceID heroId, const GoblinScreen & screen);
	void mergeSingles(const CGHeroInstance * hero);
	/// (formation) shooters at the two ends of the army, singles beside them
	void arrangeFormation(const CGHeroInstance * hero);
	void arrangeGarrisonFormation(const CGTownInstance * town);
	void arrangeFormationOf(const CArmedInstance * army, const std::function<const CArmedInstance *()> & refetch);
	/// (armyFit) the main hero lets go of stacks that cost the rest of its army more in morale than they add
	void shedMisfits(const CGHeroInstance * hero);
	/// single creatures split off the cheapest stacks into free slots: they take retaliations and block
	/// in battle (the combat search knows how to use them); merged back before troops are exchanged
	void arrangeBaits(const CGHeroInstance * hero);
	void mergeBaits(const CGHeroInstance * hero);
	/// Leaves the weakest stacks in the town while enemy heroes are about
	void leaveGarrison(const CGHeroInstance * hero, const CGTownInstance * town);
	/// Moves the strongest stacks from `source` to `destination` (keeps one unit on a source hero)
	/// takeAll: nothing is left behind as a guard (the source is a building that hands troops over)
	void pickBestCreatures(const CArmedInstance * destination, const CArmedInstance * source, bool takeAll = false);
	double transferableValue(const CGHeroInstance * from) const;
	/// army value `destination` would really gain by taking troops from `source` (see pickBestCreatures)
	enum class LoadContext { STANDARD, UNRESERVED, SUPPLY };
	double transferGain(const CArmedInstance * destination, const CArmedInstance * source, LoadContext context = LoadContext::STANDARD, unsigned leave = 0) const;
	/// > 1 when troops waiting for the main hero are big compared with its army (parameter couriers)
	double reinforcementBoost(double troops) const;
	/// (gather) what troops count for when they close the gap between the main hero and the edge it asks for against the strongest enemy hero seen lately: 1 to 3, or 0 when that is not the question
	double decisiveBoost(double troops) const;
};

}
