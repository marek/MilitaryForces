#ifndef __CG_WINGLIGHTS_H__
#define __CG_WINGLIGHTS_H__

#include "cg_vehiclefx.h"

// Navigation lights of aircraft on dark maps: red on the left wing, green on the right, white at the tail.
// Post-war aircraft also have a flashing red beacon. The lamps do not light up anything around them
class WingLights
{
public:
	static void		registerMedia();
	// swing: wing sweep in degrees
	static void		show( const VehicleMotion& motion, float swing );
	static void		spot( const Vec3& at, float radius, const Vec3& colour, float bright );
};

#endif
