#ifndef __CG_RICOCHETS_H__
#define __CG_RICOCHETS_H__

#include "cg_struck.h"

// visual only
class Ricochets
{
public:
	static void		registerMedia();
	static void		clear();
	static void		skip( const Struck& on, const Vec3& velocity );
	static void		addToScene();
};

#endif
