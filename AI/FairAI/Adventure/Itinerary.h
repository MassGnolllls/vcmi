/*
 * Itinerary.h, part of VCMI engine - FairAI
 * License: GNU General Public License v2.0 or later
 */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <vector>

namespace FAI::Itinerary
{
constexpr int DAYS = 3;
constexpr int LIMIT = 8;
constexpr int DEPTH = 4;
constexpr int WIDTH = 4;
constexpr int START = LIMIT;

struct Edge
{
	std::array<int, DAYS> full{}; // full price, before the two last-step exceptions
	bool diagonal = false;
	bool safeBefore = false;
	bool safeAfter = false;
};

struct Route
{
	std::array<int, DEPTH> stops{};
	int length = 0;
	unsigned visited = 0;
	int day = 0;
	int remaining = 0;
	double score = 0;
	bool canEnd = true;
	int last() const { return length ? stops[length - 1] : START; }
};

// Best independent pickup per available teammate. For each set of
// already claimed stops, assign any number of the remaining pickups
// without using a hero or an object twice. At most 2^8 entries.
struct Assignment
{
	double value = 0;
	std::array<int, LIMIT> collectors{};
};

struct Problem
{
	int size = 0;
	int today = 0;
	std::array<int, DAYS> allowance{};
	std::array<double, LIMIT> value{};
	std::array<bool, LIMIT> byDay{};
	// A terminal visit ends the simulation. Price the productive time
	// that a detour takes away from work beyond that frontier.
	std::array<double, LIMIT> direct{};
	std::array<double, LIMIT> continuationRate{};
	std::array<bool, LIMIT> terminal{};
	std::array<bool, LIMIT> mayStart{};
	std::array<int, LIMIT> deadline{};
	std::array<std::array<std::vector<Edge>, LIMIT>, LIMIT + 1> legs;
	unsigned required = 1; // keep the old objective on the itinerary
	std::array<Assignment, 1 << LIMIT> support{};

	void offer(int hero, const std::array<double, LIMIT> & returns)
	{
		// Taking a stop refers to a strictly larger mask. Processing in
		// ascending order only consults solutions from earlier heroes.
		for(unsigned mask = 0; mask < (1u << size); ++mask)
			for(int i = 0; i < size; ++i)
			{
				const unsigned bit = 1u << i;
				if((mask & bit) || returns[i] <= 0)
					continue;
				const auto & other = support[mask | bit];
				if(other.value + returns[i] > support[mask].value)
				{
					support[mask] = other;
					support[mask].value += returns[i];
					support[mask].collectors[i] = hero + 1; // zero denotes no assignment
				}
			}
	}

	Route begin() const
	{
		Route r;
		r.remaining = today;
		r.score = support[0].value;
		return r;
	}

	bool legalEnd(const Route & r) const
	{
		return r.canEnd && (r.visited & required) == required;
	}

	// Copy the parent before extending it. An overnight stop is tested
	// at the square occupied by the hero, including after a blocking visit.
	bool append(Route & r, int goal) const
	{
		if(goal < 0 || goal >= size || r.length >= DEPTH || (r.visited & (1u << goal))
			|| (r.length ? terminal[r.last()] : !mayStart[goal]))
			return false;
		const auto & path = legs[r.last()][goal];
		if(path.empty())
			return false;
		for(const auto & edge : path)
		{
			for(;;)
			{
				const int full = edge.full[r.day];
				if(full <= 0)
					return false;
				// For integral prices, floor(base * sqrt(2)) uniquely identifies base.
				const int straight = edge.diagonal ? static_cast<int>(std::ceil(full / std::sqrt(2.0))) : full;
				if(r.remaining >= straight)
				{
					r.remaining = std::max(0, r.remaining - full);
					if(r.remaining < straight)
						r.remaining = 0;
					r.canEnd = edge.safeAfter;
					break;
				}
				if(!edge.safeBefore || !r.canEnd || r.day + 1 >= DAYS)
					return false;
				r.remaining = allowance[++r.day];
			}
		}
		if((!r.remaining && !r.canEnd) || r.day > deadline[goal])
			return false;
		const double elapsed = static_cast<double>(today) / allowance[0] + r.day
			- static_cast<double>(r.remaining) / allowance[r.day];
		const double delay = std::max(0.0, elapsed - direct[goal]);
		// Economy can use two bundles collected during the same turn
		// regardless of which came first. Walking still consumes movement
		// for every subsequent objective and affects the final tie break.
		const double wait = byDay[goal] ? r.day : elapsed;
		r.score += value[goal] / (1 + wait) - continuationRate[goal] * delay;
		r.score += support[r.visited | (1u << goal)].value - support[r.visited].value;
		r.stops[r.length++] = goal;
		r.visited |= 1u << goal;
		return true;
	}
};

enum class OrderRule { SAME_STAND, SAME_SUFFIX, REORDER, FINISH, DEADLINES };

// Test if keeping the current order can do the same work by the same
// dates. Vary today's prefix alone or permute all remaining visits.
// With four visits and a fixed first choice this costs at most six trials.
inline Route keepOrder(const Problem & p, const Route & proposed, const std::array<int,LIMIT> & stand, OrderRule rule)
{
	if(proposed.length < 2 || proposed.stops[0] == 0)
		return {};
	std::array<int, LIMIT> due{};
	Route path = p.begin(), today;
	for(int i = 0; i < proposed.length; ++i)
	{
		const int stop = proposed.stops[i];
		if(!p.append(path, stop))
			return {};
		due[stop] = path.day;
		if(path.day == 0)
			today = path;
	}
	if(!p.legalEnd(path) || !(today.visited & 1u))
		return {};
	const bool whole = rule >= OrderRule::REORDER;
	const bool preserveToday = rule <= OrderRule::REORDER;
	const bool preserveFinish = rule != OrderRule::DEADLINES;
	auto sequence = proposed.stops;
	const auto end = sequence.begin() + (whole ? proposed.length : today.length);
	std::sort(sequence.begin(), end);
	do
	{
		Route trial = p.begin();
		for(int i = 0; i < proposed.length; ++i)
		{
			const int stop = sequence[i];
			if(!p.append(trial, stop) || trial.day > due[stop])
				break;
			// A later visit may move into today. Check the budget again
			// for every such visit, even if the original prefix has ended.
			if(preserveToday && (trial.length == today.length || (whole && !trial.day && trial.length > today.length))
				&& (trial.remaining < today.remaining
					|| (rule == OrderRule::SAME_STAND && stand[stop] != stand[today.last()])))
				break;
			if(trial.length == proposed.length && p.legalEnd(trial)
				&& (!preserveFinish || trial.day < path.day || trial.remaining >= path.remaining))
				return trial;
		}
	}
	while(std::next_permutation(sequence.begin() + 1, end));
	return {};
}

inline bool better(const Route & a, const Route & b)
{
	if(a.score != b.score)
		return a.score > b.score;
	if(a.day != b.day)
		return a.day < b.day;
	if(a.remaining != b.remaining)
		return a.remaining > b.remaining;
	return a.stops < b.stops;
}

struct Results
{
	Route exact;
	Route original; // best continuation with the old first choice
	Route beam;
	Route insertion;
	Route sample;
	std::array<Route, LIMIT> startingWith;
};

inline void keep(Route & best, const Route & candidate)
{
	if(better(candidate, best))
		best = candidate;
}

inline void enumerate(const Problem & p, const Route & parent, Results & result)
{
	if(parent.length >= DEPTH || (parent.length && p.terminal[parent.last()]))
		return;
	for(int i = 0; i < p.size; ++i)
	{
		Route next = parent;
		if(!p.append(next, i))
			continue;
		if(p.legalEnd(next))
		{
			keep(result.exact, next);
			keep(result.startingWith[next.stops[0]], next);
			if(next.stops[0] == 0)
				keep(result.original, next);
		}
		enumerate(p, next, result);
	}
}

// A switching margin is a cost of changing course. Applying it again to
// the same pickup after every step would penalize staying on the route.
inline bool continueTrip(const Results & result, int candidate, bool allowNear)
{
	if(candidate <= 0 || candidate >= LIMIT || !result.exact.length)
		return false;
	const auto & prior = result.startingWith[candidate];
	if(!prior.length)
		return false;
	return result.exact.stops[0] == candidate || (allowNear && prior.score > 0
		&& prior.score * 1.02 >= result.exact.score);
}

inline Results solve(const Problem & p)
{
	Results result;
	enumerate(p, p.begin(), result);
	// The heuristic methods can retain the original one- or two-stop plan.
	Route base = p.begin();
	if(p.append(base, 0) && (p.legalEnd(base) || (p.append(base, 1) && p.legalEnd(base))))
		result.beam = result.insertion = result.sample = base;

	std::vector<Route> frontier{p.begin()};
	for(int level = 0; level < DEPTH && !frontier.empty(); ++level)
	{
		std::vector<Route> next;
		for(const auto & parent : frontier)
			for(int i = 0; i < p.size; ++i)
			{
				Route child = parent;
				if(!p.append(child, i))
					continue;
				if(p.legalEnd(child))
					keep(result.beam, child);
				if(!p.terminal[i])
					next.push_back(child);
			}
		const size_t retain = std::min<size_t>(WIDTH, next.size());
		std::partial_sort(next.begin(), next.begin() + retain, next.end(), better);
		next.resize(retain);
		frontier.swap(next);
	}

	// Refine the strategic objective by inserting intermediate visits.
	while(result.insertion.length && result.insertion.length < DEPTH)
	{
		const Route parent = result.insertion;
		for(int i = 0; i < p.size; ++i)
			for(int slot = 0; slot <= parent.length; ++slot)
			{
				Route child = p.begin();
				for(int j = 0; j <= parent.length; ++j)
					if(!p.append(child, j == slot ? i : parent.stops[j - (j > slot)]))
						break;
				if(child.length == parent.length + 1 && p.legalEnd(child))
					keep(result.insertion, child);
			}
		if(result.insertion.length == parent.length)
			break;
	}

	// Stratify samples by first visit. Never touch the engine's generator.
	std::minstd_rand rng(127);
	for(int i = 0; i < p.size; ++i)
	{
		Route root = p.begin();
		if(!p.append(root, i))
			continue;
		for(int trial = 0; trial < 8; ++trial)
		{
			Route sample = root;
			std::array<int, LIMIT> bag{};
			for(int j = 0; j < p.size; ++j)
				bag[j] = j;
			for(int left = p.size; left > 0; --left)
			{
				if(p.legalEnd(sample))
					keep(result.sample, sample);
				if(sample.length == DEPTH || p.terminal[sample.last()])
					break;
				std::swap(bag[left - 1], bag[rng() % left]);
				Route child = sample;
				if(p.append(child, bag[left - 1]))
					sample = child;
			}
			if(p.legalEnd(sample))
				keep(result.sample, sample);
		}
	}
	return result;
}
}
