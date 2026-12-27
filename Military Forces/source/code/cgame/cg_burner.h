#ifndef __CG_BURNER_H__
#define __CG_BURNER_H__

#include "cg_local.h"

// Afterburner flame: a model with a row of bright spots in the middle and, on some engines, a red glow around it
class Burner
{
public:
	// x axis points forward
	static void		show( refEntity_t& flame, unsigned int kind, int vehicleEntity );
};

#endif
