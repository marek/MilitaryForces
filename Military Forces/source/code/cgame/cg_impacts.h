#ifndef __CG_IMPACTS_H__
#define __CG_IMPACTS_H__

#include "cg_struck.h"

// Dust, debris and spray where a bullet, shell, rocket or bomb hits. Depends on the ground and on the weapon
class Impacts
{
public:
	static void		clear();
	static void		fired( int weapon, const Vec3& place );
	static void		follow( const entityState_t& flying, const Vec3& place );
	static Struck	strike( const entityState_t& flown, const Vec3& place, const Vec3& normal, bool hitClient );
};

#endif
