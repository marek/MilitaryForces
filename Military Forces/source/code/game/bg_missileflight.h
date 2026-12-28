#pragma once

// server, clients and aim prediction must all use these functions, or the missile's positions differ
// in a TR_ACCEL trajectory trDelta is the velocity at trTime, trDuration packs weapon and burn time left

struct trajectory_t;

struct MissileMotor
{
	int		burn;			// msec the motor burns, 0 = no motor
	float	acceleration;	// units per second squared
	float	topSpeed;		// units per second, the motor makes it no faster than this
	float	coast;			// units flown without the motor while the speed drops by half
	float	turnCost;		// fraction of the speed lost in a 90 degree turn
};

namespace MissileFlight
{
	// units per second, least speed at launch
	inline constexpr float LEAVING_SPEED = 100.0f;

	// a missile at some moment
	struct State
	{
		const MissileMotor*	motor;
		float				speed;
		int					burnLeft;	// msec

		float speedAfter( float seconds ) const;
		float flownAfter( float seconds ) const;
		// msec until the missile is too slow, see tooSlow()
		int usefulTime() const;
		// returns seconds or NEVER. moveAway: speed of the target away from the missile, guidance: msec
		float timeToMeet( float distance, float moveAway, int guidance ) const;
		// apart: target position relative to the missile, velocity: assumed to stay the same
		float timeToMeet( const vec3_t apart, const vec3_t velocity, int guidance ) const;
	};
	inline constexpr float NEVER = 99.0f;

	State launched( int weapon, float launcherSpeed );
	State stateOf( const trajectory_t& path, int time );

	void light( trajectory_t& path, int weapon, const vec3_t from, const vec3_t direction, float speed, int time );
	void turn( trajectory_t& path, const vec3_t at, const vec3_t direction, int time );
	void fall( trajectory_t& path, const vec3_t at, int time );

	bool tooSlow( const State& state );
	// fraction of the speed left after a turn, from and to are unit vectors
	float keptInTurn( const MissileMotor& motor, const vec3_t from, const vec3_t to );

	// the path of a throw with that velocity. The missile starts slowly and speeds up along it for burn msec
	void lob( trajectory_t& path, const vec3_t from, const vec3_t velocity, int burn, int time );

	// 1 = the motor burns, falls to 0 while it goes out
	float burning( const trajectory_t& path, int time );
	int burnEnd( const trajectory_t& path );

	// seconds a TR_LOB missile would need to get as far without the slow start
	float lobTime( const trajectory_t& path, int time );
	// its speed as a fraction of the speed without the slow start
	float lobSpeed( const trajectory_t& path, int time );

	void positionAt( const trajectory_t& path, int time, vec3_t result );
	void velocityAt( const trajectory_t& path, int time, vec3_t result );
}
