#ifndef __CG_GUNBLAST_H__
#define __CG_GUNBLAST_H__

#include "../game/q_shared.h"
#include "../renderercommon/tr_types.h"

struct DrawInfo_GV_t;

// What happens around a tank when its main gun fires: dust blown off the ground, smoke in front of the gun
// and a shaking view when very near. Visual only. The rocking of the hull is in HullSway
class GunBlast
{
public:
	struct Barrel { Vec3 breech, muzzle; };		// back and front end, in the world

	static void		clear();
	static void		fired( int entity, const Vec3& place, float driving );
	static void		blow( int entity, int client, const DrawInfo_GV_t& drawn );
	static void		shake( refdef_t& view );
	static Barrel	barrelOf( const DrawInfo_GV_t& drawn );
};

#endif
