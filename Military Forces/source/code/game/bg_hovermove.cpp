#include "q_shared.h"
#include "../qcommon/qfiles.h"
#include "bg_public.h"
#include "bg_local.h"
#include <algorithm>
#include <cmath>

// hover flight of HC_VECTORED_THRUST planes: keys as in a helicopter, the tilt sets the wanted speed

namespace
{
	constexpr float swingSeconds = 2.5f;		// seconds the nozzles take from straight back to straight down
	constexpr float flyOffSpeed = 1.3f;			// top speed while hovering with the gear up, in stall speeds
	constexpr float wingTakesOver = 1.15f;		// hovering ends at this speed, in stall speeds. Must be above the hover entry speed or it switches back
	constexpr float nozzlesAtStall = 0.6f;		// position of the nozzles at stall speed with the gear up, 0 = back, 1 = down
	constexpr float carriesFrom = 0.4f, carriesAll = 0.9f;	// nozzle position (0 to 1) at which they start to carry the weight / carry all of it
	constexpr float leastPull = 0.3f;			// fraction of hover.pull that is left while the nozzles point back
	constexpr float brakingPull = 1.5f;			// hover.pull is multiplied by this while braking
	constexpr float ontoWing = 150.0f;			// units per second squared, how fast the velocity turns to the direction of winged flight
	constexpr float clearance = 8.0f;			// units, with less room under the wheels it is landing and cannot start to hover
	constexpr float wheel = 6.0f;				// units, half the width of the box that is traced to find the ground
	constexpr float bumpSeconds = 0.1f;			// seconds it looks ahead for obstacles while rolling on terrain
	constexpr int	powerHolding = 8, powerMost = 10, powerLeast = 6;	// throttle that is shown and heard, no effect on flight: steady / climbing or speeding up / sinking

	float towards( float from, float to, float step )
	{
		return from + std::clamp( to - from, -step, step );
	}
}

float PlayerMove::nozzleShare() const
{
	return pm->vehicle >= 0 && (availableVehicles[pm->vehicle].caps & HC_VECTORED_THRUST) ? pm->ps->gunAngle / NOZZLES_DOWN : 0.0f;
}

void PlayerMove::swingNozzles( float share )
{
	pm->ps->gunAngle = towards( pm->ps->gunAngle, share * NOZZLES_DOWN, NOZZLES_DOWN / swingSeconds * pml.frametime );
}

bool PlayerMove::flyOnNozzles()
{
	if( !(availableVehicles[pm->vehicle].caps & HC_VECTORED_THRUST) )
		return false;
	if( pm->ps->stats[STAT_HEALTH] <= 0 || pm->ps->stats[STAT_FUEL] <= 0 )
		endHover();
	else if( liftsOff() )
	{
		pm->ps->ONOFF &= ~(OO_LANDED|OO_LANDEDTERRAIN|OO_STALLED);
		pm->ps->ONOFF |= OO_HOVER;
		pm->ps->fixed_throttle = 1;
	}
	if( pm->ps->ONOFF & OO_HOVER )
	{
		hoverMove();
		return true;
	}
	swingNozzles( 0.0f );
	return false;
}

bool PlayerMove::liftsOff() const
{
	if( !(pm->ps->ONOFF & OO_LANDED) || !(pm->cmd.buttons & BUTTON_INCREASE) )
		return false;
	// a rolling take-off is not possible on open ground, on a runway the wheel brakes choose between the two
	return (pm->ps->ONOFF & OO_LANDEDTERRAIN) || ((pm->ps->ONOFF & OO_SPEEDBRAKE) && pm->ps->speed == 0);
}

// fails when stalled or about to touch the ground
bool PlayerMove::beginHover()
{
	const completeVehicleData_t& veh = availableVehicles[pm->vehicle];
	if( !(veh.caps & HC_VECTORED_THRUST) || (pm->ps->ONOFF & (OO_LANDED|OO_STALLED)) )
		return false;
	if( pm->ps->stats[STAT_HEALTH] <= 0 || pm->ps->stats[STAT_FUEL] <= 0 )
		return false;
	if( !(pm->ps->ONOFF & OO_GEAR) && nozzleShare() <= 0.0f )
		return false;
	trace_t	ground;
	vec3_t	below, wheelMins = { -wheel, -wheel, 0 }, wheelMaxs = { wheel, wheel, 0 };
	VectorCopy( pm->ps->origin, below );
	below[2] += veh.mins[2] - veh.gearheight - clearance;
	pm->trace( &ground, pm->ps->origin, wheelMins, wheelMaxs, below, pm->ps->clientNum, pm->tracemask, false );
	if( ground.fraction < 1.0f )
		return false;
	pm->ps->ONOFF |= OO_HOVER;
	pm->ps->fixed_throttle = 0;
	return true;
}

void PlayerMove::endHover()
{
	if( !(pm->ps->ONOFF & OO_HOVER) )
		return;
	vec3_t	heading = { 0, pm->ps->vehicleAngles[YAW], 0 }, ahead;
	AngleVectors( heading, ahead, nullptr, nullptr );
	pm->ps->ONOFF &= ~OO_HOVER;
	pm->ps->speed = static_cast<int>( std::max( 0.0f, DotProduct( pm->ps->velocity, ahead ) ) * 10.0f );
	pm->ps->fixed_throttle = pm->ps->stats[STAT_FUEL] > 0 ? availableVehicles[pm->vehicle].maxthrottle : 0;
}

void PlayerMove::hover_FuelFlow()
{
	if( pm->cmd.serverTime < pm->ps->timers[TIMER_FUEL] + availableVehicles[pm->vehicle].hover.fuelInterval )
		return;
	pm->ps->stats[STAT_FUEL] = std::max( 0, pm->ps->stats[STAT_FUEL] - 1 );
	pm->ps->timers[TIMER_FUEL] = pm->cmd.serverTime;
}

void PlayerMove::hoverVelocity( const vec3_t angles )
{
	const completeVehicleData_t& veh = availableVehicles[pm->vehicle];
	const HoverData& hover = veh.hover;
	const float stall = static_cast<float>( veh.stallspeed );
	const bool gearUp = !(pm->ps->ONOFF & OO_GEAR);
	const bool braking = (pm->ps->ONOFF & OO_SPEEDBRAKE) && !pm->cmd.forwardmove && !pm->cmd.rightmove;
	const int over = pm->ps->fixed_throttle - veh.maxthrottle;

	vec3_t	heading = { 0, angles[YAW], 0 }, ahead, right;
	AngleVectors( heading, ahead, right, nullptr );
	float	forward = DotProduct( pm->ps->velocity, ahead ), side = DotProduct( pm->ps->velocity, right ), up = pm->ps->velocity[2];

	swingNozzles( gearUp ? 1.0f - (1.0f - nozzlesAtStall) * std::clamp( forward / stall, 0.0f, 1.0f ) : 1.0f );
	const float carried = std::clamp( std::max( (nozzleShare() - carriesFrom) / (carriesAll - carriesFrom), forward / stall ), 0.0f, 1.0f );
	const float pitch = angles[PITCH] / hover.maxTilt, roll = angles[ROLL] / hover.maxTilt;
	const float wantForward = pitch * (pitch < 0.0f ? hover.backSpeed : gearUp ? stall * flyOffSpeed : hover.forwardSpeed) * carried;
	const float wantSide = roll * hover.sideSpeed * carried;
	const float wantUp = over > 0 ? -over * hover.sinkStep : pm->ps->fixed_throttle * hover.climbStep * carried;

	const float step = hover.pull * std::max( nozzleShare(), leastPull ) * pml.frametime;
	forward = towards( forward, wantForward, braking ? step * brakingPull : step );
	side = towards( side, wantSide, braking ? step * brakingPull : step );
	up = towards( up, wantUp, step );
	for( int i = 0; i < 3; i++ )
		pm->ps->velocity[i] = ahead[i] * forward + right[i] * side;
	pm->ps->velocity[2] = up;

	const bool working = over <= 0 && (pm->ps->fixed_throttle > 0 || forward < wantForward - 1.0f);
	pm->ps->throttle = over > 0 ? powerLeast : working ? powerMost : powerHolding;

	if( gearUp && forward >= stall * wingTakesOver )
		endHover();
}

void PlayerMove::hoverMove()
{
	const HoverData& hover = availableVehicles[pm->vehicle].hover;

	pm->ps->ONOFF &= ~OO_VAPOR;
	pm->ps->vehicleAnim = 0;
	gearAndBay( false );
	if( pm->cmd.buttons & BUTTON_BRAKE )
		helo_Brakes();

	vec3_t	vehdir, viewdir;
	VectorCopy( pm->ps->vehicleAngles, vehdir );
	VectorCopy( (pm->cmd.buttons & BUTTON_FREELOOK) ? vehdir : pm->ps->viewangles, viewdir );
	viewdir[YAW] = AngleMod( viewdir[YAW] );
	vehdir[YAW] = AngleMod( vehdir[YAW] );
	const float tilt = hover.tiltRate * pml.frametime;
	const vec3_t turnspeed = { tilt, hover.turnRate * pml.frametime, tilt };

	// tilted too far: level out smoothly, a hard limit would make the plane jump
	const bool settling = nozzleShare() < 1.0f && (pm->ps->ONOFF & OO_GEAR);
	const bool tiltedTooFar = fabsf( vehdir[PITCH] ) > hover.maxTilt || fabsf( vehdir[ROLL] ) > hover.maxTilt;
	if( tiltedTooFar )
	{
		vehdir[PITCH] = towards( vehdir[PITCH], 0.0f, tilt );
		vehdir[ROLL] = towards( vehdir[ROLL], 0.0f, tilt * 2.0f );
	}
	else
	{
		leanByKeys( vehdir, viewdir, turnspeed, { hover.maxTilt, hover.maxTilt, 0.0f } );
		if( settling && !pm->cmd.forwardmove )
			vehdir[PITCH] = towards( vehdir[PITCH], 0.0f, tilt );
		if( settling && !pm->cmd.rightmove )
			vehdir[ROLL] = towards( vehdir[ROLL], 0.0f, tilt );
	}
	VectorCopy( vehdir, pm->ps->vehicleAngles );

	hoverVelocity( vehdir );
	hover_FuelFlow();
	if( pm->ps->ONOFF & OO_HOVER )
		pm->ps->speed = static_cast<int>( VectorLength( pm->ps->velocity ) * 10.0f );
	slideMove_Plane();
}

void PlayerMove::settleOnWing( const vec3_t velocityWas )
{
	const float share = nozzleShare();
	if( share <= 0.0f || (pm->ps->ONOFF & OO_LANDED) )
		return;
	Vec3 off = Vec3( velocityWas ) - Vec3( pm->ps->velocity );
	const float far = off.length(), step = ontoWing / share * pml.frametime;
	if( far > step )
		VectorMA( pm->ps->velocity, (far - step) / far, off, pm->ps->velocity );
}

bool PlayerMove::rollOnTerrain()
{
	if( pm->ps->speed == 0 )
		return false;
	trace_t	ahead;
	vec3_t	end;
	VectorMA( pm->ps->origin, bumpSeconds, pm->ps->velocity, end );
	pm->trace( &ahead, pm->ps->origin, pm->mins, pm->maxs, end, pm->ps->clientNum, pm->tracemask, false );
	if( ahead.fraction == 1.0f && !ahead.startsolid )
		return true;
	pm->ps->speed = 0;
	VectorClear( pm->ps->velocity );
	return false;
}
