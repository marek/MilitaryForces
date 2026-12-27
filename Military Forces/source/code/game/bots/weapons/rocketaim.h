#ifndef __BOT_ROCKETAIM_H__
#define __BOT_ROCKETAIM_H__

#include "../core/mind.h"

// rockets fly along the nose, the whole aircraft is aimed
struct RocketAim
{
	static bool ready( const Bots::Mind& c );
	static Vec3 anglesFor( const GameEntity* ent, int weapon, const GameEntity* target );
	static bool onTarget( const GameEntity* ent, int weapon, const GameEntity* target, float sloppy );
};

#endif
