/*
 * $Id: g_weapon.c,v 1.3 2006-01-29 14:03:41 thebjoern Exp $
*/

// Copyright (C) 1999-2000 Id Software, Inc.
//
// g_weapon.c 
// perform the server side effects of a weapon firing

#include "g_local.h"
#include "g_entity.h"
#include "g_level.h"

/*
================
G_BounceProjectile
================
*/
// might later be of use for MFQ3

/*
======================
SnapVectorTowards

Round a vector to integers for more efficient network
transmission, but make sure that it rounds towards a given point
rather than blindly truncating.  This prevents it from truncating 
into a wall.
======================
*/
void SnapVectorTowards( vec3_t v, vec3_t to ) 
{
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) 
	{
		if ( to[i] <= v[i] ) 
			v[i] = static_cast<int>(v[i]);
		else 
			v[i] = static_cast<int>(v[i]) + 1;
	}
}

/*
===============
LogAccuracyHit
===============
*/
bool LogAccuracyHit( GameEntity* target, GameEntity* attacker )
{
	if( !target->takedamage_ ) 
		return false;

	if ( target == attacker ) 
		return false;

	if( !target->client_ ) 
		return false;

	if( !attacker->client_ ) 
		return false;

	if( target->client_->ps_.stats[STAT_HEALTH] <= 0 ) 
		return false;

	if ( OnSameTeam( target, attacker ) ) 
		return false;

	return true;
}


/*
===============
FireWeapon
===============
*/
void FireWeapon( GameEntity *ent ) 
{
	// The weapon is the one the player has selected now. What the entity shows other players can still be the
	// weapon of the vehicle before this one for a frame after a spawn, and nothing is fired on that
	const int weapon = ent->client_->ps_.weaponIndex;
	if( weapon <= 0 || weapon >= bg_numberOfWeapons )
		return;
	ent->client_->accuracy_shots_++;

	// a stealth aircraft gives itself away with what leaves its bay, not with its gun
	if( (availableVehicles[ent->client_->vehicle_].flags & VF_STEALTH) && availableWeapons[weapon].type != WT_MACHINEGUN ) 
		ent->client_->ps_.timers[TIMER_REVEAL] = std::max( ent->client_->ps_.timers[TIMER_REVEAL], theLevel.time_ + stealthPenalty( ent->client_->vehicle_ ) );

	// fire the specific weapon
	switch( availableWeapons[weapon].type ) 
	{
	case WT_ANTIAIRMISSILE:
		fire_antiair( ent );
		break;
	case WT_ANTIGROUNDMISSILE:
	case WT_ANTIRADARMISSILE:
		fire_antiground( ent );
		break;
	case WT_ROCKET:
		if( availableWeapons[weapon].flags & WF_AIMED_AT_GROUND )
			fire_rocketstrike( ent );
		else
			fire_ffar( ent );
		break;
	case WT_IRONBOMB:
	case WT_GUIDEDBOMB:
		fire_ironbomb( ent );
		break;
	case WT_MACHINEGUN:
		fire_autocannon(ent, true);
		if( availableVehicles[ent->client_->vehicle_].caps & HC_DUALGUNS ) 
			fire_autocannon(ent, true);
		break;
	case WT_BALLISTICGUN:
		fire_maingun( ent );
		break;
	case WT_FUELTANK:
		drop_fueltank( ent );
		if( availableWeapons[ent->s.weaponIndex].flags & WF_FIRE_IN_PAIRS )
			drop_fueltank( ent );
		break;
	case WT_FUELCRATE:
	case WT_AMMOCRATE:
	case WT_HEALTHCRATE:
		drop_crate( ent );
		break;
	case WT_FLAK:
		// No client flak firing yet
		break;
	case WT_NUKEBOMB:
		fire_nukebomb ( ent );
		break;
	case WT_NUKEMISSILE:
		fire_nukemissile ( ent ); 
		break;
	default:
// FIXME		G_Error( "Bad ent->s.weapon" );
		break;
	}
}

/*
===============
FireWeapon_GI
===============
*/
void FireWeapon_GI( GameEntity *ent ) 
{
	if(ent->s.eType != ET_MISC_VEHICLE)
		ent->client_->accuracy_shots_++;

	// fire the specific weapon
	switch( availableWeapons[ent->s.weaponIndex].type )
	{
	case WT_ANTIAIRMISSILE:
		LaunchMissile_GI( ent );
		break;
	case WT_FLAK:
		fire_flak_GI ( ent );
		break;
	case WT_ANTIGROUNDMISSILE:
	case WT_ANTIRADARMISSILE:
	case WT_ROCKET:
	case WT_IRONBOMB:
	case WT_GUIDEDBOMB:
	case WT_BALLISTICGUN:
	case WT_FUELTANK:
	case WT_NUKEBOMB:
	case WT_NUKEMISSILE:
		break;
	case WT_MACHINEGUN:
		fire_autocannon_GI(ent);
		break;
	default:
// FIXME		G_Error( "Bad ent->s.weapon" );
		break;
	}
}


