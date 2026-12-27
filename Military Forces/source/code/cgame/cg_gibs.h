#ifndef __CG_GIBS_H__
#define __CG_GIBS_H__

#include "cg_local.h"

// client side only
class Gibs
{
public:
	static void		registerMedia();
	static void		clear();
	static void		burst( const Vec3& place );
	static void		move( LocalEntity& one );
	static void		stain( const Vec3& place, const Vec3& normal, float radius );
	static void		addToScene();
};

#endif
