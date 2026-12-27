#include "cg_local.h"
#include "cg_burning.h"
#include "cg_vehiclefx.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace
{
	// sizes are for a tank and get scaled for other vehicles
	struct Look
	{
		Vec3	colour;
		float	alpha;
		float	life;					// seconds
		float	radius, radiusEnd;		// units (4.35 units = 1 metre), at the start / end of a puff's life
		float	rise;					// units a puff climbs during its life
		float	perSecond;				// puffs per second while the vehicle stands still
	};
	const Look faint  = { Vec3( 0.60f, 0.60f, 0.61f ), 0.22f, 1.8f, 1.8f,  7.0f,  34.0f,  8.0f };		// first visible damage
	const Look grey   = { Vec3( 0.38f, 0.38f, 0.39f ), 0.62f, 2.6f, 2.6f, 11.0f,  60.0f, 11.0f };
	const Look black  = { Vec3( 0.14f, 0.134f, 0.128f ), 1.0f, 4.4f, 4.5f, 22.0f, 130.0f, 17.0f };		// almost destroyed
	const Look doomed = { Vec3( 0.13f, 0.124f, 0.118f ), 1.00f, 6.5f, 5.5f, 32.0f,  70.0f, 16.0f };		// already destroyed

	constexpr float greyAt = 0.42f;			// damage (0 to 1) at which the smoke is grey, above this it turns black
	constexpr float flamesFrom = static_cast<float>( DAMAGE_SHOWN_FLAMES - 1 ) / DAMAGE_SHOWN_MOST;
	constexpr float flamesAtFirst = 0.35f;	// flame strength when the flames start, 0 to 1

	constexpr float flameHeight = 17.0f, flameHeightDoomed = 11.0f, flameHeightFlying = 3.6f;	// units: burning / destroyed / flying, the last two are drawn up to twice as long at speed
	constexpr float flamesFlying = 0.12f;	// fraction of the engine's length that burns while flying
	constexpr float spacing = 3.0f;			// distance between two puffs of a trail, in puff radii
	constexpr float mostPerSecond = 46.0f;	// most puffs per second
	constexpr float carried = 0.10f;		// fraction of the vehicle's speed the smoke keeps
	constexpr float drag = 2.4f;			// how quickly a puff slows down, per second
	constexpr float liftedAtOnce = 0.3f;	// fraction of the climb that happens right after the puff leaves the vehicle
	constexpr float vary = 0.22f;
	constexpr float shadeVary = 0.12f;
	constexpr float thinning = 0.9f, comesIn = 0.05f;
	constexpr float stretchMost = 3.2f;
	constexpr float strayed = 0.35f;		// random distance of a new puff from the trail, in puff radii
	constexpr float forwardOfHull = 0.8f;	// puffs are drawn this many radii closer to the viewer, so the hull does not cut them
	constexpr float thinForPilot = 0.40f, flamesForPilot = 0.85f, thinInCockpit = 0.12f;	// alpha for the vehicle's own player: smoke / flames from outside, both in the cockpit
	constexpr float farAway = 14000.0f;
	constexpr float longStep = 0.25f;		// seconds without a frame after which the trail restarts
	constexpr float longWay = 400.0f;		// units moved in one frame, more counts as a teleport and restarts the trail
	constexpr float probe = 400.0f;			// units searched downwards for the ground

	// engine position and size, as fractions of the model's size
	constexpr float planeEngine = 0.45f, planeLength = 0.22f, planeWidth = 0.02f, planeHeight = 0.2f;
	constexpr float heloEngine = 0.12f, heloLength = 0.12f, heloWidth = 0.10f, heloHeight = 0.55f;
	constexpr float hullEngine = 0.62f, hullLength = 0.14f, hullWidth = 0.35f, hullHeight = 0.75f;

	// smoke puffs thrown up by a hit
	constexpr int hitPuffs = 4, hardHitPuffs = 4;
	constexpr float hardHit = 50.0f;		// damage points at which a hit makes the most smoke
	constexpr float hitRadius = 2.2f, hitRadiusEnd = 8.0f, hitLife = 1.1f, hitSpread = 9.0f, hitRise = 9.0f, hitAlpha = 0.6f;
	const Vec3 hitColour( 0.30f, 0.29f, 0.28f );

	struct Trail
	{
		int		time = 0;
		float	due = 0;		// puffs still to be made, the fraction is carried over to the next frame
		int		laid = 0;
		Vec3	last;
	};
	Trail trails[MAX_GENTITIES];

	float mix( float a, float b, float share ) { return a + ( b - a ) * share; }

	Look between( const Look& a, const Look& b, float share )
	{
		return { lerp( a.colour, b.colour, share ), mix( a.alpha, b.alpha, share ), mix( a.life, b.life, share ), mix( a.radius, b.radius, share ),
			mix( a.radiusEnd, b.radiusEnd, share ), mix( a.rise, b.rise, share ), mix( a.perSecond, b.perSecond, share ) };
	}

	Look lookOf( float hurt, bool dead )
	{
		if( dead )
			return doomed;
		return hurt < greyAt ? between( faint, grey, hurt / greyAt ) : between( grey, black, ( hurt - greyAt ) / ( 1.0f - greyAt ) );
	}

	struct Engine
	{
		Vec3 centre, along, across;
	};

	Engine engineOf( const VehicleMotion& motion )
	{
		const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
		const float length = veh.maxs[0] - veh.mins[0], width = veh.maxs[1];
		float ahead, half, side, high;
		if( veh.cat & CAT_PLANE )
			ahead = planeEngine * veh.mins[0], half = planeLength * length, side = planeWidth * length, high = planeHeight * veh.maxs[2];
		else if( veh.cat & CAT_HELO )
			ahead = heloEngine * veh.mins[0], half = heloLength * length, side = heloWidth * width, high = heloHeight * veh.maxs[2];
		else
		{
			Vec3 mins, maxs;
			refExport.ModelBounds( veh.handle[0], mins, maxs );		// hull only, without the turret
			ahead = hullEngine * ( veh.engineInFront ? veh.maxs[0] : veh.mins[0] ), half = hullLength * length, side = hullWidth * width, high = hullHeight * maxs[2];
		}
		return { motion.origin + motion.axis[0] * ahead + motion.axis[2] * high, motion.axis[0] * half, motion.axis[1] * side };
	}

	Burning::Ground groundUnder( const Vec3& place, int skip )
	{
		trace_t hit;
		const Vec3 below = place - Vec3( 0, 0, probe );
		CGame::trace( &hit, place, nullptr, nullptr, below, skip, MASK_SOLID | MASK_WATER );
		return hit.startsolid || hit.fraction >= 1.0f ? Burning::Ground{ below[2], {} } : Burning::Ground{ hit.endpos[2], Puffs::slopeOf( hit ) };
	}
}

void DamageSmoke::clear()
{
	std::fill( std::begin( trails ), std::end( trails ), Trail{} );
}

void DamageSmoke::follow( const VehicleMotion& motion, int damage )
{
	if( !cg_damageSmoke.integer || damage <= 0 || motion.entity < 0 || motion.entity >= MAX_GENTITIES )
		return;
	Trail& trail = trails[motion.entity];
	const float seconds = ( cg.time - trail.time ) * 0.001f;
	if( seconds == 0.0f && !cg.drawingMFD )
		return;
	const Engine engine = engineOf( motion );
	const Vec3 from = trail.last, way = engine.centre - from;
	const bool anew = seconds < 0.0f || seconds > longStep || way.length() > longWay;
	trail.time = cg.time;
	trail.last = engine.centre;
	if( Puffs::distanceToView( engine.centre ) > farAway )
		return;

	const float hurt = std::min( static_cast<float>( damage ) / DAMAGE_SHOWN_MOST, 1.0f );
	const float size = Burning::sizeOf( motion.vehicle );
	const float thinForOwner = cg.renderingThirdPerson ? thinForPilot : thinInCockpit;
	const Burning::Ground ground = groundUnder( engine.centre, motion.entity );
	const bool aircraft = ( availableVehicles[motion.vehicle].cat & ( CAT_PLANE | CAT_HELO ) ) != 0;
	const bool flying = aircraft && !motion.dead;
	if( motion.dead || damage >= DAMAGE_SHOWN_FLAMES )
	{
		Burning::Fire fire;
		fire.centre = engine.centre;
		fire.along = engine.along * ( flying ? flamesFlying : 1.0f );
		fire.across = engine.across;
		fire.velocity = motion.velocity;
		fire.height = size * ( motion.dead ? flameHeightDoomed : flying ? flameHeightFlying : flameHeight );
		fire.strength = motion.dead ? 1.0f : flamesAtFirst + ( 1.0f - flamesAtFirst ) * ( hurt - flamesFrom ) / ( 1.0f - flamesFrom );
		fire.ground = ground;
		fire.seed = motion.entity;
		fire.owner = motion.client;
		fire.thinForOwner = cg.renderingThirdPerson ? flamesForPilot : thinInCockpit;
		Burning::flames( fire );
	}
	if( seconds == 0.0f )		// second view of the same frame
		return;
	if( anew )
	{
		trail.due = 0.0f;
		return;
	}

	const Look look = lookOf( hurt, motion.dead );
	const float radius = look.radius * size, speed = way.length() / seconds;
	const float perSecond = std::min( look.perSecond + speed / ( spacing * radius ), mostPerSecond );
	const Vec3 light = Puffs::lightAt( engine.centre );
	const Vec3 drift = Burning::driftAt( engine.centre, cg.time );
	trail.due += seconds * perSecond;
	for( ; trail.due >= 1.0f; trail.due -= 1.0f )
	{
		Burning::Dice dice( motion.entity, trail.laid++ );
		const float back = std::min( ( trail.due - 1.0f ) / ( seconds * perSecond ), 1.0f );
		Puff p;
		Burning::dress( p, dice );
		p.birth = cg.time - static_cast<int>( back * seconds * 1000.0f );
		p.life = static_cast<int>( look.life * ( 1.0f + vary * dice.either() ) * 1000.0f );
		p.radius = radius * ( 1.0f + vary * dice.either() );
		p.radiusEnd = look.radiusEnd * size * ( 1.0f + vary * dice.either() );
		p.start = engine.centre - way * back + Vec3( dice.either(), dice.either(), dice.either() ) * ( strayed * p.radius );
		if( speed * look.life < look.rise )
			p.start += engine.along * dice.either() + engine.across * dice.either();
		const float rise = look.rise * size * ( 1.0f + vary * dice.either() );
		p.travel = motion.velocity * ( carried / drag ) + Vec3( 0, 0, rise * liftedAtOnce );
		p.rise = rise * ( 1.0f - liftedAtOnce );
		p.drag = drag;
		p.drift = drift;
		const float gap = speed / perSecond;
		p.stretch = std::clamp( gap / radius, 1.0f, stretchMost );
		if( p.stretch > 1.0f )
		{
			p.drawnOut = way.normalized();
			p.rollSpeed = 0.0f;
			p.roll = 0.0f;
		}
		p.alpha = look.alpha;
		p.fadePower = thinning;
		p.fadeIn = comesIn;
		Burning::standsOver( p, ground );
		p.towardsViewer = forwardOfHull;
		p.owner = motion.client;
		p.thinForOwner = thinForOwner;
		const float shade = 1.0f + shadeVary * dice.either();
		for( int i = 0; i < 3; ++i )
			p.colour[i] = look.colour[i] * light[i] * shade;
		Puffs::add( p );
	}
}

void DamageSmoke::hit( const Vec3& place, int damage )
{
	if( !cg_damageSmoke.integer )
		return;
	const float hard = std::min( damage / hardHit, 1.0f ), size = sqrtf( hard );
	const Vec3 light = Puffs::lightAt( place );
	const int count = hitPuffs + static_cast<int>( hardHitPuffs * hard );
	const Burning::Ground ground = groundUnder( place, ENTITYNUM_NONE );
	static int hits;
	for( int i = 0; i < count; ++i )
	{
		Burning::Dice dice( ++hits, i );
		Puff p;
		Burning::dress( p, dice );
		p.birth = cg.time;
		p.life = static_cast<int>( hitLife * ( 1.0f + vary * dice.either() ) * 1000.0f );
		p.radius = hitRadius * size;
		p.radiusEnd = hitRadiusEnd * size * ( 1.0f + vary * dice.either() );
		p.start = place;
		p.travel = Vec3( dice.either(), dice.either(), dice.share() ) * ( hitSpread * size );
		p.rise = hitRise * size;
		p.drag = drag;
		p.drift = Burning::driftAt( place, cg.time );
		p.alpha = hitAlpha;
		p.fadeIn = comesIn;
		Burning::standsOver( p, ground );
		p.towardsViewer = forwardOfHull;
		for( int k = 0; k < 3; ++k )
			p.colour[k] = hitColour[k] * light[k];
		Puffs::add( p );
	}
}
