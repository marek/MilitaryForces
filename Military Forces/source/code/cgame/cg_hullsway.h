#ifndef __CG_HULLSWAY_H__
#define __CG_HULLSWAY_H__

#include "../game/q_shared.h"

struct DrawInfo_GV_t;

// visual only
class HullSway
{
public:
	static void		clear();
	static void		follow( const entityState_t& state, int vehicle, Vec3& angles );
	// degrees
	static void		kick( const entityState_t& state, int vehicle, float turret, float gun );
	static void		aimBarrel( const entityState_t& state, const vec3_t levelAxis[3], DrawInfo_GV_t& drawn );
	// 0 = parked, 1 = fast
	static float	driving( const entityState_t& state, int vehicle );
};

#endif
