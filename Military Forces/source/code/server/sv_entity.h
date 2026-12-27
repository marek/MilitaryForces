#ifndef __SV_ENTITY_H__
#define __SV_ENTITY_H__

#include "../game/q_shared.h"




struct worldSector_t;

struct SV_Entity
{
	static const int k_MAX_ENT_CLUSTERS = 16;

					SV_Entity();
					~SV_Entity();

	worldSector_t*	worldSector_;
	SV_Entity*		nextEntityInWorldSector_;
	float			linkedMins_[3];				// bounds when it was linked. Keep them next to the two pointers above:
	float			linkedMaxs_[3];				// an area query then reads only one place in memory per entity

	entityState_t	baseline_;					// for delta compression of initial sighting
	int				numClusters_;				// if -1, use headnode instead
	int				clusternums_[k_MAX_ENT_CLUSTERS];
	int				lastCluster_;				// if all the clusters don't fit in clusternums
	int				areanum_;
	int				areanum2_;
};







#endif // __SV_ENTITY_H__

