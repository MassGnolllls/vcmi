/*
 * Status.cpp, part of VCMI engine - FairAI
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "Status.h"

#include "../../lib/mapObjects/CGObjectInstance.h"

namespace CAI
{

namespace
{
std::mutex verdictMutex;
std::map<PlayerColor, BattleVerdict> verdicts;
}

void setBattleVerdict(PlayerColor player, const BattleVerdict & verdict)
{
	std::unique_lock lock(verdictMutex);
	verdicts[player] = verdict;
}

BattleVerdict battleVerdict(PlayerColor player)
{
	std::unique_lock lock(verdictMutex);
	auto it = verdicts.find(player);
	return it == verdicts.end() ? BattleVerdict() : it->second;
}


void Status::setBattle(BattleState state)
{
	std::unique_lock lock(mx);
	if(state == BattleState::NO_BATTLE && battle != BattleState::NO_BATTLE)
		battleEndedAt = std::chrono::steady_clock::now();
	battle = state;
	cv.notify_all();
}

BattleState Status::getBattle() const
{
	std::unique_lock lock(mx);
	return battle;
}

void Status::addQuery(QueryID id, const std::string & description)
{
	if(id == QueryID(-1))
	{
		logAi->trace("FairAI: ignoring non-query '%s'", description);
		return;
	}

	std::unique_lock lock(mx);
	remainingQueries[id] = description;
	cv.notify_all();
	logAi->debug("FairAI: query %d added (%s), open queries: %d", id.getNum(), description, remainingQueries.size());
	changedAt = std::chrono::steady_clock::now();
}

void Status::removeQuery(QueryID id)
{
	remainingQueries.erase(id);
	cv.notify_all();
	logAi->debug("FairAI: query %d answered, open queries: %d", id.getNum(), remainingQueries.size());
	changedAt = std::chrono::steady_clock::now();
}

void Status::attemptedAnsweringQuery(QueryID id, int answerRequestID)
{
	std::unique_lock lock(mx);
	requestToQueryID[answerRequestID] = id;
}

void Status::receivedAnswerConfirmation(int answerRequestID, bool success)
{
	std::unique_lock lock(mx);
	auto it = requestToQueryID.find(answerRequestID);
	if(it == requestToQueryID.end())
		return;

	QueryID query = it->second;
	requestToQueryID.erase(it);

	if(success)
		removeQuery(query);
	else
		logAi->error("FairAI: server rejected answer to query %d (%s)", query.getNum(), remainingQueries[query]);
}

int Status::getQueriesCount() const
{
	std::unique_lock lock(mx);
	return static_cast<int>(remainingQueries.size());
}

void Status::heroVisit(const CGObjectInstance * obj, bool started)
{
	std::unique_lock lock(mx);
	if(started)
	{
		objectsBeingVisited.push_back(obj ? obj->id : ObjectInstanceID());
	}
	else if(!objectsBeingVisited.empty())
	{
		// start/end notifications are guaranteed to be stack-ordered
		objectsBeingVisited.pop_back();
	}
	changedAt = std::chrono::steady_clock::now();
	cv.notify_all();
}

void Status::setMove(bool ongoing)
{
	std::unique_lock lock(mx);
	ongoingHeroMovement = ongoing;
	changedAt = std::chrono::steady_clock::now();
	cv.notify_all();
}

void Status::startedTurn()
{
	std::unique_lock lock(mx);
	havingTurn = true;
	cv.notify_all();
}

void Status::madeTurn()
{
	std::unique_lock lock(mx);
	havingTurn = false;
	cv.notify_all();
}

bool Status::haveTurn() const
{
	std::unique_lock lock(mx);
	return havingTurn;
}

void Status::waitTillFree()
{
	std::unique_lock lock(mx);
	// After a battle the server goes on with the visit that the guards had stopped - a question at the
	// place behind them (an arena, a dwelling) arrives a moment after the battle has ended; a request sent
	// before it is refused ("has to answer queries before attempting any further actions", owner's game of
	// 3.12.2026): a short quiet time after every battle
	auto settling = [this]()
	{
		return settleMs > 0 && std::chrono::steady_clock::now() - battleEndedAt < std::chrono::milliseconds(settleMs);
	};
	while(battle != BattleState::NO_BATTLE || !remainingQueries.empty() || !objectsBeingVisited.empty() || ongoingHeroMovement || settling())
	{
		cv.wait_for(lock, std::chrono::milliseconds(10));
		turnInterruption.interruptionPoint();
		// (moveWait) nothing but the movement notice is open, and nothing has changed for twenty seconds:
		// the notice of its end is lost - go on rather than stall the game
		if(ongoingHeroMovement && battle == BattleState::NO_BATTLE && remainingQueries.empty() && objectsBeingVisited.empty()
			&& std::chrono::steady_clock::now() - std::max(changedAt, battleEndedAt) > std::chrono::seconds(20))
		{
			logAi->warn("FairAI: the server's notice that a hero's movement has ended did not come within 20 seconds - going on");
			ongoingHeroMovement = false;
		}
	}
}

}
