#ifndef CG_SPELLS_H
#define CG_SPELLS_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

// When atmospherics start and stop. Computed from the level time and the seed, so it is the same for all players
struct Spells
{
	float		every = 0.0f;		// seconds from one spell to the next, 0 = never stops
	float		lasts = 180.0f;		// average length of a spell in seconds
	float		peak = 0.3f;		// time of the strongest point, 0 = start of the spell, 1 = end
	float		varies = 0.5f;		// how much length, strongest point and strength vary at random, 0 to 1
	uint32_t	seed = 0;

	// reads the map keys <name>_every and <name>_lasts (in minutes), <name>_peak and <name>_varies
	static Spells of( const char *info, const char *name );

	float at( double seconds ) const
	{
		if( every <= 0.0f )
			return 1.0f;
		if( seconds <= 0.0 )
			return 0.0f;
		const double stretch = floor( seconds / every );
		const uint32_t which = seed + static_cast<uint32_t>( stretch ) * 0x9e3779b9u;
		const auto swing = [this, which]( uint32_t part ) { return varies * ( 2.0f * chance( which + part * 0x632be5abu ) - 1.0f ); };

		const float length = std::clamp( lasts * ( 1.0f + lengthSwing * swing( 1 ) ), std::min( shortest, mostOfStretch * every ), mostOfStretch * every );
		const float begins = ( every - length ) * 0.5f * ( 1.0f + swing( 2 ) );
		const float along = ( static_cast<float>( seconds - stretch * every ) - begins ) / length;
		if( along <= 0.0f || along >= 1.0f )
			return 0.0f;
		const float heaviest = std::clamp( peak + peakSwing * swing( 3 ), earliestPeak, 1.0f - earliestPeak );
		const float part = along < heaviest ? along / heaviest : ( 1.0f - along ) / ( 1.0f - heaviest );
		const float strength = 1.0f - weakest * 0.5f * ( varies + swing( 4 ) );
		return part * part * ( 3.0f - 2.0f * part ) * strength * ( 1.0f - waves * varies * wave( seconds ) );
	}

private:
	static constexpr float shortest = 20.0f;		// shortest spell in seconds
	static constexpr float mostOfStretch = 0.9f;	// longest spell as a fraction of "every", so that there is always a break between two
	static constexpr float lengthSwing = 0.6f, peakSwing = 0.35f;
	static constexpr float earliestPeak = 0.12f;			// earliest strongest point as a fraction of the spell, so that it always builds up first
	static constexpr float weakest = 0.6f;			// largest random reduction of a spell's strength, 0 to 1
	static constexpr float waves = 0.4f;			// largest reduction of the strength by the two waves below, 0 to 1
	static constexpr double slowWave = 31.0, quickWave = 13.0;	// seconds per wave

	static float chance( uint32_t n )
	{
		n = ( n ^ ( n >> 16 ) ) * 0x45d9f3bu;
		n = ( n ^ ( n >> 16 ) ) * 0x45d9f3bu;
		return ( ( n ^ ( n >> 16 ) ) & 0xffffff ) / static_cast<float>( 0x1000000 );
	}

	static float wave( double seconds )
	{
		constexpr double turn = 2.0 * std::numbers::pi;
		return static_cast<float>( 0.5 + 0.3 * sin( turn * seconds / slowWave ) + 0.2 * sin( turn * seconds / quickWave ) );
	}
};

#endif
