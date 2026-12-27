#ifndef __CG_STRUCK_H__
#define __CG_STRUCK_H__

#include "../game/q_shared.h"
#include "../game/surfaceflags.h"

// The surface that a shot or an explosion hit, and its material
struct Struck
{
	enum class What : int
	{
		NOTHING,		// hit only air
		GROUND,			// ground, wall or roof, its material is in the field ground
		WATER,
		VEHICLE,
		LQM
	};

	What		what = What::NOTHING;
	GroundKind	ground = GroundKind::UNSAID;
	Vec3		place;
	Vec3		normal = Vec3( 0, 0, 1 );
	Vec3		thrown = Vec3( 0, 0, 1 );	// main direction in which debris flies off
	Vec3		dust;		// colour of the dust that flies off, 0 to 1

	// skip: number of the entity to ignore, -1 = none
	static Struck	between( const Vec3& from, const Vec3& to, int skip );
	static Struck	water( const Vec3& surface );
	static What		entity( int number );

	bool		hard() const;
	float		heightAt( const Vec3& point ) const;
};

Vec3 airDrift( const Vec3& point );

#endif
