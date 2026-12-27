#ifndef __BOT_CONTROL_H__
#define __BOT_CONTROL_H__

#include "../core/mind.h"

// Controllers: the keys a player would press to make the vehicle do what the steps asked for. They know how the
// vehicle answers its controls and nothing of why it is going there.

// a helicopter moves by tilting: nose down to go forward, a bank to go sideways, each by what that tilt gives in speed
struct HeloControl
{
	static constexpr float maxPitch = 30.0f;	// the forward tilt at full speed
	static constexpr float maxRoll = 40.0f;	// the bank at full sideways speed
	static constexpr float levelling = 0.75f;	// how near the wanted tilt counts as there

	// tilt to move over the ground along a heading at a speed
	static void tilt( Bots::Mind& c, float yaw, float speed );
	static void tiltAiming( Bots::Mind& c, float yaw, float speed, float pitch );

	// the most forward tilt from which it can still level and stop within that distance
	static float tiltToStop( const Bots::Mind& c, float room );

	// the gear key, pressed until the gear is down or up as wanted
	static void gear( Bots::Mind& c, bool down );

private:
	static void bankFor( Bots::Mind& c, float yaw, float speed );
	static void pitchTo( Bots::Mind& c, float pitch );
	static float share( const Bots::Mind& c, float yaw, float speed, bool sideways );
};

#endif
