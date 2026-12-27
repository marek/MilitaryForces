#ifndef CG_SKYCOLUMNS_H
#define CG_SKYCOLUMNS_H

// grid with the height of the ground, water or roofs around the view, update() measures a few columns per frame
class SkyColumns
{
public:
	static constexpr float	columnSize = 32.0f;	// in units
	static constexpr int	columns = 128;			// columns along each side of the grid, must be a power of two
	static constexpr float	reach = columnSize * ( columns / 2 - 1 );	// in units, the grid covers at least this distance around the view

	static void clear();
	static void survey();		// measures the whole map roughly, slow, call once per map
	static void update( const Vec3& eye );

	// first surface below the sky (ground, water or roof), smoothed between the columns
	struct Ground
	{
		float	height;
		float	sure;		// 1 = height is known, 0 = no ground there, for example outside the map
	};
	static Ground ground( float x, float y );
	// snow, dust: loose material on the ground, 0 to 1. crossed: 1 = drift can blow over it, 0 = water or roof
	struct Loose
	{
		float	snow, dust, crossed;
		float	wall;		// 1 = at the foot or the top edge of a wall
	};
	static Ground ground( float x, float y, Loose& loose );
	// 0 = under a roof or below the ground, 1 = open to the sky
	static float openness( float x, float y, float z );
	// takes three heights in a row. 1 = no step between them, 0 = the middle one is far off (a wall)
	static float evenness( float from, float middle, float to );
	static constexpr float	wallHeight = 16.0f;	// in units, evenness is 0 if the middle is this far off the line between the ends
};

#endif
