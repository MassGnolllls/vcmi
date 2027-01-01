/*
 * Itinerary.cpp, part of VCMI engine - FairAI
 * License: GNU General Public License v2.0 or later
 */
#include "StdInc.h"
#include "AdventureAI.h"
#include "Itinerary.h"
#include "../FairAI.h"
#include "../Perception/Perception.h"
#include "../../../lib/callback/CCallback.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapping/TerrainTile.h"
#include "../../../lib/pathfinder/CPathfinder.h"
#include "../../../lib/pathfinder/PathfinderOptions.h"
#include "../../../lib/pathfinder/TurnInfo.h"

#include <queue>

namespace CAI
{
namespace
{
struct Visit
{
	const Target * goal;
	std::vector<const CGPathNode *> path; // excluding origin, including final interaction
	bool blocking;
	bool terminal;
	int stand = -1;
	bool canLeave = false; // plain exploration square, no visit and no assumed combat
};

struct Junction
{
	int3 tile;
	const TerrainTile * terrain;
	bool safe;
	std::vector<std::pair<int, Itinerary::Edge>> outgoing;
};

// Only join squares on paths known to the moving hero. Roads can cost
// different amounts in opposite directions. A reversed price is not valid.
void connect(Itinerary::Problem & p, const std::vector<Junction> & graph, const std::vector<Visit> & visits)
{
	using namespace Itinerary;
	using Entry = std::pair<int,int>;
	for(int i = 0; i < p.size; ++i)
	{
		if(visits[i].terminal && !visits[i].canLeave)
			continue;
		std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> todo;
		std::vector<int> price(graph.size(), std::numeric_limits<int>::max());
		std::vector<std::pair<int, const Edge *>> parent(graph.size(), {-1,nullptr});
		const int start = visits[i].stand;
		price[start] = 0;
		todo.emplace(0, start);
		while(!todo.empty())
		{
			const auto [cost, from] = todo.top();
			todo.pop();
			if(price[from] < cost)
				continue;
			for(const auto & [to, move] : graph[from].outgoing)
			{
				// Nominal price picks the connecting walk. The search applies
				// day-specific costs and checks the actual overnight squares.
				const int next = cost + move.full[0];
				if(next >= price[to])
					continue;
				price[to] = next;
				parent[to] = {from, &move};
				todo.emplace(next, to);
			}
		}
		for(int j = 0; j < p.size; ++j)
		{
			const int finish = visits[j].stand;
			if(i == j || price[finish] == std::numeric_limits<int>::max())
				continue;
			auto & leg = p.legs[i][j];
			for(int v = finish; v != start; v = parent[v].first)
				leg.push_back(*parent[v].second);
			std::reverse(leg.begin(), leg.end());
			if(visits[j].blocking || (visits[j].terminal && !visits[j].canLeave))
				leg.push_back(p.legs[START][j].back());
		}
	}
}
}

const Target * AdventureAI::resumeJourney(const CGHeroInstance * hero, const CPathsInfo & paths,
	const Target & first, const std::vector<Target> & targets, int step, JourneyDue & due)
{
	const auto here = hero->visitablePos();
	const auto id = hero->id.getNum();
	if(!due.collected || !due.goal.hasValue() || due.lastStep != step-1 || due.tile.z != here.z
		|| !cb->isVisible(due.tile) || first.score <= 0 || first.score >= 100000 || targets.empty()
		|| targets.front().score >= 100000 || failedToday.count({id,due.tile})
		|| visitedFromSide.count({id,due.goal}) || mustPickTried.count({id,due.goal.getNum()}))
		return nullptr;
	const auto * item = perception.visibleObject(due.goal);
	if(!item || item->visitablePos() != due.tile)
		return nullptr;
	for(const auto & [owner,goal] : reservedBy)
		if(owner != hero->id && goal == due.goal && ownHero(owner))
			return nullptr;
	const auto live = std::find_if(targets.begin(), targets.end(), [&](const Target & t)
	{
		return t.object == due.goal && t.tile == due.tile && t.value > t.loss && t.score > 0
			&& (due.guard ? t.description == "monster" : (t.description.starts_with("object ") && t.loss <= 0));
	});
	// A stale task cannot reintroduce a filtered goal or override an
	// emergency, a hero encounter, a town order or a new strategic task.
	if(live == targets.end())
	{
		logAi->debug("FairAI %s day %d: release task hero %d index %d goal %d missing from current offers, preferred %d",
			me.toString(), today, id, step, due.goal.getNum(), first.object.getNum());
		return nullptr;
	}
	const auto routine = [&](const Target & t)
	{
		if(t.object == due.goal || t.description == "explore")
			return true;
		if(!t.description.starts_with("object ") || t.loss > 0 || !t.object.hasValue())
			return false;
		const auto * obj = perception.visibleObject(t.object);
		return obj && (obj->ID == Obj::RESOURCE || obj->ID == Obj::CAMPFIRE || obj->ID == Obj::ARTIFACT
			|| obj->ID == Obj::SPELL_SCROLL || obj->ID == Obj::TREASURE_CHEST || obj->ID == Obj::LEARNING_STONE);
	};
	// The priority score favours short walks. Test that cutoff separately
	// from the live safety, positive return and urgent-order requirements.
	const bool compete = (params.itinerary / 100000) & 4;
	const bool ordinary = routine(first) && routine(targets.front());
	if(!ordinary || (!compete && live->score * 2 < first.score))
	{
		logAi->debug("FairAI %s day %d: release task hero %d index %d goal %d score %.1f, preferred %d score %.1f ordinary %d",
			me.toString(), today, id, step, due.goal.getNum(), live->score, first.object.getNum(), first.score, ordinary ? 1 : 0);
		return nullptr;
	}
	const auto * end = paths.getPathInfo(due.tile);
	if(!end || !end->reachable() || !end->theNodeBefore)
		return nullptr;
	if(due.guard)
	{
		if(item->ID != Obj::MONSTER || end->action != EPathNodeAction::BATTLE
			|| threatAt(due.tile, ObjectInstanceID(), true) > 0)
			return nullptr;
		if(end->theNodeBefore->action == EPathNodeAction::BATTLE)
		{
			end = end->theNodeBefore;
			if(!end->theNodeBefore || !cb->isVisible(end->coord) || cb->guardingCreaturePosition(end->coord) != due.tile)
				return nullptr;
			const auto * plain = cb->getTile(end->coord);
			if(!plain || plain->visitable() || plain->blocked() || plain->isWater())
				return nullptr;
		}
	}
	else if(end->action != EPathNodeAction::BLOCKING_VISIT || fightsAtVisit(due.tile)
		|| !cb->isVisible(end->theNodeBefore->coord) || !cb->getGuardingCreatures(end->theNodeBefore->coord).empty())
		return nullptr;
	const auto * next = end;
	for(const auto * n = end; n->theNodeBefore; n = n->theNodeBefore)
	{
		if(n->turns || n->layer != EPathfindingLayer::LAND || n->coord.z != here.z || !cb->isVisible(n->coord)
			|| n->coord.dist2d(n->theNodeBefore->coord) >= 1.5
			|| (n != end && (n->action != EPathNodeAction::NORMAL || n->accessible != EPathAccessibility::ACCESSIBLE))
			|| ((n != end || due.guard) && threatAt(n->coord,ObjectInstanceID(),true) > 0))
			return nullptr;
		next = n;
	}
	const int mp = hero->movementPointsRemaining();
	const int cost = mp - end->moveRemains;
	if(next->theNodeBefore->coord != here || cost <= 0 || (due.previousCost && cost >= due.previousCost)
		|| threatAt(here,ObjectInstanceID(),true) > tolerance(hero) * defenceAt(hero,here))
		return nullptr;
	// An adjacent blocking interaction leaves the hero on the same
	// square. Allow it if there is definitely room for both today.
	const auto * preferred = paths.getPathInfo(first.tile);
	const bool fits = first.object != due.goal && preferred && preferred->reachable() && !preferred->turns
		&& preferred->action == EPathNodeAction::BLOCKING_VISIT && preferred->theNodeBefore
		&& preferred->theNodeBefore->coord == here && preferred->moveRemains >= cost;
	const auto & selected = fits ? first : *live;
	if(!fits)
		due.previousCost = cost;
	logAi->debug("FairAI %s day %d: resume task hero %d index %d offered %d detour %d goal %d at %s guard %d wanted %d selected %d next %s mp %d cost %d",
		me.toString(), today, id, step, due.offered, due.detour.getNum(), due.goal.getNum(), due.tile.toString(),
		due.guard ? 1 : 0, first.object.getNum(), selected.object.getNum(),
		(fits ? first.tile : next->coord).toString(), mp, mp - (fits ? preferred : next)->moveRemains);
	return &selected;
}

std::optional<Target> AdventureAI::planJourney(const CGHeroInstance * hero, const CPathsInfo & paths,
	const Target & first, const Target & objective, const std::vector<Target> & alternatives, const int3 & previous,
	int step, const JourneyIntent & intent, KeptVisit & kept)
{
	using namespace Itinerary;
	const int3 here = hero->visitablePos();
	const int id = hero->id.getNum();
	const int day = cb->getDate(Date::DAY);
	const bool forced = first.description == "must pick";
	const int mode = params.itinerary % 100;
	const int method = mode % 10;
	const bool guards = mode >= 10;
	const bool extensions = mode >= 20;
	const bool encounters = (params.itinerary / 100) & 1;
	const int valuation = (params.itinerary / 10000) % 10;
	const bool beyond = valuation & 1;
	const bool daily = valuation & 2;
	if(alternatives.empty() || (first.score >= 100000 && !forced) || first.score <= 0
		|| (!forced && !first.description.starts_with("object ") && first.description != "explore"
			&& !(guards && first.description == "monster"))
		|| (hero->getFactionID() != FactionID::STRONGHOLD && ownFaction(hero) != FactionID::STRONGHOLD))
		return std::nullopt;

	std::vector<Visit> visits;
	const auto add = [&](const Target & goal, bool mandatory) -> bool
	{
		const bool guard = guards && goal.description == "monster";
		if((!guard && goal.loss > 0) || goal.value <= goal.loss || goal.score <= 0 || goal.tile.z != here.z || goal.tile == here
			|| (goal.score >= 100000 && goal.description != "must pick") || failedToday.count({id,goal.tile})
			|| !cb->isVisible(goal.tile))
			return false;
		for(const auto & other : visits)
			if(other.goal->tile == goal.tile || (goal.object.hasValue() && other.goal->object == goal.object))
				return false;
		bool terminal = goal.description == "explore";
		if(!terminal)
		{
			if(!goal.object.hasValue() || (!guard && !goal.description.starts_with("object ") && goal.description != "must pick")
				|| visitedFromSide.count({id,goal.object}) || mustPickTried.count({id,goal.object.getNum()}))
				return false;
			const auto * item = perception.visibleObject(goal.object);
			if(!item || item->visitablePos() != goal.tile)
				return false;
			const auto kind = item->ID;
			if(guard && (kind != Obj::MONSTER || threatAt(goal.tile, ObjectInstanceID(), true) > 0))
				return false;
			// A hero can stop to collect nearby loot en route to a free
			// lesson. Use the existing hero-specific value of the visit.
			// Do not predict a level, skill choice or a path beyond it.
			const bool lesson = ((params.itinerary / 100000) & 8)
				&& (kind == Obj::LEARNING_STONE || kind == Obj::MARLETTO_TOWER || kind == Obj::MERCENARY_CAMP
					|| kind == Obj::GARDEN_OF_REVELATION || kind == Obj::STAR_AXIS);
			terminal = kind == Obj::MINE || guard || lesson;
			if(!terminal && kind != Obj::RESOURCE && kind != Obj::TREASURE_CHEST && kind != Obj::CAMPFIRE
				&& kind != Obj::ARTIFACT && kind != Obj::SPELL_SCROLL)
				return false;
			if(!mandatory)
				for(const auto & [other,claim] : reservedBy)
					if(other != hero->id && claim == goal.object && ownHero(other))
						return false;
		}
		// The terminal visit consumes the continuation. Never assume
		// a guard is defeated, or value the same patch of fog twice.
		if(terminal && !mandatory && !extensions)
			return false;
		const auto * end = paths.getPathInfo(goal.tile);
		// The engine can mark TWO successive nodes as BATTLE. Entering
		// the guarded square already starts the encounter. Never charge
		// another step onto the monster or plan beyond combat. Require
		// the same visible guard and a plain, visible approach square.
		if(encounters && guard && end && end->reachable() && end->action == EPathNodeAction::BATTLE
			&& end->theNodeBefore && end->theNodeBefore->action == EPathNodeAction::BATTLE)
		{
			const auto * approach = end->theNodeBefore;
			if(!approach->theNodeBefore || approach->layer != EPathfindingLayer::LAND
				|| approach->coord.z != here.z || !cb->isVisible(approach->coord)
				|| approach->coord.dist2d(goal.tile) >= 1.5 || cb->guardingCreaturePosition(approach->coord) != goal.tile
				|| threatAt(approach->coord, ObjectInstanceID(), true) > 0)
				return false;
			const auto * terrain = cb->getTile(approach->coord);
			if(!terrain || terrain->blocked() || terrain->visitable() || terrain->isWater())
				return false;
			end = approach;
		}
		if(!end || !end->reachable() || end->turns >= DAYS || !end->theNodeBefore
			|| (guard && end->action != EPathNodeAction::BATTLE)
			|| (terminal && !guard && end->action != EPathNodeAction::NORMAL && end->action != EPathNodeAction::VISIT)
			|| (!terminal && end->action != EPathNodeAction::BLOCKING_VISIT && end->action != EPathNodeAction::VISIT))
			return false;
		Visit v{&goal, {}, end->action == EPathNodeAction::BLOCKING_VISIT, terminal};
		// If we only value loot before exploration, the baseline route
		// unfairly loses the option to collect it afterwards. Extend only
		// across a normal, already visible square. The path beyond it may
		// reuse known roads, never newly discovered terrain or rewards.
		v.canLeave = beyond && mandatory && goal.description == "explore"
			&& end->action == EPathNodeAction::NORMAL && end->accessible == EPathAccessibility::ACCESSIBLE;
		if(!terminal && !v.blocking)
			return false; // only the predecessor is guaranteed to remain a normal walkable tile
		if(!guard && (!cb->getGuardingCreatures(v.blocking ? end->theNodeBefore->coord : goal.tile).empty() || fightsAtVisit(goal.tile)))
			return false;
		for(auto * n = end; n->theNodeBefore; n = n->theNodeBefore)
		{
			if(n->layer != EPathfindingLayer::LAND || n->coord.z != here.z || !cb->isVisible(n->coord)
				|| (n != end && (n->action != EPathNodeAction::NORMAL || n->accessible != EPathAccessibility::ACCESSIBLE))
				|| n->coord.dist2d(n->theNodeBefore->coord) >= 1.5 || v.path.size() >= 96)
				return false;
			v.path.push_back(n);
		}
		if(v.path.back()->theNodeBefore->coord != here || v.path.back()->turns != 0)
			return false;
		std::reverse(v.path.begin(), v.path.end());
		visits.push_back(std::move(v));
		return true;
	};
	if(!add(first, true))
		return std::nullopt;
	const bool separate = first.tile != objective.tile;
	if(separate && !add(objective, true))
		return std::nullopt;
	std::vector<const Target *> pool;
	const bool allowGoal = extensions && std::none_of(visits.begin(), visits.end(), [](const Visit & v) { return v.terminal; });
	for(const auto & t : alternatives)
		if(t.travel < DAYS && ((t.description.starts_with("object ") && t.value > 0 && t.loss <= 0)
			|| (allowGoal && (t.description == "monster" || t.description == "explore") && t.value > t.loss)))
			pool.push_back(&t);
	std::stable_sort(pool.begin(), pool.end(), [](const Target * a, const Target * b) { return a->score > b->score; });
	int goals = 0;
	for(const auto * t : pool)
	{
		if(!add(*t, false))
			continue;
		if(visits.back().terminal && (!allowGoal || ++goals > 2))
			visits.pop_back();
		if(visits.size() == LIMIT)
			break;
	}
	if(visits.size() < 2)
		return std::nullopt;
	if(std::none_of(visits.begin() + 1, visits.end(), [](const Visit & v)
		{ return !v.terminal && v.path.back()->turns == 0; }))
		return std::nullopt;

	Problem p;
	p.size = static_cast<int>(visits.size());
	p.required = separate ? 3 : 1;
	p.today = hero->movementPointsRemaining();
	PathfinderOptions options(*cb);
	options.canUseCast = false;
	CPathfinderHelper helper(*cb, hero, options);
	for(int d = 0; d < DAYS; ++d)
	{
		helper.updateTurnInfo(d);
		p.allowance[d] = helper.getMaxMovePoints(EPathfindingLayer::LAND);
		if(p.allowance[d] <= 0 || helper.getTurnInfo()->hasFlyingMovement())
			return std::nullopt;
	}

	std::vector<Junction> graph;
	std::map<int3,int> indices;
	const auto junction = [&](const int3 & tile) -> int
	{
		const auto known = indices.find(tile);
		if(known != indices.end())
			return known->second;
		const auto * terrain = cb->getTile(tile);
		if(!terrain || terrain->isWater())
			return -1;
		const int index = static_cast<int>(graph.size());
		const bool safe = threatAt(tile, ObjectInstanceID(), true) <= tolerance(hero) * defenceAt(hero,tile);
		graph.push_back({tile,terrain,safe,{}});
		indices.emplace(tile,index);
		return index;
	};
	const int origin = junction(here);
	if(origin < 0 || !graph[origin].safe)
		return std::nullopt;
	const auto move = [&](int a, int b, bool blocking)
	{
		const auto & from = graph[a];
		const auto & to = graph[b];
		Edge edge;
		edge.diagonal = from.tile.x != to.tile.x && from.tile.y != to.tile.y;
		edge.safeBefore = from.safe;
		edge.safeAfter = blocking ? from.safe : to.safe;
		for(int d = 0; d < DAYS; ++d)
		{
			helper.updateTurnInfo(d);
			edge.full[d] = helper.getMovementCost(from.tile, to.tile, from.terrain, to.terrain, 1000000, false, false, false);
		}
		return edge;
	};

	std::set<int> road{origin};
	for(int i = 0; i < p.size; ++i)
	{
		auto & v = visits[i];
		const auto * end = v.path.back();
		int from = origin;
		for(const auto * n : v.path)
		{
			const int to = junction(n->coord);
			if(to < 0)
				return std::nullopt;
			p.legs[START][i].push_back(move(from, to, n == end && v.blocking));
			if(n == end && v.canLeave)
			{
				v.stand = to;
				road.insert(to);
			}
			else if(n == end)
				v.stand = from;
			else
				road.insert(to);
			from = to;
		}
		p.value[i] = v.goal->value - v.goal->loss;
		if(params.hopeDays > 0)
			p.value[i] -= v.goal->hoped * params.hopeDays / (1 + v.goal->travel + params.hopeDays);
		if(daily && !v.terminal)
		{
			const auto * item = perception.visibleObject(v.goal->object);
			p.byDay[i] = item && (item->ID == Obj::RESOURCE || item->ID == Obj::CAMPFIRE);
		}
		p.terminal[i] = v.terminal && !v.canLeave;
		if(mode >= 30 && v.terminal)
		{
			// A shifted arrival at a frontier leaves less of the day to act
			// on new discoveries. Use the existing goal's discounted return
			// as an estimate for a day of work. Never inspect the far side.
			const double factor = mode >= 40 ? 0.5 : 1.0;
			p.direct[i] = static_cast<double>(p.today) / p.allowance[0] + end->turns
				- static_cast<double>(end->moveRemains) / p.allowance[end->turns];
			p.continuationRate[i] = factor * p.value[i] / (1 + p.direct[i]);
		}
		p.deadline[i] = (p.required & (1u << i)) ? end->turns : DAYS - 1;
		// Confirm that the graph agrees with the engine for each first leg.
		p.mayStart[i] = true;
		auto check = p.begin();
		const bool admitted = p.append(check, i);
		if(!admitted && check.day == end->turns && check.remaining == end->moveRemains && !check.canEnd)
		{
			logAi->debug("FairAI %s day %d: journey rejected overnight hero %d index %d goal %d",
				me.toString(), day, id, step, v.goal->object.getNum());
			return std::nullopt;
		}
		if(!admitted || check.day != end->turns || check.remaining != end->moveRemains)
		{
			logAi->debug("FairAI %s day %d: itinerary mismatch hero %d index %d goal %d predicted %d %d actual %d %d",
				me.toString(), day, id, step, v.goal->object.getNum(), check.day, check.remaining, int(end->turns), end->moveRemains);
			return std::nullopt;
		}
		// A new detour must be a safe pickup within today's reach. Later
		// objectives can still change its value or its order.
		p.mayStart[i] = i == 0 || (!v.terminal && end->turns == 0 && check.canEnd && v.path.front()->coord != previous);
	}
	for(const int from : road)
	{
		const int3 at = graph[from].tile;
		for(int dx = -1; dx <= 1; ++dx)
			for(int dy = -1; dy <= 1; ++dy)
			{
				if(!dx && !dy)
					continue;
				const auto it = indices.find(at + int3(dx,dy,0));
				if(it == indices.end() || !road.count(it->second))
					continue;
				const int to = it->second;
				if((to == origin && hero->getVisitedTown()) || !helper.canMoveBetween(at, it->first))
					continue;
				graph[from].outgoing.emplace_back(to, move(from,to,false));
			}
	}
	connect(p, graph, visits);
	const int partners = (params.itinerary / 1000) % 10;
	if(partners && isMain(hero))
	{
		// Use a teammate's own paths, speed and plans. These are forecasts
		// of independent actions, not reservations or remote orders.
		for(const auto * other : perception.ownHeroes())
		{
			const auto oid = other->id;
			const auto pos = other->visitablePos();
			if(oid == hero->id || pos.z != here.z || leads(other) || upgradeErrands.count(oid) || other->inBoat() || other->isGarrisoned()
				|| !other->movementPointsRemaining() || (supply && supply->courier == oid))
				continue;
			const auto close = [&](const Visit & v)
			{
				const auto tile = v.goal->tile;
				const int radius = partners == 1 ? (day <= 7 ? 3 : 5) : 9;
				return !v.terminal && pos != tile && std::max(std::abs(pos.x-tile.x), std::abs(pos.y-tile.y)) <= radius;
			};
			if(std::none_of(visits.begin(), visits.end(), close))
				continue;
			const auto routes = computePaths(other, false);
			const auto predicted = mustPickTarget(other, *routes, true);
			std::array<double, LIMIT> returns{};
			for(int i = 0; i < p.size; ++i)
			{
				const auto & v = visits[i];
				const auto & t = *v.goal;
				const bool expected = predicted && predicted->object == t.object;
				if(!close(v) || (!expected && partners == 1) || mustPickTried.count({oid.getNum(),t.object.getNum()})
					|| failedToday.count({oid.getNum(),t.tile}) || visitedFromSide.count({oid,t.object}))
					continue;
				const auto * item = perception.visibleObject(t.object);
				if(!item || (item->ID != Obj::RESOURCE && item->ID != Obj::CAMPFIRE))
					continue;
				const auto * node = routes->getPathInfo(t.tile);
				if(!node || !node->reachable() || node->turns || node->layer != EPathfindingLayer::LAND
					|| node->action != EPathNodeAction::BLOCKING_VISIT || !node->theNodeBefore)
					continue;
				bool safe = true;
				for(auto * n = node->theNodeBefore; n; n = n->theNodeBefore)
					if(n->layer != EPathfindingLayer::LAND || !cb->isVisible(n->coord)
						|| (n->theNodeBefore && (n->action != EPathNodeAction::NORMAL || n->accessible != EPathAccessibility::ACCESSIBLE))
						|| (!n->theNodeBefore && n->coord != pos)
						|| threatAt(n->coord, ObjectInstanceID(), true) > tolerance(other) * defenceAt(other,n->coord))
					{
						safe = false;
						break;
					}
				if(safe && cb->getGuardingCreatures(node->theNodeBefore->coord).empty())
					returns[i] = (expected ? 1.0 : 0.5) * p.value[i] / (1 + node->cost);
			}
			if(std::any_of(returns.begin(), returns.end(), [](double v){ return v > 0; }))
				p.offer(oid.getNum(), returns);
		}
	}
	const auto all = solve(p);
	Route pick = method == 3 ? all.beam : method == 4 ? all.insertion :
		method == 5 ? all.sample : all.exact;
	if(!all.original.length || !pick.length)
		return std::nullopt;
	bool continuing = false;
	if(method == 2 && params.itinerary % 1000 >= 200 && intent.goal.hasValue())
		for(int i = 1; i < p.size; ++i)
		{
			// Only a shorter approach to the same visible object can qualify.
			// Search has already enforced today's reach, danger and deadlines.
			const auto & v = visits[i];
			const int cost = p.today - v.path.back()->moveRemains;
			if(v.goal->object == intent.goal && p.mayStart[i] && cost > 0 && cost < intent.cost
				&& continueTrip(all, i, params.itinerary % 1000 >= 400))
			{
				pick = all.startingWith[i];
				continuing = true;
				logAi->debug("FairAI %s day %d: continuing journey hero %d index %d goal %d cost %d to %d scores %.2f %.2f",
					me.toString(), day, id, step, intent.goal.getNum(), intent.cost, cost, pick.score, all.exact.score);
				break;
			}
		}
	// Do not impose a new order just to collect the same resources
	// a few movement points earlier within this turn.
	const int orderTest = (params.itinerary / 100000) & 496;
	const int hold = (params.itinerary / 100000) & (512 | 1024);
	const auto & front = visits.front();
	const int firstCost = p.today - front.path.back()->moveRemains;
	const bool canKeep = hold && (forced || (hold & 1024)) && front.blocking && !front.terminal
		&& first.object.hasValue() && !front.path.back()->turns && firstCost > 0;
	const bool approaching = canKeep && kept.goal == first.object && kept.nextStep == step
		&& kept.expected == here && firstCost < kept.cost && !continuing;
	bool certified = false;
	if(orderTest && !continuing && pick.stops[0] != 0 && pick.score > all.original.score * 1.02 + 10)
	{
		std::array<int,LIMIT> stand{};
		for(int i = 0; i < p.size; ++i)
			stand[i] = visits[i].stand;
		auto rule = OrderRule::SAME_STAND;
		if(orderTest & 32)
			rule = OrderRule::SAME_SUFFIX;
		if(orderTest & 64)
			rule = OrderRule::REORDER;
		// Spending the end of a day differently is only comparable for
		// ordinary pickups. Never discard time before a battle, lesson,
		// mine or exploration on the strength of the date alone.
		if(orderTest & (128 | 256))
		{
			rule = (orderTest & 256) ? OrderRule::DEADLINES : OrderRule::FINISH;
			for(int i = 0; i < pick.length; ++i)
				if(visits[pick.stops[i]].terminal)
					rule = OrderRule::REORDER;
		}
		const Route witness = keepOrder(p, pick, stand, rule);
		if(witness.length)
		{
			std::string before, after;
			for(int i = 0; i < pick.length; ++i)
			{
				before += (i ? "," : "") + std::to_string(visits[pick.stops[i]].goal->object.getNum());
				after += (i ? "," : "") + std::to_string(visits[witness.stops[i]].goal->object.getNum());
			}
			logAi->debug("FairAI %s day %d: order proof hero %d index %d rule %d planned %s retained %s",
				me.toString(), day, id, step, static_cast<int>(rule), before, after);
			logAi->debug("FairAI %s day %d: retain order hero %d index %d original %d proposed %d visits %d end %d mp %d alternative %d mp %d",
				me.toString(), day, id, step, first.object.getNum(), visits[pick.stops[0]].goal->object.getNum(),
				witness.length, pick.day, pick.remaining, witness.day, witness.remaining);
			pick = witness;
			if(canKeep)
			{
				certified = true;
				kept = {};
				kept.goal = first.object;
				for(int i = 0; i < pick.length; ++i)
					kept.compared.push_back(visits[pick.stops[i]].goal->object);
			}
		}
	}
	// A fresh path search can assign a different approach square to the
	// second pickup after a single step. Decline a renewed detour through
	// the same set. Never force a move, or suppress a newly discovered goal.
	if(approaching && !certified && pick.stops[0] != 0 && pick.score > all.original.score * 1.02 + 10)
	{
		bool same = pick.length == static_cast<int>(kept.compared.size());
		for(int i = 0; i < pick.length && same; ++i)
		{
			const auto & v = visits[pick.stops[i]];
			same = v.goal->object.hasValue() && !v.terminal
				&& std::find(kept.compared.begin(), kept.compared.end(), v.goal->object) != kept.compared.end();
		}
		if(same)
		{
			logAi->debug("FairAI %s day %d: retain approach hero %d index %d goal %d skip %d cost %d to %d",
				me.toString(), day, id, step, first.object.getNum(), visits[pick.stops[0]].goal->object.getNum(), kept.cost, firstCost);
			pick = all.original;
		}
	}
	if((certified || approaching) && pick.stops[0] == 0 && front.path.size() > 1)
	{
		kept.nextStep = step + 1;
		kept.expected = front.path.front()->coord;
		kept.cost = firstCost;
	}
	else
		kept = {};
	const int choice = pick.stops[0];
	const auto & next = visits[choice];
	const bool change = choice != 0 && (continuing || pick.score > all.original.score * 1.02 + 10);
	if(partners && p.support[0].value > 0)
	{
		const auto & chosen = p.support[change ? pick.visited : all.original.visited];
		for(int i = 0; i < p.size; ++i)
			if(p.support[0].collectors[i] || chosen.collectors[i])
				logAi->debug("FairAI %s day %d: journey partner hero %d index %d goal %d available %d chosen %d at %s",
					me.toString(), day, id, step, visits[i].goal->object.getNum(), p.support[0].collectors[i]-1,
					chosen.collectors[i]-1, visits[i].goal->tile.toString());
	}
	std::string order;
	int latest = 0;
	for(int i = 0; i < pick.length; ++i)
	{
		const auto & v = visits[pick.stops[i]];
		order += (i ? "," : "") + std::to_string(v.goal->object.getNum());
		latest = std::max(latest, int(v.path.back()->turns));
	}
	const auto * edge = next.path.front();
	logAi->debug("FairAI %s day %d: itinerary plan hero %d index %d main %d forced %d mode %d count %d old %d pick %d change %d order %s latest %d finish %d mp %d scores %.2f %.2f %.2f %.2f %.2f first %s cost %d visit %d destination %s",
		me.toString(), day, id, step, isMain(hero) ? 1 : 0, forced ? 1 : 0, params.itinerary, p.size, first.object.getNum(),
		next.goal->object.getNum(), change ? 1 : 0, order, latest, pick.day, pick.remaining, all.original.score, all.exact.score,
		all.beam.score, all.insertion.score, all.sample.score, edge->coord.toString(), p.today - edge->moveRemains,
		p.today - next.path.back()->moveRemains, next.goal->tile.toString());
	if(change || pick.day > 0 || (encounters && visits[pick.last()].goal->description == "monster")
		|| ((beyond || daily) && pick.length > 1))
	{
		Route leg = p.begin();
		for(int i = 0; i < pick.length; ++i)
		{
			const int target = pick.stops[i];
			const auto & goal = *visits[target].goal;
			p.append(leg, target);
			logAi->debug("FairAI %s day %d: itinerary leg hero %d index %d slot %d goal %d at %s kind %s value %.0f loss %.0f arrival %d mp %d",
				me.toString(), day, id, step, i, goal.object.getNum(), visits[target].path.back()->coord.toString(), goal.description,
				goal.value, goal.loss, leg.day, leg.remaining);
		}
	}
	if(!change || method == 1)
		return std::nullopt;
	Target selected = *next.goal;
	if(forced)
	{
		selected.description = first.description;
		selected.score = first.score;
	}
	return selected;
}
}
