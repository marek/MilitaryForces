#include "control.h"
#include <algorithm>

float HeloControl::share( const Bots::Mind& c, float yaw, float speed, bool sideways )
{
	const vec3_t travel = { 0, yaw, 0 }, body = { 0, c.ps.vehicleAngles[YAW], 0 };
	vec3_t dir, forward, right;
	AngleVectors( travel, dir, nullptr, nullptr );
	AngleVectors( body, forward, right, nullptr );
	return DotProduct( dir, sideways ? right : forward ) * speed / std::max( 1.0f, static_cast<float>( c.veh.maxspeed ) );
}

// a few degrees off causes drift
void HeloControl::pitchTo( Bots::Mind& c, float pitch )
{
	const float error = std::clamp( pitch, -maxPitch, maxPitch ) - c.ps.vehicleAngles[PITCH];
	if( error > levelling )
		c.cmd.forwardmove = moveFull;
	else if( error < -levelling )
		c.cmd.forwardmove = -moveFull;
}

void HeloControl::bankFor( Bots::Mind& c, float yaw, float speed )
{
	const float wanted = std::clamp( share( c, yaw, speed, true ) * maxRoll, -maxRoll * 0.8f, maxRoll * 0.8f );
	const float error = wanted - c.ps.vehicleAngles[ROLL];
	if( error > levelling )
		c.cmd.rightmove = moveFull;
	else if( error < -levelling )
		c.cmd.rightmove = -moveFull;
}

void HeloControl::tilt( Bots::Mind& c, float yaw, float speed )
{
	pitchTo( c, share( c, yaw, speed, false ) * maxPitch );
	bankFor( c, yaw, speed );
}

void HeloControl::tiltAiming( Bots::Mind& c, float yaw, float speed, float pitch )
{
	pitchTo( c, pitch );
	bankFor( c, yaw, speed );
}

float HeloControl::tiltToStop( const Bots::Mind& c, float room )
{
	// it goes at the speed its tilt gives, so levelling at the pitch rate covers half that speed for tilt / rate
	// seconds, after a moment to react
	constexpr float reaction = 0.3f;
	if( room <= 0.0f )
		return 0.0f;
	const float rate = std::max( 1.0f, c.veh.turnspeed[PITCH] );
	const float perDegree = static_cast<float>( c.veh.maxspeed ) / maxPitch;
	const float a = perDegree / (2.0f * rate), b = perDegree * reaction;
	return (sqrtf( b * b + 4.0f * a * room ) - b) / (2.0f * a);
}

void HeloControl::gear( Bots::Mind& c, bool down )
{
	if( (c.veh.caps & HC_GEAR) && ((c.ps.ONOFF & OO_GEAR) != 0) != down )
		c.cmd.buttons |= BUTTON_GEAR;
}
