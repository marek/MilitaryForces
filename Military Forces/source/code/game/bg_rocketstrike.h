#pragma once

#include "q_shared.h"

// Rockets of a launcher vehicle: they go up in a high arc and land where the gun points.
// Movement, server and clients must use the same functions, or the reticle does not match the shot
namespace RocketStrike
{
	using TraceFunc = void ( * )( trace_t*, const vec3_t, const vec3_t, const vec3_t, const vec3_t, int, int, bool );

	inline constexpr float LAUNCHER_RAISED = 45.0f;		// degrees, the launcher is drawn at this angle while the rockets are selected

	struct Aim
	{
		Vec3	point;
		Vec3	forward;		// where the gun points
		bool	inRange;
	};

	bool aims( int weapon );
	// vehicle: index of the vehicle, turret and gun: its angles, skip: entity number of the shooter
	Aim aimOf( int weapon, int vehicle, const vec3_t origin, const vec3_t angles, float turret, float gun, int skip, TraceFunc trace );
	// returns the velocity of a rocket that flies under gravity from one point to the other
	Vec3 launchVelocity( const Vec3& from, const Vec3& to, int skip, TraceFunc trace );
	// how far from the aim point a rocket may land, in units
	float scatter( float distance );
}
