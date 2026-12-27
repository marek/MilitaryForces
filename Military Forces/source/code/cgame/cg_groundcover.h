#ifndef __CG_GROUNDCOVER_H__
#define __CG_GROUNDCOVER_H__

#include "../game/q_shared.h"
#include <string>
#include <vector>

// two ground types that blend into each other at a point
struct GroundMix
{
	GroundKind	under = GroundKind::UNSAID, over = GroundKind::UNSAID;
	float		share = 0.0f;		// how much of the upper type is visible, 0 to 1
	int			shader = -1;		// shader number, -1 = none

	GroundKind	mostly() const { return share > 0.5f ? over : under; }
};

// Ground types of the map, which a trace does not report
class GroundCoverMap
{
public:
	static void			load( const char* bspName );
	static GroundMix	mixAt( const Vec3& point, int surfaceFlags );
	// empty = the map has no ground types
	static const std::vector<std::string>&	shaders();
};

#endif
