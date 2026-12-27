#include "cg_local.h"
#include "cg_modelshape.h"
#include "cg_puffs.h"
#include "cg_vehiclefx.h"
#include "cg_wakes.h"
#include "cg_waterspray.h"
#include "cg_watersurface.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace
{
	const Vec3 sprayColour( 0.90f, 0.94f, 0.96f );
	constexpr float farAway = 7000.0f;		// view distance limit, in units
	constexpr float longStep = 0.25f;		// seconds, after a longer gap between frames no spray is made
	constexpr float shadeVary = 0.05f;		// random variation of the brightness, as a fraction
	constexpr float rollMost = 25.0f, spinMost = 20.0f;	// most tilt in degrees / most spin in degrees per second
	constexpr int variants = 4, rippleVariant = 3;		// number of spray pictures / index of the ripple ring among the FLECKS pictures
	constexpr float thinInCockpit = 0.35f;				// opacity of the spray for a player in the cockpit, as a fraction

	// spray at the bow of a boat, sizes in half hull widths
	constexpr float bowBegins = 28.0f, bowFull = 95.0f;	// boat speed at which spray starts / is at full strength, in units per second
	constexpr float bowPerSecond = 34.0f;	// puffs per second on each side at full strength
	constexpr float bowBack = 0.08f, bowMore = 0.30f;	// start point behind the bow, as a fraction of the hull length: least / random extra
	constexpr float bowOut = 0.55f;			// distance of the start point from the centre line, in half hull widths
	constexpr float bowCarried = 0.80f;		// forward speed of the spray, as a fraction of the boat's speed
	constexpr float bowAside = 0.26f, bowUp = 0.20f;	// sideways / upward speed, as a fraction of the boat's speed
	constexpr float bowSize = 0.16f, bowGrows = 0.62f;	// radius at the start / growth at full strength
	constexpr float bowLife = 0.85f, bowFall = 55.0f, bowAlpha = 0.55f, bowDrag = 0.8f;	// seconds / gravity in units per second squared / opacity / air drag per second

	// spray behind a low aircraft
	constexpr float skimHighest = 62.0f;	// units above the water (14 m), no spray above this
	constexpr float skimLowest = 16.0f;		// units above the water, spray is at full strength below this
	constexpr float planeBegins = 150.0f, planeFull = 420.0f;	// speed at which spray starts / is at full strength, in units per second
	constexpr float heloBegins = 60.0f, heloFull = 150.0f;	// the same for helicopters
	constexpr float skimLag = 0.3f;			// the spray moves back by this fraction of the aircraft's height
	constexpr float planeBehind = 1.0f, heloBehind = 0.3f;	// start point as a fraction of the way from centre to tail (a rotor blows water up right under it)
	constexpr float skimSpacing = 6.0f;	// units between puffs
	constexpr int skimMostPuffs = 32;		// most puffs in one frame
	constexpr float skimSize = 3.5f, skimGrows = 8.0f, skimGrowsMore = 8.0f;	// radius in units: at the start / growth / extra growth at full strength
	constexpr float skimRise = 14.0f, skimRiseMore = 66.0f, skimFall = 30.0f;	// units it rises / extra units at full strength / gravity in units per second squared
	constexpr float skimAside = 7.0f;		// units it spreads to each side
	constexpr float skimLowShare = 0.15f;	// height of the lowest puffs, as a fraction of the highest
	constexpr float skimAlong = 26.0f;		// units it is pulled along behind the aircraft
	constexpr float skimLife = 1.6f, skimAlpha = 0.46f, skimDrag = 2.2f, skimStretch = 1.5f;	// seconds / opacity / air drag per second / width relative to height
	constexpr float skimPower = 0.8f;		// how fast the spray weakens with height (higher is faster)
	constexpr float skimFadeIn = 0.03f;		// fraction of its life to fade in (short, a jet flies 30 units in this time)
	constexpr float leastStrength = 0.03f;	// weaker spray is not drawn, 0 to 1
	constexpr float streakWide = 5.0f, streakMore = 5.0f;	// half width of the foam streak on the water in units / extra at full strength

	// Splash of something that falls into water. Sizes are in half lengths of the falling object
	constexpr float leastSink = 45.0f;		// least downward speed that makes a splash, in units per second (driving into water makes none)
	constexpr float fullSink = 260.0f;		// downward speed that makes the largest splash, in units per second
	constexpr float weakest = 0.55f;		// height of the slowest splash, as a fraction of the largest
	constexpr float smallest = 1.5f, largest = 34.0f;	// limits of the object's half length, in units
	constexpr float lightest = 6.0f;		// debris shorter than this makes no splash, in units
	constexpr int splashPause = 1200;		// msec before the same object can splash again
	constexpr int columnPuffs = 16, crownPuffs = 22, rings = 3;	// puffs in the middle column / in the ring of water around it / ripples
	constexpr float columnHigh = 4.2f, columnLow = 0.8f, columnWide = 0.24f;		// height of the column's highest / lowest puffs, and its half width
	constexpr float columnSize = 0.22f, columnGrows = 0.62f, columnStretch = 2.4f;	// radius at the start / at the end / vertical stretch, so it looks like water and not smoke
	constexpr float crownOut = 1.5f, crownHigh = 1.1f, crownSize = 0.16f, crownGrows = 0.50f, crownStretch = 1.9f;	// distance the outer ring flies out / its height / radius at the start / at the end / stretch
	constexpr float splashFall = 62.0f;		// gravity, in units per second squared
	constexpr float splashAlpha = 0.90f, crownAlpha = 0.75f;	// opacity of the column / of the outer ring
	constexpr float splashLinger = 1.12f;	// how long a puff lives, as a multiple of its time in the air
	constexpr float vary = 0.25f;			// random variation, as a fraction
	constexpr float ringLife = 2.6f, ringStart = 0.7f, ringEnd = 4.2f, ringAlpha = 0.6f, ringLift = 1.3f;	// ripples: seconds / radius at the start / at the end / opacity / units above the water
	constexpr int ringPause = 320;			// msec between two ripples
	constexpr float foamWide = 2.1f;		// radius of the foam patch left on the water
	constexpr float wreckReach = 1.3f;		// a wreck this far above the water still makes a splash, in half lengths of the wreck

	struct Followed
	{
		int		time = 0;
		float	due = 0;					// fraction of the next bow puff that is due
		bool	skimming = false;
		Vec3	foot;						// where the spray of the aircraft was in the last frame
		float	way = 0;					// units moved since the last puff
		bool	seen = false, under = false;
		int		watched = 0, splashed = 0;
		Vec3	place;
	};
	Followed followed[MAX_GENTITIES];

	float varied() { return 1.0f + vary * static_cast<float>( crandom() ); }

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	Puff thrown( const Vec3& from, const Vec3& speed, float water, float life, float drag, float fall )
	{
		Puff p;
		p.birth = cg.time;
		p.life = static_cast<int>( life * 1000.0f );
		p.start = from;
		p.travel = speed * ( ( 1.0f - expf( -drag * life ) ) / drag );
		p.drag = drag;
		p.gravity = fall;
		p.groundStart = p.groundEnd = water;
		p.picture = PuffPicture::SPRAY;
		p.variant = rand() % variants;
		p.mirrored = rand() & 1;
		p.roll = rollMost * crandom();
		p.rollSpeed = spinMost * crandom();
		p.owner = -1;
		return p;
	}

	Vec3 lit( const Vec3& at )
	{
		return Puffs::lightAt( at );
	}

	void addLit( Puff& p, const Vec3& light )
	{
		const float shade = 1.0f + shadeVary * crandom();
		for( int k = 0; k < 3; ++k )
			p.colour[k] = sprayColour[k] * light[k] * shade;
		Puffs::add( p );
	}

	bool known( int entity ) { return entity >= 0 && entity < MAX_GENTITIES; }

	float sizeOf( int vehicle )
	{
		const completeVehicleData_t& veh = availableVehicles[vehicle];
		return 0.5f * std::max( veh.maxs[0] - veh.mins[0], veh.maxs[2] - veh.mins[2] );
	}

	void splash( const Vec3& surface, float size, float sink )
	{
		if( !cg_waterSplash.integer || Puffs::distanceToView( surface ) > farAway )
			return;
		size = std::clamp( size, smallest, largest );
		const float force = weakest + ( 1.0f - weakest ) * smooth( ( sink - leastSink ) / ( fullSink - leastSink ) );
		const Vec3 light = lit( surface + Vec3( 0, 0, size ) );
		constexpr float drag = 0.15f;
		const auto risen = [&]( float height ) { return sqrtf( 2.0f * splashFall * height ); };
		for( int i = 0; i < columnPuffs; ++i )
		{
			const float share = ( i + 0.5f ) / columnPuffs;
			const float up = risen( size * force * ( columnLow + ( columnHigh - columnLow ) * share ) );
			const Vec3 aside( crandom() * size * columnWide, crandom() * size * columnWide, 0 );
			Puff p = thrown( surface + aside, aside * ( 1.0f - share ) + Vec3( 0, 0, up ), surface[2], splashLinger * 2.0f * up / splashFall, drag, splashFall );
			p.radius = size * columnSize * varied();
			p.radiusEnd = size * columnGrows * varied();
			p.stretch = columnStretch;
			p.drawnOut = Vec3( 0, 0, 1 );
			p.alpha = splashAlpha;
			p.fadeIn = 0.04f;
			p.fadePower = 0.8f;
			addLit( p, light );
		}
		for( int i = 0; i < crownPuffs; ++i )
		{
			const float angle = 2.0f * std::numbers::pi_v<float> * ( i + 0.4f * crandom() ) / crownPuffs;
			const Vec3 out( cosf( angle ), sinf( angle ), 0 );
			const float up = risen( size * force * crownHigh * varied() ), life = splashLinger * 2.0f * up / splashFall;
			Puff p = thrown( surface + out * ( size * columnWide ), out * ( size * crownOut * force * varied() / life ) + Vec3( 0, 0, up ), surface[2], life, drag, splashFall );
			p.radius = size * crownSize * varied();
			p.radiusEnd = size * crownGrows * varied();
			p.stretch = crownStretch;
			p.drawnOut = ( out * crownOut + Vec3( 0, 0, 1 ) ).normalized();
			p.alpha = crownAlpha;
			p.fadeIn = 0.05f;
			addLit( p, light );
		}
		for( int i = 0; i < rings; ++i )
		{
			Puff p;
			p.birth = cg.time + i * ringPause;
			p.life = static_cast<int>( ringLife * varied() * 1000.0f );
			p.start = surface + Vec3( 0, 0, ringLift );
			p.radius = size * ringStart;
			p.radiusEnd = size * ringEnd * force;
			p.roll = 180.0f * crandom();
			p.alpha = ringAlpha;
			p.fadeIn = 0.1f;
			p.picture = PuffPicture::FLECKS;
			p.variant = rippleVariant;
			p.lying = true;
			p.owner = -1;
			addLit( p, light );
		}
		Wakes::patch( surface, size * foamWide * force, force );
	}

	// a wreck can report the same splash twice
	void splashOnce( Followed& f, const Vec3& surface, float size, float sink )
	{
		if( f.splashed && cg.time >= f.splashed && cg.time - f.splashed < splashPause )
			return;
		f.splashed = cg.time;
		splash( surface, size, sink );
	}
}

void WaterSpray::clear()
{
	std::fill( std::begin( followed ), std::end( followed ), Followed{} );
}

void WaterSpray::bow( const VehicleMotion& motion )
{
	if( !cg_boatWake.integer || !known( motion.entity ) )
		return;
	Followed& f = followed[motion.entity];
	const float seconds = ( cg.time - f.time ) * 0.001f;
	f.time = cg.time;
	const Vec3 level( motion.velocity[0], motion.velocity[1], 0 );
	const float speed = level.length();
	const Vec3 course = Vec3( motion.axis[0][0], motion.axis[0][1], 0 ).normalized();
	const float strength = smooth( ( speed - bowBegins ) / ( bowFull - bowBegins ) );
	if( seconds <= 0.0f || seconds > longStep || strength < leastStrength || level.dot( course ) < 0.0f || Puffs::distanceToView( motion.origin ) > farAway )
		return;
	const ModelShape::Waterline hull = Wakes::hullOf( motion.vehicle );
	const auto water = Wakes::waterAt( motion );
	if( !water )
		return;
	const Vec3 left( -course[1], course[0], 0 );
	const Vec3 light = lit( motion.origin );
	for( f.due += seconds * bowPerSecond * strength; f.due >= 1.0f; f.due -= 1.0f )
		for( const float side : { 1.0f, -1.0f } )
		{
			const float back = bowBack + bowMore * random();
			Vec3 from = motion.origin + course * ( hull.front - back * ( hull.front - hull.back ) ) + left * ( side * hull.half * ( bowOut + back ) );
			from[2] = *water;
			const Vec3 speedOut = level * bowCarried + left * ( side * speed * bowAside * varied() ) + Vec3( 0, 0, speed * bowUp * varied() );
			Puff p = thrown( from, speedOut, *water, bowLife * varied(), bowDrag, bowFall );
			p.radius = hull.half * bowSize;
			p.radiusEnd = hull.half * ( bowSize + bowGrows * strength ) * varied();
			p.alpha = bowAlpha * ( 0.4f + 0.6f * strength );
			p.owner = motion.client;
			p.thinForOwner = cg.renderingThirdPerson ? 1.0f : thinInCockpit;
			addLit( p, light );
		}
}

void WaterSpray::skim( const VehicleMotion& motion )
{
	if( !cg_skimSpray.integer || !known( motion.entity ) )
		return;
	Followed& f = followed[motion.entity];
	const float seconds = ( cg.time - f.time ) * 0.001f;
	f.time = cg.time;
	const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
	const bool helicopter = ( veh.cat & CAT_HELO ) != 0;
	const float speed = motion.velocity.length(), begins = helicopter ? heloBegins : planeBegins, full = helicopter ? heloFull : planeFull;
	std::optional<float> water;
	if( seconds > 0.0f && seconds <= longStep && speed > begins && Puffs::distanceToView( motion.origin ) < farAway )
		water = WaterSurface::below( motion.origin, skimHighest - veh.mins[2], motion.entity );
	if( !water )
	{
		f.skimming = false;
		return;
	}
	const float height = motion.origin[2] + veh.mins[2] - *water;
	const float strength = smooth( ( speed - begins ) / ( full - begins ) ) * powf( std::clamp( ( skimHighest - height ) / ( skimHighest - skimLowest ), 0.0f, 1.0f ), skimPower );
	const Vec3 course = Vec3( motion.velocity[0], motion.velocity[1], 0 ).normalized();
	const float lag = std::max( height, 0.0f ) * skimLag - veh.mins[0] * ( helicopter ? heloBehind : planeBehind );
	Vec3 foot = motion.origin - course * lag;
	foot[2] = *water;
	const bool wet = WaterSurface::wet( foot - Vec3( 0, 0, 1 ) );
	if( !f.skimming || !wet )
	{
		f.skimming = wet;
		f.foot = foot;
		f.way = 0.0f;
		return;
	}
	Wakes::streak( motion.entity, foot, course, streakWide + streakMore * strength, strength );
	const Vec3 gone = foot - f.foot;
	const float length = gone.length();
	const Vec3 left( -course[1], course[0], 0 );
	const Vec3 light = lit( foot );
	if( strength >= leastStrength && length > 0.0f )
	{
		int puffs = 0;
		for( float at = skimSpacing - f.way; at <= length && puffs < skimMostPuffs; at += skimSpacing, ++puffs )
		{
			const float share = at / length;
			const float life = skimLife * varied();
			const Vec3 speedUp = course * ( skimAlong * varied() ) + left * ( skimAside * crandom() ) + Vec3( 0, 0, ( skimRise + skimRiseMore * strength ) * ( skimLowShare + ( 1.0f - skimLowShare ) * random() ) );
			Puff p = thrown( f.foot + gone * share, speedUp * skimDrag, *water, life, skimDrag, skimFall );
			p.birth = cg.time - static_cast<int>( ( 1.0f - share ) * seconds * 1000.0f );
			p.radius = skimSize * varied();
			p.radiusEnd = ( skimSize + skimGrows + skimGrowsMore * strength ) * varied();
			p.stretch = skimStretch;
			p.drawnOut = course;
			p.alpha = skimAlpha * strength;
			p.fadeIn = skimFadeIn;
			addLit( p, light );
		}
	}
	f.way = fmodf( f.way + length, skimSpacing );
	f.foot = foot;
}

void WaterSpray::watch( const VehicleMotion& motion )
{
	if( !cg_waterSplash.integer || !known( motion.entity ) )
		return;
	Followed& f = followed[motion.entity];
	const float seconds = ( cg.time - f.watched ) * 0.001f;
	const bool under = WaterSurface::wet( motion.origin );
	if( f.seen && under && !f.under && seconds > 0.0f && seconds <= longStep )
	{
		const float sink = ( f.place[2] - motion.origin[2] ) / seconds;
		if( sink > leastSink )
			if( const auto water = WaterSurface::around( motion.origin, f.place[2] - motion.origin[2], 0.0f ) )
				splashOnce( f, Vec3( motion.origin[0], motion.origin[1], *water ), sizeOf( motion.vehicle ), sink );
	}
	f.seen = true;
	f.under = under;
	f.watched = cg.time;
	f.place = motion.origin;
}

void WaterSpray::wrecked( const entityState_t& entity, const Vec3& place )
{
	const int vehicle = entity.eType == ET_MISC_VEHICLE ? entity.modelindex : cgs.clientinfo[entity.clientNum].vehicle;
	if( !known( entity.number ) || vehicle < 0 || vehicle >= bg_numberOfVehicles || ( availableVehicles[vehicle].cat & CAT_BOAT ) )
		return;
	const float size = sizeOf( vehicle );
	if( const auto water = WaterSurface::around( place, size, size * wreckReach ) )
		splashOnce( followed[entity.number], Vec3( place[0], place[1], *water ), size, fullSink );
}

void WaterSpray::fragment( qhandle_t model, const Vec3& from, const Vec3& to, const Vec3& velocity )
{
	if( !cg_waterSplash.integer || velocity[2] > -leastSink )
		return;
	Vec3 mins, maxs;
	refExport.ModelBounds( model, mins, maxs );
	const float length = std::max( maxs[0] - mins[0], maxs[1] - mins[1] );
	if( length < lightest || !WaterSurface::wet( to ) || WaterSurface::wet( from ) )
		return;
	if( const auto water = WaterSurface::around( to, from[2] - to[2], 0.0f ) )
		splash( Vec3( to[0], to[1], *water ), length * 0.5f, -velocity[2] );
}
