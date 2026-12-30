/*
 * BuildPlan.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

/// Claude AI (26.12.2026): the build orders of all our towns as one problem.
///
/// The rules this replaces scored one building at a time by what it brings over some weeks and what it costs. They
/// could not see that wood and ore, not gold, hold a realm back in weeks three to six, nor that the walls want to
/// stand the day before the creatures grow. In games without an opponent 30,000 to 57,000 gold lay idle from day 28
/// on while the second and third town spent their first two weeks on the way to a City Hall.
/// Here the coming weeks are played through in numbers - income, growth, one building a day and town, the troops the
/// gold left over buys - for thousands of build orders; the best one says what is built today and what is kept back.
/// Everything comes from the game's data, for any faction. No game access: the caller fills in the state, so the
/// same code runs in the laboratory (lab/plan3.cpp).
namespace CAI
{
namespace plan
{

constexpr int RESOURCES = 7; ///< wood, mercury, ore, sulfur, crystal, gems, gold - the order of the game
constexpr int GOLD = 6;
constexpr int LEVELS = 8;
constexpr int MAX_DAYS = 56;
using Res = std::array<float, RESOURCES>;

struct Building
{
	int id = 0;
	std::string name;
	Res cost{};
	uint64_t needs = 0;    ///< bits of the buildings that must stand first
	Res income{};          ///< what it adds a day (a hall: beyond the one it replaces)
	int level = -1;        ///< a dwelling: the creature level, from 0
	int grade = 0;         ///< a dwelling: 0 plain, 1 upgraded
	int walls = 0;         ///< 2 Citadel, 3 Castle
	int hordeLevel = -1;   ///< a building that adds to the growth of one level ...
	float horde = 0;       ///< ... by this much a week
	bool capitol = false;  ///< one in the whole realm
	bool market = false;   ///< a place that trades resources: the more of them, the better the rates
	float extra = 0;       ///< what it is worth besides, in army value, from the day it stands

	/// does it add to growth or income (or stand in the way of what does)?
	bool counts() const
	{
		return level >= 0 || walls > 0 || hordeLevel >= 0 || capitol || market
			|| std::any_of(income.begin(), income.end(), [](float x) { return x > 0; });
	}
};

struct Kind
{
	float value = 0; ///< army value of one creature
	Res cost{};
};

struct Faction
{
	std::vector<Building> buildings; ///< at most 64
	std::array<std::array<Kind, 2>, LEVELS> kinds{};
	std::array<float, LEVELS> growth{}; ///< a week, without walls
};

struct Town
{
	int faction = 0;
	uint64_t built = 0;
	uint64_t closed = 0;                ///< cannot be built here (forbidden, refused by the server, by itself)
	std::array<float, LEVELS> flat{};   ///< growth from elsewhere (dwellings on the map, artifacts), as long as the dwelling stands
	std::array<float, LEVELS> pool{};   ///< waiting to be bought
	bool mayBuild = true;               ///< no building yet today
};

struct State
{
	int day = 1;                        ///< the day of the game, from 1
	Res have{};
	Res income{};                       ///< a day, without what our towns' halls and silos bring: mines, artifacts
	Res finds{};                        ///< a day, expected from the map
	Res later{};                        ///< a day, from laterDay on: mines we do not hold yet but count on
	int laterDay = 0;
	int fadeDay = 28;                   ///< after this day of the game the map gives half of `finds`
	Res findsLater{};                   ///< a day, from findsDay on instead of `finds`: a small map is picked clean in a week
	int findsDay = 1000;
	std::vector<float> guards;          ///< the army value the guards around our towns ask for, rising: `finds` come in full once half of them can be beaten ...
	float findLeast = 1;                ///< ... and at this share while none can
	std::vector<Town> towns;
	std::vector<std::array<float, LEVELS>> plain; ///< by faction: creatures of the plain kind we already have
	double army = 0;                    ///< army value of all our troops today
};

struct Order
{
	std::vector<std::vector<uint8_t>> items; ///< by town: indices into the faction's buildings, best first
	std::vector<uint64_t> hold;              ///< by town: buildings whose price is kept back until they are paid
	std::vector<uint64_t> buy;               ///< by town: buildings for which gold may buy the wood, ore ... that is missing
	std::vector<uint8_t> towns;              ///< which town chooses first
	std::vector<uint8_t> wait;               ///< (warPlan) by town: so many days nothing is built there, the gold goes into troops
	std::array<uint8_t, GOLD> keep{{255, 255, 255, 255, 255, 255}}; ///< (planSell) units of each resource that are not sold; 255: none of it is
};

struct Step
{
	std::vector<int> build;  ///< by town: index of the building that goes up today, -1 none
	Res held{};              ///< kept back at the end of the day
	Res bought{};            ///< to be bought on the market for today's buildings
	Res sold{};              ///< (planSell) to be sold today for the gold that troops or a building lack
};

struct Outcome
{
	double score = 0;
	std::array<float, MAX_DAYS> army{};
	std::array<float, MAX_DAYS> gold{};
	Step today;
	std::vector<std::vector<std::pair<int, int>>> log; ///< by town: (days from now, building) - only when asked for
};

class Planner
{
public:
	static constexpr int SPELL = 2000; ///< length of one short search
	std::vector<Faction> factions;
	State state;
	Res price{250, 500, 250, 500, 500, 500, 1}; ///< what the market reckons a unit is worth, in gold
	int days = 35;
	double endWeight = 7;     ///< what the last day and the growth after it count, in days
	double firstWeight = 0;   ///< (planLeave) what the army of today counts beyond its day, in days
	int ripeDay = 21;         ///< a day of the game before this one counts less: day / ripeDay
	double fade = 0;          ///< (warFade) >0: a day counts less the farther ahead it lies, 1/e after so many days
	double least = 8000;      ///< army value below which a day is measured against this instead of the first order's army
	double upgradeRate = 0.2; ///< share of the plain creatures that pass an upgraded dwelling a day
	bool mayWait = false;     ///< (warPlan) an order may also leave a day without a building, for the troops that wait
	bool maySell = false;     ///< (planSell) wood, ore and the rest beyond what the order keeps are sold when gold is all that troops or a building lack
	double heatFrom = 3.0;    ///< the search accepts a worse order the more easily the hotter it is: from this ...
	double heatTo = 0.02;     ///< ... to this, in points of the score

	/// the goals in their order, each with what it still needs before it
	std::vector<uint8_t> withNeeds(size_t t, const std::vector<uint8_t> & goals) const
	{
		const Town & town = state.towns[t];
		const auto & all = factions[town.faction].buildings;
		std::vector<uint8_t> order;
		uint64_t seen = town.built | town.closed;
		std::vector<uint8_t> open;
		for(uint8_t goal : goals)
		{
			open.assign(1, goal);
			int guard = 0;
			while(!open.empty() && ++guard < 512)
			{
				const uint8_t b = open.back();
				if(b >= all.size() || (seen & (1ull << b)))
				{
					open.pop_back();
					continue;
				}
				bool ready = true;
				for(size_t n = 0; n < all.size(); ++n)
					if((all[b].needs & (1ull << n)) && !(seen & (1ull << n)))
					{
						open.push_back(static_cast<uint8_t>(n));
						ready = false;
						break;
					}
				if(ready)
				{
					order.push_back(b);
					seen |= 1ull << b;
					open.pop_back();
				}
			}
		}
		return order;
	}

	/// buildings already standing or impossible are left out, the rest in an order that respects what each one needs
	void tidy(Order & order) const
	{
		const size_t n = state.towns.size();
		order.items.resize(n);
		order.hold.resize(n, 0);
		order.buy.resize(n, 0);
		order.wait.resize(n, 0);
		if(order.towns.size() != n)
		{
			order.towns.resize(n);
			for(size_t i = 0; i < n; ++i)
				order.towns[i] = static_cast<uint8_t>(i);
		}
		for(size_t t = 0; t < n; ++t)
		{
			const Town & town = state.towns[t];
			const auto & all = factions[town.faction].buildings;
			std::vector<uint8_t> left;
			uint64_t seen = 0;
			for(uint8_t b : order.items[t])
			{
				const uint64_t bit = 1ull << b;
				if(b < all.size() && !(town.built & bit) && !(town.closed & bit) && !(seen & bit))
				{
					left.push_back(b);
					seen |= bit;
				}
			}
			for(size_t b = 0; b < all.size(); ++b)
			{
				const uint64_t bit = 1ull << b;
				if(!(town.built & bit) && !(town.closed & bit) && !(seen & bit))
					left.push_back(static_cast<uint8_t>(b));
			}
			sortByNeeds(left, all, town.built);
			order.items[t] = std::move(left);
		}
	}

	/// how much of the finds an army of this value gets at: the guards around our towns keep the rest
	float openShare(double army) const
	{
		if(state.guards.empty())
			return 1.0f;
		const auto beaten = std::upper_bound(state.guards.begin(), state.guards.end(), static_cast<float>(army)) - state.guards.begin();
		return state.findLeast + (1.0f - state.findLeast) * std::min(1.0f, static_cast<float>(beaten) / (0.5f * static_cast<float>(state.guards.size())));
	}

	Outcome run(const Order & order, bool keepLog = false) const
	{
		Outcome out;
		const size_t n = state.towns.size();
		out.today.build.assign(n, -1);
		if(keepLog)
			out.log.resize(n);
		Res have = state.have;
		std::array<uint64_t, 16> built{};
		std::array<std::array<float, LEVELS>, 16> pool{};
		std::array<int, 16> walls{};
		Res halls{};
		bool capitol = false;
		int markets = 0;
		const size_t towns = std::min<size_t>(n, 16);
		for(size_t t = 0; t < towns; ++t)
		{
			const Town & town = state.towns[t];
			const auto & all = factions[town.faction].buildings;
			built[t] = town.built;
			pool[t] = town.pool;
			for(size_t b = 0; b < all.size(); ++b)
				if(town.built & (1ull << b))
				{
					walls[t] = std::max(walls[t], all[b].walls);
					capitol = capitol || all[b].capitol;
					markets += all[b].market ? 1 : 0;
					for(int r = 0; r < RESOURCES; ++r)
						halls[r] += all[b].income[r];
				}
		}
		std::array<std::array<float, LEVELS>, 8> plain{};
		for(size_t f = 0; f < std::min<size_t>(state.plain.size(), 8); ++f)
			plain[f] = state.plain[f];
		double army = state.army;
		const int horizon = std::min(days, MAX_DAYS);
		double lastGrowth = 0;
		for(int d = 0; d < horizon; ++d)
		{
			const int day = state.day + d;
			if(d > 0)
			{
				const float fade = (day <= state.fadeDay ? 1.0f : 0.5f) * openShare(army);
				const Res & finds = day >= state.findsDay ? state.findsLater : state.finds;
				for(int r = 0; r < RESOURCES; ++r)
					have[r] += halls[r] + state.income[r] + finds[r] * fade + (day >= state.laterDay ? state.later[r] : 0.0f);
				if(day % 7 == 1)
					for(size_t t = 0; t < towns; ++t)
						grow(t, built[t], walls[t], pool[t]);
			}
			// ---- (planSell) the market takes what the order does not keep
			Res held{};
			auto sell = [&](double wanted, const Res * cost, bool all)
			{
				if(!maySell || markets <= 0 || wanted <= 0)
					return 0.0;
				const double rate = std::min(0.05 * (markets + 1), 0.5);
				auto spare = [&](int r)
				{
					if(order.keep[r] == 255)
						return 0.0;
					return std::floor(std::max(0.0, static_cast<double>(have[r]) - held[r] - order.keep[r] - (cost ? (*cost)[r] : 0.0f)));
				};
				if(all)
				{
					double sum = 0;
					for(int r = 0; r < GOLD; ++r)
						sum += spare(r) * price[r] * rate;
					if(sum < wanted)
						return 0.0;
				}
				double got = 0;
				static const std::array<int, 6> turn{{1, 3, 5, 4, 2, 0}}; // the rare ones first, wood last
				for(int r : turn)
				{
					const double units = std::min(spare(r), std::ceil((wanted - got) / (price[r] * rate)));
					if(units <= 0)
						continue;
					have[r] -= static_cast<float>(units);
					got += units * price[r] * rate;
					if(d == 0)
						out.today.sold[r] += static_cast<float>(units);
					if(got >= wanted)
						break;
				}
				have[GOLD] += static_cast<float>(got);
				return got;
			};
			// ---- buildings
			for(size_t k = 0; k < towns; ++k)
			{
				const size_t t = order.towns[k];
				if(d == 0 && !state.towns[t].mayBuild)
					continue;
				if(t < order.wait.size() && d < order.wait[t])
					continue;
				const auto & all = factions[state.towns[t].faction].buildings;
				for(uint8_t b : order.items[t])
				{
					const uint64_t bit = 1ull << b;
					const Building & building = all[b];
					if((built[t] & bit) || (building.needs & built[t]) != building.needs || (building.capitol && capitol))
						continue;
					bool rest = true;
					for(int r = 0; r < GOLD; ++r)
						if(building.cost[r] > 0 && have[r] - held[r] < building.cost[r])
						{
							rest = false;
							break;
						}
					// what the market asks for the rest that is missing
					double trade = 0;
					if(!rest && markets > 0 && (order.buy[t] & bit))
					{
						const double rate = std::min(0.05 * (markets + 1), 0.5);
						for(int r = 0; r < GOLD; ++r)
							if(const float lack = building.cost[r] - std::max(0.0f, have[r] - held[r]); building.cost[r] > 0 && lack > 0)
								trade += std::ceil(lack) * price[r] / rate;
					}
					if(maySell && rest && trade <= 0)
						if(const double lack = building.cost[GOLD] - (have[GOLD] - held[GOLD]); lack > 0)
							sell(lack, &building.cost, true);
					if((rest || trade > 0) && have[GOLD] - held[GOLD] >= building.cost[GOLD] + trade)
					{
						if(trade > 0)
						{
							for(int r = 0; r < GOLD; ++r)
								if(const float lack = building.cost[r] - std::max(0.0f, have[r] - held[r]); building.cost[r] > 0 && lack > 0)
								{
									have[r] += std::ceil(lack);
									if(d == 0)
										out.today.bought[r] += std::ceil(lack);
								}
							have[GOLD] -= static_cast<float>(trade);
						}
						built[t] |= bit;
						for(int r = 0; r < RESOURCES; ++r)
						{
							have[r] -= building.cost[r];
							halls[r] += building.income[r];
						}
						walls[t] = std::max(walls[t], building.walls);
						capitol = capitol || building.capitol;
						markets += building.market ? 1 : 0;
						if(building.level >= 0 && building.grade == 0)
							pool[t][building.level] += factions[state.towns[t].faction].growth[building.level];
						army += building.extra;
						if(d == 0)
							out.today.build[t] = b;
						if(keepLog)
							out.log[t].emplace_back(d, b);
						break;
					}
					if(order.hold[t] & bit)
					{
						// kept back: wood, ore and the rest from now on, the gold once it is all that is missing
						for(int r = 0; r < GOLD; ++r)
							held[r] += building.cost[r];
						if(rest || trade > 0)
							held[GOLD] += building.cost[GOLD] + static_cast<float>(trade);
					}
				}
			}
			if(d == 0)
				out.today.held = held;
			// ---- troops: the most army for the gold first
			if(maySell && markets > 0)
				sell(waiting(built, pool, towns) - (have[GOLD] - held[GOLD]), nullptr, false);
			double free = have[GOLD] - held[GOLD];
			if(free > 0)
				army += recruit(have, held, free, built, pool, towns);
			// ---- the plain creatures we have pass an upgraded dwelling by and by
			for(size_t f = 0; f < std::min<size_t>(factions.size(), 8); ++f)
			{
				uint64_t any = 0;
				for(size_t t = 0; t < towns; ++t)
					if(static_cast<size_t>(state.towns[t].faction) == f)
						any |= built[t];
				if(!any)
					continue;
				for(int l = 0; l < LEVELS; ++l)
				{
					if(plain[f][l] <= 0 || upgradeBit[f][l] == 0 || !(any & upgradeBit[f][l]))
						continue;
					const Kind & a = factions[f].kinds[l][0];
					const Kind & b = factions[f].kinds[l][1];
					const double price = b.cost[GOLD] - a.cost[GOLD];
					double count = std::min<double>(plain[f][l], plain[f][l] * upgradeRate + 0.5);
					if(price > 0)
						count = std::min(count, std::max(0.0, static_cast<double>(have[GOLD] - held[GOLD])) / price);
					for(int r = 0; r < GOLD; ++r)
						if(const double c = b.cost[r] - a.cost[r]; c > 0)
							count = std::min(count, std::max(0.0, static_cast<double>(have[r] - held[r])) / c);
					if(count <= 0)
						continue;
					plain[f][l] -= static_cast<float>(count);
					for(int r = 0; r < RESOURCES; ++r)
						have[r] -= static_cast<float>(count * std::max(0.0f, b.cost[r] - a.cost[r]));
					army += count * (b.value - a.value);
				}
			}
			out.army[d] = static_cast<float>(army);
			out.gold[d] = have[GOLD];
			if(d == horizon - 1)
			{
				// what grows after the last day, as far as the income of a week pays for it
				double value = 0;
				double price = 0;
				for(size_t t = 0; t < towns; ++t)
				{
					std::array<float, LEVELS> more{};
					grow(t, built[t], walls[t], more);
					const Faction & faction = factions[state.towns[t].faction];
					for(int l = 0; l < LEVELS; ++l)
						if(more[l] > 0)
						{
							const Kind & kind = faction.kinds[l][upgradeBit[state.towns[t].faction][l] && (built[t] & upgradeBit[state.towns[t].faction][l]) ? 1 : 0];
							value += more[l] * kind.value;
							price += more[l] * kind.cost[GOLD];
						}
				}
				const double week = 7.0 * (halls[GOLD] + state.income[GOLD] + state.later[GOLD]) + have[GOLD];
				lastGrowth = price > 0 ? value * std::min(1.0, week / price) : 0.0;
			}
		}
		out.score = 0;
		for(int d = 0; d < horizon; ++d)
			out.score += weight(d) * out.army[d] / reference[d];
		out.score += firstWeight * out.army[0] / reference[0];
		out.score += endWeight * (out.army[horizon - 1] + lastGrowth) / referenceEnd;
		lastEnd = out.army[horizon - 1] + lastGrowth;
		return out;
	}

	/// looks for a better order from the best of the starts; tries: orders played through
	Order search(std::vector<Order> starts, int tries, uint32_t seed)
	{
		prepare();
		Order best;
		double bestScore = -1;
		for(auto & start : starts)
			tidy(start);
		if(starts.empty())
			return best;
		reference.fill(1.0f);
		referenceEnd = 1;
		{
			// what the first start leads to is the measure: every day counts the same, as a share of it
			const Outcome base = run(starts.front());
			for(int d = 0; d < MAX_DAYS; ++d)
				reference[d] = static_cast<float>(std::max<double>(least, base.army[d]));
			referenceEnd = std::max(least, lastEnd);
		}
		std::vector<std::pair<double, size_t>> rank;
		for(size_t i = 0; i < starts.size(); ++i)
			rank.emplace_back(-run(starts[i]).score, i);
		std::sort(rank.begin(), rank.end());
		std::mt19937 rng(seed);
		best = starts[rank.front().second];
		bestScore = -rank.front().first;
		if(tries > 2 * SPELL)
		{
			// many short searches from every start, hot at first, then the best of them is polished: the orders
			// form valleys (income first, troops first) that one long search does not leave
			const int spells = std::max(1, static_cast<int>(0.65 * tries / SPELL));
			std::vector<std::pair<double, Order>> found;
			for(int k = 0; k < spells; ++k)
			{
				Order current = starts[rank[k % rank.size()].second];
				double score = anneal(current, SPELL, heatFrom, heatTo, rng);
				found.emplace_back(score, std::move(current));
			}
			std::sort(found.begin(), found.end(), [](const auto & a, const auto & b) { return a.first > b.first; });
			const int rest = std::max(1, (tries - spells * SPELL) / 2);
			for(size_t k = 0; k < std::min<size_t>(2, found.size()); ++k)
			{
				const double score = anneal(found[k].second, rest, 0.3 * heatFrom, heatTo, rng);
				if(score > bestScore + 1e-9)
				{
					bestScore = score;
					best = found[k].second;
				}
			}
		}
		else
		{
			Order current = best;
			const double score = anneal(current, tries, 0.3 * heatFrom, heatTo, rng);
			if(score > bestScore + 1e-9)
			{
				bestScore = score;
				best = current;
			}
		}
		return best;
	}

	/// simulated annealing: order becomes the best one met, its score is returned
	double anneal(Order & order, int steps, double from, double to, std::mt19937 & rng) const
	{
		auto chance = [&rng]() { return static_cast<double>(rng() >> 8) / 16777216.0; };
		const size_t n = state.towns.size();
		Order current = order;
		double score = run(current).score;
		double bestScore = score;
		const double cooling = std::pow(to / from, 1.0 / std::max(1, steps));
		double heat = from;
		for(int i = 0; i < steps; ++i)
		{
			heat *= cooling;
			Order next = current;
			const size_t t = rng() % n;
			if(mayWait && t < next.wait.size() && rng() % 8 == 0)
			{
				next.wait[t] = static_cast<uint8_t>(rng() % 7);
				const double value = run(next).score;
				if(value >= score || std::exp((value - score) / heat) > chance())
				{
					current = std::move(next);
					score = value;
					if(score > bestScore + 1e-9)
					{
						bestScore = score;
						order = current;
					}
				}
				continue;
			}
			if(maySell && rng() % 12 == 0)
			{
				static const std::array<uint8_t, 8> levels{{0, 3, 5, 10, 15, 20, 30, 255}};
				next.keep[rng() % GOLD] = levels[rng() % levels.size()];
				const double value = run(next).score;
				if(value >= score || std::exp((value - score) / heat) > chance())
				{
					current = std::move(next);
					score = value;
					if(score > bestScore + 1e-9)
					{
						bestScore = score;
						order = current;
					}
				}
				continue;
			}
			auto & items = next.items[t];
			const uint32_t what = rng() % 16;
			if(what < 9 && items.size() > 1)
			{
				// (the front of the list decides the coming days: it is tried more often)
				const size_t span = rng() % 3 == 0 ? items.size() : std::min<size_t>(items.size(), 8);
				const size_t a = rng() % items.size();
				const size_t b = rng() % span;
				if(what < 2)
					std::swap(items[a], items[b]);
				else
				{
					const uint8_t moved = items[a];
					items.erase(items.begin() + a);
					items.insert(items.begin() + std::min(b, items.size()), moved);
					// a building that comes earlier often pays only with its price kept back, or with the market's help
					if(const uint32_t flags = rng() % 8; flags < 4)
					{
						const uint64_t bit = 1ull << moved;
						next.hold[t] = flags & 1 ? next.hold[t] | bit : next.hold[t] & ~bit;
						next.buy[t] = flags & 2 ? next.buy[t] | bit : next.buy[t] & ~bit;
					}
				}
				sortByNeeds(items, factions[state.towns[t].faction].buildings, state.towns[t].built);
			}
			else if(what < 12 && !items.empty())
				next.hold[t] ^= 1ull << items[rng() % std::min<size_t>(items.size(), 10)];
			else if(what < 15 && !items.empty())
				next.buy[t] ^= 1ull << items[rng() % std::min<size_t>(items.size(), 10)];
			else if(n > 1)
				std::swap(next.towns[rng() % n], next.towns[rng() % n]);
			else
				continue;
			const double value = run(next).score;
			if(value >= score || std::exp((value - score) / heat) > chance())
			{
				current = std::move(next);
				score = value;
				if(score > bestScore + 1e-9)
				{
					bestScore = score;
					order = current;
				}
			}
		}
		return bestScore;
	}

	/// what one unit more of a resource, had today, adds to the score of this order - in army value a day
	double worthOf(const Order & order, int resource, float amount)
	{
		const double base = run(order).score;
		state.have[resource] += amount;
		const double more = run(order).score;
		state.have[resource] -= amount;
		return (more - base) / amount;
	}

	/// the whole problem as numbers in a line, for the log and the laboratory (lab/plan4.cpp reads it with load)
	std::string save() const
	{
		std::ostringstream out;
		auto res = [&out](const Res & r) { for(float x : r) out << ' ' << x; };
		auto levels = [&out](const std::array<float, LEVELS> & r) { for(float x : r) out << ' ' << x; };
		out << days << ' ' << endWeight << ' ' << ripeDay << ' ' << least;
		res(price);
		out << ' ' << factions.size();
		for(const auto & f : factions)
		{
			out << ' ' << f.buildings.size();
			for(const auto & b : f.buildings)
			{
				std::string name = b.name;
				std::replace(name.begin(), name.end(), ' ', '_');
				out << ' ' << b.id << ' ' << (name.empty() ? "?" : name) << ' ' << b.needs << ' ' << b.level << ' ' << b.grade << ' ' << b.walls << ' ' << b.hordeLevel << ' '
					<< b.horde << ' ' << b.capitol << ' ' << b.market << ' ' << b.extra;
				res(b.cost);
				res(b.income);
			}
			for(const auto & k : f.kinds)
				for(const auto & kind : k)
				{
					out << ' ' << kind.value;
					res(kind.cost);
				}
			levels(f.growth);
		}
		out << ' ' << state.day << ' ' << state.army << ' ' << state.laterDay << ' ' << state.fadeDay;
		res(state.have);
		res(state.income);
		res(state.finds);
		res(state.later);
		out << ' ' << state.towns.size();
		for(const auto & t : state.towns)
		{
			out << ' ' << t.faction << ' ' << t.built << ' ' << t.closed << ' ' << t.mayBuild;
			levels(t.flat);
			levels(t.pool);
		}
		for(size_t f = 0; f < factions.size(); ++f)
			levels(f < state.plain.size() ? state.plain[f] : std::array<float, LEVELS>{});
		out << ' ' << state.findLeast << ' ' << state.guards.size();
		for(float x : state.guards)
			out << ' ' << x;
		out << ' ' << state.findsDay;
		res(state.findsLater);
		return out.str();
	}

	bool load(std::istream & in)
	{
		auto res = [&in](Res & r) { for(float & x : r) in >> x; };
		auto levels = [&in](std::array<float, LEVELS> & r) { for(float & x : r) in >> x; };
		size_t count = 0;
		if(!(in >> days >> endWeight >> ripeDay >> least))
			return false;
		res(price);
		in >> count;
		factions.assign(count, {});
		for(auto & f : factions)
		{
			in >> count;
			f.buildings.assign(count, {});
			for(auto & b : f.buildings)
			{
				in >> b.id >> b.name >> b.needs >> b.level >> b.grade >> b.walls >> b.hordeLevel >> b.horde >> b.capitol >> b.market >> b.extra;
				res(b.cost);
				res(b.income);
			}
			for(auto & k : f.kinds)
				for(auto & kind : k)
				{
					in >> kind.value;
					res(kind.cost);
				}
			levels(f.growth);
		}
		in >> state.day >> state.army >> state.laterDay >> state.fadeDay;
		res(state.have);
		res(state.income);
		res(state.finds);
		res(state.later);
		in >> count;
		state.towns.assign(count, {});
		for(auto & t : state.towns)
		{
			in >> t.faction >> t.built >> t.closed >> t.mayBuild;
			levels(t.flat);
			levels(t.pool);
		}
		state.plain.assign(factions.size(), {});
		for(auto & p : state.plain)
			levels(p);
		if(!in)
			return false;
		state.guards.clear();
		state.findLeast = 1;
		if(float least = 1; in >> least >> count) // (older dumps end before this)
		{
			state.findLeast = least;
			state.guards.assign(count, 0);
			for(float & x : state.guards)
				in >> x;
			state.findsDay = 1000;
			state.findsLater = {};
			if(int from = 0; in >> from) // (as do these)
			{
				state.findsDay = from;
				res(state.findsLater);
			}
		}
		return true;
	}

	void prepare()
	{
		upgradeBit.assign(factions.size(), {});
		for(size_t f = 0; f < factions.size(); ++f)
			for(size_t b = 0; b < factions[f].buildings.size(); ++b)
			{
				const Building & building = factions[f].buildings[b];
				if(building.level >= 0 && building.level < LEVELS && building.grade == 1)
					upgradeBit[f][building.level] = 1ull << b;
			}
		dwellingBit.assign(factions.size(), {});
		for(size_t f = 0; f < factions.size(); ++f)
			for(size_t b = 0; b < factions[f].buildings.size(); ++b)
			{
				const Building & building = factions[f].buildings[b];
				if(building.level >= 0 && building.level < LEVELS && building.grade == 0)
					dwellingBit[f][building.level] = 1ull << b;
			}
		// the kinds in the order of what a gold piece brings
		ranking.clear();
		for(size_t f = 0; f < factions.size(); ++f)
			for(int l = 0; l < LEVELS; ++l)
				for(int g = 0; g < 2; ++g)
				{
					const Kind & kind = factions[f].kinds[l][g];
					if(kind.value > 0 && kind.cost[GOLD] > 0)
						ranking.push_back({kind.value / kind.cost[GOLD], static_cast<int>(f), l, g});
				}
		std::sort(ranking.begin(), ranking.end(), [](const Ranked & a, const Ranked & b) { return a.ratio > b.ratio; });
	}

private:
	struct Ranked
	{
		float ratio;
		int faction;
		int level;
		int grade;
	};

	double weight(int d) const
	{
		return std::min(1.0, static_cast<double>(state.day + d) / std::max(1, ripeDay)) * (fade > 0 ? std::exp(-d / fade) : 1.0);
	}

	std::vector<std::array<uint64_t, LEVELS>> upgradeBit;
	std::vector<std::array<uint64_t, LEVELS>> dwellingBit;
	std::vector<Ranked> ranking;
	std::array<float, MAX_DAYS> reference{};
	double referenceEnd = 1;
	mutable double lastEnd = 0;

	static void sortByNeeds(std::vector<uint8_t> & items, const std::vector<Building> & all, uint64_t built)
	{
		// each building after what it needs, else in the order given
		bool fine = true;
		uint64_t have = built;
		for(uint8_t b : items)
		{
			if((all[b].needs & have) != all[b].needs)
			{
				fine = false;
				break;
			}
			have |= 1ull << b;
		}
		if(fine)
			return;
		std::vector<uint8_t> sorted;
		sorted.reserve(items.size());
		have = built;
		uint64_t done = 0;
		while(sorted.size() < items.size())
		{
			bool any = false;
			for(uint8_t b : items)
				if(!(done & (1ull << b)) && (all[b].needs & have) == all[b].needs)
				{
					sorted.push_back(b);
					have |= 1ull << b;
					done |= 1ull << b;
					any = true;
					break;
				}
			if(!any)
			{
				// what can never be built (its needs are closed here) stays at the end
				for(uint8_t b : items)
					if(!(done & (1ull << b)))
						sorted.push_back(b);
				break;
			}
		}
		items = std::move(sorted);
	}

	void grow(size_t t, uint64_t built, int walls, std::array<float, LEVELS> & pool) const
	{
		const Town & town = state.towns[t];
		const Faction & faction = factions[town.faction];
		const float factor = walls >= 3 ? 2.0f : walls == 2 ? 1.5f : 1.0f;
		for(int l = 0; l < LEVELS; ++l)
			if(dwellingBit[town.faction][l] & built)
				pool[l] += faction.growth[l] * factor + town.flat[l];
		for(size_t b = 0; b < faction.buildings.size(); ++b)
			if(faction.buildings[b].hordeLevel >= 0 && (built & (1ull << b)) && (dwellingBit[town.faction][faction.buildings[b].hordeLevel] & built))
				pool[faction.buildings[b].hordeLevel] += faction.buildings[b].horde;
	}

	/// (planSell) what the creatures for sale cost, in gold
	double waiting(const std::array<uint64_t, 16> & built, const std::array<std::array<float, LEVELS>, 16> & pool, size_t towns) const
	{
		double cost = 0;
		for(size_t t = 0; t < towns; ++t)
		{
			const int f = state.towns[t].faction;
			for(int l = 0; l < LEVELS; ++l)
				if(pool[t][l] > 0.01f)
					cost += pool[t][l] * factions[f].kinds[l][upgradeBit[f][l] && (built[t] & upgradeBit[f][l]) ? 1 : 0].cost[GOLD];
		}
		return cost;
	}

	double recruit(Res & have, const Res & held, double free, const std::array<uint64_t, 16> & built, std::array<std::array<float, LEVELS>, 16> & pool, size_t towns) const
	{
		double gained = 0;
		for(const Ranked & r : ranking)
		{
			for(size_t t = 0; t < towns; ++t)
			{
				if(state.towns[t].faction != r.faction || pool[t][r.level] <= 0.01f)
					continue;
				const bool upgraded = upgradeBit[r.faction][r.level] && (built[t] & upgradeBit[r.faction][r.level]);
				if(upgraded != (r.grade == 1))
					continue;
				const Kind & kind = factions[r.faction].kinds[r.level][r.grade];
				double count = std::min<double>(pool[t][r.level], free / kind.cost[GOLD]);
				for(int k = 0; k < GOLD; ++k)
					if(kind.cost[k] > 0)
						count = std::min(count, std::max(0.0, static_cast<double>(have[k] - held[k])) / kind.cost[k]);
				if(count <= 0)
					continue;
				pool[t][r.level] -= static_cast<float>(count);
				for(int k = 0; k < RESOURCES; ++k)
					have[k] -= static_cast<float>(count * kind.cost[k]);
				free -= count * kind.cost[GOLD];
				gained += count * kind.value;
				if(free < 1)
					return gained;
			}
		}
		return gained;
	}
};

}
}
