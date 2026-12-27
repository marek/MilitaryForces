#ifndef __CG_TRACKMARKS_H__
#define __CG_TRACKMARKS_H__

// Marks that tracks and tyres leave on the ground. Visual only: each client creates them from the movement
// of the vehicles it sees, nothing is sent
class TrackMarks
{
public:
	static void registerMedia();
	static void clear();
	static void follow( const entityState_t& ent, int vehicle, const vec3_t origin, const vec3_t axis[3] );
	static void addToScene();
};

#endif
