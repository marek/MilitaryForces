/*
 * $Id: cg_event.c,v 1.8 2006-01-29 14:03:40 thebjoern Exp $
*/

#include "cg_local.h"
#include "cg_gibs.h"
#include "cg_impacts.h"
#include "cg_missiletrails.h"
#include "cg_waterspray.h"
#include "cg_vehiclefx.h"

//==========================================================================

/*
===================
CGame::placeString

Also called by scoreboard drawing
===================
*/
const char	*CGame::placeString( int rank ) {
	static char	str[64];
	char	*s, *t;

	if ( rank & RANK_TIED_FLAG ) {
		rank &= ~RANK_TIED_FLAG;
		t = "Tied for ";
	} else {
		t = "";
	}

	if ( rank == 1 ) {
		s = /* S_COLOR_BLUE */"1st"/* S_COLOR_WHITE */;		// draw in blue
	} else if ( rank == 2 ) {
		s = /* S_COLOR_RED */"2nd"/*S_COLOR_WHITE*/;		// draw in red
	} else if ( rank == 3 ) {
		s = /* S_COLOR_YELLOW */"3rd"/*S_COLOR_WHITE*/;		// draw in yellow
	} else if ( rank == 11 ) {
		s = "11th";
	} else if ( rank == 12 ) {
		s = "12th";
	} else if ( rank == 13 ) {
		s = "13th";
	} else if ( rank % 10 == 1 ) {
		s = va("%ist", rank);
	} else if ( rank % 10 == 2 ) {
		s = va("%ind", rank);
	} else if ( rank % 10 == 3 ) {
		s = va("%ird", rank);
	} else {
		s = va("%ith", rank);
	}

	Com_sprintf( str, sizeof( str ), "%s%s", t, s );
	return str;
}

//==========================================================================

/*
================
CGame::itemPickup

A New item was picked up this frame
================
*/
void CGame::itemPickup( int itemNum ) {
	cg.itemPickup = itemNum;
	cg.itemPickupTime = cg.time;
	cg.itemPickupBlendTime = cg.time;
}


/*
================
CG_PainEvent

Also called by playerstate transition
================
*/
void ClientEntity::painEvent( int health ) {
	char	*snd;

	// don't do more than two pain sounds a second
	if ( cg.time - this->pe.painTime < 500 ) {
		return;
	}

	if ( health < 25 ) {
		snd = "*pain25_1.wav";
	} else if ( health < 50 ) {
		snd = "*pain50_1.wav";
	} else if ( health < 75 ) {
		snd = "*pain75_1.wav";
	} else {
		snd = "*pain100_1.wav";
	}
	SoundSystem::startSound( nullptr, this->currentState.number, CHAN_VOICE, 
		CGame::customSound( this->currentState.number, snd ) );

	// save pain time for programitic twitch animation
	this->pe.painTime = cg.time;
	this->pe.painDirection ^= 1;
}



/*
==============
CG_EntityEvent

An entity has an event value
also called by CG_CheckPlayerstateEvents
==============
*/

#define	DEBUGNAME(x) if(cg_debugEvents.integer){CGame::printf(x"\n");}

void ClientEntity::entityEvent( vec3_t position )
{
	entityState_t	*es;
	int				event;
	Vec3			dir;
	const char		*s;
	int				clientNum;
	clientInfo_t	*ci;

	es = &this->currentState;
	event = es->event & ~EV_EVENT_BITS;

	if ( cg_debugEvents.integer ) {
		CGame::printf( "ent:%3i  event:%3i ", es->number, event );
	}

	if ( !event ) {
		DEBUGNAME("ZEROEVENT");
		return;
	}

	clientNum = es->clientNum;
	if ( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		clientNum = 0;
	}
	ci = &cgs.clientinfo[ clientNum ];

	switch ( event ) {
	//
	// movement generated events
	//

	case EV_WATER_TOUCH:
		DEBUGNAME("EV_WATER_TOUCH");
		SoundSystem::startSound (nullptr, es->number, CHAN_AUTO, cgs.media.watrInSound );
		break;
	case EV_WATER_LEAVE:
		DEBUGNAME("EV_WATER_LEAVE");
		SoundSystem::startSound (nullptr, es->number, CHAN_AUTO, cgs.media.watrOutSound );
		break;
	case EV_WATER_UNDER:
		DEBUGNAME("EV_WATER_UNDER");
		SoundSystem::startSound (nullptr, es->number, CHAN_AUTO, cgs.media.watrUnSound );
		break;
	case EV_WATER_CLEAR:
		DEBUGNAME("EV_WATER_CLEAR");
		SoundSystem::startSound (nullptr, es->number, CHAN_AUTO, CGame::customSound( es->number, "*gasp.wav" ) );
		break;

	case EV_ITEM_PICKUP:
		DEBUGNAME("EV_ITEM_PICKUP");
		{
			gitem_t	*item;
			int		index;

			index = es->eventParm;		// player predicted

			if ( index < 1 || index >= bg_numItems ) {
				break;
			}
			item = &bg_itemlist[ index ];

			// powerups and team items will have a separate global sound, this one
			// will be played at prediction time
			if ( item->giType == IT_TEAM) {
				SoundSystem::startSound (nullptr, es->number, CHAN_AUTO,	cgs.media.n_healthSound );
			} else {
				SoundSystem::startSound (nullptr, es->number, CHAN_AUTO,	SoundSystem::registerSound( item->pickup_sound, false ) );
			}

			// show icon and name on status bar
			if ( es->number == cg.snap->ps.clientNum ) {
				CGame::itemPickup( index );
			}
		}
		break;

	case EV_GLOBAL_ITEM_PICKUP:
		DEBUGNAME("EV_GLOBAL_ITEM_PICKUP");
		{
			gitem_t	*item;
			int		index;

			index = es->eventParm;		// player predicted

			if ( index < 1 || index >= bg_numItems ) {
				break;
			}
			item = &bg_itemlist[ index ];
			// powerup pickups are global
			if( item->pickup_sound ) {
				SoundSystem::startSound (nullptr, cg.snap->ps.clientNum, CHAN_AUTO, SoundSystem::registerSound( item->pickup_sound, false ) );
			}

			// show icon and name on status bar
			if ( es->number == cg.snap->ps.clientNum ) {
				CGame::itemPickup( index );
			}
		}
		break;

	//
	// weapon events
	//

	case EV_FIRE_MG:
		DEBUGNAME("EV_FIRE_WEAPON");
		if( cg_debugEvents.integer )
		{
			// the directions of the chin, top and ball positions as this client was told them
			CGame::printf( "stations %d aimed", es->eventParm );
			for( int n = 0; n < 3; n++ )
				CGame::printf( " %d %d", static_cast<int>( roundf( AngleNormalize180( es->gunPitch[n] ) ) ), static_cast<int>( roundf( AngleNormalize180( es->turretYaw[n] ) ) ) );
			CGame::printf( "\n" );
		}
		this->stationsFired = es->eventParm;
		this->fireMachinegun( false );
		break;

	case EV_FIRE_WEAPON:
		DEBUGNAME("EV_FIRE_WEAPON");
		this->fireWeapon();
		break;

	case EV_FIRE_FLARE:
		DEBUGNAME("EV_FIRE_FLARE");
		break;
	
	case EV_NUKE:
		DEBUGNAME("EV_NUKE");
		this->nukeEffect( es );
		break;

	case EV_FLAK:
		DEBUGNAME("EV_FLAK");
		this->flakEffect( es );
		break;

	//=================================================================

	//
	// other events
	//
	case EV_ITEM_POP:
		DEBUGNAME("EV_ITEM_POP");
		SoundSystem::startSound (nullptr, es->number, CHAN_AUTO, cgs.media.respawnSound );
		break;
	case EV_ITEM_RESPAWN:
		DEBUGNAME("EV_ITEM_RESPAWN");
		this->miscTime = cg.time;	// scale up from this
		SoundSystem::startSound (nullptr, es->number, CHAN_AUTO, cgs.media.respawnSound );
		break;

	//
	// missile impacts
	//
	case EV_MISSILE_HIT:
		DEBUGNAME("EV_MISSILE_HIT");
		MissileTrails::finish( es->number, Vec3( position ) );
		ByteToDir( es->eventParm, dir );
		CGame::missileHitWall( es->weaponIndex, 0, position, dir, IMPACTSOUND_DEFAULT, Impacts::strike( *es, Vec3( position ), dir, true ) );
		break;

	case EV_MISSILE_MISS:
		DEBUGNAME("EV_MISSILE_MISS");
		MissileTrails::finish( es->number, Vec3( position ) );
		ByteToDir( es->eventParm, dir );
		CGame::missileHitWall( es->weaponIndex, 0, position, dir, IMPACTSOUND_DEFAULT, Impacts::strike( *es, Vec3( position ), dir, false ) );
		break;

	case EV_MISSILE_MISS_METAL:
		DEBUGNAME("EV_MISSILE_MISS_METAL");
		MissileTrails::finish( es->number, Vec3( position ) );
		ByteToDir( es->eventParm, dir );
		CGame::missileHitWall( es->weaponIndex, 0, position, dir, IMPACTSOUND_METAL, Impacts::strike( *es, Vec3( position ), dir, false ) );
		break;

	// MFQ3 events

	case EV_VEHICLE_HIT:
		DEBUGNAME("EV_VEHICLE_HIT");
		DamageSmoke::hit( Vec3( position ), es->eventParm );
		break;

	case EV_VEHICLE_DIE:
		DEBUGNAME("EV_VEHICLE_DIE");
		CGame::genericExplosion( position, EXPLODE_VEHICLE_DIE );
		WaterSpray::wrecked( *es, Vec3( position ) );
		if( es->eventParm )
			CGame::cookOff( position, this->vehicleShown() );
		break;

	case EV_VEHICLE_GIB:
		DEBUGNAME("EV_VEHICLE_GIB");
		if( const int vehicle = this->vehicleShown(); vehicle >= 0 && ( availableVehicles[vehicle].cat & CAT_LQM ) )
			Gibs::burst( Vec3( position ) );
		else
		{
			CGame::genericExplosion( position, EXPLODE_VEHICLE_GIB );
			Wrecks::leave( this->wreckLeft() );
		}
		WaterSpray::wrecked( *es, Vec3( position ) );
		if( es->eventParm )
			CGame::cookOff( position, this->vehicleShown() );
		break;

	case EV_BUILDING_EXPLODE:
		DEBUGNAME("EV_BUILDING_EXPLODE");
		CGame::genericExplosion( position, EXPLODE_BUILDING );
		break;

	case EV_GEAR_UP_FULL:
		DEBUGNAME("EV_GEAR_UP_FULL");
		this->gearAnimStartTime = 0;
		this->gearAnim = GEAR_ANIM_STOP;
		this->gearAnimFrame = GEAR_UP;
		break;

	case EV_GEAR_UP:
		DEBUGNAME("EV_GEAR_UP");
		this->gearAnimStartTime = cg.time;
		this->gearAnim = GEAR_ANIM_UP;
		break;

	case EV_GEAR_STOP:
		DEBUGNAME("EV_GEAR_STOP");
		this->gearAnimStartTime = 0;
		this->gearAnim = GEAR_ANIM_STOP;
		break;

	case EV_GEAR_DOWN:
		DEBUGNAME("EV_GEAR_DOWN");
		this->gearAnimStartTime = cg.time;
		this->gearAnim = GEAR_ANIM_DOWN;
		break;

	case EV_GEAR_DOWN_FULL:
		DEBUGNAME("EV_GEAR_DOWN_FULL");
		this->gearAnimStartTime = 0;
		this->gearAnim = GEAR_ANIM_STOP;
		{
			// old version
			/*
			if( this->currentState.eType == ET_VEHICLE ) {
			    clientInfo_t	*ci;
				int				clientNum;
			    clientNum = this->currentState.clientNum;
				if ( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
					Common::error( ERR_DROP, "Bad clientNum on player entity (EV_GEAR_DOWN_FULL)");
				}
				ci = &cgs.clientinfo[ clientNum ];
				this->gearAnimFrame = availableVehicles[ci->vehicle].maxGearFrame;
			} else if( this->currentState.eType == ET_MISC_VEHICLE ) {
				this->gearAnimFrame = availableVehicles[this->currentState.modelindex].maxGearFrame;
			}
			*/
			// New version
			clientInfo_t	*ci;
			int				clientNum;
			clientNum = this->currentState.clientNum;
			if( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
				this->gearAnimFrame = availableVehicles[this->currentState.modelindex].maxGearFrame;
			} else {
				ci = &cgs.clientinfo[ clientNum ];
				this->gearAnimFrame = availableVehicles[ci->vehicle].maxGearFrame;
			}
		}
		break;
	
	case EV_BAY_UP_FULL:
		DEBUGNAME("EV_BAY_UP_FULL");
		this->bayAnimStartTime = 0;
		this->bayAnim = BAY_ANIM_STOP;
		this->bayAnimFrame = BAY_UP;
		break;

	case EV_BAY_UP:
		DEBUGNAME("EV_BAY_UP");
		this->bayAnimStartTime = cg.time;
		this->bayAnim = BAY_ANIM_UP;
		break;

	case EV_BAY_STOP:
		DEBUGNAME("EV_BAY_STOP");
		this->bayAnimStartTime = 0;
		this->bayAnim = BAY_ANIM_STOP;
		break;

	case EV_BAY_DOWN:
		DEBUGNAME("EV_BAY_DOWN");
		this->bayAnimStartTime = cg.time;
		this->bayAnim = BAY_ANIM_DOWN;
		break;

	case EV_BAY_DOWN_FULL:
		DEBUGNAME("EV_BAY_DOWN_FULL");
		this->bayAnimStartTime = 0;
		this->bayAnim = BAY_ANIM_STOP;
		break;

	case EV_GENERAL_SOUND:
		DEBUGNAME("EV_GENERAL_SOUND");
		if ( cgs.gameSounds[ es->eventParm ] ) {
			SoundSystem::startSound (nullptr, es->number, CHAN_VOICE, cgs.gameSounds[ es->eventParm ] );
		} else {
			s = CGame::configString( CS_SOUNDS + es->eventParm );
			SoundSystem::startSound (nullptr, es->number, CHAN_VOICE, CGame::customSound( es->number, s ) );
		}
		break;

	case EV_GLOBAL_SOUND:	// play from the player's head so it never diminishes
		DEBUGNAME("EV_GLOBAL_SOUND");
		if ( cgs.gameSounds[ es->eventParm ] ) {
			SoundSystem::startSound (nullptr, cg.snap->ps.clientNum, CHAN_AUTO, cgs.gameSounds[ es->eventParm ] );
		} else {
			s = CGame::configString( CS_SOUNDS + es->eventParm );
			SoundSystem::startSound (nullptr, cg.snap->ps.clientNum, CHAN_AUTO, CGame::customSound( es->number, s ) );
		}
		break;

	case EV_GLOBAL_TEAM_SOUND:	// play from the player's head so it never diminishes
		{
			DEBUGNAME("EV_GLOBAL_TEAM_SOUND");
			switch( es->eventParm ) {
				case GTS_RED_CAPTURE: // CTF: red team captured the blue flag, 1FCTF: red team captured the neutral flag
					if ( cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_RED )
						CGame::addBufferedSound( cgs.media.captureYourTeamSound );
					else
						CGame::addBufferedSound( cgs.media.captureOpponentSound );
					break;
				case GTS_BLUE_CAPTURE: // CTF: blue team captured the red flag, 1FCTF: blue team captured the neutral flag
					if ( cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_BLUE )
						CGame::addBufferedSound( cgs.media.captureYourTeamSound );
					else
						CGame::addBufferedSound( cgs.media.captureOpponentSound );
					break;
				case GTS_RED_RETURN: // CTF: blue flag returned, 1FCTF: never used
					if ( cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_RED )
						CGame::addBufferedSound( cgs.media.returnYourTeamSound );
					else
						CGame::addBufferedSound( cgs.media.returnOpponentSound );
					//
					CGame::addBufferedSound( cgs.media.blueFlagReturnedSound );
					break;
				case GTS_BLUE_RETURN: // CTF red flag returned, 1FCTF: neutral flag returned
					if ( cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_BLUE )
						CGame::addBufferedSound( cgs.media.returnYourTeamSound );
					else
						CGame::addBufferedSound( cgs.media.returnOpponentSound );
					//
					CGame::addBufferedSound( cgs.media.redFlagReturnedSound );
					break;

				case GTS_RED_TAKEN: // CTF: red team took blue flag, 1FCTF: blue team took the neutral flag
					// if this player picked up the flag then a sound is played in CG_CheckLocalSounds
					if (cg.snap->ps.objectives & OB_BLUEFLAG ) {
					}
					else {
					if (cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_BLUE) {
						 	CGame::addBufferedSound( cgs.media.enemyTookYourFlagSound );
						}
						else if (cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_RED) {
 							CGame::addBufferedSound( cgs.media.yourTeamTookEnemyFlagSound );
						}
					}
					break;
				case GTS_BLUE_TAKEN: // CTF: blue team took the red flag, 1FCTF red team took the neutral flag
					// if this player picked up the flag then a sound is played in CG_CheckLocalSounds
					if (cg.snap->ps.objectives & OB_REDFLAG ) {
					}
					else {
						if (cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_RED) {
							CGame::addBufferedSound( cgs.media.enemyTookYourFlagSound );
						}
						else if (cgs.clientinfo[cg.clientNum].team == ClientBase::TEAM_BLUE) {
							CGame::addBufferedSound( cgs.media.yourTeamTookEnemyFlagSound );
						}
					}
					break;

				case GTS_REDTEAM_SCORED:
					CGame::addBufferedSound(cgs.media.redScoredSound);
					break;
				case GTS_BLUETEAM_SCORED:
					CGame::addBufferedSound(cgs.media.blueScoredSound);
					break;
				case GTS_REDTEAM_TOOK_LEAD:
					CGame::addBufferedSound(cgs.media.redLeadsSound);
					break;
				case GTS_BLUETEAM_TOOK_LEAD:
					CGame::addBufferedSound(cgs.media.blueLeadsSound);
					break;
				case GTS_TEAMS_ARE_TIED:
					CGame::addBufferedSound( cgs.media.teamsTiedSound );
					break;

				// MFQ3
				case GTS_NUKE:
					SoundSystem::startLocalSound(cgs.media.nukeFarSound, CHAN_ANNOUNCER);
					break;
				default:
					break;
			}
			break;
		}

	case EV_PAIN:
		// local player sounds are triggered in CG_CheckLocalSounds,
		// so ignore events on the player
		DEBUGNAME("EV_PAIN");
		if ( this->currentState.number != cg.snap->ps.clientNum ) {
			this->painEvent( es->eventParm );
		}
		break;

	case EV_DEATH1:
	case EV_DEATH2:
	case EV_DEATH3:
		DEBUGNAME("EV_DEATHx");
		SoundSystem::startSound( nullptr, es->number, CHAN_VOICE, 
				CGame::customSound( es->number, va("*death%i.wav", event - EV_DEATH1 + 1) ) );
		break;


	case EV_OBITUARY:
		DEBUGNAME("EV_OBITUARY");
	    CGame::vehicleObituary( es );
		break;

	case EV_DEBUG_LINE:
		DEBUGNAME("EV_DEBUG_LINE");
		this->beam();
		break;

	default:
		DEBUGNAME("UNKNOWN");
		Common::error( ERR_DROP, "Unknown event: %i", event );
		break;
	}

}


/*
==============
CG_CheckEvents

==============
*/
void ClientEntity::checkEvents()
{
	// check for event-only entities
	if ( this->currentState.eType > ET_EVENTS )
	{
		if ( this->previousEvent )
		{
			return;	// already fired
		}
		this->previousEvent = 1;

		// if this is a player event set the entity number of the client entity number
		if ( this->currentState.eFlags & EF_PLAYER_EVENT )
		{
			this->currentState.number = this->currentState.otherEntityNum;
		}

		this->currentState.event = this->currentState.eType - ET_EVENTS;
	} 
	else 
	{
		// check for events riding with another entity
		if ( this->currentState.event == this->previousEvent )
		{
			return;
		}
		this->previousEvent = this->currentState.event;
		if ( ( this->currentState.event & ~EV_EVENT_BITS ) == 0 )
		{
			return;
		}
	}

	// calculate the position at exactly the frame time
	GameShared::evaluateTrajectory( &this->currentState.pos, cg.snap->serverTime, this->lerpOrigin );
	this->setEntitySoundPosition();

	this->entityEvent( this->lerpOrigin );
}

