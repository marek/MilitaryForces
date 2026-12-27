#pragma once

#include "g_local.h"

// for WF_LEADS_TARGET missiles
namespace MissileGuidance
{
	bool leads( int weapon );
	Vec3 velocityOf( const GameEntity* target );
	// unit vector, empty = cannot hit
	std::optional<Vec3> launchDirection( const GameEntity* launcher, const Vec3& start, int weapon, const GameEntity* target );
	Vec3 courseTo( GameEntity* missile );
	// relative to the missile now, empty = still closing
	// apart: missile to target. moved: missile relative to target in the last step
	std::optional<Vec3> nearestPass( const Vec3& apart, const Vec3& moved );
}
