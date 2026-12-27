#ifndef __CG_PUFFS_H__
#define __CG_PUFFS_H__

#include "../game/q_shared.h"

// what a puff looks like, cg_puffs.cpp sets the picture sheet for each
enum class PuffPicture : int
{
	DUST,
	SMOKE,
	SPRAY,
	FLECKS,		// 4 variants, the last one is a ripple ring
	// the spray in these pictures points left, except in CLODS
	JET,
	CLODS,
	SPLASH,
	SPARKS,
	THICK_SMOKE,	// 8 variants
	// the next two are animated: moment selects the frame, burnt removes the parts that have burnt away
	FIREBALL,
	FLAME,			// the flame's foot is at the bottom of the picture
	VEHICLE_FLAME,	// 8 still variants for vehicles and wrecks, the foot is at the bottom of the picture
	// bombs only: FUEL_SMOKE has 8 variants, FUEL_BALL is an animated ball of burning fuel with soot,
	// FUEL_FLAMES are animated flames along the ground
	FUEL_SMOKE,
	FUEL_BALL,
	FUEL_FLAMES		// foot at the bottom, variant 0 = wide low strip of flames, 1 to flameParts = single parts of it
};
inline constexpr int flameParts = 4;
inline constexpr int fireMoments = 64, fuelMoments = 64;		// frames until a fire animation repeats

// set once at birth. Everything else follows from the age, so it looks the same at any frame rate
struct Puff
{
	int			birth = 0;			// msec, cg.time when it appears
	int			life = 0;			// msec
	Vec3		start;
	Vec3		travel;				// units it moves during its life, fast at first, then slowing down
	float		drag = 1.0f;		// how quickly it slows down, per second
	float		gravity = 0.0f;		// units per second squared, downwards. The puff can sink into the ground
	float		rise = 0.0f;		// extra units it climbs by the end of its life
	float		riseFrom = 0.0f;	// fraction of its life after which that climb starts
	float		groundStart = 0.0f, groundEnd = 0.0f;	// ground height under the start / the end of its path
	float		groundBulge = 0.0f;	// units the ground rises above a straight line in the middle of the path, the puff follows it
	Vec3		slopeStart, slopeEnd;	// ground slope along x and y at the start / the end of the path
	float		radius = 1.0f, radiusEnd = 1.0f;
	float		stretch = 1.0f;		// width divided by height, measured along drawnOut if that is set
	Vec3		drawnOut;			// unit vector, direction the puff is stretched in, 0 = none. The top of a flame points this way
	float		roll = 0.0f, rollSpeed = 0.0f;			// degrees, degrees per second
	Vec3		colour;				// 0 to 1, the light at its place is already included
	float		alpha = 0.0f;
	float		fadePower = 1.1f;	// how it fades with age: 1 = evenly, higher = earlier
	float		fadeIn = 0.1f;		// fraction of its life until it reaches full alpha
	int			fadeStart = 0;			// msec, when it was dropped because the pool was full, 0 = not dropped
	PuffPicture	picture = PuffPicture::DUST;
	int			variant = 0;
	bool		mirrored = false;
	float		moment = 0.0f;		// frame of the fire animation, the decimals blend to the next frame
	float		burnt = 0.0f;		// 0 to 1, how much has burnt away, the coldest parts vanish first
	Vec3		drift;				// units per second, wind that carries it
	bool		lying = false;		// flat on the ground instead of facing the viewer
	float		towardsViewer = 0.0f;	// drawn this many radii closer to the viewer, so the vehicle does not cut it
	float		thinForOwner = 1.0f;	// alpha factor for the player inside the vehicle
	int			owner = 0;			// client number of the player in the vehicle that made it
	bool		used = false;
};

// keeps one pool of puffs for each picture sheet
class Puffs
{
public:
	static void		registerMedia();
	static void		clear();
	static void		add( const Puff& puff );
	// draws the puff in this frame only
	static void		show( const Puff& puff );
	static void		addToScene();
	static Vec3		lightAt( const Vec3& point );
	static Vec3		slopeOf( const trace_t& ground );
	static float	distanceToView( const Vec3& point );
};

#endif
