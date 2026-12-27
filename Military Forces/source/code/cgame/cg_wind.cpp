#include "cg_local.h"
#include "cg_wind.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
	constexpr float UNITS_PER_METRE = 4.35f;

	// map wind
	constexpr float BREEZE = 3.0f;				// metres per second, for maps that set no wind
	constexpr float BREEZE_YAW = 40.0f;			// degrees, wind direction for maps that set no wind
	constexpr float MEASURED_AT = 10.0f * UNITS_PER_METRE;	// height above the ground at which the wind has the map's speed
	constexpr float HEIGHT_POWER = 0.2f;		// exponent for how the wind speed grows with height, value for open country
	constexpr float HIGHEST = 600.0f * UNITS_PER_METRE;		// above this height the wind speed stops growing
	constexpr float STILL_LAYER = 2.0f * UNITS_PER_METRE;	// below this height the wind fades to nothing at the ground
	constexpr float GUSTS = 0.4f;				// strength of the gusts, as a fraction of the wind speed
	constexpr float GUST_LENGTH = 1900.0f;		// length of one gust, in units
	constexpr float GUST_TIME = 9.0f;			// seconds in which the front of a gust changes shape
	constexpr float GUST_BENDS = 0.1f;			// how much the front of a gust curves, higher values tear smoke trails apart
	constexpr float EDDIES = 0.22f;				// strength of sideways and vertical swirls, as a fraction of the wind speed
	constexpr std::array<float, 2> EDDY_LENGTHS{ 1900.0f, 900.0f };	// size of the large / small swirls, in units
	constexpr std::array<float, 2> EDDY_SHARES{ 1.0f, 0.5f };	// strength of the large / small swirls
	constexpr float EDDY_TIME = 13.0f;			// seconds in which a large swirl changes, small ones take twice as long
	constexpr float EDDY_RISE = 0.5f;			// vertical strength of the swirls, as a fraction of the sideways strength

	// grid of ground heights, filled once when the map is loaded
	constexpr int GROUND_CELLS = 48;			// cells along each side of the grid
	constexpr int GROUND_TRIES = 24;			// downward steps from the top of the map, to get below solid parts above the sky

	// wakes of aircraft
	constexpr int MAX_CRAFT = 32;				// aircraft with a wake, a new one replaces one that is out of sight
	constexpr int MAX_SAMPLES = 40;				// wake points kept for each aircraft
	constexpr int SAMPLE_TIME = 100;			// msec between two wake points
	constexpr float WAKE_LIFE = 4.0f;			// seconds a wake lasts
	constexpr int LONGEST_PAUSE = 500;			// msec an aircraft may be out of sight, after that its wake restarts
	constexpr float LONGEST_LEAP = 700.0f;		// units moved in one step, more is a teleport and restarts the wake
	constexpr float LEAST_SPEED = 100.0f;		// units per second, slower planes leave no wake, at twice this speed it has full strength
	constexpr float PUSH = 0.10f;				// speed of the air dragged along behind a plane, as a fraction of the plane's speed
	constexpr float PUSH_LIFE = 0.9f;			// seconds until that air has slowed to a third
	constexpr float PUSH_SIZE = 0.3f;			// radius of that air stream, in wingspans
	constexpr float SWIRL = 0.07f;				// air speed at the edge of a wingtip vortex core, as a fraction of the plane's speed
	constexpr float SWIRL_LIFE = 2.2f;			// seconds until the vortex has slowed to a third
	constexpr float APART = 0.39f;				// distance of each vortex from the plane's centre line, in wingspans
	constexpr float CORE = 0.22f, CORE_GROWS = 0.10f;	// radius of a vortex core in wingspans / growth per second
	constexpr float SINK = 0.02f;				// how fast a wake sinks, as a fraction of the plane's speed
	constexpr float WASH = 11.0f * UNITS_PER_METRE;	// air speed under a rotor, in units per second
	constexpr float WASH_LIFE = 1.3f;			// seconds until the rotor wash has slowed to a third
	constexpr float WASH_SIZE = 0.42f;			// radius of the rotor wash, in rotor spans
	constexpr float WIDENS = 0.35f;				// how much a wake widens per second, in spans
	constexpr float REACH = 3.0f;				// a wake has no effect farther away than this, in spans

	constexpr float CLOUD_FEELS = 0.5f;			// a wake reaches this much farther for smoke clouds, as a fraction of the cloud's radius
	constexpr float TURNS_OUT = 14.0f * UNITS_PER_METRE;	// below this height the rotor wash turns from down to outward

	constexpr float WAKE_NEAR_DISTANCE = 1.5f;		// distance for wakeNear() in spans, closer than this the air speed changes within a few units

	struct Sample
	{
		Vec3	place, left, down;
		float	strength = 0;					// units per second: speed of the plane / air speed under the rotor
		int		time = 0;
	};

	// one piece of the wake line in this frame. A Ball encloses GROUP pieces, so far ones are skipped quickly
	struct Stretch
	{
		Vec3	from, way;
		float	overLength = 0;					// 1 / length squared
	};
	struct Ball
	{
		Vec3	middle;
		float	radius = 0;
	};
	constexpr int GROUP = 6;

	struct Wake
	{
		int		entity = -1;
		int		seen = 0;
		Wind::Craft craft = Wind::Craft::Plane;
		float	size = 0;
		int		first = 0, count = 0;
		std::array<Sample, MAX_SAMPLES> samples;
		Vec3	middle;							// centre of a sphere around the whole wake
		float	radius = 0;
		int		laid = -1;						// msec, time the stretches were computed for, -1 = outdated
		std::array<Stretch, MAX_SAMPLES> stretches;
		std::array<Ball, MAX_SAMPLES / GROUP + 1> balls;

		const Sample& sample( int i ) const { return samples[( first + i ) % MAX_SAMPLES]; }
		Sample& newest() { return samples[( first + count - 1 ) % MAX_SAMPLES]; }
		void add( const Sample& s )
		{
			if( count == MAX_SAMPLES )
			{
				first = ( first + 1 ) % MAX_SAMPLES;
				--count;
			}
			samples[( first + count++ ) % MAX_SAMPLES] = s;
		}
	};

	std::array<Wake, MAX_CRAFT> wakes;
	Vec3	along, across;						// unit vectors: wind direction / to its left
	float	speed;								// units per second, at the height MEASURED_AT
	Vec3	mapMins, mapMaxs;
	std::array<float, GROUND_CELLS * GROUND_CELLS> ground;

	float wave( float turns )
	{
		const float x = turns - floorf( turns );
		return x < 0.5f ? 16.0f * x * ( 0.5f - x ) : 16.0f * ( x - 0.5f ) * ( x - 1.0f );
	}

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	float bell( float x ) { return expf( -x * x ); }

	// true if there is only sky above the place, false under a roof
	bool openAbove( const Vec3& place )
	{
		trace_t tr;
		const Vec3 from( place[0], place[1], place[2] + 1.0f ), to( place[0], place[1], mapMaxs[2] + 1.0f );
		CGame::trace( &tr, from, nullptr, nullptr, to, ENTITYNUM_NONE, MASK_SOLID );
		return !tr.startsolid && tr.fraction < 1.0f && ( tr.surfaceFlags & SURF_SKY );
	}

	void lookForGround()
	{
		CollisionModel::modelBounds( CollisionModel::inlineModel( 0 ), mapMins, mapMaxs );
		const float step = ( mapMaxs[2] - mapMins[2] ) / GROUND_TRIES;
		float lowest = mapMaxs[2];
		for( int i = 0; i < GROUND_CELLS * GROUND_CELLS; ++i )
		{
			Vec3 from( std::lerp( mapMins[0], mapMaxs[0], ( i % GROUND_CELLS + 0.5f ) / GROUND_CELLS ),
				std::lerp( mapMins[1], mapMaxs[1], ( i / GROUND_CELLS + 0.5f ) / GROUND_CELLS ), mapMaxs[2] );
			ground[i] = mapMaxs[2];
			for( int k = 0; k < GROUND_TRIES; ++k, from[2] -= step )
			{
				const Vec3 to( from[0], from[1], mapMins[2] );
				trace_t tr;
				CGame::trace( &tr, from, nullptr, nullptr, to, ENTITYNUM_NONE, MASK_SOLID | MASK_WATER );
				if( tr.startsolid || ( tr.surfaceFlags & SURF_SKY ) )
					continue;
				if( tr.fraction >= 1.0f )
					break;
				if( !openAbove( Vec3( tr.endpos ) ) )
					continue;
				lowest = std::min( lowest, ground[i] = tr.endpos[2] );
				break;
			}
		}
		for( float& height : ground )
			if( height >= mapMaxs[2] )
				height = lowest;
	}

	float heightOverGround( const Vec3& point )
	{
		float at[2];
		int cell[2];
		for( int i = 0; i < 2; ++i )
		{
			at[i] = std::clamp( ( point[i] - mapMins[i] ) / ( mapMaxs[i] - mapMins[i] ) * GROUND_CELLS - 0.5f, 0.0f, GROUND_CELLS - 1.001f );
			cell[i] = static_cast<int>( at[i] );
			at[i] -= cell[i];
		}
		const float* row = &ground[cell[1] * GROUND_CELLS + cell[0]];
		return point[2] - std::lerp( std::lerp( row[0], row[1], at[0] ), std::lerp( row[GROUND_CELLS], row[GROUND_CELLS + 1], at[0] ), at[1] );
	}

	Vec3 blowing( const Vec3& point, float height, int time )
	{
		const float over = std::clamp( height, 0.0f, HIGHEST );
		const float mean = speed * powf( over / MEASURED_AT, HEIGHT_POWER ) * smooth( over / STILL_LAYER );
		const float seconds = time * 0.001f;
		const float ahead = point.dot( along ) - speed * seconds, aside = point.dot( across );
		const float gust = wave( ahead / GUST_LENGTH + GUST_BENDS * wave( aside / GUST_LENGTH + seconds / GUST_TIME ) );
		Vec3 air = along * ( mean * ( 1.0f + GUSTS * gust ) );
		for( size_t i = 0; i < EDDY_LENGTHS.size(); ++i )
		{
			const float x = ahead / EDDY_LENGTHS[i], y = aside / EDDY_LENGTHS[i], z = point[2] / EDDY_LENGTHS[i], turning = seconds / ( EDDY_TIME * ( i + 1 ) );
			const float strength = mean * EDDIES * EDDY_SHARES[i];
			air += across * ( strength * wave( x + 0.4f * z + turning ) );
			air[2] += strength * EDDY_RISE * wave( 0.8f * x + 0.7f * y - turning );
		}
		return air;
	}

	Vec3 sunk( const Wake& wake, const Sample& s, float age )
	{
		// rotor wash slows down as it sinks
		const float way = s.strength * ( wake.craft == Wind::Craft::Helicopter ? WASH_LIFE * ( 1.0f - expf( -age / WASH_LIFE ) ) : SINK * age );
		return s.place + s.down * way;
	}

	void layOut( Wake& wake, int time )
	{
		wake.laid = time;
		const int last = wake.count - 1;
		Vec3 from = sunk( wake, wake.sample( 0 ), ( time - wake.sample( 0 ).time ) * 0.001f );
		for( int i = 0; i < last; ++i )
		{
			const Sample& next = wake.sample( i + 1 );
			const Vec3 to = sunk( wake, next, std::max( 0.0f, ( time - next.time ) * 0.001f ) );
			wake.stretches[i] = { from, to - from, 1.0f / std::max( ( to - from ).lengthSquared(), 0.01f ) };
			from = to;
		}
		for( int first = 0; first < last; first += GROUP )
		{
			const int end = std::min( first + GROUP, last );
			Ball& ball = wake.balls[first / GROUP];
			ball.middle = ( wake.stretches[first].from + wake.stretches[end - 1].from + wake.stretches[end - 1].way ) * 0.5f;
			ball.radius = 0.0f;
			for( int i = first; i < end; ++i )
				ball.radius = std::max( { ball.radius, ( wake.stretches[i].from - ball.middle ).length(), ( wake.stretches[i].from + wake.stretches[i].way - ball.middle ).length() } );
		}
	}

	// air speed from one wake, taken at its nearest point. wider: extra reach in units, used for clouds
	Vec3 wakeAt( Wake& wake, const Vec3& point, int time, float wider = 0.0f )
	{
		const float felt = wake.radius + REACH * wider;
		if( ( point - wake.middle ).lengthSquared() > felt * felt || wake.count < 2 )
			return Vec3();
		if( wake.laid != cg.time )
			layOut( wake, cg.time );
		const float reach = REACH * ( wake.size + wider );
		float nearest = reach;
		nearest *= nearest;
		int found = -1;
		float foundShare = 0.0f, beyond = 0.0f;
		Vec3 foundPlace, foundWay;
		for( int i = 0; i + 1 < wake.count; ++i )
		{
			if( i % GROUP == 0 )
			{
				const Ball& ball = wake.balls[i / GROUP];
				const float most = reach + ball.radius;
				if( ( point - ball.middle ).lengthSquared() > most * most )
				{
					i += GROUP - 1;
					continue;
				}
			}
			const Stretch& stretch = wake.stretches[i];
			const float exact = ( point - stretch.from ).dot( stretch.way ) * stretch.overLength, share = std::clamp( exact, 0.0f, 1.0f );
			const Vec3 place = stretch.from + stretch.way * share;
			const float away = ( point - place ).lengthSquared();
			if( away < nearest )
			{
				nearest = away;
				found = i;
				foundShare = share;
				foundPlace = place;
				foundWay = stretch.way;
				const bool end = ( i == 0 && exact < 0.0f ) || ( i + 2 == wake.count && exact > 1.0f );
				beyond = end ? fabsf( exact - share ) / sqrtf( stretch.overLength ) : 0.0f;
			}
		}
		if( found < 0 )
			return Vec3();
		const Sample& a = wake.sample( found );
		const Sample& b = wake.sample( found + 1 );
		const float age = ( time - ( a.time + ( b.time - a.time ) * foundShare ) ) * 0.001f;
		if( age < 0.0f || age >= WAKE_LIFE )
			return Vec3();
		const float strength = a.strength + ( b.strength - a.strength ) * foundShare;
		const float ends = bell( beyond / wake.size ) * smooth( ( WAKE_LIFE - age ) / ( 0.3f * WAKE_LIFE ) );
		const Vec3 off = point - foundPlace, left = lerp( a.left, b.left, foundShare ).normalized(), down = lerp( a.down, b.down, foundShare ).normalized();
		if( wake.craft == Wind::Craft::Helicopter )
		{
			const float wide = wake.size * ( WASH_SIZE + WIDENS * age ) + wider;
			return down * ( strength * expf( -age / WASH_LIFE ) * bell( off.length() / wide ) * ends );
		}
		const float wide = wake.size * ( PUSH_SIZE + WIDENS * age ) + wider;
		Vec3 air = foundWay.normalized() * ( strength * PUSH * expf( -age / PUSH_LIFE ) * bell( off.length() / wide ) );
		const float core = wake.size * ( CORE + CORE_GROWS * age ) + wider, swirl = strength * SWIRL * expf( -age / SWIRL_LIFE );
		const float x = off.dot( left ), z = -off.dot( down );
		for( const float side : { 1.0f, -1.0f } )
		{
			const float dx = x - side * APART * wake.size, distance = dx * dx + z * z;
			const float turning = side * swirl * 2.0f * core / ( distance + core * core );
			air += ( left * -z - down * dx ) * turning;
		}
		return air * ends;
	}

	Wake* wakeOf( int entity )
	{
		Wake* oldest = &wakes[0];
		for( Wake& wake : wakes )
		{
			if( wake.entity == entity )
				return &wake;
			if( wake.seen < oldest->seen )
				oldest = &wake;
		}
		if( oldest->entity >= 0 && cg.time >= oldest->seen && cg.time - oldest->seen <= LONGEST_PAUSE )
			return nullptr;
		oldest->count = 0;
		oldest->entity = entity;
		return oldest;
	}

	void surround( Wake& wake )
	{
		Vec3 mins( wake.sample( 0 ).place ), maxs = mins;
		float strongest = 0.0f;
		for( int i = 0; i < wake.count; ++i )
		{
			const Sample& s = wake.sample( i );
			strongest = std::max( strongest, s.strength );
			for( int k = 0; k < 3; ++k )
			{
				mins[k] = std::min( mins[k], s.place[k] );
				maxs[k] = std::max( maxs[k], s.place[k] );
			}
		}
		const float sinks = wake.craft == Wind::Craft::Helicopter ? strongest * WASH_LIFE : strongest * SINK * WAKE_LIFE;
		wake.middle = ( mins + maxs ) * 0.5f;
		wake.radius = ( maxs - mins ).length() * 0.5f + REACH * wake.size + sinks;
	}
}

void Wind::registerMap()
{
	readConfig();
	lookForGround();
	clear();
}

void Wind::readConfig()
{
	float yaw = BREEZE_YAW, metres = BREEZE;
	sscanf( CGame::configString( CS_WIND ), "%f %f", &yaw, &metres );
	const float angle = DEG2RAD( yaw );
	along = Vec3( cosf( angle ), sinf( angle ), 0.0f );
	across = Vec3( -along[1], along[0], 0.0f );
	speed = std::max( metres, 0.0f ) * UNITS_PER_METRE;
}

void Wind::clear()
{
	for( Wake& wake : wakes )
	{
		wake.entity = -1;
		wake.count = wake.seen = 0;
	}
}

Vec3 Wind::airAt( const Vec3& point, int time )
{
	if( !cg_wind.integer )
		return Vec3();
	const float height = heightOverGround( point );
	Vec3 air = blowing( point, height, time );
	for( Wake& wake : wakes )
		if( wake.count )
			air += wakeAt( wake, point, time );
	if( air[2] < 0.0f )
		air[2] *= smooth( height / STILL_LAYER );
	return air;
}

Vec3 Wind::stirredAt( const Vec3& point, float radius, int leftOut, int time )
{
	Vec3 air;
	for( Wake& wake : wakes )
	{
		if( !wake.count || wake.entity == leftOut )
			continue;
		Vec3 stirred = wakeAt( wake, point, time, radius * CLOUD_FEELS );
		if( wake.craft == Craft::Helicopter && stirred[2] < 0.0f )
		{
			const float turned = 1.0f - smooth( heightOverGround( point ) / TURNS_OUT );
			Vec3 outward = point - wake.newest().place;
			outward[2] = 0.0f;
			const float away = outward.length();
			if( away > 1.0f )
				stirred += outward * ( -stirred[2] * turned / away );
			stirred[2] *= 1.0f - turned;
		}
		air += stirred;
	}
	return air;
}

bool Wind::anyWakes()
{
	return cg_wind.integer && std::any_of( wakes.begin(), wakes.end(), []( const Wake& wake ) { return wake.count > 1; } );
}

Vec3 Wind::windAt( const Vec3& point, int time )
{
	return cg_wind.integer ? blowing( point, heightOverGround( point ), time ) : Vec3();
}

Vec3 Wind::openAt( const Vec3& point, int time )
{
	return cg_wind.integer ? blowing( point, MEASURED_AT, time ) : Vec3();
}

Vec3 Wind::mean()
{
	return cg_wind.integer ? along * speed : Vec3();
}

bool Wind::wakeNear( const Vec3& middle, float radius, int time )
{
	return cg_wind.integer && std::any_of( wakes.begin(), wakes.end(), [&]( const Wake& wake ) {
		const float reach = wake.radius + radius;
		if( wake.count < 2 || time - wake.seen > WAKE_LIFE * 1000.0f || ( middle - wake.middle ).lengthSquared() > reach * reach )
			return false;
		const float felt = WAKE_NEAR_DISTANCE * wake.size + radius;
		for( int i = 0; i + 1 < wake.count; ++i )
		{
			const Vec3 from = wake.sample( i ).place, way = wake.sample( i + 1 ).place - from;
			const float share = std::clamp( ( middle - from ).dot( way ) / std::max( way.lengthSquared(), 0.01f ), 0.0f, 1.0f );
			if( ( middle - from - way * share ).lengthSquared() < felt * felt )
				return true;
		}
		return false; } );
}

void Wind::passed( int entity, Craft craft, const Vec3& place, const Vec3& left, const Vec3& up, float size, float power )
{
	if( !cg_wind.integer )
		return;
	Wake* const found = wakeOf( entity );
	if( !found )
		return;
	Wake& wake = *found;
	if( wake.count && ( cg.time < wake.seen || cg.time - wake.seen > LONGEST_PAUSE || ( place - wake.newest().place ).length() > LONGEST_LEAP ) )
		wake.count = 0;
	wake.craft = craft;
	wake.size = size;
	wake.seen = cg.time;
	Sample now;
	now.place = place;
	now.left = left;
	now.down = -up;
	now.time = cg.time;
	now.strength = WASH * power;
	if( wake.count > 1 && cg.time - wake.sample( wake.count - 2 ).time <= SAMPLE_TIME )
		--wake.count;
	if( wake.count )
	{
		Sample& before = wake.newest();
		if( cg.time <= before.time )
			return;
		if( craft == Craft::Plane )
		{
			const float flown = ( place - before.place ).length() * 1000.0f / ( cg.time - before.time );
			now.strength = flown * power * smooth( flown / LEAST_SPEED - 1.0f );
			if( wake.count == 1 )
				before.strength = now.strength;
		}
	}
	else if( craft == Craft::Plane )
		now.strength = 0.0f;
	wake.add( now );
	wake.laid = -1;
	surround( wake );
}
