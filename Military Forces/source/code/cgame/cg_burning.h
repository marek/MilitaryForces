#ifndef __CG_BURNING_H__
#define __CG_BURNING_H__

#include "cg_puffs.h"
#include <cstdint>

// Smoke and flames shared by damaged vehicles and wrecks
class Burning
{
public:
	// random numbers from a seed, so a puff looks the same in every frame
	class Dice
	{
	public:
		Dice( int seed, int which );
		float	share();
		float	either() { return share() * 2.0f - 1.0f; }
		int		below( int count );
	private:
		uint32_t	state;
	};

	// the ground under a point
	struct Ground
	{
		float	height = 0;
		Vec3	slope;				// rise of the ground per unit along x and y
	};
	static void		standsOver( Puff& puff, const Ground& ground );

	// where flames stand on a vehicle, and how the vehicle moves
	struct Fire
	{
		Vec3	centre;
		Vec3	along, across;		// from the centre to the end and to the side of the burning area
		Vec3	velocity;
		float	height = 0;			// height of a flame, in units
		float	strength = 0;		// 0 = no fire, 1 = full fire
		Ground	ground;
		int		seed = 0;
		int		owner = 0;			// client inside the vehicle
		float	thinForOwner = 1.0f;	// opacity for the player inside the vehicle, as a fraction
	};
	static void		flames( const Fire& fire );

	static Vec3		driftAt( const Vec3& place, int time );

	static float	sizeOf( int vehicle );
	static void		dress( Puff& puff, Dice& dice );

	static void		kindle( Puff& puff, Dice& dice, float share );

	static constexpr float veryFarDown = 65536.0f;
};

#endif
