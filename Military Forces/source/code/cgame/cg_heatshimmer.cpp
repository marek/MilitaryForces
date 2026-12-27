#include "cg_local.h"
#include "cg_heatshimmer.h"
#include "cg_puffs.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	constexpr const char* shaderName = "heatShimmer";	// built into the renderer, there is no shader script for it
	constexpr int maxDiscs = 768;
	constexpr int maxFires = 32;
	constexpr float farAway = 2600.0f, farFade = 0.6f;	// max distance in units / fraction of it where the shimmer starts to fade
	constexpr float nearFade = 2.5f;		// a disc fades out when the view is closer to its edge than this many disc radii
	constexpr float leastPixels = 3.0f;		// radius in pixels, smaller discs are not drawn
	constexpr float leastStrength = 0.02f;
	constexpr float nextDisc = 0.7f;		// distance from disc to disc in radii, small enough to look like one stream

	// must match heatshimmer_fp.glsl
	constexpr int fullByte = 255;
	constexpr int largeBit = 128;
	constexpr int clearShare = 16, mostClear = 7;
	constexpr float clearStep = 24.0f;		// units per step
	constexpr int asideSteps = 15;
	constexpr float alongSteps = 2.0f, radiusSteps = 8.0f;	// steps per unit

	// a jet
	constexpr float nozzleRadius = 2.3f;	// in units (4.35 units = 1 metre)
	constexpr float maxPairRadius = 0.95f;		// two nozzles: max radius as a fraction of half the distance between them
	constexpr float idleHeat = 0.35f;		// heat at idle, as a fraction of full power without afterburner
	constexpr float burnerHeat = 1.35f;	// the same with afterburner
	constexpr float jetShort = 16.0f, jetLong = 72.0f;	// length of the stream with a cold engine / at full power, in units
	constexpr float jetWide = 1.3f, jetWider = 3.6f;	// radius of the stream at the nozzle / at its end, in nozzle radii
	constexpr float jetStrength = 0.85f, jetEnd = 0.25f;

	// a turbine in a tank
	constexpr float grilleReach = 13.0f, grilleRise = 7.0f;
	constexpr float grilleWide = 2.4f, grilleWider = 5.0f;
	constexpr float grilleIdle = 0.55f;		// heat at idle, as a fraction of full power

	// a fire
	constexpr float fireLow = 1.2f, fireHigh = 3.8f;	// in fire radii: start of the shimmer above the ground / its height
	constexpr float fireWide = 1.0f, fireWider = 1.7f;
	constexpr float fireStrength = 0.8f, fireEnd = 0.35f;
	constexpr float fireClear = 20.0f;		// in units, things closer behind the fire than this do not shimmer
	constexpr float fireDying = 0.4f;		// fraction of its burning time in which the shimmer fades out at the end

	struct Disc
	{
		Vec3	at;
		Vec3	from;			// start of the stream that the disc belongs to
		float	radius;
		float	strength;
		float	clear;			// in units, things closer behind the disc than this do not shimmer
		bool	large;
		float	distance;
	};

	struct Fire
	{
		Vec3	foot;
		float	radius;
		int		start, end;
	};

	std::array<Disc, maxDiscs> discs;
	std::array<Fire, maxFires> fires;
	int discCount;
	qhandle_t shader;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	float mix( float a, float b, float share ) { return a + ( b - a ) * share; }

	bool isJet( EngineKind kind )
	{
		return kind == EngineKind::JetFighter || kind == EngineKind::JetLight || kind == EngineKind::JetAttack || kind == EngineKind::JetBomber || kind == EngineKind::JetClassic;
	}

	void add( Disc disc )
	{
		const Vec3 to = disc.at - Vec3( cg.refdef.vieworg );
		if( to.dot( Vec3( cg.refdef.viewaxis[0] ) ) < 0.0f )
			return;
		disc.distance = to.length();
		disc.strength *= 1.0f - smooth( ( disc.distance / farAway - farFade ) / ( 1.0f - farFade ) );
		disc.strength *= smooth( ( disc.distance / disc.radius - 1.0f ) / nearFade );
		const float pixels = disc.radius / std::max( disc.distance, 1.0f ) * cg.refdef.width * 0.5f / tanf( DEG2RAD( cg.refdef.fov_x ) * 0.5f );
		if( disc.strength < leastStrength || pixels < leastPixels )
			return;
		if( discCount < maxDiscs )
		{
			discs[discCount++] = disc;
			return;
		}
		Disc& farthest = *std::max_element( discs.begin(), discs.end(), []( const Disc& a, const Disc& b ) { return a.distance < b.distance; } );
		if( disc.distance < farthest.distance )
			farthest = disc;
	}

	Vec3 turned( const VehicleMotion& motion, const Vec3& v )
	{
		return motion.axis[0] * v[0] + motion.axis[1] * v[1] + motion.axis[2] * v[2];
	}

	void stream( const Vec3& from, const Vec3& way, float reach, float rise, float wide, float wider, float strong, float weak, float clear, bool large )
	{
		for( float back = 0.0f; back <= reach; )
		{
			const float share = back / reach, radius = mix( wide, wider, share );
			add( { from + way * back + Vec3( 0, 0, rise * share * share ), from, radius, mix( strong, weak, share ), clear + back, large, 0.0f } );
			back += radius * nextDisc;
		}
	}

	Vec3 swungDown( const Vec3& way, float degrees )
	{
		const float down = DEG2RAD( degrees ), c = cosf( down ), s = sinf( down );
		return Vec3( way[0] * c - way[2] * s, way[1], way[0] * s + way[2] * c );
	}

	void jets( const VehicleMotion& motion, const completeVehicleData_t& veh )
	{
		// throttle 10 is full power, above 10 is afterburner
		const float power = motion.throttle * veh.maxthrottle / 10.0f;
		const float heat = std::min( power > 1.0f ? burnerHeat : mix( idleHeat, 1.0f, std::clamp( power, 0.0f, 1.0f ) ), burnerHeat );
		const float clear = veh.maxs[0] - veh.mins[0];
		Vec3 nozzles[MAX_EXHAUSTS];
		Vec3 ways[MAX_EXHAUSTS];
		int count = 0;
		for( const char* name : { "tag_ab1", "tag_ab2" } )
		{
			orientation_t tag;
			char tagName[MAX_QPATH];
			Q_strncpyz( tagName, name, sizeof(tagName) );
			if( count < std::min( veh.engines, MAX_EXHAUSTS ) && refExport.LerpTag( &tag, veh.handle[BP_PLANE_BODY], 0, 0, 1.0f, tagName ) )
			{
				ways[count] = Vec3( -1, 0, 0 );
				nozzles[count++] = Vec3( tag.origin );
			}
		}
		for( int i = 0; i < veh.numExhausts && !( i == 0 && count ); ++i )
		{
			ways[count] = swungDown( Vec3( veh.exhausts[i].dir ), motion.nozzles );
			nozzles[count++] = Vec3( veh.exhausts[i].pos );
		}
		const float radius = count == 2 ? std::min( nozzleRadius, fabsf( nozzles[0][1] - nozzles[1][1] ) * 0.5f * maxPairRadius ) : nozzleRadius;
		for( int i = 0; i < count; ++i )
			stream( motion.origin + turned( motion, nozzles[i] + ways[i] * radius ), turned( motion, ways[i] ), mix( jetShort, jetLong, std::min( heat, 1.0f ) ), 0.0f,
				radius * jetWide, radius * jetWider, heat * jetStrength, heat * jetEnd, clear, false );
	}

	void grille( const VehicleMotion& motion, const completeVehicleData_t& veh )
	{
		const float heat = mix( grilleIdle, 1.0f, std::clamp( fabsf( motion.throttle ), 0.0f, 1.0f ) );
		const float clear = ( veh.maxs[0] - veh.mins[0] ) * 0.5f;
		for( int i = 0; i < veh.numExhausts; ++i )
			stream( motion.origin + turned( motion, Vec3( veh.exhausts[i].pos ) ), turned( motion, Vec3( veh.exhausts[i].dir ) ), grilleReach, grilleRise,
				grilleWide, grilleWider, heat * jetStrength, heat * jetEnd, clear, false );
	}

	void draw( const Disc& disc )
	{
		const Vec3 left( cg.refdef.viewaxis[1] ), up( cg.refdef.viewaxis[2] ), way = disc.at - disc.from;
		const float right = -way.dot( left ), high = way.dot( up ), seen = sqrtf( right * right + high * high ), whole = way.length();
		const bool still = seen < 0.01f;
		const Vec3 along = still ? up : ( left * -right + up * high ) * ( 1.0f / seen );
		const Vec3 across = still ? left * -1.0f : ( left * -high + up * -right ) * ( 1.0f / seen );
		const int aside = whole > 0.0f ? static_cast<int>( seen / whole * asideSteps + 0.5f ) : 0;
		const int clear = std::min( static_cast<int>( ceilf( disc.clear / clearStep ) ), mostClear );
		const int packed[4] = { ( disc.large ? largeBit : 0 ) + clear * clearShare + aside, static_cast<int>( seen * alongSteps ),
			static_cast<int>( disc.radius * radiusSteps ), static_cast<int>( disc.strength * fullByte ) };
		polyVert_t verts[4];
		for( int i = 0; i < 4; ++i )
		{
			const bool one = i == 1 || i == 2, top = i >= 2;
			const Vec3 at = disc.at + ( across * ( one ? 1.0f : -1.0f ) + along * ( top ? 1.0f : -1.0f ) ) * disc.radius;
			at.copyTo( verts[i].xyz );
			verts[i].st[0] = one;
			verts[i].st[1] = top;
			for( int k = 0; k < 4; ++k )
				verts[i].modulate[k] = static_cast<byte>( std::clamp( packed[k], 0, fullByte ) );
		}
		refExport.AddPolyToScene( shader, 4, verts, 1 );
	}
}

void HeatShimmer::registerMedia()
{
	shader = refExport.RegisterShader( shaderName );
}

void HeatShimmer::clear()
{
	fires.fill( Fire{} );
	discCount = 0;
}

void HeatShimmer::engine( const VehicleMotion& motion )
{
	if( !cg_heatShimmer.integer )
		return;
	const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
	if( Puffs::distanceToView( motion.origin ) > farAway )
		return;
	if( isJet( veh.engineKind ) )
		jets( motion, veh );
	else if( veh.engineKind == EngineKind::GasTurbine )
		grille( motion, veh );
}

void HeatShimmer::fire( const Vec3& foot, float radius, float strength )
{
	if( !cg_heatShimmer.integer )
		return;
	stream( foot + Vec3( 0, 0, radius * fireLow ), Vec3( 0, 0, 1 ), radius * fireHigh, 0.0f, radius * fireWide, radius * fireWider,
		strength * fireStrength, strength * fireEnd, fireClear, true );
}

void HeatShimmer::burn( const Vec3& foot, float radius, int msec )
{
	Fire& oldest = *std::min_element( fires.begin(), fires.end(), []( const Fire& a, const Fire& b ) { return a.end < b.end; } );
	oldest = { foot, radius, cg.time, cg.time + msec };
}

void HeatShimmer::addToScene()
{
	for( const Fire& f : fires )
		if( cg.time >= f.start && cg.time < f.end )
			fire( f.foot, f.radius, smooth( static_cast<float>( f.end - cg.time ) / ( ( f.end - f.start ) * fireDying ) ) );
	std::sort( discs.begin(), discs.begin() + discCount, []( const Disc& a, const Disc& b ) { return a.distance > b.distance; } );
	if( shader )
		for( int i = 0; i < discCount; ++i )
			draw( discs[i] );
	discCount = 0;
}
