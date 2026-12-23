/*
 * GoblinPlan.h, part of VCMI engine - FairAI
 * License: GNU General Public License v2.0 or later
 */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include "GoblinWeights.h"

namespace FAI::GoblinPlan
{
struct Army
{
	double value = 0;
	bool goblins = false;
	bool orcs = false;
	bool birds = false;
	int wolfSpeed = 0;

	bool add(std::string_view kind, int count, double worth, int speed)
	{
		if(count <= 1)
			return false;
		if(!goblins && count >= 5 && (kind == "core:goblin" || kind == "core:hobgoblin"))
			goblins = true;
		else if(!wolfSpeed && (kind == "core:goblinWolfRider" || kind == "core:hobgoblinWolfRider"))
			wolfSpeed = speed;
		else if(!orcs && (kind == "core:orc" || kind == "core:orcChieftain"))
			orcs = true;
		else if(!birds && (kind == "core:roc" || kind == "core:thunderbird"))
			birds = true;
		else
			return false;
		value += worth * count;
		return true;
	}

	bool supported() const
	{
		return goblins && wolfSpeed > 0 && value >= 3000 && value <= 22000;
	}
};

struct Guard
{
	int lo, hi;
	double worth;
	int speed;
	bool shoots;
};

struct Decision
{
	int best = 0;
	std::array<double, 3> score{};
};

inline Decision evaluate(const Army & a, const Guard & g, const std::array<double, 3> & cost,
	const std::array<double, 3> & downside, int mode)
{
	Decision result;
	if(!a.supported() || g.lo < 1 || g.hi < g.lo)
		return result;
	const auto limit = [](double x) { return std::clamp(x, -1.5, 1.5); };
	const double size = limit(std::log2(a.value / 8000));
	const double orcs = a.orcs, birds = a.birds, shooter = g.shoots;
	const double speed = limit((g.speed - 6) / 3.0);
	const double pressure = limit(((0.5 * g.lo + 0.5 * g.hi) * g.worth / a.value - 0.5) * 4);
	const double fast = g.speed >= a.wolfSpeed;
	const std::array<double, 18> x{1, size, orcs, birds, shooter, speed, pressure, fast,
		orcs*shooter, birds*shooter, birds*fast, size*shooter, size*fast, size*pressure,
		shooter*pressure, orcs*fast, orcs*birds, fast*pressure};
	// Training used the logged forecast with five decimal places.
	const auto points = [](double v) { return std::round(v * 100000) / 1000; };
	const double offset = mode == 4 ? 1.5 : mode == 5 ? -1.5 : 0.;
	for(int n = 1; n <= 2; ++n)
	{
		double estimate = 0;
		for(size_t i = 0; i < x.size(); ++i)
			estimate += coefficients[n-1][i] * x[i];
		const double forecast = points(cost[n]) - points(cost[0]) + caution * points(downside[n]);
		result.score[n] = trust * estimate + (1 - trust) * forecast + margin + offset;
		if(result.score[n] < result.score[result.best])
			result.best = n;
	}
	return result;
}

inline int action(int mode, int simulated, int fitted)
{
	switch(mode)
	{
		case 2: return simulated;
		case 3:
		case 4:
		case 5: return fitted;
		case 6: return 2;
		case 7: return 1;
		default: return 0;
	}
}
}
