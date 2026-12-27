#ifndef __CG_CASINGS_H__
#define __CG_CASINGS_H__

#include "cg_local.h"

// client side only
class Casings
{
public:
	static void		registerMedia();
	static void		clear();
	static void		fired( const ClientEntity& shooter, bool main, int weapon );
	// x axis points out of the barrel
	static void		atMuzzle( int entity, int weapon, const refEntity_t* flashes, int count );
	// call after the vehicles are added
	static void		fromUnseen();
	static void		move( LocalEntity& one );
};

#endif
