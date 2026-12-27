#ifndef __CG_WATERSPRAY_H__
#define __CG_WATERSPRAY_H__

#include "../game/q_shared.h"

struct VehicleMotion;

// client side only
class WaterSpray
{
public:
	static void clear();
	static void bow( const VehicleMotion& motion );
	static void skim( const VehicleMotion& motion );
	static void watch( const VehicleMotion& motion );
	static void wrecked( const entityState_t& entity, const Vec3& place );
	static void fragment( qhandle_t model, const Vec3& from, const Vec3& to, const Vec3& velocity );
};

#endif
