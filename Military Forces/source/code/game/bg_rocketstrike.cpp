#include "q_shared.h"
#include "../qcommon/qfiles.h"
#include "bg_public.h"
#include "bg_rocketstrike.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr float ARC_HEIGHT = 0.25f;			// height of the arc as a fraction of the distance, this gives a launch at 45 degrees
	constexpr float LEAST_ARC = 60.0f;			// units above the higher end of the path
	constexpr float BELOW_SKY = 0.85f;			// highest point as a fraction of the free height
	constexpr float SCATTER_LEAST = 100.0f;		// units
	constexpr float SCATTER_PER_UNIT = 0.03f;	// more units for each unit of distance
}

bool RocketStrike::aims( int weapon )
{
	return weapon > 0 && weapon < bg_numberOfWeapons && ( availableWeapons[weapon].flags & WF_AIMED_AT_GROUND );
}

RocketStrike::Aim RocketStrike::aimOf( int weapon, int vehicle, const vec3_t origin, const vec3_t angles, float turret, float gun, int skip, TraceFunc trace )
{
	Vec3 forward, right, up, level, along;
	AngleVectors( angles, forward, right, up );
	RotatePointAroundVector( level, up, forward, turret );
	CrossProduct( up, level, right );
	RotatePointAroundVector( along, right, level, gun );
	const vec3_t& offset = availableVehicles[vehicle].gunoffset;
	const Vec3 start = Vec3( origin ) + along * offset[0] + right * offset[1] + up * offset[2];
	const Vec3 end = start + along * availableWeapons[weapon].range;
	trace_t tr;
	trace( &tr, start, nullptr, nullptr, end, skip, MASK_SHOT|MASK_WATER, false );
	return { Vec3( tr.endpos ), along, tr.fraction < 1.0f && !( tr.surfaceFlags & SURF_NOIMPACT ) };
}

Vec3 RocketStrike::launchVelocity( const Vec3& from, const Vec3& to, int skip, TraceFunc trace )
{
	const float climb = to[2] - from[2];
	Vec3 flat = to - from;
	flat[2] = 0.0f;
	const float higherEnd = std::max( climb, 0.0f );
	const float wanted = higherEnd + std::max( flat.length() * ARC_HEIGHT, LEAST_ARC );
	trace_t tr;
	trace( &tr, from, nullptr, nullptr, from + Vec3( 0, 0, wanted / BELOW_SKY ), skip, MASK_SOLID, false );
	const float top = std::max( tr.fraction * wanted, higherEnd + LEAST_ARC );
	const float seconds = sqrtf( 2.0f * top / DEFAULT_GRAVITY ) + sqrtf( 2.0f * ( top - climb ) / DEFAULT_GRAVITY );
	Vec3 velocity = flat * ( 1.0f / seconds );
	velocity[2] = sqrtf( 2.0f * DEFAULT_GRAVITY * top );
	return velocity;
}

float RocketStrike::scatter( float distance )
{
	return SCATTER_LEAST + distance * SCATTER_PER_UNIT;
}
