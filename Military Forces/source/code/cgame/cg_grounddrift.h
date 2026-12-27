#ifndef CG_GROUNDDRIFT_H
#define CG_GROUNDDRIFT_H

#include "cg_airborne.h"

// Gusts that blow loose snow or sand along the ground in winding streams. They have their own timing and also
// occur when no snow falls and no dust storm blows. A snowfall or a dust storm makes them heavier
class GroundDrift
{
public:
	static void load();
	static void configure( const char *info );
	static bool any();
	// falling: strength of the snowfall or dust storm at the moment, 0 to 1
	static void addToScene( const Airborne::View& view, float seconds, float shown, bool heaviest, float falling );
	static bool isOf( const char *weather );
};

#endif
