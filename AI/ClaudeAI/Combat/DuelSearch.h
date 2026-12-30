/*
 * DuelSearch.h, part of VCMI engine - ClaudeAI
 *
 * A search over what EVERY unit does next, for battles against the army of a hero (duelSearch).
 *
 * The plain search judges an action of the unit whose turn it is by playing the rest of the round with
 * one rule for all other units, ours and theirs: strike the best target in reach, else walk at the
 * enemy. Nobody waits for the others, nobody holds back - so a plan that needs two units is never
 * seen, and in a logged battle of 25.12.2026 three hasted stacks charged alone and then faced seven.
 *
 * Here every unit has a rule of its own out of a small set (strike or advance, strike only what is in
 * reach, wait and strike late, lie in wait ...). The rules are improved one unit after the other: ours
 * for every promising action of the unit whose turn it is, theirs as the answer to our best line, ours
 * again. ("Portfolio greedy search", Churchill and Buro 2013, made for battles of small units.)
 * The action whose line comes out best against their answer is played; the rules themselves are thrown
 * away - the next unit searches anew from the state it finds.
 *
 * Works on the simulator's state only; nothing here asks the game anything, and nothing about the
 * enemy is used that a player does not see on the battlefield.
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CombatSim.h"
#include <cstdio>
#include <cstdlib>
#include <optional>

namespace CAI::Combat
{

struct DuelOptions
{
	BattleSide side = BattleSide::ATTACKER; ///< our side
	int lastRound = 0;                      ///< the current round
	int rounds = 1;                         ///< rounds played on after it
	double next = 0.5;                      ///< weight of each further round, as a share of the one before
	double power = 1.0;                     ///< what counts is the difference of what both sides have left, each to this power (2: the square law, the stronger side is the more careful one)
	OutcomeWeights outcome;                 ///< slope > 0: a state counts for what will be left at the end of the battle
	int passes = 1;                         ///< how often their rules are improved against ours (0: they strike or advance, as the plain search has it)
	int top = 5;                            ///< actions for which our rules are searched
	double mix = 0;                         ///< share of the value that comes from an enemy that simply strikes or advances
	bool plain = false;                     ///< in every second of the samples the enemy strikes or advances instead of thinking
	int budget = 2000;                      ///< play-outs one decision may spend
	int sweeps = 1;                         ///< how often the rules of a side are gone through, unit by unit, while something still changes
	bool seed = false;                      ///< our rules start from the best single rule for all our units
	bool forethought = false;               ///< the enemy starts from rules of its own, made against troops of ours that strike or advance (it does not know our plan)
	bool endOnly = false;                   ///< what counts is the state after the last round alone
	int think = 0;                          ///< the best thinkTop actions are played once more against an enemy whose units search for themselves (1), with our later units doing so as well (2); + 4: our rules are improved once more in that play-out
	int thinkTop = 5;
	int thinkRounds = 1;                    ///< ... in this many rounds, the current one first; after that the rules decide
	double thinkNext = 0.15;                ///< weight of the round after in what such a unit looks at (the plain search's battleNextPct)
	int samples = 0;                        ///< play-outs with rolled damage per action in that second look, the same dice for every action (0: one with the expected damage)
	uint64_t diceSeed = 0x9E3779B97F4A7C15ULL;
	double early = 0;                       ///< what a blow takes from a unit that has not had its turn yet counts this share more when the rules pick a target
	double thinkShare = 1.0;                ///< share of that play-out in the value of the action, the rest is what the rules made of it
	uint8_t guardTurns = 0;                 ///< > 0: the enemy is played by GuardModel, looking this many turns ahead (map guards)
	Stance enemyStance = Stance::CHARGE;    ///< ... and by this rule where the model has no say
	std::vector<Stance> rules;              ///< the set the rules are taken from (CHARGE, the start, is always in it)
};

class DuelSearch
{
public:
	explicit DuelSearch(const DuelOptions & options)
		: o(options)
	{
		enemy = o.side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
	}

	/// \p after: the state after each action of the unit whose turn it is. \p values: what each is worth to us
	void judge(const std::vector<SimState> & after, std::vector<double> & values, const SimState * before = nullptr)
	{
		const int n = static_cast<int>(after.size());
		values.assign(n, 0);
		if(!n)
			return;
		if(o.outcome.slope > 0)
			prepareOutcome(before ? *before : after.front());
		scale = std::pow(std::max(1.0, 0.5 * (after.front().sideValue(o.side) + after.front().sideValue(enemy))), 1.0 - o.power);
		Rules start(after.front().units.size(), static_cast<uint8_t>(Stance::CHARGE));
		for(size_t u = 0; u < start.size(); ++u)
			if(after.front().units[u].side == enemy)
				start[u] = static_cast<uint8_t>(o.enemyStance);
		if(o.forethought && !o.guardTurns)
		{
			// (the state before our action is the same for all of them; what the enemy plans, it plans from there)
			const SimState & now = before ? *before : after.front();
			improve(now, start, play(now, start), enemy);
		}
		std::vector<Rules> plan(n, start);
		for(int i = 0; i < n; ++i)
		{
			values[i] = play(after[i], plan[i]);
			if(!o.seed)
				continue;
			for(Stance rule : o.rules)
			{
				Rules same = start;
				for(size_t u = 0; u < same.size(); ++u)
					if(after.front().units[u].side == o.side)
						same[u] = static_cast<uint8_t>(rule);
				const double value = play(after[i], same);
				if(value > values[i] + 1e-6)
				{
					values[i] = value;
					plan[i] = same;
				}
			}
		}
		std::vector<int> order(n);
		for(int pass = 0; ; ++pass)
		{
			// our rules, for each of the best actions by itself: an action is judged by the best use of it
			for(int i = 0; i < n; ++i)
				order[i] = i;
			std::stable_sort(order.begin(), order.end(), [&values](int a, int b) { return values[a] > values[b]; });
			const int top = std::min(std::max(1, o.top), n);
			for(int k = 0; k < top; ++k)
				values[order[k]] = improve(after[order[k]], plan[order[k]], values[order[k]], o.side);
			if(pass >= o.passes || playouts >= o.budget)
				break;
			// their answer to the line that is best for us now
			int best = 0;
			for(int i = 1; i < n; ++i)
				if(values[i] > values[best] + 1e-6)
					best = i;
			Rules answer = plan[best];
			improve(after[best], answer, values[best], enemy);
			const auto & units = after[best].units;
			for(int i = 0; i < n; ++i)
			{
				for(size_t u = 0; u < units.size(); ++u)
					if(units[u].side == enemy)
						plan[i][u] = answer[u];
				values[i] = play(after[i], plan[i]);
			}
		}
		if(o.think <= 0)
			return;
		// the best of them once more, against units that think for themselves
		for(int i = 0; i < n; ++i)
			order[i] = i;
		std::stable_sort(order.begin(), order.end(), [&values](int a, int b) { return values[a] > values[b]; });
		const int top = std::min(std::max(1, o.thinkTop), n);
		double lowest = std::numeric_limits<double>::max();
		for(int k = 0; k < top; ++k)
		{
			const int i = order[k];
			double value = thinkingRun(after[i], plan[i]);
			if(o.think & 4)
			{
				// our rules are improved once more, against the enemy that thinks
				thinking = true;
				value = improve(after[i], plan[i], value, o.side);
				thinking = false;
			}
			values[i] = (1 - o.thinkShare) * values[i] + o.thinkShare * value;
			lowest = std::min(lowest, values[i]);
		}
		// (what was not played again does not win by an older, kinder count)
		for(int k = top; k < n; ++k)
			values[order[k]] = std::min(values[order[k]], lowest - 1.0);
	}

	/// Against map guards (guardSearch). The battle plan has judged every action by the best plan for all our units at
	/// once (\p seeds); here every unit gets a rule of its own for the best actions, starting from that plan. What
	/// counts is the state at the end of the plan (endOnly), the guards played by their model (guardTurns).
	void judgePlans(const std::vector<SimState> & after, const std::vector<uint8_t> & seeds, std::vector<double> & values)
	{
		const int n = static_cast<int>(after.size());
		std::vector<int> order(n);
		for(int i = 0; i < n; ++i)
			order[i] = i;
		std::stable_sort(order.begin(), order.end(), [&values](int a, int b) { return values[a] > values[b]; });
		const int top = std::min(std::max(1, o.top), n);
		double lowest = std::numeric_limits<double>::max();
		for(int k = 0; k < top; ++k)
		{
			const int i = order[k];
			Rules rules(after[i].units.size(), static_cast<uint8_t>(o.enemyStance));
			for(size_t u = 0; u < rules.size(); ++u)
				if(after[i].units[u].side == o.side)
					rules[u] = seeds[i];
			double value = improve(after[i], rules, play(after[i], rules), o.side);
			if(o.samples > 0)
			{
				double sum = 0;
				for(int r = 0; r < o.samples; ++r)
				{
					dice = diceOf(r);
					sum += run(after[i], rules.data());
				}
				dice = 0;
				value = sum / o.samples;
			}
			values[i] = value;
			lowest = std::min(lowest, value);
		}
		for(int k = top; k < n; ++k)
			values[order[k]] = std::min(values[order[k]], lowest - 1.0);
	}

	int playouts = 0;
	int thoughts = 0; ///< play-outs of units that search for themselves
	int changes = 0; ///< rules changed on the way

private:
	using Rules = std::vector<uint8_t>;
	DuelOptions o;
	BattleSide enemy = BattleSide::DEFENDER;
	bool thinking = false; ///< the rules are being improved against units that search for themselves
	uint64_t dice = 0;     ///< (judgePlans) the dice of a play-out with rolled damage
	double scale = 1.0;    ///< (DuelOptions::power) brings the powers back to the size of an army

	std::vector<double> listed;  ///< (outcome) value of one creature by the creature list
	std::vector<double> weights; ///< ... and the part of its weight that stays the same during the search

	void prepareOutcome(const SimState & s)
	{
		if(!listed.empty())
			return;
		const double WALKS = 0.75; // who has to walk strikes in fewer rounds than who shoots
		const auto & w = o.outcome;
		const auto melee = [&s](size_t i, size_t e)
		{
			const auto & u = s.units[i];
			return u.meleeAttacks * u.meleeFactor * s.damage->melee(i, e);
		};
		const auto shots = [&s](size_t i, size_t e)
		{
			const auto & u = s.units[i];
			return u.shooter && u.shots > 0 ? 0.5 * u.rangedAttacks * u.rangedFactor * (s.damage->ranged(i, e, false) + s.damage->ranged(i, e, true)) : 0.0;
		};
		const size_t n = s.units.size();
		listed.assign(n, 0.0);
		weights.assign(n, 1.0);
		std::vector<std::optional<double>> match(n); // logarithm of what a creature counts for in this battle over its value in the list
		double mean = 0;
		double sum = 0;
		for(size_t i = 0; i < n; ++i)
		{
			const auto & u = s.units[i];
			listed[i] = u.value;
			double blows = 0;
			double arrows = 0;
			double suffered = 0;
			double health = 0;
			for(size_t e = 0; e < n; ++e)
			{
				const auto & foe = s.units[e];
				if(!foe.alive() || foe.machine || foe.side == u.side)
					continue;
				const double part = static_cast<double>(foe.totalHP());
				health += part;
				blows += part * melee(i, e);
				arrows += part * shots(i, e);
				suffered += foe.count * std::max(melee(e, i), shots(e, i));
			}
			if(u.value <= 0 || health <= 0 || suffered <= 0)
				continue;
			const double dealt = (u.shots > 0 ? std::max(arrows, blows) : WALKS * blows) / health;
			match[i] = 0.5 * std::log(std::max(1e-9, dealt * u.maxHP / suffered)) - std::log(u.value);
			if(!u.machine)
			{
				mean += u.remainingValue() * *match[i];
				sum += u.remainingValue();
			}
		}
		mean /= std::max(1.0, sum);
		for(size_t i = 0; i < n; ++i)
			weights[i] = std::exp((match[i] ? w.match * (*match[i] - mean) : 0.0) + (s.units[i].machine ? w.machine : 0.0));
	}

	/// turns unit \p i still has to walk before it can strike an enemy, four at most
	static int turnsAway(const SimState & sim, size_t i)
	{
		const auto & u = sim.units[i];
		int far = FIELD_SIZE;
		for(const auto & e : sim.units)
			if(e.side != u.side && e.alive() && !e.machine)
				far = std::min<int>(far, BattleHex::getDistance(u.pos, e.pos));
		const int speed = std::max(1, u.speed);
		return std::clamp((far - 2 + speed) / speed, 0, 4);
	}

	/// What will be left of \p side at the end of the battle, minus what will be left of the other one. Fitted on staged
	/// battles between heroes: each side keeps a share that follows from the logarithm of both strengths, a unit's
	/// strength being its value times a weight
	double outcome(const SimState & sim, BattleSide side) const
	{
		const auto & w = o.outcome;
		std::array<double, 2> strength{1.0, 1.0};
		std::array<double, 2> left{};
		for(size_t i = 0; i < sim.units.size(); ++i)
		{
			const auto & u = sim.units[i];
			if(!u.alive() || listed[i] <= 0)
				continue;
			const int k = u.side == side ? 0 : 1;
			const double value = listed[i] * (u.count - 1 + static_cast<double>(u.firstHP) / u.maxHP);
			double weight = weights[i];
			if(!u.machine)
			{
				left[k] += value;
				double exponent = w.size * std::log(std::max(1.0, value) / 2000.0);
				if(!u.shooter || u.shots <= 0)
					exponent += w.late * turnsAway(sim, i);
				else if(!sim.isBlocked(static_cast<int>(i)))
					exponent += w.shooter;
				weight *= std::exp(exponent);
			}
			strength[k] += value * weight;
		}
		const double edge = std::log(strength[0] / strength[1]);
		const auto kept = [&w](double x) { return w.most / (1.0 + std::exp(-(w.base + w.slope * x))); };
		return left[0] * kept(edge) - left[1] * kept(-edge);
	}

	/// What a state is worth to a side: what it has left minus what the other side has left
	double worth(const SimState & sim, BattleSide side) const
	{
		if(o.outcome.slope > 0)
			return sim.battleOver() ? sim.evaluate(side) : outcome(sim, side);
		if(o.power == 1.0)
			return sim.evaluate(side);
		return scale * (std::pow(sim.sideValue(side), o.power) - std::pow(sim.sideValue(side == o.side ? enemy : o.side), o.power));
	}

	/// (test) CAI_DUEL_TRACE=FILE: every line of the second look step by step into a file
	static std::FILE * traced()
	{
		static std::FILE * const out = std::getenv("CAI_DUEL_TRACE") ? std::fopen(std::getenv("CAI_DUEL_TRACE"), "a") : nullptr;
		return out;
	}
	void tell(const SimState & sim, const char * what, int unit, double value) const
	{
		std::fprintf(traced(), "duel|%s|round %d", what, sim.round);
		if(unit >= 0)
			std::fprintf(traced(), "|unit %d side %d x%d @%d|type %d target %d hex %d", unit, static_cast<int>(sim.units[unit].side), sim.units[unit].count, sim.units[unit].pos.toInt(),
				static_cast<int>(sim.lastAction.type), sim.lastAction.target, sim.lastAction.hex.toInt());
		std::fprintf(traced(), "|value %.0f|", value);
		for(const auto & u : sim.units)
			if(u.alive())
				std::fprintf(traced(), " %d:%dx%d@%d", static_cast<int>(u.side), static_cast<int>(&u - sim.units.data()), u.count, u.pos.toInt());
		std::fprintf(traced(), "\n");
		std::fflush(traced());
	}

	double run(const SimState & start, const uint8_t * rules)
	{
		++playouts;
		SimState sim = start;
		sim.rules = rules;
		sim.rulesRound = o.lastRound;
		sim.earlyBonus = o.early;
		if(dice)
			sim.noiseState = dice;
		sim.guardModel[enemy == BattleSide::ATTACKER ? 0 : 1] = o.guardTurns;
		if(o.endOnly)
		{
			sim.playout(o.lastRound + o.rounds);
			return sim.evaluate(o.side);
		}
		double total = 0;
		double sum = 0;
		double weight = 1;
		for(int r = 0; r <= o.rounds; ++r)
		{
			sim.playout(o.lastRound + r);
			const double value = worth(sim, o.side);
			if(sim.battleOver())
			{
				// nothing changes any more: what is left counts for all the rounds still to come
				for(int k = r; k <= o.rounds; ++k)
				{
					total += weight * value;
					sum += weight;
					weight *= o.next;
				}
				break;
			}
			total += weight * value;
			sum += weight;
			weight *= o.next;
		}
		return total / sum;
	}

	/// Everything a unit may sensibly do: every shot, every blow in reach (from the hex next to the fewest other
	/// enemies), what strike-or-advance would do, waiting, defending
	static void actionsOf(const SimState & s, int unit, std::vector<SimAction> & out)
	{
		out.clear();
		auto add = [&out](const SimAction & action)
		{
			for(const auto & have : out)
				if(have.type == action.type && have.target == action.target && have.hex == action.hex)
					return;
			out.push_back(action);
		};
		{
			SimState t = s;
			t.rules = nullptr;
			t.stance = {Stance::CHARGE, Stance::CHARGE};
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
		else if(u.canMove || s.isBlocked(unit))
		{
			std::array<int8_t, FIELD_SIZE> dist;
			s.reachable(unit, dist);
			for(int i = 0; i < n; ++i)
			{
				if(!s.units[i].alive() || s.units[i].side == u.side)
					continue;
				int bestHex = -1;
				int bestRank = std::numeric_limits<int>::max();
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
					const int rank = neighbours * 64 + dist[h];
					if(rank < bestRank)
					{
						bestRank = rank;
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

	/// What the plain search of a battle AI would do with \p unit: the action after which the rest of the round,
	/// played by strike or advance, ends best for its side - with a look at the round after
	SimAction thought(const SimState & s, int unit)
	{
		std::vector<SimAction> actions;
		actionsOf(s, unit, actions);
		const BattleSide own = s.units[unit].side;
		const SimAction * best = nullptr;
		double bestValue = -std::numeric_limits<double>::max();
		for(const auto & action : actions)
		{
			SimState t = s;
			t.rules = nullptr;
			t.noiseState = 0; // (what the dice will show nobody knows: a unit thinks in expected damage)
			t.stance = {Stance::CHARGE, Stance::CHARGE};
			t.apply(unit, action);
			++thoughts;
			t.playout(s.round);
			double value = worth(t, own);
			if(o.thinkNext > 0 && !t.battleOver())
			{
				t.playout(s.round + 1);
				value += o.thinkNext * (worth(t, own) - value);
			}
			if(value > bestValue + 1e-6)
			{
				bestValue = value;
				best = &action;
			}
		}
		return *best;
	}

	double thinkingRun(const SimState & start, const Rules & rules)
	{
		if(o.samples <= 0)
			return thinkingRun(start, rules, 0, true);
		double sum = 0;
		for(int run = 0; run < o.samples; ++run)
			sum += o.plain && run % 2 == 0 ? thinkingRun(start, withEnemy(start, rules, Stance::CHARGE), diceOf(run), false) : thinkingRun(start, rules, diceOf(run), true);
		return sum / o.samples;
	}

	uint64_t diceOf(int run) const
	{
		uint64_t z = o.diceSeed + 0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(run + 1);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		z ^= z >> 31;
		return z ? z : 1;
	}

	double thinkingRun(const SimState & start, const Rules & rules, uint64_t dice, bool enemyThinks)
	{
		SimState sim = start;
		if(traced())
			tell(sim, "LINE", -1, sim.evaluate(o.side));
		sim.noiseState = dice;
		sim.rules = rules.data();
		sim.rulesRound = o.lastRound;
		sim.earlyBonus = o.early;
		double total = 0;
		double sum = 0;
		double weight = 1;
		for(int r = 0; r <= o.rounds; ++r)
		{
			if(r < o.thinkRounds)
			{
				for(int step = 0; step < 200; ++step)
				{
					const int unit = sim.nextActiveUnit();
					if(unit < 0 || sim.round > o.lastRound + r)
						break;
					const auto & u = sim.units[unit];
					if(u.active && u.stunned < 0.5 && (u.canMove || u.shooter) && (u.side == enemy ? enemyThinks : (o.think & 2) != 0))
						sim.apply(unit, thought(sim, unit));
					else
						sim.playDefault(unit);
					if(traced())
						tell(sim, "step", unit, sim.evaluate(o.side));
				}
			}
			else
				sim.playout(o.lastRound + r);
			const double value = worth(sim, o.side);
			if(traced())
				tell(sim, "after round", -1, value);
			if(sim.battleOver())
			{
				for(int k = r; k <= o.rounds; ++k)
				{
					total += weight * value;
					sum += weight;
					weight *= o.next;
				}
				break;
			}
			total += weight * value;
			sum += weight;
			weight *= o.next;
		}
		return total / sum;
	}

	double play(const SimState & start, const Rules & rules)
	{
		if(thinking)
			return thinkingRun(start, rules);
		const double value = run(start, rules.data());
		if(o.mix <= 0)
			return value;
		const Rules plain = withEnemy(start, rules, Stance::CHARGE);
		return plain == rules ? value : (1 - o.mix) * value + o.mix * run(start, plain.data());
	}

	Rules withEnemy(const SimState & start, const Rules & rules, Stance stance) const
	{
		Rules plain = rules;
		for(size_t u = 0; u < plain.size(); ++u)
			if(start.units[u].side == enemy)
				plain[u] = static_cast<uint8_t>(stance);
		return plain;
	}

	/// One round over the units of \p whose, the most valuable first: each takes the rule that is best for its side
	double improve(const SimState & start, Rules & rules, double value, BattleSide whose)
	{
		std::vector<int> units;
		for(int u = 0; u < static_cast<int>(start.units.size()); ++u)
			if(start.units[u].side == whose && start.units[u].alive() && (start.units[u].canMove || start.units[u].shooter))
				units.push_back(u);
		std::stable_sort(units.begin(), units.end(), [&start](int a, int b)
		{
			return start.units[a].remainingValue() > start.units[b].remainingValue();
		});
		const double sign = whose == o.side ? 1 : -1;
		for(int sweep = 0, moved = 1; sweep < std::max(1, o.sweeps) && moved; ++sweep)
		{
		moved = 0;
		for(int u : units)
		{
			const uint8_t first = rules[u];
			uint8_t bestRule = first;
			auto attempt = [&](Stance rule)
			{
				if(static_cast<uint8_t>(rule) == first || playouts >= o.budget)
					return;
				rules[u] = static_cast<uint8_t>(rule);
				const double tried = play(start, rules);
				if(sign * tried > sign * value + 1e-6)
				{
					value = tried;
					bestRule = static_cast<uint8_t>(rule);
				}
			};
			attempt(Stance::CHARGE);
			for(Stance rule : o.rules)
				attempt(rule);
			rules[u] = bestRule;
			changes += bestRule != first;
			moved += bestRule != first;
		}
		}
		return value;
	}
};

}
