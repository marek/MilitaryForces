/*
 * $Id: bg_planemove.c,v 1.6 2006-01-29 14:03:41 thebjoern Exp $
*/

#include "q_shared.h"
#include "../qcommon/qfiles.h"
#include "bg_public.h"
#include "bg_local.h"
#include <algorithm>

constexpr float TERRAIN_ROLL_SPEED = 40.0f;	// units per second, speed limit on open ground away from a runway
constexpr float NOZZLE_TURN_LOSS = 0.8f;		// fraction of the turn rate lost with the nozzles straight down
constexpr float JET_WRECK_NOSE_DROP = 40.0f;		// degrees per second
constexpr float JET_WRECK_STEEPEST = 70.0f;			// degrees, steepest dive of a shot down jet
constexpr float PROPELLER_WRECK_STEEPEST = 45.0f;	// same for a WW1 or WW2 plane
constexpr float WRECK_GRAVITY = 50.0f;				// units per second squared, real gravity is 43 at our scale
constexpr float WRECK_LEAST_SPEED = 50.0f;			// units per second, slower planes turn down as if this fast

// Pitch of a shot down plane after this frame. WW1 and WW2 planes keep flying and gravity bends their path down
static float wreckPitch( int vehicle, float pitch, float speed, float seconds )
{
	const bool jet = ( availableVehicles[vehicle].gameset & MF_GAMESET_MODERN ) != 0;
	if( pitch >= ( jet ? JET_WRECK_STEEPEST : PROPELLER_WRECK_STEEPEST ) )
		return pitch;
	if( jet )
		return pitch + JET_WRECK_NOSE_DROP * seconds;
	return pitch + RAD2DEG( WRECK_GRAVITY * cosf( DEG2RAD( pitch ) ) / std::max( speed, WRECK_LEAST_SPEED ) ) * seconds;
}



/*
===================
plane_Brakes

===================
*/
void PlayerMove::plane_Brakes()
{
	if( !(pm->ps->ONOFF & OO_LANDED) &&
		!(availableVehicles[pm->vehicle].caps & HC_SPEEDBRAKE) ) {
		return;
	}

	if( pm->cmd.serverTime < pm->ps->timers[TIMER_BRAKE] ) {
		return;
	}

	if( pm->ps->ONOFF & OO_SPEEDBRAKE ) {
		pm->ps->ONOFF &= ~OO_SPEEDBRAKE;
	}
	else {
		pm->ps->ONOFF |= OO_SPEEDBRAKE;
	}
	pm->ps->timers[TIMER_BRAKE] = pm->cmd.serverTime + 500;
}


// retractable gear that is down in flight costs speed and agility
bool PlayerMove::gearInAirflow() const
{
	return (availableVehicles[pm->vehicle].caps & HC_GEAR) && (pm->ps->ONOFF & OO_GEAR) && !(pm->ps->ONOFF & OO_LANDED);
}

// true once for each key press, holding the key has no further effect
bool PlayerMove::togglePressed( int button, int heldFlag )
{
	if( !(pm->cmd.buttons & button) ) {
		pm->ps->pm_flags &= ~heldFlag;
		return false;
	}
	return !(pm->ps->pm_flags & heldFlag);
}

/*
===================
PM_Toggle_Gear

===================
*/
bool PlayerMove::toggle_PlaneGear()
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

	if( pm->ps->speed > availableVehicles[pm->vehicle].stallspeed * 10 * SPEED_GREEN_ARC ) {
		pm->ps->timers[TIMER_GEAR] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime + 100;
		return false;
	}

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



/*
===================
PlayerMove::toggle_Bay

===================
*/
bool PlayerMove::toggle_Bay()
{
	if( !(availableVehicles[pm->vehicle].caps & HC_WEAPONBAY) ) {
		return false;
	}

	if( pm->cmd.serverTime < pm->ps->timers[TIMER_BAY] && pm->ps->timers[TIMER_BAYANIM] ) {
		return false;
	}

	if( pm->ps->ONOFF & OO_WEAPONBAY ) {
		PlayerMove::addEvent( EV_BAY_UP );
		pm->ps->timers[TIMER_BAYANIM] = pm->cmd.serverTime + availableVehicles[pm->vehicle].bayTime;
//		pm->ps->ONOFF &= ~OO_GEAR;
	}
	else {
		PlayerMove::addEvent( EV_BAY_DOWN );
		pm->ps->timers[TIMER_BAYANIM] = pm->cmd.serverTime + availableVehicles[pm->vehicle].bayTime;
//		pm->ps->ONOFF |= OO_GEAR;
	}
	pm->ps->timers[TIMER_BAY] = pm->cmd.serverTime + availableVehicles[pm->vehicle].bayTime + 100;
	pm->ps->timers[TIMER_BAYCLOSE] = 0;
	return true;
}


/*
===================
PlayerMove::plane_FuelFlow

===================
*/

void PlayerMove::plane_FuelFlow( int throttle )
{
	int fuelflow = (20 - throttle) * 1000;

	// afterburner takes additional fuel
	if( throttle > 10 ) fuelflow -= 4000;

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
PlayerMove::planeAccelerate

===================
*/
void PlayerMove::planeAccelerate()
{
    float	throttle = pm->ps->fixed_throttle;
    float	topspeed = availableVehicles[pm->vehicle].maxspeed;
    int		maxthrottle = availableVehicles[pm->vehicle].maxthrottle;
	int		minthrottle = availableVehicles[pm->vehicle].minthrottle;
    float	currspeed = static_cast<float>(pm->ps->speed)/10;
    float	stallspeed = static_cast<float>(availableVehicles[pm->vehicle].stallspeed);
    float	accel = availableVehicles[pm->vehicle].accel * pml.frametime/3;
    float	decel = accel;

    float	acceleration;

	if( gearInAirflow() ) topspeed *= GEAR_DOWN_SPEED;

	// check for overriding throttle
	if( pm->ps->stats[STAT_HEALTH] > 0 && !pm->advancedControls ) {
		if( pm->cmd.forwardmove > 0 ) throttle = maxthrottle;
		else if( pm->cmd.forwardmove < 0 ) throttle = minthrottle;
	}

	// check for fuel
	if( pm->ps->stats[STAT_FUEL] <= 0 ) throttle = 0;

	// set it back
	pm->ps->throttle = throttle;

    // accel depends on thrust
    accel *= ( 1 + ( throttle - maxthrottle ) / maxthrottle );
	if( throttle > 10 ) accel *= (throttle/10);

    // decel depends on speed
    decel *= ( 1 + ( currspeed - topspeed ) / topspeed);
	if( currspeed > topspeed ) decel *= (currspeed/topspeed);
	// decel depends on gear/brakes
	if( pm->ps->ONOFF & OO_SPEEDBRAKE ) {
		decel *= 1.7f;
	}
	if( pm->ps->ONOFF & OO_GEAR ) {
		decel *= 1.1f;
	}
	if( pm->ps->ONOFF & OO_LANDED ) {
		float factor = (stallspeed - currspeed) / stallspeed;
		if( factor > 0 ) {
			decel *= factor+1;
		}
		accel *= 0.8f;
	}
    acceleration = accel - decel;

    // accel depens on angle
	if( !(pm->ps->ONOFF & OO_LANDEDTERRAIN) )
	    acceleration += pm->ps->vehicleAngles[0]/90;

    currspeed += acceleration;
    if( currspeed < 0 )
		currspeed = 0;

	if( (pm->ps->ONOFF & OO_LANDED) && currspeed > stallspeed * 1.5f ) 
		currspeed = stallspeed *1.5f;
	if( pm->ps->ONOFF & OO_LANDEDTERRAIN )
		currspeed = std::min( currspeed, TERRAIN_ROLL_SPEED );

    if( currspeed <= stallspeed && !beginHover() ) {
		pm->ps->ONOFF |= OO_STALLED;
    }

    pm->ps->speed = currspeed*10;

	// fuel flow
	PlayerMove::plane_FuelFlow( throttle );

}

void PlayerMove::gearAndBay( bool dead )
{
	// gear
	if( !dead && togglePressed( BUTTON_GEAR, PMF_GEAR_HELD ) && toggle_PlaneGear() ) {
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

/*
===================
PlayerMove::planeMove

===================
*/

void PlayerMove::planeMove( ) 
{
    vec3_t	viewdir;
    vec3_t	vehdir;
    vec3_t	diff;
    vec3_t	turnspeed;
    float	targroll;
    bool	dead = (pm->ps->stats[STAT_HEALTH] <= 0);
	bool	verydead = (pm->ps->stats[STAT_HEALTH] <= GIB_HEALTH);
    int		i;
	int		anim = 0;
	const Vec3	velocityWas( pm->ps->velocity );
	const float	pitchWas = pm->ps->vehicleAngles[PITCH], rollWas = pm->ps->vehicleAngles[ROLL];

	if( verydead ) return;

	// clear FX
	pm->ps->ONOFF &= ~OO_VAPOR;

	gearAndBay( dead );

	// brake
	if( !dead && (pm->cmd.buttons & BUTTON_BRAKE) ) {
		plane_Brakes();
	}

    // local vectors
    VectorCopy( pm->ps->vehicleAngles, vehdir );
	if( pm->ps->ONOFF & OO_LANDED ) vehdir[0] = 0;
	// freelook - plane keeps current heading
	if( (pm->cmd.buttons & BUTTON_FREELOOK) && !dead ) {
		VectorCopy( vehdir, viewdir );
	}
	else { // normal - plane follows camera
		VectorCopy( pm->ps->viewangles, viewdir );
	}

	// set yaw to 0 <= x <= 360
	viewdir[YAW] = AngleMod( viewdir[YAW] );
	vehdir[YAW] = AngleMod( vehdir[YAW] );

	PlayerMove::planeAccelerate();

	// swing wings
	if( availableVehicles[pm->vehicle].caps & HC_SWINGWING && !dead ) {
		float speed = pm->ps->speed/10;
		float min = availableVehicles[pm->vehicle].stallspeed * 1.5f;
		float max = availableVehicles[pm->vehicle].maxspeed * 0.8f;
		float diff = max - min;
		float maxangle = availableVehicles[pm->vehicle].swingangle;
		if( speed >= min ) {
			if( speed < max ) {
				pm->ps->gunAngle = (speed - min) * (maxangle / diff);
			} else {
				pm->ps->gunAngle = maxangle;
			}
		}
	}

    if( dead ) {
		pm->ps->vehicleAngles[PITCH] = wreckPitch( pm->vehicle, pm->ps->vehicleAngles[PITCH], pm->ps->speed/10, pml.frametime );
		AngleVectors( pm->ps->vehicleAngles, pm->ps->velocity, nullptr, nullptr );
		VectorScale( pm->ps->velocity, (float)pm->ps->speed/10, pm->ps->velocity );
		// dirty trick to remember bankangle
		if( pm->ps->vehicleAngles[2] <= 0 ) {
			pm->ps->vehicleAngles[2] -= availableVehicles[pm->vehicle].turnspeed[2]/2 * pml.frametime;
			if( pm->ps->vehicleAngles[2] < -360 ) pm->ps->vehicleAngles[2] += 360;
		}
		else {
			pm->ps->vehicleAngles[2] += availableVehicles[pm->vehicle].turnspeed[2]/2 * pml.frametime;
			if( pm->ps->vehicleAngles[2] > 360 ) pm->ps->vehicleAngles[2] -= 360;
		}
		slideMove_Plane();
		return;
    }

	for( i = PITCH; i <= ROLL; i++ ) {
	    turnspeed[i] = availableVehicles[pm->vehicle].turnspeed[i] * pml.frametime * ( gearInAirflow() ? GEAR_DOWN_TURN : 1.0f );
		// no hard turns below flying speed
		if( nozzleShare() > 0.0f ) turnspeed[i] *= 1.0f - NOZZLE_TURN_LOSS * nozzleShare();
	}

	// ground movement
	if( pm->ps->ONOFF & OO_LANDED ) {
		float speed = static_cast<float>(pm->ps->speed)/10;
		if( (availableVehicles[pm->vehicle].caps & HC_TAILDRAGGER) ) {
			if( speed > availableVehicles[pm->vehicle].stallspeed/2 ) {
				vehdir[0] = 0;
			} else if( speed > (static_cast<float>(availableVehicles[pm->vehicle].stallspeed)/2 + 
							availableVehicles[pm->vehicle].tailangle) ) {
				vehdir[0] = -(static_cast<float>(availableVehicles[pm->vehicle].stallspeed)/2 - speed);
			} else {
				vehdir[0] = availableVehicles[pm->vehicle].tailangle;
			}
		} else {
			vehdir[0] = 0;
		}
		vehdir[2] = 0;
		for( i = PITCH; i <= YAW; i++ ) {
			diff[i] = viewdir[i] - vehdir[i];
			if( diff[i] > 180 ) diff[i] -= 360;
			else if( diff[i] < -180 ) diff[i] += 360;
		}
		if( speed > 0 ) {
			if( diff[YAW] < -turnspeed[YAW] ) vehdir[YAW] -= turnspeed[YAW];
			else if( diff[YAW] > turnspeed[YAW] ) vehdir[YAW] += turnspeed[YAW];
			else vehdir[YAW] = viewdir[YAW];
			if( speed > availableVehicles[pm->vehicle].stallspeed &&
				diff[PITCH] < 0 ) {
				if( diff[PITCH] < -turnspeed[PITCH] ) vehdir[PITCH] -= turnspeed[PITCH];
				else vehdir[PITCH] = viewdir[PITCH];
				pm->ps->ONOFF &= ~(OO_LANDED|OO_STALLED);
			}	
		}
	}
	// air movement
	else {
	    // stalled
	    if( pm->ps->ONOFF & OO_STALLED ) {
			if( vehdir[PITCH] < 50 ) vehdir[PITCH] += turnspeed[PITCH];
			if( vehdir[ROLL] < -5 ) vehdir[YAW] += turnspeed[YAW];
			else if( vehdir[ROLL] > 5 ) vehdir[YAW] -= turnspeed[YAW];

			if( viewdir[PITCH] >= vehdir[PITCH]  ) {//&&
				//viewdir[YAW] < vehdir[YAW] + 10 &&		// disable because it was too difficult
				//viewdir[YAW] > vehdir[YAW] - 10 ) {
				pm->ps->ONOFF &= ~OO_STALLED;
			}
//			Common::printf( "Stalled\n" );    
	    }
	    // normal flight
	    else {
//			Common::printf( "Normal\n" );
			// yaw/pitch
			for( i = PITCH; i <= YAW; i++ ) {
				diff[i] = viewdir[i] - vehdir[i];
    
				if( diff[i] > 180 ) diff[i] -= 360;
				else if( diff[i] < -180 ) diff[i] += 360;

				if( diff[i] < -turnspeed[i] ) vehdir[i] -= turnspeed[i];
				else if( diff[i] > turnspeed[i] ) vehdir[i] += turnspeed[i];
				else vehdir[i] = viewdir[i];
			}

			// roll
			if( diff[YAW] > 1 ) targroll = -90;
			else if( diff[YAW] < -1 ) targroll = 90;
			else targroll = 0;

			diff[ROLL] = targroll - vehdir[ROLL];

			if( diff[ROLL] < -turnspeed[ROLL] ) vehdir[ROLL] -= turnspeed[ROLL];
			else if( diff[ROLL] > turnspeed[ROLL] ) vehdir[ROLL] += turnspeed[ROLL];
			else vehdir[ROLL] = targroll;

			// animations dependent on movement
			if( diff[PITCH] < -8 || diff[YAW] > 8 || diff[YAW] < -8 ) {	// up
				anim = 3;
				// vapor effect on positive Gs
				if( availableVehicles[pm->vehicle].caps & HC_VAPOR ) {
					int speed = pm->ps->speed/10;
					if( diff[PITCH] < -70 || diff[YAW] > 70 || diff[YAW] < -70 ) {
						if( speed < availableVehicles[pm->vehicle].stallspeed * SPEED_GREEN_ARC &&
							speed > availableVehicles[pm->vehicle].stallspeed * SPEED_YELLOW_ARC ) {
							pm->ps->ONOFF |= OO_VAPOR;
//							pm->ps->ONOFF &= ~OO_VAPOR;
						}
					}
//					else if( diff[PITCH] < -50 || diff[YAW] > 50 || diff[YAW] < -50 ) {
//						if( speed < availableVehicles[pm->vehicle].stallspeed * SPEED_GREEN_ARC &&
//							speed > availableVehicles[pm->vehicle].stallspeed * SPEED_YELLOW_ARC ) {
//							pm->ps->ONOFF |= OO_VAPOR;
//							pm->ps->ONOFF &= ~OO_VAPOR_BIG;
//						}
//					}
				}
			}
			else if( diff[PITCH] > 8 ) { // down
				anim = 6;
			}
			if( diff[ROLL] < -8 ) {
				anim++;
			}
			else if( diff[ROLL] > 8 ) {
				anim += 2;
			}
			pm->ps->vehicleAnim = anim;

		//	Common::printf( va("anim is %d\n", anim) );
		//	Common::printf( va( "diff %.1f %.1f %.1f\n", diff[0], diff[1], diff[2] ) ); 
	      //  Common::printf( va("hdg: %.1f diff: %.1f\n", viewdir[YAW], diff[YAW]) );
	    //   Common::printf( va("view: %.1f %.1f %.1f\n", viewdir[PITCH], viewdir[YAW], viewdir[ROLL]) );
	        //Common::printf( va("move: %.1f %.1f %.1f\n", vehdir[PITCH], vehdir[YAW], vehdir[ROLL]) );
			//}
		}
		if( (availableVehicles[pm->vehicle].caps & HC_GEAR) && (pm->ps->ONOFF & OO_GEAR) &&
			(pm->ps->speed > availableVehicles[pm->vehicle].stallspeed * 10 * SPEED_GREEN_ARC) &&
			!pm->ps->timers[TIMER_GEARANIM] ) {
			PlayerMove::addEvent( EV_GEAR_UP );
//			pm->ps->ONOFF &= ~OO_GEAR;
			pm->ps->timers[TIMER_GEAR] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime + 100;
			pm->ps->timers[TIMER_GEARANIM] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime;
		}
		// wheel brakes off when airborne
		if( !(availableVehicles[pm->vehicle].caps & HC_SPEEDBRAKE) &&
			(pm->ps->ONOFF & OO_SPEEDBRAKE) ) {
			pm->ps->ONOFF &= ~ OO_SPEEDBRAKE;
		}
    }
	// return angles
	VectorCopy( vehdir, pm->ps->vehicleAngles );
	if( pm->ps->ONOFF & OO_LANDEDTERRAIN )
		lieOnGround( vehdir[YAW], pitchWas, rollWas, vehdir[PITCH] );

	// speed
	if( pm->ps->ONOFF & OO_LANDED ) vehdir[0] = 0;
	AngleVectors( vehdir, pm->ps->velocity, nullptr, nullptr );
	VectorScale( pm->ps->velocity, (float)pm->ps->speed/10, pm->ps->velocity );
	settleOnWing( velocityWas );

	if( !(pm->ps->ONOFF & OO_LANDEDTERRAIN) || rollOnTerrain() )
		slideMove_Plane();
}

void PlayerMove::planeMoveAdvanced( ) 
{
    vec3_t	viewdir;
    vec3_t	vehdir;
	Vec3	forward, right, up, temp;
    vec3_t	diff;
    vec3_t	turnspeed;
    bool	dead = (pm->ps->stats[STAT_HEALTH] <= 0);
	bool	verydead = (pm->ps->stats[STAT_HEALTH] <= GIB_HEALTH);
    int		i;
//	int		anim = 0;
	float	ratepitch, rateroll, rateyaw;
	const Vec3	velocityWas( pm->ps->velocity );
	const float	pitchWas = pm->ps->vehicleAngles[PITCH], rollWas = pm->ps->vehicleAngles[ROLL];

	if( verydead ) return;

	// clear FX
	pm->ps->ONOFF &= ~OO_VAPOR;

	gearAndBay( dead );

	// brake
	if( !dead && (pm->cmd.buttons & BUTTON_BRAKE) ) {
		plane_Brakes();
	}

    // local vectors
    VectorCopy( pm->ps->vehicleAngles, vehdir );
	if( pm->ps->ONOFF & OO_LANDED ) vehdir[0] = 0;
	// freelook - plane keeps current heading
	if( (pm->cmd.buttons & BUTTON_FREELOOK) && !dead ) {
		VectorCopy( vehdir, viewdir );
	}
	else { // normal - plane follows camera
		VectorCopy( pm->ps->viewangles, viewdir );
	}

	// set yaw to 0 <= x <= 360
	viewdir[YAW] = AngleMod( viewdir[YAW] );
	vehdir[YAW] = AngleMod( vehdir[YAW] );

	PlayerMove::planeAccelerate();

	// swing wings
	if( availableVehicles[pm->vehicle].caps & HC_SWINGWING && !dead ) {
		float speed = pm->ps->speed/10;
		float min = availableVehicles[pm->vehicle].stallspeed * 1.5f;
		float max = availableVehicles[pm->vehicle].maxspeed * 0.8f;
		float diff = max - min;
		float maxangle = availableVehicles[pm->vehicle].swingangle;
		if( speed >= min ) {
			if( speed < max ) {
				pm->ps->gunAngle = (speed - min) * (maxangle / diff);
			} else {
				pm->ps->gunAngle = maxangle;
			}
		}
	}

    if( dead ) {
		pm->ps->vehicleAngles[PITCH] = wreckPitch( pm->vehicle, pm->ps->vehicleAngles[PITCH], pm->ps->speed/10, pml.frametime );
		AngleVectors( pm->ps->vehicleAngles, pm->ps->velocity, nullptr, nullptr );
		VectorScale( pm->ps->velocity, (float)pm->ps->speed/10, pm->ps->velocity );
		// dirty trick to remember bankangle
		if( pm->ps->vehicleAngles[2] <= 0 ) {
			pm->ps->vehicleAngles[2] -= availableVehicles[pm->vehicle].turnspeed[2]/2 * pml.frametime;
			if( pm->ps->vehicleAngles[2] < -360 ) pm->ps->vehicleAngles[2] += 360;
		}
		else {
			pm->ps->vehicleAngles[2] += availableVehicles[pm->vehicle].turnspeed[2]/2 * pml.frametime;
			if( pm->ps->vehicleAngles[2] > 360 ) pm->ps->vehicleAngles[2] -= 360;
		}
		slideMove_Plane();
		return;
    }

	for( i = PITCH; i <= ROLL; i++ ) {
	    turnspeed[i] = availableVehicles[pm->vehicle].turnspeed[i] * pml.frametime * ( gearInAirflow() ? GEAR_DOWN_TURN : 1.0f );
		if( nozzleShare() > 0.0f ) turnspeed[i] *= 1.0f - NOZZLE_TURN_LOSS * nozzleShare();
	}

	// ground movement
	if( pm->ps->ONOFF & OO_LANDED ) {
		float speed = static_cast<float>(pm->ps->speed)/10;
		if( (availableVehicles[pm->vehicle].caps & HC_TAILDRAGGER) ) {
			if( speed > availableVehicles[pm->vehicle].stallspeed/2 ) {
				vehdir[0] = 0;
			} else if( speed > (static_cast<float>(availableVehicles[pm->vehicle].stallspeed)/2 + 
							availableVehicles[pm->vehicle].tailangle) ) {
				vehdir[0] = -(static_cast<float>(availableVehicles[pm->vehicle].stallspeed)/2 - speed);
			} else {
				vehdir[0] = availableVehicles[pm->vehicle].tailangle;
			}
		} else {
			vehdir[0] = 0;
		}
		vehdir[2] = 0;
		for( i = PITCH; i <= YAW; i++ ) {
			diff[i] = viewdir[i] - vehdir[i];
			if( diff[i] > 180 ) diff[i] -= 360;
			else if( diff[i] < -180 ) diff[i] += 360;
		}
		if( speed > 0 ) {
			if( diff[YAW] < -turnspeed[YAW] ) vehdir[YAW] -= turnspeed[YAW];
			else if( diff[YAW] > turnspeed[YAW] ) vehdir[YAW] += turnspeed[YAW];
			else vehdir[YAW] = viewdir[YAW];
			if( speed > availableVehicles[pm->vehicle].stallspeed &&
				diff[PITCH] < 0 ) {
				if( diff[PITCH] < -turnspeed[PITCH] ) vehdir[PITCH] -= turnspeed[PITCH];
				else vehdir[PITCH] = viewdir[PITCH];
				pm->ps->ONOFF &= ~(OO_LANDED|OO_STALLED);
			}	
		}
	}
	// air movement
	else {
	    // stalled
	    if( pm->ps->ONOFF & OO_STALLED ) {
			if( vehdir[PITCH] < 50 ) vehdir[PITCH] += turnspeed[PITCH];
			if( vehdir[ROLL] < -5 ) vehdir[YAW] += turnspeed[YAW];
			else if( vehdir[ROLL] > 5 ) vehdir[YAW] -= turnspeed[YAW];

			if( viewdir[PITCH] >= vehdir[PITCH]  ) {//&&
				//viewdir[YAW] < vehdir[YAW] + 10 &&		// disable because it was too difficult
				//viewdir[YAW] > vehdir[YAW] - 10 ) {
				pm->ps->ONOFF &= ~OO_STALLED;
			}
//			Common::printf( "Stalled\n" );    
	    }
	    // normal flight
	    else 
		{
//			Common::printf("moves: %d %d %d\n", pm->cmd.forwardmove, pm->cmd.rightmove, pm->cmd.upmove );

			ratepitch = static_cast<float>(pm->cmd.forwardmove)/127;
			rateyaw = static_cast<float>(pm->cmd.upmove)/127;
			rateroll = static_cast<float>(pm->cmd.rightmove)/127;

			AngleVectors( vehdir, forward, temp, up );
			// see anglestoaxis funcion for explanation:
			VectorSubtract( vec3_origin, temp, right );

			if( ratepitch )
			{
				RotatePointAroundVector( temp, right, forward, ratepitch );
				VectorCopy( temp, forward );
				CrossProduct( forward, right, up );
			}
			if( rateyaw )
			{
				RotatePointAroundVector( temp, up, forward, rateyaw );
				VectorCopy( temp, forward );
				CrossProduct( forward, up, right );
			}
			if( rateroll )
			{
//				vehdir[2] += rateroll;
				RotatePointAroundVector( temp, forward, up, rateroll );
				VectorCopy( temp, up );
				CrossProduct( forward, up, right );
			}

			//if( rateroll == 2 )	// debugging test
			{
				// get pitch and yaw 
				vectoangles(forward, vehdir);
				// inverted flight
				if( up[2] < 0 )
					vehdir[2] += 180;
//				vehdir[2] = AxisToRoll(forward, right, up);
			}


			while( vehdir[0] < -180 ) vehdir[0] += 360;
			while( vehdir[0] > 180 ) vehdir[0] -= 360;
			while( vehdir[1] < 0 ) vehdir[1] += 360;
			while( vehdir[1] > 360 ) vehdir[1] -= 360;
			while( vehdir[2] < -180 ) vehdir[2] += 360;
			while( vehdir[2] > 180 ) vehdir[2] -= 360;

// ende bub
		}


		if( (availableVehicles[pm->vehicle].caps & HC_GEAR) && (pm->ps->ONOFF & OO_GEAR) &&
			(pm->ps->speed > availableVehicles[pm->vehicle].stallspeed * 10 * SPEED_GREEN_ARC) &&
			!pm->ps->timers[TIMER_GEARANIM] ) {
			PlayerMove::addEvent( EV_GEAR_UP );
//			pm->ps->ONOFF &= ~OO_GEAR;
			pm->ps->timers[TIMER_GEAR] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime + 100;
			pm->ps->timers[TIMER_GEARANIM] = pm->cmd.serverTime + availableVehicles[pm->vehicle].gearTime;
		}
		// wheel brakes off when airborne
		if( !(availableVehicles[pm->vehicle].caps & HC_SPEEDBRAKE) &&
			(pm->ps->ONOFF & OO_SPEEDBRAKE) ) {
			pm->ps->ONOFF &= ~ OO_SPEEDBRAKE;
		}
    }
	// return angles
	VectorCopy( vehdir, pm->ps->vehicleAngles );
	if( pm->ps->ONOFF & OO_LANDEDTERRAIN )
		lieOnGround( vehdir[YAW], pitchWas, rollWas, vehdir[PITCH] );

	// speed
	if( pm->ps->ONOFF & OO_LANDED ) vehdir[0] = 0;
	AngleVectors( vehdir, pm->ps->velocity, nullptr, nullptr );
	VectorScale( pm->ps->velocity, (float)pm->ps->speed/10, pm->ps->velocity );
	settleOnWing( velocityWas );

	if( !(pm->ps->ONOFF & OO_LANDEDTERRAIN) || rollOnTerrain() )
		slideMove_Plane();
}





/*
===============
PlayerMove::addTouchEnt_Plane
===============
*/
void PlayerMove::addTouchEnt_Plane( int entityNum ) {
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
bool PlayerMove::slideMove_Plane() {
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

		// calculate position we are trying to move to
		VectorMA( pm->ps->origin, time_left, pm->ps->velocity, end );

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
			PlayerMove::addTouchEnt_Plane( trace.entityNum );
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
				VectorScale( dir, d, clipVelocity );

				CrossProduct (planes[i], planes[j], dir);
				VectorNormalize( dir );
				d = DotProduct( dir, endVelocity );
				VectorScale( dir, d, endClipVelocity );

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
			VectorCopy( endClipVelocity, endVelocity );
			break;
		}
	}

	// don't change velocity if in a timer (FIXME: is this correct?)
	if ( pm->ps->pm_time ) {
		VectorCopy( primal_velocity, pm->ps->velocity );
	}

	return ( bumpcount != 0 );
}


