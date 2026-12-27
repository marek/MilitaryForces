#ifndef __CG_WINGTIPS_H__
#define __CG_WINGTIPS_H__

struct VehicleMotion;

// client side only
class WingtipLines
{
public:
	static void registerMedia();
	static void clear();
	static void follow( const VehicleMotion& motion, float swing );
	static void addToScene();
	static float loadOf( int entity );
};

#endif
