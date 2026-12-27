#include "cg_local.h"
#include "cg_puffs.h"
#include "cg_vehiclefx.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace
{
	// exhaust smoke of one engine type, at idle and at full load
	struct Fumes
	{
		Vec3	idle, working;			// smoke colour at idle / at full load, 0 to 1
		float	idleAlpha, workingAlpha;	// opacity at idle / at full load, 0 to 1
		float	life;					// seconds a puff lasts
		float	radius, radiusEnd;		// radius of a new puff / of an old puff, in units (4.35 units = 1 metre)
		float	speed;					// units per second, speed of the smoke as it leaves the pipe at full load
		float	rise;					// units a puff climbs during its life
	};
	const Fumes fumes[] = {
		/* NONE    */ {},
		/* DIESEL  */ { Vec3( 0.42f, 0.41f, 0.39f ), Vec3( 0.29f, 0.26f, 0.23f ), 0.07f, 0.72f, 2.8f, 1.1f, 8.5f, 48.0f, 34.0f },
		/* PETROL  */ { Vec3( 0.62f, 0.65f, 0.70f ), Vec3( 0.57f, 0.59f, 0.62f ), 0.05f, 0.55f, 2.4f, 0.9f, 7.0f, 38.0f, 22.0f },
		/* TURBINE */ { Vec3( 0.80f, 0.78f, 0.74f ), Vec3( 0.80f, 0.77f, 0.72f ), 0.05f, 0.65f, 1.7f, 1.6f, 9.0f, 80.0f, 18.0f },
	};
	static_assert( std::size( fumes ) == static_cast<size_t>( ExhaustLook::Count ) );

	constexpr float idlePerSecond = 5.0f, workingPerSecond = 42.0f;	// puffs per second from each pipe
	constexpr float idleSpeed = 0.3f;		// smoke speed at idle, as a fraction of the speed at full load
	constexpr float idleSize = 0.6f;		// puff size at idle, as a fraction of the size at full load
	constexpr float cruising = 0.12f;		// engine load when driving steadily at top speed, 1 = full load
	constexpr float attack = 0.10f, release = 0.80f;		// seconds for the smoke to follow a rising load / a falling load
	constexpr float settling = 0.9f;		// seconds under load until the engine burns cleaner
	constexpr float unsettling = 0.35f;		// seconds after the load drops until the engine smokes fully again
	constexpr float settledClean = 0.5f;	// fraction of the smoke that is gone once the engine burns cleaner
	constexpr float moreAtSpeed = 3.2f;		// extra puffs at top speed, as a multiple of the normal rate, fills the long trail
	constexpr float loadExponent = 0.3f;		// exponent, lower = more smoke when the speed is only a little below the asked speed
	constexpr float still = 6.0f;			// units per second, a slower vehicle counts as standing
	constexpr float lightWeight = 5.0f, lightShare = 0.35f;	// vehicles under this many tonnes smoke less / their opacity as a fraction of normal
	constexpr float farAway = 5000.0f;		// units from the view, no smoke is made beyond this
	constexpr float longStep = 0.25f;		// seconds between two frames, a longer gap resets the engine
	constexpr float drag = 2.6f;			// how fast a puff slows down, per second
	constexpr float carried = 0.25f;		// fraction of the vehicle's speed the smoke keeps
	constexpr float loadedSizeMore = 0.35f;	// how much larger puffs end at full load, as a fraction
	constexpr float vary = 0.4f;			// random variation between puffs, as a fraction
	constexpr float spreadOut = 0.24f;		// random spread around the pipe's direction, 0 = none
	constexpr float rollMost = 20.0f, rollSpeed = 14.0f;	// degrees, largest starting angle of a puff / degrees per second, fastest turn
	constexpr float stretchLeast = 1.5f, stretchMore = 1.1f;	// length of a puff against its width: smallest / random extra
	constexpr float liftedAtOnce = 0.25f;	// fraction of the rise that happens as the smoke leaves the pipe
	constexpr float thinning = 2.2f;		// fade exponent, higher = a puff turns thin earlier in its life
	constexpr float uneven = 0.55f;			// largest random loss of a puff's opacity, as a fraction
	constexpr float shadeVary = 0.12f;		// random variation of a puff's brightness, as a fraction
	constexpr float forwardOfHull = 0.9f;	// draw puffs this many radii closer to the viewer, or the hull would cut into them
	constexpr float groundDepth = 40.0f;	// units below the pipe to search for the ground
	constexpr float thinForDriver = 0.8f;	// opacity of the smoke for the driver of the vehicle, as a fraction of normal
	constexpr int variants = 4;

	struct Engine
	{
		int time = 0;
		float load = 0;			// 0 = idle, 1 = full load
		float averageLoad = 0;		// follows load slowly, the engine burns cleaner while this is high
		float due = 0;			// fraction of the next puff that is due
	};
	Engine engines[MAX_GENTITIES];

	float varied() { return 1.0f + vary * static_cast<float>( crandom() ); }

	Vec3 turned( const VehicleMotion& motion, const Vec3& v )
	{
		return motion.axis[0] * v[0] + motion.axis[1] * v[1] + motion.axis[2] * v[2];
	}

	void puffAt( const VehicleMotion& motion, const exhaustPort_t& port, const Fumes& look, float load, float share, int age )
	{
		const Vec3 pipe = motion.origin + turned( motion, Vec3( port.pos ) + Vec3( 0, port.width * 0.5f * crandom(), 0 ) );
		Vec3 at = pipe;
		if( CGame::pointContents( at, motion.entity ) & MASK_WATER )
			return;
		const Vec3 strayed = Vec3( port.dir ) + Vec3( crandom(), crandom(), crandom() ) * spreadOut;
		const Vec3 out = turned( motion, strayed.normalized() );
		const float speed = look.speed * ( idleSpeed + ( 1.0f - idleSpeed ) * load ) * varied();
		const float size = ( idleSize + ( 1.0f - idleSize ) * load ) * varied();

		Puff p;
		p.birth = cg.time - age;
		p.life = static_cast<int>( look.life * varied() * 1000.0f );
		p.start = pipe - motion.velocity * ( age * 0.001f );
		p.travel = ( out * speed + motion.velocity * carried ) / drag;
		p.drag = drag;
		p.radius = look.radius * size;
		p.radiusEnd = look.radiusEnd * size * ( 1.0f + loadedSizeMore * load );
		const float rise = look.rise * varied();
		const Vec3 trail = out * speed + motion.velocity * ( carried - 1.0f ) + Vec3( 0, 0, rise * liftedAtOnce * drag );
		p.drawnOut = trail.normalized();
		p.stretch = stretchLeast + stretchMore * random();
		p.fadePower = thinning;
		p.riseFrom = 0.0f;
		p.roll = rollMost * crandom();
		p.rollSpeed = rollSpeed * crandom();
		p.alpha = ( 1.0f - uneven * random() ) * share * ( look.idleAlpha + ( look.workingAlpha - look.idleAlpha ) * sqrtf( load ) );
		p.fadeIn = 0.1f;
		p.picture = PuffPicture::SMOKE;
		p.variant = rand() % variants;
		p.mirrored = rand() & 1;
		p.towardsViewer = forwardOfHull;
		p.owner = motion.client;
		p.thinForOwner = thinForDriver;

		trace_t hit;
		Vec3 below = pipe - Vec3( 0, 0, groundDepth );
		CGame::trace( &hit, at, nullptr, nullptr, below, motion.entity, MASK_SOLID | MASK_WATER );
		p.groundStart = p.groundEnd = hit.endpos[2];
		p.slopeStart = p.slopeEnd = Puffs::slopeOf( hit );
		p.travel[2] += rise * liftedAtOnce;
		p.rise = rise * ( 1.0f - liftedAtOnce );
		p.travel[2] = std::max( p.travel[2], p.groundStart - p.start[2] + p.radius );

		const Vec3 light = Puffs::lightAt( pipe );
		const float shade = 1.0f + shadeVary * crandom();
		for( int i = 0; i < 3; ++i )
			p.colour[i] = ( look.idle[i] + ( look.working[i] - look.idle[i] ) * load ) * light[i] * shade;
		Puffs::add( p );
	}

	void follow( Engine& engine, const VehicleMotion& motion, float topSpeed, float seconds )
	{
		const float speed = motion.velocity.dot( motion.axis[0] );
		const float asked = motion.throttle * topSpeed;
		const float along = asked < 0.0f ? -speed : speed;
		float wanted = fabsf( speed ) > still ? cruising * fabsf( speed ) / topSpeed : 0.0f;
		if( asked != 0.0f && along > -still )
			wanted = std::max( wanted, powf( std::max( 1.0f - along / fabsf( asked ), 0.0f ), loadExponent ) );
		wanted = std::clamp( wanted, 0.0f, 1.0f );
		engine.load += ( wanted - engine.load ) * ( 1.0f - expf( -seconds / ( wanted > engine.load ? attack : release ) ) );
		engine.averageLoad += ( engine.load - engine.averageLoad ) * ( 1.0f - expf( -seconds / ( engine.load > engine.averageLoad ? settling : unsettling ) ) );
	}
}

void Exhaust::clear()
{
	std::fill( std::begin( engines ), std::end( engines ), Engine{} );
}

void Exhaust::smoke( const VehicleMotion& motion )
{
	const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
	if( !cg_exhaust.integer || !veh.numExhausts || motion.entity < 0 || motion.entity >= MAX_GENTITIES )
		return;
	Engine& engine = engines[motion.entity];
	const float seconds = ( cg.time - engine.time ) * 0.001f;
	if( seconds == 0.0f )
		return;
	engine.time = cg.time;
	if( seconds < 0.0f || seconds > longStep )
	{
		engine = Engine{ cg.time };
		return;
	}
	const float topSpeed = std::max( veh.maxspeed * GROUND_SPEED_SCALE, 1.0f );
	follow( engine, motion, topSpeed, seconds );
	if( Puffs::distanceToView( motion.origin ) > farAway )
		return;

	const Fumes& look = fumes[static_cast<size_t>( engineType( veh.engineKind ).exhaust )];
	const int ports = std::min( veh.numExhausts, MAX_EXHAUSTS );
	const float share = ( veh.mass > 0.0f && veh.mass < lightWeight ? lightShare : 1.0f ) / sqrtf( ports );
	const float smoking = std::max( engine.load - settledClean * engine.averageLoad, 0.0f );
	const float speedShare = std::min( motion.velocity.length() / topSpeed, 1.0f );
	engine.due += seconds * ( idlePerSecond + ( workingPerSecond - idlePerSecond ) * smoking * ( 1.0f + moreAtSpeed * speedShare ) );
	const int step = std::max( static_cast<int>( seconds * 1000.0f ), 1 );
	for( ; engine.due >= 1.0f; engine.due -= 1.0f )
		for( int i = 0; i < ports; ++i )
			puffAt( motion, veh.exhausts[i], look, smoking, share, rand() % step );
}
