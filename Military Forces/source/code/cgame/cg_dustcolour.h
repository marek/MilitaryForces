#ifndef __CG_DUSTCOLOUR_H__
#define __CG_DUSTCOLOUR_H__

#include "../game/q_shared.h"
#include "../game/surfaceflags.h"

// Dust colour for each kind of ground, 0 to 1. Sand, earth, snow and stone use a paler version of the
// ground texture's colour. Grass does not, because its dust is not green
class DustColours
{
public:
	static void		load();		// call after the map is loaded
	// layer: 0 = base ground, 1 = the ground blended over it
	static Vec3		of( GroundKind kind, int shader, int layer );
};

#endif
