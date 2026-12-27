#ifndef __CG_HEATSHIMMER_H__
#define __CG_HEATSHIMMER_H__

#include "cg_vehiclefx.h"

// Heat haze: hot air behind jet nozzles, tank turbine grilles and over fires makes the background wobble.
// The hot vehicle itself, smoke, flames and the sight marks stay sharp
class HeatShimmer
{
public:
	static void		registerMedia();
	static void		clear();
	static void		engine( const VehicleMotion& motion );
	static void		fire( const Vec3& foot, float radius, float strength );
	static void		burn( const Vec3& foot, float radius, int msec );
	static void		addToScene();
};

#endif
