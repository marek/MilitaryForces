#ifndef __CG_PICKUPS_H__
#define __CG_PICKUPS_H__

// Health, ammunition and fuel on the map. They stand still on the ground and tilt with its slope.
// Drawing only: the server decides where a pickup is taken, from a box around its origin.
class Pickups
{
public:
	static float		yawTowards( const entityState_t& item, const Vec3& viewer );
	// sinceSpawned in msec
	static void			addToScene( const entityState_t& item, const Vec3& origin, float yaw, int sinceSpawned );
	// loads the shadow model <model>_shade
	static qhandle_t	registerShade( const char* model );
};

#endif
