/*
 * Deployment.h, part of VCMI engine - FairAI
 * License: GNU General Public License v2.0 or later
 */
#pragma once

#include <iterator>
#include "GoblinPlan.h"
#include "DeploymentWeights.h"

namespace FAI::Deployment
{
// Order 1 puts riders in front of goblins. Order 2 reverses them.
// Preserve the same remaining positions as in the paired trials.
inline int priority(std::string_view kind, int count, int order)
{
	if(count == 1)
		return 4;
	if(kind == "core:goblinWolfRider" || kind == "core:hobgoblinWolfRider")
		return order == 2 ? 1 : 0;
	if(kind == "core:goblin" || kind == "core:hobgoblin")
		return order == 2 ? 0 : 1;
	if(kind == "core:orc" || kind == "core:orcChieftain")
		return 2;
	return 3;
}

struct Army : GoblinPlan::Army
{
	double wolfValue = 0, goblinValue = 0, wingValue = 0;
	bool raiders = false;

	bool add(std::string_view key, int count, double worth, int speed)
	{
		if(!GoblinPlan::Army::add(key, count, worth, speed))
			return false;
		switch(priority(key, count, 1))
		{
			case 0: wolfValue = count * worth; raiders = key == "core:hobgoblinWolfRider"; break;
			case 1: goblinValue = count * worth; break;
			case 3: wingValue = count * worth; break;
		}
		return true;
	}
};

struct Plan
{
	int best = -1;
	std::array<double, 6> score{};
};

inline Plan evaluate(const Army & a, const GoblinPlan::Guard & g, bool extraShot,
	const std::array<double, 6> & cost, const std::array<double, 6> & downside, int mode)
{
	Plan plan;
	if(mode < 8 || mode > 18 || !a.supported() || g.lo < 1 || g.hi < g.lo)
		return plan;
	const auto limit = [](double v) { return std::clamp(v, -1.5, 1.5); };
	const double size = limit(std::log2(a.value / 8000));
	const double orcs = a.orcs, birds = a.birds, shooter = g.shoots;
	const double speed = limit((g.speed - 6) / 3.0);
	const double pressure = limit(((0.5 * g.lo + 0.5 * g.hi) * g.worth / a.value - 0.5) * 4);
	const double fast = g.speed >= a.wolfSpeed;
	const double wolves = (a.wolfValue / a.value - .4) * 3;
	const double goblins = (a.goblinValue / a.value - .25) * 4;
	const double wings = a.wingValue / a.value * 2;
	const double gap = limit((a.wolfSpeed - g.speed) / 3.0);
	const double burst = g.shoots && extraShot;
	const double upgrade = a.raiders;
	const std::array<double, 30> x{1, size, orcs, birds, shooter, speed, pressure, fast,
		orcs*shooter, birds*shooter, birds*fast, size*shooter, size*fast, size*pressure,
		shooter*pressure, orcs*fast, orcs*birds, fast*pressure,
		wolves, goblins, wings, gap, burst, upgrade, wolves*shooter, wolves*speed,
		goblins*pressure, burst*wings, gap*pressure, upgrade*pressure};
	const auto points = [](double v) { return std::round(v * 100000) / 1000; };
	// A 1.5 point shift did not change any decision in twelve live
	// openings. Also test larger differences across the observed range.
	const double extraMargin = mode == 14 ? 3. : mode == 15 ? 5. : mode == 16 ? 7. : 0.;
	const double bias = margin + extraMargin + (mode == 10 ? 1.5 : mode == 11 ? -1.5 : 0.);
	const double mix = mode == 12 ? 0. : mode == 13 ? 1. : mode == 17 ? .5 : trust;
	plan.best = 0;
	for(int k = 1; k < 6; ++k)
	{
		double estimate = 0;
		for(size_t i = 0; i < std::size(coefficients[k-1]); ++i)
			estimate += coefficients[k-1][i] * x[i];
		const double forecast = points(cost[k]) - points(cost[0]) + caution * points(downside[k]);
		plan.score[k] = mix * estimate + (1 - mix) * forecast + (k % 3 ? bias : 0.);
		if(plan.score[k] < plan.score[plan.best])
			plan.best = k;
	}
	// Keep the number of screens, with riders always in the first position.
	if(mode == 18)
		plan.best %= 3;
	return plan;
}
}
