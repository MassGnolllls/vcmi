/*
 * HexTables.h, part of VCMI engine - FairAI
 *
 * The battlefield as numbers and bits, for the simulator and the model of the guards.
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/BattleHexArray.h"
#include "../../../lib/battle/Unit.h"

#include <algorithm>
#include <bit>
#include <cassert>

namespace CAI::Combat
{

constexpr int FIELD_SIZE = GameConstants::BFIELD_SIZE;

/// The hexes of the field as bits, for flooding it in a few operations per step
struct Bits
{
	std::array<uint64_t, 3> w;

	void set(int h) { w[h >> 6] |= uint64_t{1} << (h & 63); }
	void reset(int h) { w[h >> 6] &= ~(uint64_t{1} << (h & 63)); }
	bool test(int h) const { return w[h >> 6] >> (h & 63) & 1; }
	bool none() const { return !(w[0] | w[1] | w[2]); }
	Bits operator|(const Bits & o) const { return {{w[0] | o.w[0], w[1] | o.w[1], w[2] | o.w[2]}}; }
	Bits operator&(const Bits & o) const { return {{w[0] & o.w[0], w[1] & o.w[1], w[2] & o.w[2]}}; }
	Bits without(const Bits & o) const { return {{w[0] & ~o.w[0], w[1] & ~o.w[1], w[2] & ~o.w[2]}}; }
	/// every hex moves n numbers up or down (0 < n < 64)
	Bits up(int n) const { return {{w[0] << n, (w[1] << n) | (w[0] >> (64 - n)), (w[2] << n) | (w[1] >> (64 - n))}}; }
	Bits down(int n) const { return {{(w[0] >> n) | (w[1] << (64 - n)), (w[1] >> n) | (w[2] << (64 - n)), w[2] >> n}}; }
	template<typename F> void each(F && f) const
	{
		for(int k = 0; k < 3; ++k)
			for(uint64_t left = w[k]; left; left &= left - 1)
				f(k * 64 + std::countr_zero(left));
	}
};

/// The battlefield as numbers: neighbours, distances and the second hex of a wide unit, taken once from the engine's
/// own functions. Half the time of a play-out went into asking for them again and again.
struct HexTables
{
	std::array<std::array<int16_t, 6>, FIELD_SIZE> next{};
	std::array<uint8_t, FIELD_SIZE> nextCount{};
	std::array<std::array<int16_t, FIELD_SIZE>, 2> tail{}; ///< [attacker, defender]: the second hex of a unit two hexes wide
	std::array<bool, FIELD_SIZE> available{};
	std::array<std::array<uint8_t, FIELD_SIZE>, FIELD_SIZE> distance{};
	/// the hexes around a unit: narrow, wide attacker, wide defender
	std::array<std::array<Bits, FIELD_SIZE>, 3> around{};
	/// where a unit stands to strike another one, for each of these three kinds [who strikes][who is struck][where that one stands]
	struct Places
	{
		std::array<uint8_t, 14> hex{};
		uint8_t count = 0;
		const uint8_t * begin() const { return hex.data(); }
		const uint8_t * end() const { return hex.data() + count; }
	};
	std::array<std::array<std::array<Places, FIELD_SIZE>, 3>, 3> strikeFrom{};
	static int kind(bool wide, BattleSide side) { return !wide ? 0 : side == BattleSide::DEFENDER ? 2 : 1; }
	static constexpr int FARTHEST = 24;
	std::array<std::array<Bits, FARTHEST + 1>, FIELD_SIZE> within{}; ///< the hexes up to so many steps away as the crow flies
	Bits availableBits{};
	std::array<Bits, 2> rows{}; ///< even rows, odd rows (their neighbours above and below are numbered differently)

	/// the hexes next to any of these (hexes that are not available may be among them)
	Bits spread(const Bits & from) const
	{
		const Bits even = from & rows[0];
		const Bits odd = from & rows[1];
		return from.up(1) | from.down(1) | even.down(17) | even.down(16) | even.up(18) | even.up(17) | odd.down(18) | odd.down(17) | odd.up(17) | odd.up(16);
	}

	HexTables()
	{
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			const BattleHex hex(h);
			for(int side = 0; side < 2; ++side)
			{
				tail[side][h] = -1;
				for(const auto & part : battle::Unit::getHexes(hex, true, side ? BattleSide::DEFENDER : BattleSide::ATTACKER))
					if(part.toInt() != h)
						tail[side][h] = static_cast<int16_t>(part.toInt());
			}
		}
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			const BattleHex hex(h);
			available[h] = hex.isAvailable();
			for(const auto & n : hex.getNeighbouringTiles())
				if(n.isValid())
					next[h][nextCount[h]++] = static_cast<int16_t>(n.toInt());
			for(int other = 0; other < FIELD_SIZE; ++other)
			{
				distance[h][other] = BattleHex::getDistance(hex, BattleHex(other));
				for(int steps = distance[h][other]; steps <= FARTHEST; ++steps)
					within[h][steps].set(other);
			}
			for(int kind = 0; kind < 3; ++kind)
				for(const auto & n : battle::Unit::getSurroundingHexes(hex, kind > 0, kind == 2 ? BattleSide::DEFENDER : BattleSide::ATTACKER))
					if(n.isValid())
						around[kind][h].set(n.toInt());
			for(int struck = 0; struck < 3; ++struck)
				for(const auto & n : battle::Unit::getSurroundingHexes(hex, struck > 0, struck == 2 ? BattleSide::DEFENDER : BattleSide::ATTACKER))
				{
					if(!n.isValid())
						continue;
					const int beside = n.toInt();
					addPlace(strikeFrom[0][struck][h], beside);
					// a wide one stands there with either of its hexes
					for(int side = 0; side < 2; ++side)
						for(const int head : {beside, n.getX() > 0 ? beside - 1 : -1, n.getX() < GameConstants::BFIELD_WIDTH - 1 ? beside + 1 : -1})
							if(head >= 0 && (around[struck][h].test(head) || (tail[side][head] >= 0 && around[struck][h].test(tail[side][head]))))
								addPlace(strikeFrom[1 + side][struck][h], head);
				}
		}
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			if(available[h])
				availableBits.set(h);
			rows[(h / GameConstants::BFIELD_WIDTH) % 2].set(h);
		}
#ifndef NDEBUG
		// flooding by bits relies on the engine's numbering
		for(int h = 0; h < FIELD_SIZE; ++h)
		{
			Bits one{};
			one.set(h);
			Bits listed{};
			for(int k = 0; k < nextCount[h]; ++k)
				listed.set(next[h][k]);
			assert(!available[h] || ((spread(one) & availableBits).w == (listed & availableBits).w && tail[0][h] == h - 1 && tail[1][h] == h + 1));
		}
#endif
	}

private:
	static void addPlace(Places & places, int hex)
	{
		if(std::find(places.begin(), places.end(), hex) == places.end())
			places.hex[places.count++] = static_cast<uint8_t>(hex);
	}
};

inline const HexTables & hexes()
{
	static const HexTables tables;
	return tables;
}

}
