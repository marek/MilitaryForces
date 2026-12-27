#ifndef __CG_WATERSURFACE_H__
#define __CG_WATERSURFACE_H__

#include "../game/q_shared.h"
#include <optional>

// Finds the water surface of the map
class WaterSurface
{
public:
	// height of the water up to depth units below from, none if something solid is in the way
	static std::optional<float>	below( const Vec3& from, float depth, int skip );
	// height of the water between above units over the point and under units below it, ignores solids
	static std::optional<float>	around( const Vec3& point, float above, float under );
	static bool		wet( const Vec3& point );
	// units of open water from surface in direction way (of length 1), at most length
	static float	openFrom( const Vec3& surface, const Vec3& way, float length );
};

#endif
