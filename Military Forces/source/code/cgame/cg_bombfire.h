#ifndef __CG_BOMBFIRE_H__
#define __CG_BOMBFIRE_H__

#include "cg_struck.h"

// The fireball of a bomb and the black smoke column it leaves, which drifts with the wind.
// Everything is chosen when the bomb explodes. Each frame is then computed from the time since the explosion
class BombFire
{
public:
	static void		clear();
	static bool		light( int weapon, const Struck& struck );
	static void		addToScene();

	static constexpr int mostPuffs = 1700;		// max puffs drawn in one frame, for all bombs together
};

#endif
