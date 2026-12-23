/*
 * DeepSearch.h, part of VCMI engine - ClaudeAI
 *
 * A search over our next decisions in a battle against map guards ("guard solver", proposal K4 of
 * the evaluation of 23.12.2026), with rolled damage on request (proposal K2).
 *
 * The usual search of the battle AI judges every action of the unit whose turn it is by playing the
 * battle on with a plan - one script for all our units (hold, advance, lie in wait ...). What our
 * next unit does is then whatever the plan says. Here the best actions are searched on: at each of
 * our next decisions every blow and shot in reach, waiting, defending and the action each plan
 * would take are tried, and the best of them are followed to the decision after. The guards answer
 * by GuardModel, the copy of the combat AI that plays them in the game. A line is worth what the
 * best plan makes of it from its end - so a deeper search never counts less than a shallower one
 * with expected damage, it only finds what no single plan plays: the cheap unit that takes the
 * retaliation before the strong one strikes, the shooter that waits one turn longer.
 *
 * Works on the simulator's state only; nothing here asks the game anything.
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CombatSim.h"

namespace CAI::Combat
{

struct DeepOptions
{
	BattleSide side = BattleSide::ATTACKER; ///< our side
	int depth = 1;                          ///< further decisions of ours that are searched
	int beam = 3;                           ///< actions followed deeper at each of them
	int samples = 0;                        ///< play-outs with rolled damage per judged line (0: expected damage)
	int planEnd = 0;                        ///< last round played
	uint8_t guardTurns = 0;                 ///< GuardModel's look-ahead for the enemy (0: the enemy plays by its stance)
	Stance enemyStance = Stance::STALK;
	std::vector<Stance> ownPlans;           ///< the plans a line is finished with
	int budget = 1500;                      ///< play-outs the whole search may spend
	uint64_t seed = 0x9E3779B97F4A7C15ULL;
};

class DeepSearch
{
public:
	explicit DeepSearch(const DeepOptions & options)
		: o(options)
	{
		own = o.side == BattleSide::ATTACKER ? 0 : 1;
		enemy = 1 - own;
		if(o.ownPlans.empty())
			o.ownPlans = {Stance::HOLD, Stance::CHARGE};
	}

	/// What the state after the root action is worth to our side
	double value(const SimState & afterRoot)
	{
		return node(afterRoot, o.depth);
	}

	/// What a line is worth when our plans finish it: the best plan, by expected damage or by the mean
	/// of play-outs with rolled damage (the same dice for every line)
	double finish(const SimState & state)
	{
		double best = -std::numeric_limits<double>::max();
		const int runs = std::max(1, o.samples);
		for(Stance plan : o.ownPlans)
		{
			double sum = 0;
			for(int run = 0; run < runs; ++run)
			{
				SimState sim = state;
				sim.stance[own] = plan;
				sim.stance[enemy] = o.enemyStance;
				sim.guardModel[enemy] = o.guardTurns;
				if(o.samples > 0)
					sim.noiseState = diceOf(run);
				sim.playout(o.planEnd);
				sum += sim.evaluate(o.side);
				++playouts;
			}
			best = std::max(best, sum / runs);
		}
		return best;
	}

	/// the dice of play-out number \p run: the same for every line that is compared
	uint64_t diceOf(int run) const
	{
		uint64_t z = o.seed + 0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(run + 1);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		z ^= z >> 31;
		return z ? z : 1;
	}

	int playouts = 0;
	int nodes = 0;
	int deepest = 0;

private:
	DeepOptions o;
	int own = 0;
	int enemy = 1;

	/// Plays the enemy's turns (and the turns of units of ours that cannot act) until a unit of ours
	/// has a decision to make. -1: the battle or the horizon ended first.
	int advance(SimState & s) const
	{
		for(int step = 0; step < 400; ++step)
		{
			const int unit = s.nextActiveUnit();
			if(unit < 0 || s.round > o.planEnd)
				return -1;
			if(s.heroCast(s.units[unit].side) && (s.battleOver() || !s.units[unit].alive()))
				continue;
			const auto & u = s.units[unit];
			if(u.side == o.side && u.active && u.stunned < 0.5)
				return unit;
			s.playDefault(unit);
		}
		return -1;
	}

	static bool same(const SimAction & a, const SimAction & b)
	{
		if(a.type != b.type)
			return false;
		switch(a.type)
		{
		case SimActionType::MOVE:
			return a.hex == b.hex;
		case SimActionType::ATTACK:
			return a.target == b.target && a.hex == b.hex;
		case SimActionType::SHOOT:
			return a.target == b.target;
		default:
			return true;
		}
	}

	/// The actions tried for \p unit: what each of our plans would do, every shot, every blow in reach
	/// (from the hex next to the fewest other enemies), waiting and defending
	void actionsOf(const SimState & s, int unit, std::vector<SimAction> & out) const
	{
		out.clear();
		auto add = [&out](const SimAction & action)
		{
			for(const auto & have : out)
				if(same(have, action))
					return;
			out.push_back(action);
		};
		for(Stance plan : o.ownPlans)
		{
			SimState t = s;
			t.stance[own] = plan;
			t.playDefault(unit);
			add(t.lastAction);
		}
		const auto & u = s.units[unit];
		const int n = static_cast<int>(s.units.size());
		if(s.canShoot(unit))
		{
			for(int i = 0; i < n; ++i)
				if(s.units[i].alive() && s.units[i].side != u.side)
					add({SimActionType::SHOOT, i, BattleHex()});
		}
		if(u.canMove || s.isBlocked(unit))
		{
			std::array<int8_t, FIELD_SIZE> dist;
			s.reachable(unit, dist);
			for(int i = 0; i < n; ++i)
			{
				if(!s.units[i].alive() || s.units[i].side == u.side)
					continue;
				int bestHex = -1;
				int bestNeighbours = std::numeric_limits<int>::max();
				for(int h = 0; h < FIELD_SIZE; ++h)
				{
					if(dist[h] < 0)
						continue;
					const BattleHex hex(h);
					if((hex != u.pos && !s.canStand(unit, hex)) || !s.adjacent(unit, hex, i) || (hex != u.pos && s.stoppedAt(unit, hex)))
						continue;
					int neighbours = 0;
					for(int k = 0; k < n; ++k)
						if(k != i && s.units[k].alive() && s.units[k].side != u.side && s.adjacent(unit, hex, k))
							++neighbours;
					// fewest further enemies beside us; among those the shortest way
					const int rank = neighbours * 64 + dist[h];
					if(rank < bestNeighbours)
					{
						bestNeighbours = rank;
						bestHex = h;
					}
				}
				if(bestHex >= 0)
					add({SimActionType::ATTACK, i, BattleHex(bestHex)});
			}
		}
		if(!u.waited)
			add({SimActionType::WAIT, -1, BattleHex()});
		add({SimActionType::DEFEND, -1, BattleHex()});
	}

	double node(SimState s, int depth)
	{
		++nodes;
		deepest = std::max(deepest, o.depth - depth);
		s.stance[enemy] = o.enemyStance;
		s.guardModel[enemy] = o.guardTurns;
		const int unit = advance(s);
		if(unit < 0)
			return s.evaluate(o.side);
		if(depth <= 0 || playouts >= o.budget)
			return finish(s);

		std::vector<SimAction> actions;
		actionsOf(s, unit, actions);
		struct Line
		{
			double value;
			SimState after;
		};
		std::vector<Line> lines;
		lines.reserve(actions.size());
		for(const auto & action : actions)
		{
			SimState t = s;
			t.apply(unit, action);
			const double v = finish(t);
			lines.push_back({v, std::move(t)});
			if(playouts >= o.budget)
				break;
		}
		std::sort(lines.begin(), lines.end(), [](const Line & a, const Line & b) { return a.value > b.value; });
		double best = lines.front().value;
		const int follow = std::min<int>(o.beam, static_cast<int>(lines.size()));
		for(int i = 0; i < follow && playouts < o.budget; ++i)
			best = std::max(best, node(lines[i].after, depth - 1));
		return best;
	}
};

}
