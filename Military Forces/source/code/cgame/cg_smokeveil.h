#ifndef __CG_SMOKEVEIL_H__
#define __CG_SMOKEVEIL_H__

#include "../game/q_shared.h"

// dims lights by the atmospherics / particles in front
class SmokeVeil
{
public:
	static void		clear();
	static void		add( const Vec3& at, float radius, float alpha );	// alpha 0 to 1
	// 0 = hidden, 1 = clear
	static float	letsThrough( const Vec3& place );
};

#endif
