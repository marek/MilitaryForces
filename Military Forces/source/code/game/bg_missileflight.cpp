#include "q_shared.h"
#include "bg_public.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
	constexpr int WEAPON_SHIFT = 16;			// trDuration holds the weapon above this bit and the burn time in msec below it
	constexpr int BURN_MASK = ( 1 << WEAPON_SHIFT ) - 1;
	constexpr float LEAST_SHARE = 0.35f;		// fraction of top speed, a slower missile cannot steer
	constexpr float LOB_START = 0.02f;			// speed at launch as a fraction of the full speed
	constexpr float GOES_OUT = 250.0f;			// msec before the end of the burn over which flame and smoke fade out
	constexpr float WIRE_STEPS = 8.0f;			// velocities are sent in steps of 1/8 unit
	constexpr float SECONDS = 0.001f, MSEC = 1000.0f;

	float dragOf( const MissileMotor& motor ) { return std::numbers::ln2_v<float> / std::max( motor.coast, 1.0f ); }

	float gainTime( const MissileFlight::State& s ) { return std::max( 0.0f, ( s.motor->topSpeed - s.speed ) / std::max( s.motor->acceleration, 1.0f ) ); }

	const MissileMotor& motorOf( int weapon )
	{
		return availableWeapons[weapon > 0 && weapon < bg_numberOfWeapons ? weapon : 0].motor;
	}

	float speedOf( const trajectory_t& path ) { return VectorLength( path.trDelta ); }

	// round as the network data does, so that server and clients compute the same path
	void setCourse( trajectory_t& path, const vec3_t from, const vec3_t direction, float speed, int time )
	{
		path.trType = TR_ACCEL;
		path.trTime = time;
		VectorCopy( from, path.trBase );
		for( int i = 0; i < 3; ++i )
			path.trDelta[i] = roundf( direction[i] * speed * WIRE_STEPS ) / WIRE_STEPS;
	}
}

float MissileFlight::State::speedAfter( float seconds ) const
{
	const float burn = std::min( seconds, burnLeft * SECONDS );
	const float pushed = speed + motor->acceleration * std::min( burn, gainTime( *this ) );
	return pushed / ( 1.0f + dragOf( *motor ) * pushed * std::max( 0.0f, seconds - burn ) );
}

float MissileFlight::State::flownAfter( float seconds ) const
{
	const float burn = std::min( seconds, burnLeft * SECONDS );
	const float gaining = std::min( burn, gainTime( *this ) );
	const float pushed = speed + motor->acceleration * gaining;
	const float drag = dragOf( *motor );
	return ( speed + pushed ) * 0.5f * gaining + pushed * ( burn - gaining ) + log1pf( drag * pushed * std::max( 0.0f, seconds - burn ) ) / drag;
}

int MissileFlight::State::usefulTime() const
{
	const float pushed = std::max( speedAfter( burnLeft * SECONDS ), 1.0f );
	const float coasting = ( 1.0f / ( LEAST_SHARE * motor->topSpeed ) - 1.0f / pushed ) / dragOf( *motor );
	return burnLeft + static_cast<int>( std::max( 0.0f, coasting ) * MSEC );
}

// awayAfter returns the distance of the target after a number of seconds
template<typename AwayAfter>
static float firstMeeting( const MissileFlight::State& missile, int guidance, AwayAfter awayAfter )
{
	constexpr float step = 0.1f;
	const float until = std::min( guidance, missile.usefulTime() ) * SECONDS;
	float before = awayAfter( 0.0f );
	for( float seconds = step; seconds < until + step; seconds += step )
	{
		const float left = awayAfter( seconds ) - missile.flownAfter( seconds );
		if( left <= 0.0f )
			return seconds - step * left / std::min( left - before, -1.0f );
		before = left;
	}
	return MissileFlight::NEVER;
}

float MissileFlight::State::timeToMeet( float distance, float moveAway, int guidance ) const
{
	return firstMeeting( *this, guidance, [&]( float seconds ) { return distance + moveAway * seconds; } );
}

float MissileFlight::State::timeToMeet( const vec3_t apart, const vec3_t velocity, int guidance ) const
{
	return firstMeeting( *this, guidance, [&]( float seconds )
	{
		vec3_t then;
		VectorMA( apart, seconds, velocity, then );
		return VectorLength( then );
	} );
}

MissileFlight::State MissileFlight::launched( int weapon, float launcherSpeed )
{
	const MissileMotor& motor = motorOf( weapon );
	return { &motor, std::max( launcherSpeed, LEAVING_SPEED ), motor.burn };
}

MissileFlight::State MissileFlight::stateOf( const trajectory_t& path, int time )
{
	const State then{ &motorOf( path.trDuration >> WEAPON_SHIFT ), speedOf( path ), path.trDuration & BURN_MASK };
	const int since = std::max( 0, time - path.trTime );
	return { then.motor, then.speedAfter( since * SECONDS ), std::max( 0, then.burnLeft - since ) };
}

void MissileFlight::light( trajectory_t& path, int weapon, const vec3_t from, const vec3_t direction, float speed, int time )
{
	const State state = launched( weapon, speed );
	setCourse( path, from, direction, state.speed, time );
	path.trDuration = weapon << WEAPON_SHIFT | std::min( state.burnLeft, BURN_MASK );
}

float MissileFlight::keptInTurn( const MissileMotor& motor, const vec3_t from, const vec3_t to )
{
	const float rightAngles = acosf( std::clamp( DotProduct( from, to ), -1.0f, 1.0f ) ) / ( std::numbers::pi_v<float> * 0.5f );
	return powf( 1.0f - motor.turnCost, rightAngles );
}

void MissileFlight::turn( trajectory_t& path, const vec3_t at, const vec3_t direction, int time )
{
	const State state = stateOf( path, time );
	Vec3 before( path.trDelta );
	VectorNormalize( before );
	setCourse( path, at, direction, state.speed * keptInTurn( *state.motor, before, direction ), time );
	path.trDuration = ( path.trDuration & ~BURN_MASK ) | state.burnLeft;
}

void MissileFlight::fall( trajectory_t& path, const vec3_t at, int time )
{
	Vec3 velocity;
	GameShared::evaluateTrajectoryDelta( &path, time, velocity );
	path.trType = TR_GRAVITY;
	path.trTime = time;
	path.trDuration = 0;
	VectorCopy( at, path.trBase );
	VectorCopy( velocity, path.trDelta );
}

void MissileFlight::lob( trajectory_t& path, const vec3_t from, const vec3_t velocity, int burn, int time )
{
	path.trType = TR_LOB;
	path.trTime = time;
	path.trDuration = std::min( burn, BURN_MASK );
	VectorCopy( from, path.trBase );
	VectorCopy( velocity, path.trDelta );
}

bool MissileFlight::tooSlow( const State& state )
{
	return !state.burnLeft && state.speed < LEAST_SHARE * state.motor->topSpeed;
}

int MissileFlight::burnEnd( const trajectory_t& path )
{
	return path.trTime + ( path.trDuration & BURN_MASK );
}

float MissileFlight::burning( const trajectory_t& path, int time )
{
	// only these two store a burn time, other motors are always on
	if( path.trType != TR_ACCEL && path.trType != TR_LOB )
		return path.trType == TR_GRAVITY ? 0.0f : 1.0f;
	return std::clamp( ( burnEnd( path ) - time ) / GOES_OUT, 0.0f, 1.0f );
}

float MissileFlight::lobTime( const trajectory_t& path, int time )
{
	const float seconds = ( time - path.trTime ) * SECONDS, burn = path.trDuration * SECONDS;
	const float pushed = std::clamp( seconds, 0.0f, burn );
	const float gained = burn > 0.0f ? ( 1.0f - LOB_START ) * pushed * pushed / ( 2.0f * burn ) : 0.0f;
	return LOB_START * std::min( seconds, burn ) + gained + std::max( seconds - burn, 0.0f );
}

float MissileFlight::lobSpeed( const trajectory_t& path, int time )
{
	const float burnt = path.trDuration > 0 ? static_cast<float>( time - path.trTime ) / path.trDuration : 1.0f;
	return std::lerp( LOB_START, 1.0f, std::clamp( burnt, 0.0f, 1.0f ) );
}

void MissileFlight::positionAt( const trajectory_t& path, int time, vec3_t result )
{
	const State start = stateOf( path, path.trTime );
	const float seconds = ( time - path.trTime ) * SECONDS;
	const float flown = seconds > 0.0f ? start.flownAfter( seconds ) : start.speed * seconds;
	VectorMA( path.trBase, flown / std::max( start.speed, 1.0f ), path.trDelta, result );
}

void MissileFlight::velocityAt( const trajectory_t& path, int time, vec3_t result )
{
	VectorScale( path.trDelta, stateOf( path, time ).speed / std::max( speedOf( path ), 1.0f ), result );
}
