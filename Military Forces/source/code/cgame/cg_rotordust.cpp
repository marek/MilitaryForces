#include "cg_local.h"
#include "cg_dustcolour.h"
#include "cg_groundcover.h"
#include "cg_puffs.h"
#include "cg_vehiclefx.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace
{
	// the dust one kind of ground gives off under a rotor
	struct Raised
	{
		PuffPicture	picture;
		float		perSecond;		// puffs per second at full strength
		float		alpha;			// opacity, 0 to 1
		float		size;			// size of a puff, 1 = as on sand
		float		life;			// seconds a puff lasts
		float		rise;			// how high a puff rises, 1 = as on sand
		float		spin;			// fastest turn of a puff, degrees per second
		float		flecksPerSecond;	// puffs with blades of grass per second, added to the dust
	};
	constexpr Raised offHard = { PuffPicture::DUST,   10.0f, 0.12f, 0.8f, 1.2f, 0.4f, 10.0f, 0.0f };
	constexpr Raised raised[] = {
		/* UNSAID   */ offHard,
		/* SAND     */ { PuffPicture::DUST,   90.0f, 0.58f, 1.0f, 2.1f, 1.0f, 14.0f, 0.0f },
		/* EARTH    */ { PuffPicture::DUST,   60.0f, 0.44f, 0.9f, 1.9f, 0.9f, 14.0f, 0.0f },
		/* SNOW     */ { PuffPicture::DUST,   80.0f, 0.60f, 1.0f, 2.3f, 1.1f, 16.0f, 0.0f },
		/* GRASS    */ { PuffPicture::DUST,   12.0f, 0.22f, 0.8f, 1.4f, 0.5f, 10.0f, 14.0f },
		/* CONCRETE */ offHard,
		/* ROCK     */ offHard,
		/* METAL    */ offHard,
	};
	constexpr Raised offWater = { PuffPicture::SPRAY,  220.0f, 0.30f, 0.50f, 1.0f, 0.12f, 6.0f, 0.0f };
	static_assert( std::size( raised ) == static_cast<size_t>( GroundKind::COUNT ) );

	// Puffs are made at these rates per second, then dropped at random on ground that gives off less
	constexpr float mostPuffs = 220.0f, mostFlecks = 14.0f;

	// distances in rotor diameters
	constexpr float highest = 2.0f;			// height of the rotor above the ground, higher raises no dust
	constexpr float lowest = 0.35f;			// height of the rotor at which the dust is strongest
	constexpr float ringNear = 0.30f, ringFar = 0.46f;		// inner / outer radius of the ring on the ground where the dust starts
	constexpr float reach = 0.42f, reachMore = 0.50f;		// distance the dust travels outwards: at no strength / added at full strength
	constexpr float sizeStart = 0.13f, sizeEnd = 0.34f;		// radius of a puff at the start / at the end
	constexpr float curl = 0.38f;			// how high the dust curls up at the outer edge of the ring
	constexpr float probe = 0.35f;			// how far above and below the ring to search for the ground

	constexpr float strengthPower = 1.6f;	// exponent, keeps the dust light at hover height and strong near the ground
	constexpr float leastStrength = 0.02f;	// below this strength (0 to 1) no dust is made
	constexpr float leastRate = 0.35f;		// puffs at the lowest strength, as a fraction of the full rate
	constexpr float alphaPower = 0.7f;		// exponent, how the opacity grows with the strength
	constexpr float halfDustSpeed = 90.0f;			// units per second (about 20 m/s), a helicopter this fast raises half the dust
	constexpr float washSpeed = 110.0f;		// units per second the air moves down, sets how far the ring lags behind a moving helicopter
	constexpr float farAway = 6000.0f;		// units from the view, no dust is made beyond this
	constexpr float longStep = 0.25f;		// seconds between two frames, a longer gap resets the dust
	constexpr float parkedHeight = 8.0f;	// units between hull and ground, a landed aircraft lower than this stands on its wheels
	constexpr float following = 0.4f;		// seconds for the dust to follow a change of the rotor
	constexpr float drag = 1.5f;			// how fast a puff slows down, per second
	constexpr float curlFrom = 0.25f;		// fraction of its life after which a puff curls up
	constexpr float stretchLeast = 1.3f, stretchMore = 0.8f;	// length of a puff against its width: smallest / random extra
	constexpr float vary = 0.25f;			// random variation between puffs, as a fraction
	constexpr float rollMost = 25.0f;		// degrees, small because the puffs are painted with light from above
	constexpr float shadeVary = 0.08f;		// random variation of a puff's brightness, as a fraction
	constexpr float goldenAngle = 2.39996323f;	// radians, spreads the puffs evenly around the ring
	constexpr float thinForPilot = 0.55f, thinInCockpit = 0.30f;	// opacity for the pilot in third person / in the cockpit, as a fraction of normal
	constexpr float fleckAlpha = 0.9f, fleckSize = 0.15f, fleckSpin = 200.0f, fleckLife = 1.3f;	// grass: opacity, rotor diameters, degrees per second, seconds
	constexpr float leastWay = 0.2f;		// shortest way of a puff in front of a wall, as a fraction of its full way
	constexpr float spraySpread = 2.3f;		// width of a puff of spray along the ring, relative to its height
	constexpr float ripplesPerSecond = 3.0f, rippleLife = 1.5f, rippleAlpha = 0.40f, rippleHeight = 0.6f;	// rings on water: per second, seconds, opacity, units above the water
	constexpr float rippleStart = 0.35f, rippleEnd = 1.25f;	// radius at the start / at the end, in rotor diameters
	constexpr int variants = 4, fleckVariants = 3, rippleVariant = 3;
	const Vec3 fleckColour( 0.80f, 0.76f, 0.46f );
	const Vec3 sprayColour( 0.86f, 0.90f, 0.93f );

	struct Blowing
	{
		int time = 0;
		float strength = 0;			// 0 to 1, follows the rotor with a delay
		float puffs = 0, flecks = 0, ripples = 0;	// fraction of the next puff of each kind that is due
		int turn = 0;								// counts the puffs, each one goes in a new direction
	};
	Blowing blowing[MAX_GENTITIES];

	float varied() { return 1.0f + vary * static_cast<float>( crandom() ); }

	int bodyOf( const completeVehicleData_t& veh ) { return veh.handle[( veh.cat & CAT_PLANE ) ? static_cast<int>( BP_PLANE_BODY ) : static_cast<int>( BP_HELO_BODY )]; }

	Vec3 rotorCentre( const completeVehicleData_t& veh, const VehicleMotion& motion )
	{
		orientation_t tag;
		if( !refExport.LerpTag( &tag, bodyOf( veh ), 0, 0, 1.0f, "tag_mrotor" ) )
			return motion.origin;
		return motion.origin + motion.axis[0] * tag.origin[0] + motion.axis[1] * tag.origin[1] + motion.axis[2] * tag.origin[2];
	}

	bool groundUnder( const Vec3& from, float depth, int skip, trace_t& hit )
	{
		Vec3 start = from, end = from - Vec3( 0, 0, depth );
		CGame::trace( &hit, start, nullptr, nullptr, end, skip, MASK_SOLID | MASK_WATER );
		return !hit.startsolid && hit.fraction < 1.0f && !( hit.surfaceFlags & SURF_SKY );
	}

	struct Ring
	{
		const VehicleMotion& motion;
		Vec3 centre;			// middle of the ring, on the ground
		float diameter, strength;
	};

	void raisePuff( const Ring& ring, Blowing& state, bool fleck, int birth )
	{
		const float angle = state.turn++ * goldenAngle + vary * crandom();
		const Vec3 out( cosf( angle ), sinf( angle ), 0 );
		const float d = ring.diameter;
		const float over = probe * d;
		trace_t hit;
		Vec3 start = ring.centre + out * ( d * ( ringNear + ( ringFar - ringNear ) * random() ) ) + Vec3( 0, 0, over );
		if( !groundUnder( start, 2.0f * over, ring.motion.entity, hit ) )
			return;
		const Vec3 foot( hit.endpos );
		const Vec3 slopeStart = Puffs::slopeOf( hit );
		const bool water = hit.contents & MASK_WATER;
		const GroundMix mix = GroundCoverMap::mixAt( foot, hit.surfaceFlags );
		const int layer = random() < mix.share ? 1 : 0;
		const GroundKind ground = layer ? mix.over : mix.under;
		const size_t known = static_cast<size_t>( ground );
		const Raised& kind = water ? offWater : known < std::size( raised ) ? raised[known] : offHard;
		if( random() * ( fleck ? mostFlecks : mostPuffs ) >= ( fleck ? kind.flecksPerSecond : kind.perSecond ) )
			return;

		float way = d * ( reach + reachMore * ring.strength ) * varied();
		const Vec3 low = foot + Vec3( 0, 0, sizeEnd * d );
		Vec3 far = low + out * way, from = low;
		CGame::trace( &hit, from, nullptr, nullptr, far, ring.motion.entity, MASK_SOLID );
		way *= std::max( hit.fraction, leastWay );
		Vec3 target = foot + out * way;
		const bool landsThere = groundUnder( target + Vec3( 0, 0, over ), 2.0f * over, ring.motion.entity, hit );
		const float beyond = landsThere ? hit.endpos[2] : foot[2];
		const Vec3 slopeEnd = landsThere ? Puffs::slopeOf( hit ) : slopeStart;
		const Vec3 half = foot + out * ( way * 0.5f );
		const float bulge = groundUnder( half + Vec3( 0, 0, over ), 2.0f * over, ring.motion.entity, hit ) ? hit.endpos[2] - 0.5f * ( foot[2] + beyond ) : 0.0f;

		const float size = kind.size * varied();
		Puff p;
		p.birth = birth;
		p.life = static_cast<int>( ( fleck ? fleckLife : kind.life ) * varied() * 1000.0f );
		p.radius = d * ( fleck ? fleckSize : sizeStart * size );
		p.radiusEnd = d * ( fleck ? fleckSize * 2.0f : sizeEnd * size );
		p.start = foot + Vec3( 0, 0, p.radius );
		target[2] = beyond + p.radius;
		p.travel = target - p.start;
		p.drag = drag;
		p.rise = d * curl * ( 0.4f + 0.6f * ring.strength ) * varied() * ( fleck ? 1.0f : kind.rise );
		p.riseFrom = curlFrom;
		p.groundStart = foot[2];
		p.groundEnd = beyond;
		p.groundBulge = bulge;
		p.slopeStart = slopeStart;
		p.slopeEnd = slopeEnd;
		p.stretch = fleck ? 1.0f : stretchLeast + stretchMore * random();
		if( !fleck )
			p.drawnOut = out;
		if( !fleck && water )
		{
			p.drawnOut = Vec3( -out[1], out[0], 0 );
			p.stretch = spraySpread * varied();
		}
		p.roll = rollMost * crandom();
		p.rollSpeed = ( fleck ? fleckSpin : kind.spin ) * crandom();
		p.alpha = fleck ? fleckAlpha : kind.alpha * powf( ring.strength, alphaPower );
		p.fadeIn = fleck ? 0.25f : 0.18f;
		p.picture = fleck ? PuffPicture::FLECKS : kind.picture;
		p.variant = rand() % ( fleck ? fleckVariants : variants );
		p.mirrored = rand() & 1;
		p.owner = ring.motion.client;
		p.thinForOwner = cg.renderingThirdPerson ? thinForPilot : thinInCockpit;
		const Vec3 dust = fleck ? fleckColour : water ? sprayColour : DustColours::of( ground, mix.shader, layer );
		const Vec3 light = Puffs::lightAt( p.start + Vec3( 0, 0, p.radiusEnd ) );
		const float shade = 1.0f + shadeVary * crandom();
		for( int i = 0; i < 3; ++i )
			p.colour[i] = dust[i] * light[i] * shade;
		Puffs::add( p );
	}

	void raiseRipple( const Ring& ring, int birth )
	{
		const float d = ring.diameter;
		Puff p;
		p.birth = birth;
		p.life = static_cast<int>( rippleLife * varied() * 1000.0f );
		p.start = ring.centre + Vec3( crandom(), crandom(), 0 ) * ( vary * ringNear * d ) + Vec3( 0, 0, rippleHeight );
		p.radius = d * rippleStart;
		p.radiusEnd = d * rippleEnd;
		p.roll = 180.0f * crandom();
		p.colour = sprayColour;
		p.alpha = rippleAlpha * powf( ring.strength, alphaPower );
		p.fadeIn = 0.25f;
		p.picture = PuffPicture::FLECKS;
		p.variant = rippleVariant;
		p.lying = true;
		p.owner = ring.motion.client;
		Puffs::add( p );
	}
}

void RotorDust::clear()
{
	std::fill( std::begin( blowing ), std::end( blowing ), Blowing{} );
}

void RotorDust::blow( const VehicleMotion& motion )
{
	const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
	if( !cg_rotorDust.integer || motion.entity < 0 || motion.entity >= MAX_GENTITIES || veh.rotorDiameter <= 0.0f )
		return;
	Blowing& state = blowing[motion.entity];
	const float seconds = ( cg.time - state.time ) * 0.001f;
	state.time = cg.time;
	if( seconds == 0.0f )
		return;
	if( seconds < 0.0f || seconds > longStep || Puffs::distanceToView( motion.origin ) > farAway )
	{
		state.strength = 0.0f;
		return;
	}

	const float diameter = veh.rotorDiameter;
	const Vec3 rotor = rotorCentre( veh, motion );
	trace_t hit;
	if( !groundUnder( rotor, highest * diameter, motion.entity, hit ) )
	{
		state.strength = 0.0f;
		return;
	}
	const float height = hit.fraction * highest;
	float strength = powf( std::clamp( ( highest - height ) / ( highest - lowest ), 0.0f, 1.0f ), strengthPower );
	// a parked aircraft blows only as hard as its throttle is open
	Vec3 mins, maxs;
	refExport.ModelBounds( bodyOf( veh ), mins, maxs );
	if( motion.landed && motion.origin[2] + mins[2] - hit.endpos[2] < parkedHeight )
		strength *= std::clamp( motion.throttle, 0.0f, 1.0f );
	if( veh.cat & CAT_PLANE )
		strength *= std::clamp( motion.nozzles / NOZZLES_DOWN, 0.0f, 1.0f );
	const Vec3 level( motion.velocity[0], motion.velocity[1], 0 );
	const float speed = level.length();
	strength /= 1.0f + ( speed / halfDustSpeed ) * ( speed / halfDustSpeed );
	state.strength += ( strength - state.strength ) * ( 1.0f - expf( -seconds / following ) );
	strength = state.strength;
	if( strength < leastStrength )
		return;

	const Vec3 foot( hit.endpos );
	const Ring ring{ motion, foot - level * ( height * diameter / washSpeed ), diameter, strength };
	const float share = leastRate + ( 1.0f - leastRate ) * strength;
	state.puffs += seconds * share * mostPuffs;
	state.flecks += seconds * share * mostFlecks;
	if( hit.contents & MASK_WATER )
		state.ripples += seconds * ripplesPerSecond;
	const int step = static_cast<int>( seconds * 1000.0f );
	for( ; state.puffs >= 1.0f; state.puffs -= 1.0f )
		raisePuff( ring, state, false, cg.time - rand() % std::max( step, 1 ) );
	for( ; state.ripples >= 1.0f; state.ripples -= 1.0f )
		raiseRipple( ring, cg.time );
	for( ; state.flecks >= 1.0f; state.flecks -= 1.0f )
		raisePuff( ring, state, true, cg.time - rand() % std::max( step, 1 ) );
}
