/*
 * $Id: bg_helomove.c,v 1.5 2005-11-21 17:28:20 thebjoern Exp $
*/

#include "q_shared.h"
#include "../qcommon/qfiles.h"
#include "bg_public.h"
#include "bg_local.h"
#include <algorithm>


constexpr float MAX_HELO_PITCH = 30.0f;
constexpr float MAX_HELO_ROLL = 40.0f;
constexpr int MAX_HELO_TARGROLL = 20;
constexpr int PFRONT = 0;
constexpr int PBACK = 1;
constexpr int PLEFT = 2;
constexpr int PRIGHT = 3;
constexpr int PFRONTC = 4;
constexpr int PBACKC = 5;
constexpr int PLEFTC = 6;
constexpr int PRIGHTC = 7;
constexpr int PMAX = 8;

/*
===================
PlayerMove::helo_FuelFlow

===================
*/

void PlayerMove::helo_FuelFlow( int throttle )
{
	int fuelflow = (20 - throttle) * 1000;

	if( pm->cmd.serverTime < pm->ps->timers[TIMER_FUEL] + fuelflow ) {
		return;
	}	

	pm->ps->stats[STAT_FUEL]--;
	if( pm->ps->stats[STAT_FUEL] <= 0 ) {
		pm->ps->stats[STAT_FUEL] = 0;
		pm->ps->throttle = pm->ps->fixed_throttle = 0;
	}

	pm->ps->timers[TIMER_FUEL] = pm->cmd.serverTime;
}


/*
===================
PM_AdjustToTerrain

===================
*/
//static void PM_AdjustToTerrainHelo( void ) 
//{
//	trace_t		tr;
//	vec3_t		dir, forward, right;
//	vec3_t		start[PMAX], end[PMAX];
//	float		hLength, hWidth, hLengthC, hWidthC;
//	int			i;
//	float		angleX, angleY, angleXC, angleYC;
//	float		heightX, heightY, heightXC, heightYC;
//	bool	fall = false;	
//	float		height;
//
//	// set the height
//	VectorSet( start[0], pm->ps->origin[0], pm->ps->origin[1], pm->ps->origin[2] + 30 );
//	VectorSet( end[0], pm->ps->origin[0], pm->ps->origin[1], pm->ps->origin[2] + pm->mins[2] - 2 );
//	pm->trace ( &tr, 
//				start[0], 
//				0,//availableVehicles[pm->vehicle].mins, 
//				0,//availableVehicles[pm->vehicle].maxs, 
//				end[0], 
//				pm->ps->clientNum, 
//				MASK_SOLID );
//	height = tr.endpos[2] - availableVehicles[pm->vehicle].mins[2] + 1;
//
//	if( tr.fraction < 1.0f ) {
//
//		// set up start and endpoints for full and close distance
//		VectorSet( dir, 0, pm->ps->vehicleAngles[1], 0 );
//		AngleVectors( dir, forward, right, 0 );
//		VectorMA( pm->ps->origin, availableVehicles[pm->vehicle].maxs[0], forward, start[PFRONT] );
//		VectorMA( pm->ps->origin, availableVehicles[pm->vehicle].mins[0], forward, start[PBACK] );
//		VectorMA( pm->ps->origin, availableVehicles[pm->vehicle].maxs[1], right, start[PRIGHT] );
//		VectorMA( pm->ps->origin, availableVehicles[pm->vehicle].mins[1], right, start[PLEFT] );
//		VectorMA( pm->ps->origin, 1, forward, start[PFRONTC] );
//		VectorMA( pm->ps->origin, -1, forward, start[PBACKC] );
//		VectorMA( pm->ps->origin, 1, right, start[PRIGHTC] );
//		VectorMA( pm->ps->origin, -1, right, start[PLEFTC] );
//		for( i = 0; i < PMAX; i++ ) {
//			VectorCopy( start[i], end[i] );
//			start[i][2] = pm->ps->origin[2] + 20;
//			end[i][2] = pm->ps->origin[2] - 40;
//		}
//		// get the projected length&width
//		VectorSubtract( start[PFRONT], start[PBACK], forward );
//		hLength = VectorLength( forward );
//		VectorSubtract( start[PRIGHT], start[PLEFT], right );
//		hWidth = VectorLength( right );
//		VectorSubtract( start[PFRONTC], start[PBACKC], forward );
//		hLengthC = VectorLength( forward );
//		VectorSubtract( start[PRIGHTC], start[PLEFTC], right );
//		hWidthC = VectorLength( right );
//
//		// do the ray tracing
//		for( i = 0; i < PMAX; i++ ) {
//			pm->trace ( &tr, 
//						start[i], 
//						vec3_origin, 
//						vec3_origin,
//						end[i], 
//						pm->ps->clientNum, 
//						MASK_SOLID );
//			VectorCopy( tr.endpos, end[i] ); // New
//			if( tr.fraction == 1 ) fall = true;
//		}
//		// New way
//		VectorSubtract( end[PFRONT], end[PBACK], forward );
//		vectoangles( forward, dir );
//		angleX = dir[0];
//		heightX = pm->ps->origin[2] + (end[PFRONT][2] - end[PBACK][2])/2;
//
//		VectorSubtract( end[PRIGHT], end[PLEFT], forward );
//		vectoangles( forward, dir );
//		angleY = dir[0];
//		heightY = pm->ps->origin[2] + (end[PRIGHT][2] - end[PLEFT][2])/2;
//
//		VectorSubtract( end[PFRONTC], end[PBACKC], forward );
//		vectoangles( forward, dir );
//		angleXC = dir[0];
//		heightXC = pm->ps->origin[2] + (end[PFRONTC][2] - end[PBACKC][2])/2;
//
//		VectorSubtract( end[PRIGHTC], end[PLEFTC], forward );
//		vectoangles( forward, dir );
//		angleYC = dir[0];
//		heightYC = pm->ps->origin[2] + (end[PRIGHTC][2] - end[PLEFTC][2])/2;
//
//		// check which one to use
//		if( !fall ) {
//			pm->ps->vehicleAngles[PITCH] = angleX;
//			pm->ps->vehicleAngles[ROLL] = angleY;
//		} else {
//			float diffp, diffr;
//			if( heightXC < heightX ) {
//				diffp = angleX - pm->ps->vehicleAngles[PITCH];
//			} else {
//				diffp = angleXC - pm->ps->vehicleAngles[PITCH];
//			}
//			while( diffp > 180 ) diffp -= 360;
//			while( diffp < -180) diffp += 360;
//			if( diffp > 0 ) {
//				pm->ps->vehicleAngles[0] += availableVehicles[pm->vehicle].turnspeed[0] * pml.frametime;
//			} else if( diffp < 0 ) {
//				pm->ps->vehicleAngles[0] -= availableVehicles[pm->vehicle].turnspeed[0] * pml.frametime;
//			}
//			if( heightYC < heightY ) {
//				diffr = angleY - pm->ps->vehicleAngles[ROLL];
//			} else {
//				diffr = angleYC - pm->ps->vehicleAngles[ROLL];
//			}
//			while( diffr > 180 ) diffr -= 360;
//			while( diffr < -180) diffr += 360;
//			if( diffr > 0 ) {
//				pm->ps->vehicleAngles[2] += availableVehicles[pm->vehicle].turnspeed[0] * pml.frametime;
//			} else if( diffr < 0 ) {
//				pm->ps->vehicleAngles[2] -= availableVehicles[pm->vehicle].turnspeed[0] * pml.frametime;
//			}
//		}
//		// set height
//		pm->ps->origin[2] = height;
//	} else {
//		pm->ps->ONOFF &= ~(OO_LANDED|OO_LANDEDTERRAIN);
//		if( pm->ps->ONOFF & OO_STALLED ) {
//			if( pm->ps->vehicleAngles[0] > 269 || pm->ps->vehicleAngles[0] < 90 ) 
//				pm->ps->vehicleAngles[0] -= availableVehicles[pm->vehicle].turnspeed[0] * pml.frametime;
//		} else {
//			if( pm->ps->vehicleAngles[0] < 89 || pm->ps->vehicleAngles[0] > 270 )
//				pm->ps->vehicleAngles[0] += availableVehicles[pm->vehicle].turnspeed[0] * pml.frametime;
//		}
////		Common::printf( "%.1f\n", pm->ps->vehicleAngles[2] );
//	}
//}

/*
===================
PM_Toggle_Gear

===================
*/
bool PlayerMove::toggle_HeloGear()
{
	if( !(availableVehicles[pm->vehicle].caps & HC_GEAR) ) {
		return false;
	}

	if( pm->ps->ONOFF & OO_LANDED ) {
		return false;
	}

	if( pm->cmd.serverTime < pm->ps->timers[TIMER_GEAR] && pm->ps->timers[TIMER_GEARANIM] ) {
		return false;
	}

	// a helicopter's gear goes up and down at any speed and in any attitude, and only when the pilot says so

	if( pm->ps->ONOFF & OO_GEAR ) {
		PlayerMove::addEvent( EV_GEAR_UP );
		pm->ps->timers[TIMER_GEARANIM] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime;
//		pm->ps->ONOFF &= ~OO_GEAR;
	}
	else {
		PlayerMove::addEvent( EV_GEAR_DOWN );
		pm->ps->timers[TIMER_GEARANIM] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime;
//		pm->ps->ONOFF |= OO_GEAR;
	}
	pm->ps->timers[TIMER_GEAR] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime + 100;
	return true;
}

void PlayerMove::helo_Brakes()
{
	if( pm->cmd.serverTime < pm->ps->timers[TIMER_BRAKE] ) return;

	if( pm->ps->ONOFF & OO_SPEEDBRAKE ) {
		pm->ps->ONOFF &= ~OO_SPEEDBRAKE;
	}
	else {
		pm->ps->ONOFF |= OO_SPEEDBRAKE;
	}

	pm->ps->timers[TIMER_BRAKE] = pm->cmd.serverTime + 500;

}

/*
===================
PlayerMove::heloAccelerate

===================
*/
void PlayerMove::heloAccelerate()
{
    float	throttle = pm->ps->fixed_throttle;
    int		maxthrottle = availableVehicles[pm->vehicle].maxthrottle;
//	int		minthrottle = availableVehicles[pm->vehicle].minthrottle;
	float	maxforwardspeed = availableVehicles[pm->vehicle].maxspeed * ( gearInAirflow() ? GEAR_DOWN_SPEED : 1.0f );
	float	maxrightspeed = maxforwardspeed;
	float	maxliftspeed = maxforwardspeed*0.00525;
	float	maxspeed = sqrt(maxforwardspeed*maxforwardspeed + 
							maxrightspeed*maxrightspeed + 
							maxliftspeed*maxliftspeed);
	float	stallspeed = static_cast<float>(availableVehicles[pm->vehicle].stallspeed);
	float	curforwardspeed;
	float	curliftspeed;
	float	curliftspeedadjust;
	float	currightspeed;
	float	curspeed;
	float	curspeedadjust;
	float	totalthrottle;
	Vec3	vehdir;
	
	// Copy Vehicle Direction
	VectorCopy( pm->ps->vehicleAngles, vehdir );
	vehdir[YAW] = AngleMod( vehdir[YAW] );

	curforwardspeed = (vehdir[PITCH]/MAX_HELO_PITCH)*availableVehicles[pm->vehicle].maxspeed * ( gearInAirflow() ? GEAR_DOWN_SPEED : 1.0f );
	currightspeed = (vehdir[ROLL]/MAX_HELO_ROLL)*availableVehicles[pm->vehicle].maxspeed * ( gearInAirflow() ? GEAR_DOWN_SPEED : 1.0f );
	// each helicopter climbs and sinks at its own rate
	const float liftRate = availableVehicles[pm->vehicle].liftRate > 0 ? availableVehicles[pm->vehicle].liftRate : 1.0f;
	curliftspeed = ( throttle > maxthrottle ? -(throttle-maxthrottle)*20 : throttle * 25 ) * liftRate;	// real vert speed	
	curliftspeedadjust = throttle > maxthrottle ? 0 : throttle * 25 * liftRate;					// adjusted vert speed, don't want down movement to effect fuel usage "more"
	// what the instruments show is what the helicopter does: over the ground no more than its top speed, however it is tilted
	const float overGround = std::min( static_cast<float>( sqrt(curforwardspeed*curforwardspeed + currightspeed*currightspeed) ), maxforwardspeed );
	curspeed = sqrt(overGround*overGround + curliftspeed*curliftspeed);						// real total speed
	curspeedadjust = sqrt(curforwardspeed*curforwardspeed + currightspeed*currightspeed + curliftspeedadjust*curliftspeedadjust);	// adjusted total speed, dont want down movement to effect throttle more
	totalthrottle = (curspeedadjust/maxspeed)*10;

	// check for fuel 
	if( pm->ps->stats[STAT_FUEL] <= 0 ) { 
		pm->ps->throttle = 0;
	}

	if( (pm->ps->ONOFF & OO_LANDED) && curspeed > stallspeed * 1.5f ) 
		curspeed = stallspeed *1.5f;

    pm->ps->speed = curspeed*10;

	pm->ps->throttle = throttle;

	// fuel flow
	PlayerMove::helo_FuelFlow( totalthrottle );

}

void PlayerMove::leanByKeys( vec3_t vehdir, const vec3_t viewdir, const vec3_t turnspeed, const Lean& most )
{
	vec3_t	diff;
	float	targroll;

	// yaw
	diff[YAW] = viewdir[YAW] - vehdir[YAW];
	if( diff[YAW] > 180 ) diff[YAW] -= 360;
	else if( diff[YAW] < -180 ) diff[YAW] += 360;
	if( diff[YAW] < -turnspeed[YAW] ) vehdir[YAW] -= turnspeed[YAW];
	else if( diff[YAW] > turnspeed[YAW]) vehdir[YAW] += turnspeed[YAW];
	else vehdir[YAW] = viewdir[YAW];

	if( pm->ps->ONOFF & OO_SPEEDBRAKE ) {
		// pitch
		if(pm->cmd.forwardmove > 0)
			vehdir[PITCH] += turnspeed[PITCH]*1.25;
		else if(pm->cmd.forwardmove < 0)
			vehdir[PITCH] -= turnspeed[PITCH]*1.25;
		if( pm->ps->ONOFF & OO_SPEEDBRAKE && pm->cmd.forwardmove == 0) {
			if(vehdir[PITCH] > 0)
				vehdir[PITCH] -= std::min(vehdir[PITCH], turnspeed[PITCH]*1.05f);
			else if(vehdir[PITCH] < 0)
				vehdir[PITCH] += std::min(-vehdir[PITCH], turnspeed[PITCH]*1.05f);
		}

		// roll
		if(pm->cmd.rightmove > 0)
			vehdir[ROLL] += turnspeed[ROLL]*2;
		else if(pm->cmd.rightmove < 0)
			vehdir[ROLL] -= turnspeed[ROLL]*2;
		
		// handle roll dependended on yaw otherwise return the vehicle ROLL to normal
		if( diff[YAW] > 1 ) targroll = -most.turning;
		else if( diff[YAW] < -1 ) targroll = most.turning;
		else targroll = 0;
		diff[ROLL] = targroll - vehdir[ROLL];
		if( diff[ROLL] < -turnspeed[ROLL] ) vehdir[ROLL] -= turnspeed[ROLL];
		else if( diff[ROLL] > turnspeed[ROLL] ) vehdir[ROLL] += turnspeed[ROLL];
		else vehdir[ROLL] = targroll;
	} else {
		// pitch
		if(pm->cmd.forwardmove > 0)
			vehdir[PITCH] += turnspeed[PITCH];
		else if(pm->cmd.forwardmove < 0)
			vehdir[PITCH] -= turnspeed[PITCH];

		// roll
		if(pm->cmd.rightmove > 0)
			vehdir[ROLL] += turnspeed[ROLL];
		else if(pm->cmd.rightmove < 0)
			vehdir[ROLL] -= turnspeed[ROLL];
	}

	// limit roll and pitch
	vehdir[PITCH] = vehdir[PITCH] < 0 ? std::max(-most.pitch, vehdir[PITCH]) : std::min (most.pitch, vehdir[PITCH]);
	vehdir[ROLL] = vehdir[ROLL] < 0 ? std::max(-most.roll, vehdir[ROLL]) : std::min (most.roll, vehdir[ROLL]);
}

// On the ground the hull lies the way the ground does, not level with the horizon: nose and one side as far
// down as the surface under it slopes, eased so that touching down does not snap it over
void PlayerMove::lieOnGround( float yaw, float pitchWas, float rollWas, float standingPitch )
{
	constexpr float groundBelow = 96.0f, settleRate = 60.0f, steepest = 30.0f;
	vec3_t below;
	trace_t ground;
	VectorCopy( pm->ps->origin, below );
	below[2] -= groundBelow - pm->mins[2];
	pm->trace( &ground, pm->ps->origin, nullptr, nullptr, below, pm->ps->clientNum, pm->tracemask, false );
	float wantPitch = 0.0f, wantRoll = 0.0f;
	if( ground.fraction < 1.0f && ground.plane.normal[2] > 0.1f )
	{
		vec3_t ahead, right;
		const vec3_t heading = { 0, yaw, 0 };
		AngleVectors( heading, ahead, right, nullptr );
		wantPitch = std::clamp( RAD2DEG( atan2( DotProduct( ground.plane.normal, ahead ), ground.plane.normal[2] ) ), -steepest, steepest );
		wantRoll = std::clamp( RAD2DEG( atan2( DotProduct( ground.plane.normal, right ), ground.plane.normal[2] ) ), -steepest, steepest );
	}
	const float step = settleRate * pml.frametime;
	pm->ps->vehicleAngles[PITCH] = pitchWas + std::clamp( AngleSubtract( wantPitch + standingPitch, pitchWas ), -step, step );
	pm->ps->vehicleAngles[ROLL] = rollWas + std::clamp( AngleSubtract( wantRoll, rollWas ), -step, step );
}

/*
===================
PlayerMove::heloMove

===================
*/

void PlayerMove::heloMove( ) 
{
    vec3_t	viewdir;
    vec3_t	vehdir;
    vec3_t	diff;
    vec3_t	turnspeed;
    bool	dead = (pm->ps->stats[STAT_HEALTH] <= 0);
	bool	verydead = (pm->ps->stats[STAT_HEALTH] <= GIB_HEALTH);
    int		i;
//	int		anim = 0;
	// Speed related stuff
    float	throttle = pm->ps->fixed_throttle;
    int		maxthrottle = availableVehicles[pm->vehicle].maxthrottle;
//	int		maxforwardspeed = availableVehicles[pm->vehicle].maxspeed;
//	int		maxrightspeed = availableVehicles[pm->vehicle].turnspeed[YAW];
//	int		maxliftspeed = maxforwardspeed*0.00525;
//	int		maxspeed = sqrt(maxforwardspeed*maxforwardspeed + maxrightspeed*maxrightspeed + maxliftspeed*maxliftspeed);
	float	curforwardspeed;
	float	curliftspeed;
	float	currightspeed;
//	float	curspeed = pm->ps->speed;
	Vec3  forwardvel,rightvel, liftvel, deltavel;
	// Turret stuff
	Vec3		forward, up;
	Vec3		temp;
	float		turret_yaw = pm->ps->turretAngle;
	float		gun_pitch = pm->ps->gunAngle;
	Vec3		turretdir;
	float		min, max;
	float		turnModifier = 1.0f;

	if( verydead ) return;

	// clear FX
	pm->ps->ONOFF &= ~OO_VAPOR;


	// gear
	if( !dead && togglePressed( BUTTON_GEAR, PMF_GEAR_HELD ) && toggle_HeloGear() ) {
		pm->ps->pm_flags |= PMF_GEAR_HELD;
	}

	// gearanim
	if( !dead && pm->ps->timers[TIMER_GEARANIM] &&
		pm->cmd.serverTime >= pm->ps->timers[TIMER_GEARANIM] ) {
		pm->ps->timers[TIMER_GEARANIM] = 0;
		if( pm->ps->ONOFF & OO_GEAR ) {
			pm->ps->ONOFF &= ~OO_GEAR;
		} else {
			pm->ps->ONOFF |= OO_GEAR;
		}
	}
	// update gear
	if( pm->updateGear ) {
		// sync anim
		if( pm->ps->ONOFF & OO_GEAR ) {
			PlayerMove::addEvent( EV_GEAR_DOWN_FULL );
		} else {
			PlayerMove::addEvent( EV_GEAR_UP_FULL );
		}
		pm->updateGear = false;
	}

	// bay
	if( availableVehicles[pm->vehicle].caps & HC_WEAPONBAY ) {
		if( !dead && togglePressed( BUTTON_WEAPONBAY, PMF_BAY_HELD ) && toggle_Bay() ) {
			pm->ps->pm_flags |= PMF_BAY_HELD;
		}

		// bayanim
		if( !dead ) {
			if( pm->ps->timers[TIMER_BAYANIM] ) {
				if( pm->cmd.serverTime >= pm->ps->timers[TIMER_BAYANIM] ) {
					pm->ps->timers[TIMER_BAYANIM] = 0;
					if( pm->ps->ONOFF & OO_WEAPONBAY ) {
						pm->ps->ONOFF &= ~OO_WEAPONBAY;
					} else {
						pm->ps->ONOFF |= OO_WEAPONBAY;
						pm->ps->timers[TIMER_BAYCLOSE] = pm->cmd.serverTime + 10000;
					}
				}
			} else {
				if( pm->ps->timers[TIMER_BAYCLOSE] && 
					pm->cmd.serverTime >= pm->ps->timers[TIMER_BAYCLOSE] ) {
					PlayerMove::toggle_Bay();
				}
			}
		}

		// update bay
		if( pm->updateBay ) {
			// sync anim
			if( pm->ps->ONOFF & OO_WEAPONBAY ) {
				PlayerMove::addEvent( EV_BAY_DOWN_FULL );
			} else {
				PlayerMove::addEvent( EV_BAY_UP_FULL );
			}
			pm->updateBay = false;
		}
	}

	// get the actual turret angles
	AngleVectors( pm->ps->vehicleAngles, forward, nullptr, up );
	RotatePointAroundVector( temp, up, forward, turret_yaw );
	vectoangles( temp, turretdir );
	turretdir[PITCH] += gun_pitch;

    // local vectors
    VectorCopy( pm->ps->vehicleAngles, vehdir );
	if( pm->ps->ONOFF & OO_LANDED ) vehdir[PITCH] = vehdir[ROLL] = 0;

	//
	// Set current speeds (Do it here to allow more realistic crash)
	//
	if((pm->ps->ONOFF & OO_LANDED) && (throttle > maxthrottle))
		pm->ps->fixed_throttle = throttle = 0;
	curforwardspeed = (vehdir[PITCH]/MAX_HELO_PITCH)*availableVehicles[pm->vehicle].maxspeed * ( gearInAirflow() ? GEAR_DOWN_SPEED : 1.0f );
	currightspeed = (vehdir[ROLL]/MAX_HELO_ROLL)*availableVehicles[pm->vehicle].maxspeed * ( gearInAirflow() ? GEAR_DOWN_SPEED : 1.0f );
	curliftspeed = ( throttle > maxthrottle ? -(throttle-maxthrottle)*20 : throttle * 25 ) * ( availableVehicles[pm->vehicle].liftRate > 0 ? availableVehicles[pm->vehicle].liftRate : 1.0f );
			// Forward speed
			VectorCopy(vehdir, forwardvel);
			forwardvel[PITCH] = 0;				// Don't let vehicle angels effect verticle acceleration
			AngleVectors(forwardvel, forwardvel, nullptr, nullptr );
			forwardvel = forwardvel * ( curforwardspeed );

			// Sideways speed
			VectorCopy(vehdir,  rightvel);
			rightvel[PITCH] = rightvel[ROLL] = 0;
			AngleVectors( rightvel,  nullptr, rightvel, nullptr );
			rightvel = rightvel * ( currightspeed );

			// Lift Speed
			VectorCopy(vehdir,  liftvel);
			liftvel[PITCH] = liftvel[YAW] = 0;
			AngleVectors( liftvel, nullptr , nullptr, liftvel );
			liftvel = liftvel * ( curliftspeed );

			// delta vel
			// a helicopter is as fast sideways or backwards as forwards: fully tilted any way it does its top speed, and
			// tilting two ways at once, or pulling collective while rolled, adds nothing to that
			deltavel = forwardvel + rightvel;
			deltavel = liftvel + deltavel;
			if( const float overGround = sqrtf( deltavel[0] * deltavel[0] + deltavel[1] * deltavel[1] ), top = availableVehicles[pm->vehicle].maxspeed * ( gearInAirflow() ? GEAR_DOWN_SPEED : 1.0f ); overGround > top )
			{
				deltavel[0] *= top / overGround;
				deltavel[1] *= top / overGround;
			}

	// brake
	if( pm->cmd.buttons & BUTTON_BRAKE ) {
		helo_Brakes();
	}
	
	// freelook - plane keeps current heading
	if( (pm->cmd.buttons & BUTTON_FREELOOK) && !dead ) {
		VectorCopy( vehdir, viewdir );
		viewdir[0] = 0;
	}
	else { // normal - plane follows camera
		VectorCopy( pm->ps->viewangles, viewdir );
	}

	// set yaw to 0 <= x <= 360
	viewdir[YAW] = AngleMod( viewdir[YAW] );
	vehdir[YAW] = AngleMod( vehdir[YAW] );
	turretdir[YAW] = AngleMod( turretdir[YAW] );
	turretdir[PITCH] = AngleMod( turretdir[PITCH] );

	// Check acceleration
	PlayerMove::heloAccelerate();

    if( dead ) {
		pm->ps->vehicleAngles[PITCH] = 30*sin(pm->ps->origin[2]/25);
		pm->ps->vehicleAngles[ROLL] = 20*sin(pm->ps->origin[2]/50);	

		VectorCopy(deltavel, pm->ps->velocity);			// copy to velocity
		pm->ps->velocity[ROLL] = -DEFAULT_GRAVITY/10;

		// dirty trick to remember bankangle
		if( pm->ps->vehicleAngles[1] <= 0 ) {
			pm->ps->vehicleAngles[1] -= availableVehicles[pm->vehicle].turnspeed[1]*1.3 * pml.frametime;
			if( pm->ps->vehicleAngles[1] < -360 ) pm->ps->vehicleAngles[1] += 360;
		}
		else {
			pm->ps->vehicleAngles[1] += availableVehicles[pm->vehicle].turnspeed[1]*1.3 * pml.frametime;
			if( pm->ps->vehicleAngles[1] > 360 ) pm->ps->vehicleAngles[1] -= 360;
		}
		slideMove_Helo();
		return;
    }

	for( i = PITCH; i <= ROLL; i++ ) {
	    turnspeed[i] = availableVehicles[pm->vehicle].turnspeed[i] * pml.frametime * ( gearInAirflow() ? GEAR_DOWN_TURN : 1.0f );
	}

	// ground movement
	if( pm->ps->ONOFF & OO_LANDED ) {
		if(!(pm->ps->ONOFF & OO_LANDEDTERRAIN)) {
			if(pm->cmd.forwardmove > 0) {
					VectorCopy(vehdir, forwardvel);
					forwardvel[PITCH] = forwardvel[ROLL] = 0;
					AngleVectors(forwardvel, forwardvel, nullptr, nullptr );
					pm->ps->speed = availableVehicles[pm->vehicle].turnspeed[PITCH];
					forwardvel = forwardvel * ( availableVehicles[pm->vehicle].turnspeed[PITCH] );
			} else if (pm->cmd.forwardmove < 0) {
					VectorCopy(vehdir, forwardvel);
					forwardvel[PITCH] = forwardvel[ROLL] = 0;
					AngleVectors(forwardvel, forwardvel, nullptr, nullptr );
					pm->ps->speed = availableVehicles[pm->vehicle].turnspeed[PITCH]*10;
					forwardvel = forwardvel * ( -availableVehicles[pm->vehicle].turnspeed[PITCH] );
			}
				
			// turn the hull
			if(pm->ps->ONOFF & OO_STALLED)
				turnModifier *= -1;

			if(pm->cmd.rightmove > 0 )
				vehdir[YAW] -= turnspeed[YAW]/2 * turnModifier;
			else if(pm->cmd.rightmove < 0 )
				vehdir[YAW] += turnspeed[YAW]/2 * turnModifier;

			deltavel = forwardvel;
		}
	// air movement
	} else {
		leanByKeys( vehdir, viewdir, turnspeed, { MAX_HELO_PITCH, MAX_HELO_ROLL, MAX_HELO_TARGROLL } );
    }

	// Show turrets
	// get the angle difference
	for( i = PITCH; i <= YAW; i++ ) {
		diff[i] = ( pm->gunnerAngles ? pm->gunnerAngles[i] : pm->ps->viewangles[i] ) - turretdir[i];
		if( diff[i] > 180 ) diff[i] -= 360;
		else if( diff[i] < -180 ) diff[i] += 360;
	}	
	// turn the turret
	if( diff[YAW] < -turnspeed[TURRET_YAW] ) turret_yaw -= turnspeed[TURRET_YAW];
	else if( diff[YAW] > turnspeed[TURRET_YAW] ) turret_yaw += turnspeed[TURRET_YAW];
	else turret_yaw += diff[YAW];
	if( turret_yaw > 180 ) turret_yaw -= 360;// limit to +- 180
	// the turret is the vehicle's gun when that is a turret, whatever else is selected
	const unsigned ownGun = availableVehicles[pm->vehicle].weapons[WP_MACHINEGUN];
	const completeWeaponData_t& turretGun = availableWeapons[ownGun && availableWeapons[ownGun].turret ? ownGun : pm->ps->weaponIndex];
	// a gun fixed to the nose still follows the look a few degrees either way, so it can be aimed with the mouse
	constexpr float fixedGunCone = 4.0f;
	const bool fixedGun = !turretGun.turret;
	min = fixedGun ? -fixedGunCone : turretGun.minturns[1];
	max = fixedGun ? fixedGunCone : turretGun.maxturns[1];
	if( max > min ) {
		if( turret_yaw > max ) turret_yaw = max;
		else if( turret_yaw < min ) turret_yaw = min;
	} else {
		if( turret_yaw > 0 && turret_yaw < min ) turret_yaw = min;
		else if( turret_yaw < 0 && turret_yaw > max ) turret_yaw = max;
	}
	if( turret_yaw < 0 ) turret_yaw += 360;// clamp back to pos
	else if( turret_yaw > 360 ) turret_yaw -= 360;

	
	// turn the gun
	if( diff[PITCH] < -turnspeed[GUN_PITCH] ) gun_pitch -= turnspeed[GUN_PITCH];
	else if( diff[PITCH] > turnspeed[GUN_PITCH] ) gun_pitch += turnspeed[GUN_PITCH];
	else gun_pitch += diff[PITCH];
	min = fixedGun ? -fixedGunCone : turretGun.minturns[0];
	max = fixedGun ? fixedGunCone : turretGun.maxturns[0];
	if( gun_pitch > 180 ) gun_pitch -= 360;// limit to +-180 to make it easier
	if( gun_pitch > max ) gun_pitch = max;
	else if( gun_pitch < min ) gun_pitch = min;
	if( gun_pitch < 0 ) gun_pitch += 360;// clamp it back to pos
	else if( gun_pitch > 360 ) gun_pitch -= 360;

	// return angles
	const float pitchWas = pm->ps->vehicleAngles[PITCH], rollWas = pm->ps->vehicleAngles[ROLL];
	VectorCopy( vehdir, pm->ps->vehicleAngles );
	if( pm->ps->ONOFF & OO_LANDED )
		lieOnGround( vehdir[YAW], pitchWas, rollWas, 0.0f );
	pm->ps->turretAngle = turret_yaw;
	pm->ps->gunAngle = gun_pitch;

	// speed
	if( pm->ps->ONOFF & OO_LANDED ) vehdir[0] = 0;
	
	// Copy final vel
	VectorCopy(deltavel, pm->ps->velocity);

	slideMove_Helo();
}

/*
===============
PM_AddTouchEnt_Plane
===============
*/
void PlayerMove::addTouchEnt_Helo( int entityNum ) {
	int		i;

	if ( entityNum == ENTITYNUM_WORLD ) {
		if( pm->ps->pm_type != PM_VEHICLE )
		    return;
	}
	if ( pm->numtouch == MAXTOUCH ) {
		return;
	}

	// see if it is already added
	for ( i = 0 ; i < pm->numtouch ; i++ ) {
		if ( pm->touchents[ i ] == entityNum ) {
			return;
		}
	}

	// add it
	pm->touchents[pm->numtouch] = entityNum;
	pm->numtouch++;
}


/*
==================
slideMove_Plane

Returns true if the velocity was clipped in some way
==================
*/
constexpr int MAX_CLIP_PLANES = 5;
bool PlayerMove::slideMove_Helo() {
	int			bumpcount, numbumps;
	Vec3		dir;
	float		d;
	int			numplanes;
	vec3_t		planes[MAX_CLIP_PLANES];
	Vec3		primal_velocity;
	Vec3		clipVelocity;
	int			i, j, k;
	trace_t	trace;
	Vec3		end;
	float		time_left;
	float		into;
	Vec3		endVelocity;
	Vec3		endClipVelocity;

	numbumps = 4;

	VectorCopy (pm->ps->velocity, primal_velocity);

	time_left = pml.frametime;

	// never turn against the ground plane
	if ( pml.groundPlane ) {
		numplanes = 1;
		VectorCopy( pml.groundTrace.plane.normal, planes[0] );
	} else {
		numplanes = 0;
	}

	// never turn against original velocity
	VectorNormalize2( pm->ps->velocity, planes[numplanes] );
	numplanes++;

	for ( bumpcount=0 ; bumpcount < numbumps ; bumpcount++ ) {
		VectorMA(pm->ps->origin, time_left, pm->ps->velocity, end );			// calculate position we are trying to move to

		// see if we can make it there
		pm->trace ( &trace, 
					pm->ps->origin, 
					pm->mins, 
					pm->maxs, 
					end, 
					pm->ps->clientNum, 
					pm->tracemask,
					false);

		if (trace.allsolid) {

			pm->trace ( &trace, 
					pm->ps->origin, 
					nullptr, 
					nullptr, 
					end, 
					pm->ps->clientNum, 
					pm->tracemask,
					false);

			if( trace.allsolid ) {
				// entity is completely trapped in another solid
				pm->ps->velocity[2] = 0;	// don't build up falling damage, but allow sideways acceleration
				return true;
			}
		}

		if (trace.fraction > 0) {
			// actually covered some distance
			VectorCopy (trace.endpos, pm->ps->origin);
		}

		if (trace.fraction == 1) {
			 break;		// moved the entire distance
		}

		// save entity for contact
		if(	trace.entityNum != ENTITYNUM_WORLD ||
			pm->ps->stats[STAT_HEALTH] <= 0 ||
			(trace.entityNum == ENTITYNUM_WORLD &&
//				!(trace.surfaceFlags & SURF_NOIMPACT) &&
			!(trace.surfaceFlags & SURF_SKY)) ) {
			PlayerMove::addTouchEnt_Helo( trace.entityNum );
		}

		time_left -= time_left * trace.fraction;

		if (numplanes >= MAX_CLIP_PLANES) {
			// this shouldn't really happen
			VectorClear( pm->ps->velocity );
			return true;
		}

		//
		// if this is the same plane we hit before, nudge velocity
		// out along it, which fixes some epsilon issues with
		// non-axial planes
		//
		for ( i = 0 ; i < numplanes ; i++ ) {
			if ( DotProduct( trace.plane.normal, planes[i] ) > 0.99 ) {
				VectorAdd( trace.plane.normal, pm->ps->velocity, pm->ps->velocity );
				break;
			}
		}
		if ( i < numplanes ) {
			continue;
		}
		VectorCopy (trace.plane.normal, planes[numplanes]);
		numplanes++;

		//
		// modify velocity so it parallels all of the clip planes
		//

		// find a plane that it enters
		for ( i = 0 ; i < numplanes ; i++ ) {
			into = DotProduct( pm->ps->velocity, planes[i] );
			if ( into >= 0.1 ) {
				continue;		// move doesn't interact with the plane
			}

			// see how hard we are hitting things
			if ( -into > pml.impactSpeed ) {
				pml.impactSpeed = -into;
			}

			// slide along the plane
			PlayerMove::clipVelocity (pm->ps->velocity, planes[i], clipVelocity, OVERCLIP );

			// slide along the plane
			PlayerMove::clipVelocity (endVelocity, planes[i], endClipVelocity, OVERCLIP );

			// see if there is a second plane that the New move enters
			for ( j = 0 ; j < numplanes ; j++ ) {
				if ( j == i ) {
					continue;
				}
				if ( DotProduct( clipVelocity, planes[j] ) >= 0.1 ) {
					continue;		// move doesn't interact with the plane
				}

				// try clipping the move to the plane
				PlayerMove::clipVelocity( clipVelocity, planes[j], clipVelocity, OVERCLIP );
				PlayerMove::clipVelocity( endClipVelocity, planes[j], endClipVelocity, OVERCLIP );

				// see if it goes back into the first clip plane
				if ( DotProduct( clipVelocity, planes[i] ) >= 0 ) {
					continue;
				}

				// slide the original velocity along the crease
				CrossProduct (planes[i], planes[j], dir);
				VectorNormalize( dir );
				d = DotProduct( dir, pm->ps->velocity );
				clipVelocity = dir * ( d );

				CrossProduct (planes[i], planes[j], dir);
				VectorNormalize( dir );
				d = DotProduct( dir, endVelocity );
				endClipVelocity = dir * ( d );

				// see if there is a third plane the the New move enters
				for ( k = 0 ; k < numplanes ; k++ ) {
					if ( k == i || k == j ) {
						continue;
					}
					if ( DotProduct( clipVelocity, planes[k] ) >= 0.1 ) {
						continue;		// move doesn't interact with the plane
					}

					// stop dead at a tripple plane interaction
					VectorClear( pm->ps->velocity );
					return true;
				}
			}

			// if we have fixed all interactions, try another move
			VectorCopy( clipVelocity, pm->ps->velocity );
			endVelocity = endClipVelocity;
			break;
		}
	}

	// don't change velocity if in a timer (FIXME: is this correct?)
	if ( pm->ps->pm_time ) {
		VectorCopy( primal_velocity, pm->ps->velocity );
	}

	return ( bumpcount != 0 );
	return false;
}


