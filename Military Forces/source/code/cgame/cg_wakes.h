#ifndef __CG_WAKES_H__
#define __CG_WAKES_H__

#include "cg_modelshape.h"
#include <optional>

struct VehicleMotion;

// Foam on the water: the wake of a boat, the streak under a low and fast aircraft, the patch where something
// fell in. Visual only, each client makes it from the vehicles it sees
class Wakes
{
public:
	static void registerMedia();
	static void clear();
	static void follow( const VehicleMotion& motion );
	// half: half the width in units, strength: 0 to 1
	static void streak( int entity, const Vec3& foot, const Vec3& course, float half, float strength );
	static void patch( const Vec3& surface, float radius, float strength );
	static void addToScene();
	static const ModelShape::Waterline& hullOf( int vehicle );
	static std::optional<float> waterAt( const VehicleMotion& motion );
};

#endif
