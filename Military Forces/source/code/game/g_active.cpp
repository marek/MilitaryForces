/*
 * $Id: g_active.c,v 1.11 2007-06-17 17:11:12 minkis Exp $
*/

// Copyright (C) 1999-2000 Id Software, Inc.
//

#include "g_local.h"
#include "g_level.h"
#include "g_plane.h"
#include "g_helo.h"
#include "bots/bot.h"

/*
===============
G_DamageFeedback

Called just before a snapshot is sent to the given player.
Totals up all damage and generates both the player_state_t
damage values to that client for pain blends and kicks, and
global pain sound events for all clients.
===============
*/
static void P_DamageFeedback( GameEntity *player ) 
{
	GameClient* client = player->client_;
	if( client->ps_.pm_type == PM_DEAD ) 
		return;

	// total points of damage shot at the player this frame
	float count = client->damage_done_;
	if ( count == 0 ) 
		return;		// didn't take any damage

	if ( count > 255 ) 
		count = 255;

	// send the information to the client

	// world damage (falling, slime, etc) uses a special code
	// to make the blend blob centered instead of positional
	if( client->damage_fromWorld_ ) 
	{
		client->ps_.damagePitch = 255;
		client->ps_.damageYaw = 255;

		client->damage_fromWorld_ = false;
	} 
	else 
	{
		Vec3	angles;
		vectoangles( client->damage_from_, angles );
		client->ps_.damagePitch = angles[PITCH]/360.0 * 256;
		client->ps_.damageYaw = angles[YAW]/360.0 * 256;
	}

	// play an apropriate pain sound
	if( (theLevel.time_ > player->pain_debounce_time_) && !(player->flags_ & FL_GODMODE) )
	{
		player->pain_debounce_time_ = theLevel.time_ + 700;

// a player has one event slot per frame, so a second Game::addEvent() in the same frame can replace the first
/* MFQ3: don't create this event because (1) we don't need it and (2) it masks out our EV_VEHICLE_GIB event
         approximatley 15% of the time (for some reason, possibly that the previous Game::addEvent( EV_VEHICLE_GIB ) has not
		 yet been processed and we therefore overwrite that event with this one)

		Game::addEvent( player, EV_PAIN, player->health );
		client->ps.damageEvent++;
*/
	}

	client->ps_.damageCount = count;

	//
	// clear totals
	//
	client->damage_done_ = 0;
	client->damage_knockback_ = 0;
}



/*
=============
P_WorldEffects

Check for lava / slime contents and drowning
=============
*/
static void P_WorldEffects( GameEntity *ent ) 
{
	int			waterlevel;

	if( ent->client_->noclip_ ) 
	{
		ent->client_->airOutTime_ = theLevel.time_ + 20000;	// don't need air
		return;
	}

	waterlevel = ent->waterlevel_;

	//
	// check for drowning
	//
	if( waterlevel == 3 ) 
	{
		// if out of air, start drowning
		if( ent->client_->airOutTime_ < theLevel.time_)
		{
			// drown!
			ent->client_->airOutTime_ += 3000;
			if( ent->health_ > 0 ) 
			{
				// take more damage the longer underwater
				ent->damage_ += 5;
				if( ent->damage_ > 8 )
					ent->damage_ = 8;

				// play a gurp sound instead of a normal pain sound
/*				if (ent->health <= ent->damage) {
					Game::sound(ent, CHAN_VOICE, Game::soundIndex("*drown.wav"));
				} else if (rand()&1) {
					Game::sound(ent, CHAN_VOICE, Game::soundIndex("sound/player/gurp1.wav"));
				} else {
					Game::sound(ent, CHAN_VOICE, Game::soundIndex("sound/player/gurp2.wav"));
				}
*/
				// don't play a normal pain sound
//				ent->pain_debounce_time = level.time + 200;

				Game::damage (ent, nullptr, nullptr, nullptr, nullptr, 
					ent->damage_, DAMAGE_NO_PROTECTION, MOD_WATER, CAT_ANY);
			}
		}
	} 
	else 
	{
		ent->client_->airOutTime_ = theLevel.time_ + 3000;
		ent->damage_ = 5;
	}

	//
	// check for sizzle damage (move to pmove?)
	//
	if( waterlevel && 
		(ent->watertype_&(CONTENTS_LAVA|CONTENTS_SLIME)) ) 
	{
		if( ent->health_ > 0
			&& ent->pain_debounce_time_ <= theLevel.time_	) 
		{
			if( ent->watertype_ & CONTENTS_LAVA) 
			{
				Game::damage (ent, nullptr, nullptr, nullptr, nullptr, 
					30*waterlevel, 0, MOD_LAVA, CAT_ANY);
			}
			if( ent->watertype_ & CONTENTS_SLIME) 
			{
				Game::damage (ent, nullptr, nullptr, nullptr, nullptr, 
					10*waterlevel, 0, MOD_SLIME, CAT_ANY);
			}
		}
	}
}


///*
//===============
//G_SetClientSound
//===============
//*/
//void G_SetClientSound( gentity_t *ent ) {
//	if (ent->waterlevel && (ent->watertype&(CONTENTS_LAVA|CONTENTS_SLIME)) ) {
//		ent->client->ps.loopSound = theLevel.snd_fry;
//	} else {
//		ent->client->ps.loopSound = 0;
//	}
//}



//==============================================================

/*
==============
ClientImpacts
==============
*/
static void ClientImpacts( GameEntity *ent, pmove_t *pm )
{
	trace_t	trace;
	trace = {};

	for( int i=0 ; i<pm->numtouch ; i++ ) 
	{
		int j;
		for( j=0 ; j<i ; j++ ) 
		{
			if( pm->touchents[j] == pm->touchents[i] ) 
				break;
		}
		if( j != i ) 
			continue;	// duplicated

		if( pm->touchents[i] < 0 ) 
			continue;
		GameEntity* other = theLevel.getEntity(pm->touchents[i]);

		// The move can only have run into something solid to it. A number that leads to anything else (seen: a
		// spent bullet, which nothing collides with) is not what was hit, and nobody dies of touching it
		if( !other || (pm->touchents[i] != ENTITYNUM_WORLD && (!other->inuse_ || !(other->r.contents & pm->tracemask))) )
		{
			Common::dPrintf( "touch of entity %d by %d ignored: %s is not solid to it\n", pm->touchents[i], ent->s.number,
				other && other->classname_ ? other->classname_ : "nothing" );
			continue;
		}

#ifdef MF_BOT_DEBUG
		if( g_botDebug.integer >= 2 && (ent->r.svFlags & SVF_BOT) )
			Common::printf( "BOTTOUCH t %d bot %d touched %d %s contents %x org %.0f %.0f %.0f vel %.0f %.0f %.0f mins %.0f %.0f %.0f maxs %.0f %.0f %.0f\n", theLevel.time_, ent->s.number,
				pm->touchents[i], other->classname_ ? other->classname_ : "-", other->r.contents, ent->r.currentOrigin[0], ent->r.currentOrigin[1], ent->r.currentOrigin[2],
				ent->client_->ps_.velocity[0], ent->client_->ps_.velocity[1], ent->client_->ps_.velocity[2], pm->mins[0], pm->mins[1], pm->mins[2], pm->maxs[0], pm->maxs[1], pm->maxs[2] );
#endif
		if( (( ent->r.svFlags & SVF_BOT || (ent->client_->vehicle_ >= 0) ) && ( ent->touchFunc_ )) ) 
			ent->touchFunc_->execute( other, &trace );

		if( !other->touchFunc_ ) 
			continue;

		other->touchFunc_->execute( ent, &trace );
	}

}

/*
============
Game::touchTriggers

Find all trigger entities that ent's current position touches.
Spectators will only interact with teleporters.
============
*/
void	Game::touchTriggers( GameEntity *ent ) 
{
	if( !ent->client_ ) 
		return;

	// dead clients don't activate triggers!
	if( ent->client_->ps_.stats[STAT_HEALTH] <= 0 ) 
		return;

	Vec3		mins, maxs;
	static vec3_t	range = { 40, 40, 52 };
	VectorSubtract( ent->client_->ps_.origin, range, mins );
	VectorAdd( ent->client_->ps_.origin, range, maxs );

	int	touch[MAX_GENTITIES];
	int num = GameHost::areaEntities( mins, maxs, touch, MAX_GENTITIES );

	// can't use ent->absmin, because that has a one unit pad
	VectorAdd( ent->client_->ps_.origin, ent->r.mins, mins );
	VectorAdd( ent->client_->ps_.origin, ent->r.maxs, maxs );

	for( int i=0 ; i<num ; i++ ) 
	{
		GameEntity* hit = theLevel.getEntity(touch[i]);

		if( !hit || !hit->touchFunc_ && !ent->touchFunc_ ) 
			continue;

		if( !( hit->r.contents & CONTENTS_TRIGGER ) ) 
			continue;

		// use seperate code for determining if an item is picked up
		// so you don't have to actually contact its bounding box
		if( hit->s.eType == ET_ITEM )
		{
			if( !GameShared::playerTouchesItem( &ent->client_->ps_, &hit->s, theLevel.time_ ) ) 
				continue;
		} 
		else 
		{
			if( !GameHost::entityContact( mins, maxs, hit, false ) ) 
				continue;
		}

		trace_t		trace;
		trace = {};

		if( hit->touchFunc_ ) 
			hit->touchFunc_->execute( ent, &trace );
	}

}

/*
=================
NotSelectedThink
=================
*/
// MFQ3 for the time when no vehicle is selected
static void NotSelectedThink( GameEntity *ent, usercmd_t *ucmd ) 
{
	pmove_t	pm;
	GameClient	*client;
	
	client = ent->client_;

	client->ps_.pm_type = PM_FREEZE;
	client->ps_.speed = 0;
	
	// set up for pmove
	pm = {};
	pm.ps = &client->ps_;
	pm.cmd = *ucmd;
	pm.tracemask = MASK_PLAYERSOLID & ~CONTENTS_BODY;	// spectators can fly through bodies
	pm.trace = GameHost::trace;
	pm.pointcontents = GameHost::pointContents;
	pm.entityMass = Game::shovableMass;

	// perform a pmove
	Pmove (&pm);
	// save results of pmove
//	VectorCopy( client->ps.origin, ent->s.origin );

	Game::touchTriggers( ent );
	// wait until clients got the explosion
	if( theLevel.time_ - ent->eventTime_ > EVENT_VALID_MSEC )
		GameHost::unlinkEntity( ent );

	client->oldbuttons_ = client->buttons_;
	client->buttons_ = ucmd->buttons;

}




/*
=================
SpectatorThink
=================
*/
static void SpectatorThink( GameEntity *ent, usercmd_t *ucmd ) 
{
	pmove_t	pm;
	GameClient	*client;

	client = ent->client_;

	if( client->sess_.spectatorState_ != GameClient::ClientSession::SPECTATOR_FOLLOW ) 
	{
		client->ps_.pm_type = PM_SPECTATOR;
		client->ps_.speed = g_spectSpeed.integer;	// faster than normal

		// set up for pmove
		pm = {};
		pm.ps = &client->ps_;
		pm.cmd = *ucmd;
		pm.tracemask = MASK_PLAYERSOLID & ~CONTENTS_BODY;	// spectators can fly through bodies
		pm.trace = GameHost::trace;
		pm.pointcontents = GameHost::pointContents;
		pm.entityMass = Game::shovableMass;

		// perform a pmove
		pm.vehicle = -1;
		Pmove (&pm);
		// save results of pmove
		VectorCopy( client->ps_.origin, ent->s.origin );

		Game::touchTriggers( ent );
		GameHost::unlinkEntity( ent );
	}

	client->oldbuttons_ = client->buttons_;
	client->buttons_ = ucmd->buttons;

	// attack button cycles through spectators
	if( ( client->buttons_ & BUTTON_ATTACK ) && ! ( client->oldbuttons_ & BUTTON_ATTACK ) ) {
		Cmd_FollowCycle_f( ent, 1 );
	}
}


/*
=================
MissionEditorThink
=================
*/
static void MissionEditorThink( GameEntity *ent, usercmd_t *ucmd ) 
{
	pmove_t	pm;
	GameClient	*client;

	client = ent->client_;

	if( client->sess_.spectatorState_ != GameClient::ClientSession::SPECTATOR_FOLLOW ) 
	{
		client->ps_.pm_type = PM_SPECTATOR;
		client->ps_.speed = g_spectSpeed.integer;	// faster than normal
		// set up for pmove
		pm = {};
		pm.ps = &client->ps_;
		pm.cmd = *ucmd;
		pm.tracemask = MASK_PLAYERSOLID & ~CONTENTS_BODY;	// spectators can fly through bodies
		pm.trace = GameHost::trace;
		pm.pointcontents = GameHost::pointContents;
		pm.entityMass = Game::shovableMass;

		// perform a pmove
		pm.vehicle = -1;
		Pmove (&pm);
		// save results of pmove
		VectorCopy( client->ps_.origin, ent->s.origin );

		Game::touchTriggers( ent );
		GameHost::unlinkEntity( ent );
	}

	client->oldbuttons_ = client->buttons_;
	client->buttons_ = ucmd->buttons;
}

/*
=================
ClientInactivityTimer

Returns false if the client is dropped
=================
*/
static bool ClientInactivityTimer( GameClient *client ) 
{
	if( !g_inactivity.integer ) 
	{
		// give everyone some time, so if the operator sets g_inactivity during
		// gameplay, everyone isn't kicked
		client->inactivityTime_ = theLevel.time_ + 60 * 1000;
		client->inactivityWarning_ = false;
	} 
	else if( client->pers_.cmd_.forwardmove || 
			  client->pers_.cmd_.rightmove || 
			  client->pers_.cmd_.upmove ||
			  (client->pers_.cmd_.buttons & BUTTON_ATTACK) ) 
	{
		client->inactivityTime_ = theLevel.time_ + g_inactivity.integer * 1000;
		client->inactivityWarning_ = false;
	} 
	else if( !client->pers_.localClient_ ) 
	{
		if( theLevel.time_ > client->inactivityTime_ )
		{
			GameHost::dropClient( client->ps_.clientNum,// client - theLevel.clients_, 
							   "Dropped due to inactivity" );
			return false;
		}
		if( theLevel.time_ > client->inactivityTime_ - 10000 && !client->inactivityWarning_ ) 
		{
			client->inactivityWarning_ = true;
			GameHost::sendServerCommand( client->ps_.clientNum,//client - level.clients, 
									  "cp \"Ten seconds until inactivity drop!\n\"" );
		}
	}
	return true;
}

/*
==================
ClientTimerActions

Actions that happen once a second
==================
*/
static void ClientTimerActions( GameEntity *ent, int msec ) 
{
	GameClient	*client = ent->client_;
	client->timeResidual_ += msec;

	while( client->timeResidual_ >= 1000 ) 
	{
		client->timeResidual_ -= 1000;

		// count down health when over max
		if( ent->health_ > client->ps_.stats[STAT_MAX_HEALTH] ) {
			ent->health_--;
		}
	}
}

/*
====================
ClientIntermissionThink
====================
*/
static void ClientIntermissionThink( GameClient *client ) 
{
	// the level will exit when everyone wants to or after timeouts

	// swap and latch button actions
	client->oldbuttons_ = client->buttons_;
	client->buttons_ = client->pers_.cmd_.buttons;
	if( client->buttons_ & ( BUTTON_ATTACK|BUTTON_ATTACK_MAIN ) & ( client->oldbuttons_ ^ client->buttons_ ) )
	{ 
		// this used to be an ^1 but once a player says ready, it should stick
		client->readyToExit_ = true;
	}
}


/*
================
ClientEvents

Events will be passed on to the clients for presentation,
but any server game effects are handled here
================
*/
static void ClientEvents( GameEntity *ent, int oldEventSequence ) 
{
	GameClient *client = ent->client_;

	if( oldEventSequence < client->ps_.eventSequence - MAX_PS_EVENTS ) 
		oldEventSequence = client->ps_.eventSequence - MAX_PS_EVENTS;

	for( int i = oldEventSequence ; i < client->ps_.eventSequence ; i++ ) 
	{
		int event = client->ps_.events[ i & (MAX_PS_EVENTS-1) ];

		switch ( event ) 
		{
		case EV_FIRE_MG:
			fire_autocannon( ent, false );
			Bots::onShot( ent );
			break;

		case EV_FIRE_WEAPON:
			FireWeapon( ent );
			Bots::onShot( ent );
			break;

		case EV_FIRE_FLARE:
				if(ent->client_->ps_.weaponIndex == WI_CFLARE || availableVehicles[ent->client_->vehicle_].weapons[7] == WI_CFLARE)
					fire_cflare( ent );
				else
					fire_flare( ent );
			break;

		default:
			break;
		}
	}

}

///*
//==============
//StuckInOtherClient
//==============
//*/
//
//static int StuckInOtherClient(gentity_t *ent) {
//	int i;
//	gentity_t	*ent2;
//
//	ent2 = &g_entities[0];
//	for ( i = 1; i <= MAX_CLIENTS; i++, ent2++ ) {
//		if ( ent2 == ent ) {
//			continue;
//		}
//		if ( !ent2->inuse ) {
//			continue;
//		}
//		if ( !ent2->client ) {
//			continue;
//		}
//		if ( ent2->health <= 0 ) {
//			continue;
//		}
//		//
//		if (ent2->r.absmin[0] > ent->r.absmax[0])
//			continue;
//		if (ent2->r.absmin[1] > ent->r.absmax[1])
//			continue;
//		if (ent2->r.absmin[2] > ent->r.absmax[2])
//			continue;
//		if (ent2->r.absmax[0] < ent->r.absmin[0])
//			continue;
//		if (ent2->r.absmax[1] < ent->r.absmin[1])
//			continue;
//		if (ent2->r.absmax[2] < ent->r.absmin[2])
//			continue;
//		return true;
//	}
//	return false;
//}


/*
==============
SendPendingPredictableEvents
==============
*/
static void SendPendingPredictableEvents( playerState_t *ps )
{
	// if there are still events pending
	if( ps->entityEventSequence < ps->eventSequence )
	{
		// create a temporary entity for this event which is sent to everyone
		// except the client who generated the event
		int seq = ps->entityEventSequence & (MAX_PS_EVENTS-1);
		int event = ps->events[ seq ] | ( ( ps->entityEventSequence & 3 ) << 8 );

		// set external event to zero before calling GameShared::playerStateToEntityState
		int extEvent = ps->externalEvent;
		ps->externalEvent = 0;

		// create temporary entity for event
		GameEntity* t = Game::tempEntity( ps->origin, event );
		int number = t->s.number;
		GameShared::playerStateToEntityState( ps, &t->s, true );
		t->s.number = number;
		t->s.eType = ET_EVENTS + event;
		t->s.eFlags |= EF_PLAYER_EVENT;
		t->s.otherEntityNum = ps->clientNum;

		// send to everyone except the client who generated the event
		t->r.svFlags |= SVF_NOTSINGLECLIENT;
		t->r.singleClient = ps->clientNum;

		// set back external event
		ps->externalEvent = extEvent;
	}
}

// the weight of a ground vehicle with someone at the wheel, which another vehicle can shove; 0 for anything else
float Game::shovableMass( int entityNum )
{
	GameEntity* ent = entityNum >= 0 && entityNum < ENTITYNUM_MAX_NORMAL ? theLevel.getEntity( entityNum ) : nullptr;
	if( !ent || !ent->inuse_ || !ent->client_ || ent->client_->vehicle_ < 0 || ent->health_ <= 0 )
		return 0.0f;
	const completeVehicleData_t& veh = availableVehicles[ent->client_->vehicle_];
	if( !(veh.cat & CAT_GROUND) )
		return 0.0f;
	return veh.mass > 0 ? veh.mass : 20.0f;
}

void Game::riderAngles( GameClient *rider, GameClient *pilot, vec3_t out )
{
	for( int i = 0; i < 3; i++ ) 
		out[i] = SHORT2ANGLE( (short)( rider->pers_.cmd_.angles[i] + pilot->ps_.delta_angles[i] ) );
}

bool Game::riderVehicleValid( GameClient *pilot, GameEntity *veh )
{
	if( !pilot || !veh || pilot->pers_.connected_ != GameClient::ClientPersistant::CON_CONNECTED ) 
		return false;
	if( pilot->sess_.sessionTeam_ == ClientBase::TEAM_SPECTATOR || pilot->sess_.ridingClient_ >= 0 ) 
		return false;
	if( pilot->vehicle_ < 0 || (availableVehicles[pilot->vehicle_].cat & CAT_LQM) ) 
		return false;
	if( veh->health_ <= 0 || (pilot->ps_.pm_flags & PMF_VEHICLESELECT) ) 
		return false;
	return true;
}

void Game::riderThink( GameEntity *ent )
{
	GameClient* client = ent->client_;
	int pilotNum = client->sess_.ridingClient_;

	client->ps_.commandTime = client->pers_.cmd_.serverTime;
	GameClient* pilot = theLevel.getClient( pilotNum );
	GameEntity* vehicle = theLevel.getEntity( pilotNum );
	if( !Game::riderVehicleValid( pilot, vehicle ) ) 
	{
		Rider_Leave( ent, true );
		return;
	}

	const bool gunner = client->sess_.seat_ == 1 && VehicleData::vehicleHasTurret( pilot->vehicle_ );
	if( !gunner && (availableVehicles[pilot->vehicle_].cat & (CAT_HELO|CAT_BOAT)) && (client->pers_.cmd_.buttons & BUTTON_ATTACK) &&
		client->riderAmmo_ > 0 && theLevel.time_ >= client->riderFireTime_ && client->vehicle_ >= 0 ) 
	{
		const int weapon = availableVehicles[client->vehicle_].weapons[WP_MACHINEGUN];
		if( weapon ) 
		{
			Vec3 angles;
			Game::riderAngles( client, pilot, angles );
			fire_riderGun( ent, vehicle, angles );
			client->riderAmmo_--;
			client->riderFireTime_ = theLevel.time_ + availableWeapons[weapon].fireInterval;
		}
	}
}

void Game::riderEndFrame( GameEntity *ent )
{
	GameClient* client = ent->client_;
	int pilotNum = client->sess_.ridingClient_;
	GameClient* pilot = theLevel.getClient( pilotNum );

	if( !Game::riderVehicleValid( pilot, theLevel.getEntity( pilotNum ) ) ) 
		return;

	int flags = (pilot->ps_.eFlags & ~(EF_VOTED | EF_TEAMVOTED)) | (client->ps_.eFlags & (EF_VOTED | EF_TEAMVOTED));
	int commandTime = client->ps_.commandTime;
	client->ps_ = pilot->ps_;
	client->ps_.pm_flags |= PMF_FOLLOW;
	client->ps_.eFlags = flags;
	client->ps_.commandTime = commandTime;
	if( client->sess_.seat_ == 1 && VehicleData::vehicleHasTurret( pilot->vehicle_ ) ) 
		Game::riderAngles( client, pilot, client->ps_.viewangles );
	else if( availableVehicles[pilot->vehicle_].cat & (CAT_HELO|CAT_BOAT) ) 
	{
		Game::riderAngles( client, pilot, client->ps_.viewangles );
		client->ps_.ammo[WP_MACHINEGUN] = client->riderAmmo_;
	}

	ent->s.eType = ET_INVISIBLE;
	ent->s.vehicleEnt = pilotNum;
	ent->s.seat = client->sess_.seat_;
	ent->r.contents = 0;
	ent->takedamage_ = false;
	GameHost::unlinkEntity( ent );
}

/*
==============
ClientThink

This will be called once for each client frame, which will
usually be a couple times for each server frame on fast clients.

If "g_synchronousClients 1" is set, this will be called exactly
once for each server frame, which makes for smooth demo recording.
==============
*/
static void ClientThink_real( GameEntity *ent ) 
{
	GameClient	*client = ent->client_;

	// event queue
	ent->eventSent_ = false;
	Game::sendEventFromQueue( ent );

	// don't think if the client is not yet connected (and thus not yet spawned in)
	if( client->pers_.connected_ != GameClient::ClientPersistant::CON_CONNECTED ) 
		return;

	// mark the time, so the connection sprite can be removed
	usercmd_t	*ucmd = &ent->client_->pers_.cmd_;

	// sanity check the command time to prevent speedup cheating
	if( ucmd->serverTime > theLevel.time_ + 200 ) 
	{
		ucmd->serverTime = theLevel.time_ + 200;
//		Common::printf("serverTime <<<<<\n" );
	}
	if( ucmd->serverTime < theLevel.time_ - 1000 ) 
	{
		ucmd->serverTime = theLevel.time_ - 1000;
//		Common::printf("serverTime >>>>>\n" );
	} 

	if( client->sess_.ridingClient_ >= 0 ) 
	{
		Game::riderThink( ent );
		return;
	}

	int msec = ucmd->serverTime - client->ps_.commandTime;
	// following others may result in bad times, but we still want
	// to check for follow toggles
	if( msec < 1 && client->sess_.spectatorState_ != GameClient::ClientSession::SPECTATOR_FOLLOW ) 
		return;

	if( msec > 200 ) 
		msec = 200;

	if( pmove_msec.integer < 8 ) 
	{
		CvarSystem::set("pmove_msec", "8");
		CvarSystem::update(&pmove_msec);
	}
	else if( pmove_msec.integer > 33 ) 
	{
		CvarSystem::set("pmove_msec", "33");
		CvarSystem::update(&pmove_msec);
	}

	if( pmove_fixed.integer || client->pers_.pmoveFixed_ ) 
	{
		ucmd->serverTime = ((ucmd->serverTime + pmove_msec.integer-1) / pmove_msec.integer) * pmove_msec.integer;
		//if (ucmd->serverTime - client->ps.commandTime <= 0)
		//	return;
	}

	//
	// check for exiting intermission
	//
	if( theLevel.intermissiontime_ ) 
	{
		ClientIntermissionThink( client );
		return;
	}

	// spectators don't do much
	if( client->sess_.sessionTeam_ == ClientBase::TEAM_SPECTATOR ) 
	{
		if( client->sess_.spectatorState_ == GameClient::ClientSession::SPECTATOR_SCOREBOARD ) 
			return;
		if( g_gametype.integer == GT_MISSION_EDITOR ) 
			MissionEditorThink( ent, ucmd );
		else 
			SpectatorThink( ent, ucmd );
		return;
	}

	// MFQ3 vehicle not selected
	if( client->ps_.pm_flags & PMF_VEHICLESELECT ) 
	{
		if( theLevel.time_ > client->respawnTime_ && client->nextVehicle_ >= 0 ) 
		{
			// forcerespawn is to prevent users from waiting out powerups
			if( g_forcerespawn.integer > 0 && ( theLevel.time_ - client->respawnTime_ ) > g_forcerespawn.integer * 1000 ) 
			{
				client->ps_.pm_flags &= ~PMF_VEHICLESELECT;
				client->ps_.pm_flags |= PMF_VEHICLESPAWN;
			}
		
			// pressing attack or use is the normal respawn method
			if( ucmd->buttons & ( BUTTON_ATTACK|BUTTON_ATTACK_MAIN ) ) 
			{
				client->ps_.pm_flags &= ~PMF_VEHICLESELECT;
				client->ps_.pm_flags |= PMF_VEHICLESPAWN;
			}
		}
		else 
		{
			NotSelectedThink( ent, ucmd );
			return;
		}
	}

	// MFQ3 just selected vehicle
	if( (client->ps_.pm_flags & PMF_VEHICLESPAWN))
	{
		client->ps_.pm_flags &= ~PMF_VEHICLESPAWN;

		if( client->ps_.pm_flags & PMF_RECHARGING )
			switch_vehicle( ent );
		else
			respawn( ent );

		return;
	}

	// MFQ3 finish selection
	if( client->vehicle_ < 0 )
	{
		NotSelectedThink( ent, ucmd );
		return;
	}

	// check for inactivity timer, but never drop the local client of a non-dedicated server
	if( !ClientInactivityTimer( client ) ) 
		return;

	if( client->noclip_ ) 
	{
		client->ps_.pm_type = PM_NOCLIP;
	}
	else if( client->ps_.stats[STAT_HEALTH] <= 0 )
	{
		if( client->vehicle_ < 0 || 
			client->ps_.stats[STAT_HEALTH] <= GIB_HEALTH ) 
			client->ps_.pm_type = PM_DEAD;
		else 
			client->ps_.pm_type = PM_VEHICLE;
	} 
	else if( client->vehicle_ >= 0 ) 
		client->ps_.pm_type = PM_VEHICLE;
	else 
		client->ps_.pm_type = PM_FREEZE;

	// first the general functionality, then the cat-specific one
	if( client->vehicle_ >= 0 && (availableVehicles[client->vehicle_].flags & VF_STEALTH) && (client->ps_.ONOFF & OO_WEAPONBAY) &&
		client->ps_.timers[TIMER_REVEAL] < theLevel.time_ + stealthPenalty( client->vehicle_ ) ) 
		client->ps_.timers[TIMER_REVEAL] = theLevel.time_ + stealthPenalty( client->vehicle_ );
	if( VehicleData::switchesWeapon( client->vehicle_, client->ps_.weaponNum, ucmd->weapon ) )
	{
		unlock(ent);
//		untrack(ent);
	} 
	else 
	{
		updateTargetTracking(ent);
	}
	tellIfTracked( ent );
	// category specific actions if any
	if( availableVehicles[client->vehicle_].cat & CAT_PLANE)
		reinterpret_cast<Entity_Plane*>(ent)->checkForTakeoffOrLanding();
	else if( availableVehicles[client->vehicle_].cat & CAT_HELO) 
		reinterpret_cast<Entity_Helicopter*>(ent)->checkForTakeoffOrLanding();

	// don't forget to update flags!
	ent->ONOFF_ = ent->client_->ps_.ONOFF;

	// set up for pmove
	int oldEventSequence = client->ps_.eventSequence;

	pmove_t		pm;
	pm = {};

	pm.ps = &client->ps_;
	pm.cmd = *ucmd;
	if( pm.ps->pm_type == PM_DEAD ) 
		pm.tracemask = MASK_PLAYERSOLID & ~CONTENTS_BODY;
	else if( ent->r.svFlags & SVF_BOT ) 
		pm.tracemask = MASK_PLAYERSOLID | CONTENTS_BOTCLIP;
	else 
		pm.tracemask = MASK_PLAYERSOLID;

	pm.trace = GameHost::trace;
	pm.pointcontents = GameHost::pointContents;
	pm.entityMass = Game::shovableMass;
	pm.debugLevel = g_debugMove.integer;

	pm.pmove_fixed = (pmove_fixed.integer!=0) | client->pers_.pmoveFixed_;
	pm.pmove_msec = pmove_msec.integer;

	VectorCopy( client->ps_.origin, client->oldOrigin_ );

	// setup vehicle for pmove
	pm.advancedControls = client->advancedControls_;
	pm.vehicle = client->vehicle_;
	const float sinkBefore = -client->ps_.velocity[2];
	pm.updateGear = ent->updateGear_;
	pm.updateBay = ent->updateBay_;

	static vec3_t gunnerAngles;
	const bool gunStations = client->vehicle_ >= 0 && (availableVehicles[client->vehicle_].flags & VF_GUNSTATIONS);
	VectorCopy( client->ps_.viewangles, client->stationAim_ );
	if( client->vehicle_ >= 0 && VehicleData::vehicleHasTurret( client->vehicle_ ) ) 
	{
		for( int r = 1; r <= theLevel.maxclients_; r++ ) 
		{
			GameClient* rider = theLevel.getClient( r );
			if( !rider || rider->pers_.connected_ != GameClient::ClientPersistant::CON_CONNECTED ||
				rider->sess_.ridingClient_ != ent->s.number || rider->sess_.seat_ != 1 ) 
				continue;
			Game::riderAngles( rider, client, gunnerAngles );
			pm.gunnerAngles = gunnerAngles;
			// a gunner aboard has the gun positions: they aim where he looks and fire on his trigger
			if( gunStations )
			{
				VectorCopy( gunnerAngles, client->stationAim_ );
				pm.cmd.buttons &= ~BUTTON_ATTACK;
				if( rider->pers_.cmd_.buttons & (BUTTON_ATTACK|BUTTON_ATTACK_MAIN) ) 
					pm.cmd.buttons |= BUTTON_ATTACK;
			}
			else if( availableWeapons[availableVehicles[client->vehicle_].weapons[WP_MACHINEGUN]].turret )
			{
				// the vehicle's gun is its turret: the gunner has it, on either trigger
				pm.cmd.buttons &= ~BUTTON_ATTACK;
				if( rider->pers_.cmd_.buttons & (BUTTON_ATTACK|BUTTON_ATTACK_MAIN) ) 
					pm.cmd.buttons |= BUTTON_ATTACK;
			}
			else if( availableWeapons[client->ps_.weaponIndex].turret ) 
			{
				pm.cmd.buttons &= ~BUTTON_ATTACK_MAIN;
				if( rider->pers_.cmd_.buttons & (BUTTON_ATTACK|BUTTON_ATTACK_MAIN) ) 
					pm.cmd.buttons |= BUTTON_ATTACK_MAIN;
			}
			break;
		}
	}
	// the gun positions swing round to the aim at their own rate, and one that has not arrived does not fire
	if( gunStations )
	{
		const float seconds = std::clamp( ( pm.cmd.serverTime - client->ps_.commandTime ) * 0.001f, 0.0f, 0.2f );
		client->stationsLagging_ = VehicleData::gunStationsTrack( client->vehicle_, client->ps_.vehicleAngles, client->stationAim_, seconds,
			client->stationPitch_, client->stationYaw_ );
		pm.stationsLagging = client->stationsLagging_;
	}
	VectorCopy( ent->s.angles, pm.ps->vehicleAngles );
	pm.ps->speed = client->ps_.speed;
	pm.ps->gunAngle = client->ps_.gunAngle;
	pm.ps->turretAngle = client->ps_.turretAngle;

	pm.ps->generic1 = GameShared::damageShown( ent->health_, client->pers_.maxHealth_ );

	if( ent->rechargetime_ > theLevel.time_ ) 
		pm.ps->pm_flags |= PMF_RECHARGING;
	else 
		pm.ps->pm_flags &= ~PMF_RECHARGING;

	Pmove (&pm);

	// an LQM who comes down too fast is hurt by the landing; under a parachute the sink rate is well below this
	constexpr float landingDamagePerSpeed = 0.45f;
	if( (availableVehicles[client->vehicle_].cat & CAT_LQM) && sinkBefore > LQM_SAFE_LANDING && client->ps_.velocity[2] > -1.0f && ent->health_ > 0 )
		Game::damage( ent, nullptr, ent, nullptr, nullptr, static_cast<int>( (sinkBefore - LQM_SAFE_LANDING) * landingDamagePerSpeed ), DAMAGE_NO_PROTECTION, MOD_FALLING, CAT_ANY );

	if( client->devHold_ )
	{
		VectorCopy( client->devHoldOrigin_, client->ps_.origin );
		VectorCopy( client->devHoldAngles_, client->ps_.vehicleAngles );
		VectorClear( client->ps_.velocity );
		// a plane that stands still opens its canopy
		if( ( availableVehicles[client->vehicle_].cat & CAT_PLANE ) && client->devHoldThrottle_ > 0 )
			client->ps_.velocity[2] = 2.0f;
		// otherwise it hits what is ahead at once
		client->ps_.speed = 0;
		client->ps_.throttle = client->ps_.fixed_throttle = client->devHoldThrottle_;
	}

	// save pmove results for vehicle
	VectorCopy( pm.ps->vehicleAngles, ent->s.angles );
	client->ps_.speed = pm.ps->speed;
	client->ps_.gunAngle = pm.ps->gunAngle;
	client->ps_.turretAngle = pm.ps->turretAngle;
	ent->updateGear_ = pm.updateGear;
	ent->updateBay_ = pm.updateBay;

	// for GV's check for crashland
	if( availableVehicles[client->vehicle_].cat & CAT_GROUND )
	{
		if( client->ps_.ONOFF & OO_VAPOR ) 
		{
			client->ps_.ONOFF &= ~OO_VAPOR;
			float impact = pm.landingSpeed - 100;
			if( impact > 0 )
				Game::damage( ent, nullptr, ent, nullptr, nullptr, impact/2, DAMAGE_NO_PROTECTION, MOD_CRASH, CAT_ANY );
		}
	}

	// save results of pmove
	if( ent->client_->ps_.eventSequence != oldEventSequence ) 
		ent->eventTime_ = theLevel.time_;

	if( g_smoothClients.integer ) 
		GameShared::playerStateToEntityStateExtraPolate( &ent->client_->ps_, &ent->s, ent->client_->ps_.commandTime, true );
	else
		GameShared::playerStateToEntityState( &ent->client_->ps_, &ent->s, true );

	SendPendingPredictableEvents( &ent->client_->ps_ );

	// use the snapped origin for linking so it matches client predicted versions
	VectorCopy( ent->s.pos.trBase, ent->r.currentOrigin );

	VectorCopy( pm.mins, ent->r.mins );
	VectorCopy( pm.maxs, ent->r.maxs );

	ent->waterlevel_ = pm.waterlevel;
	ent->watertype_ = pm.watertype;

	if( client->vehicle_ >= 0 && ent->waterlevel_ && 
		!(availableVehicles[client->vehicle_].cat & CAT_GROUND) &&
		!(availableVehicles[client->vehicle_].cat & CAT_BOAT) )
	{
	    Game::damage( ent, nullptr, ent, nullptr, nullptr, 100000, DAMAGE_NO_PROTECTION, MOD_CRASH, CAT_ANY );
	}

	// g_debugGround 1 writes what a person's ground vehicle is doing ten times a second, and every frame while
	// something is off (2: bots' vehicles as well). GVODD names what is off
	if( g_debugGround.integer && pm.ground.valid && ( g_debugGround.integer > 1 || !(ent->r.svFlags & SVF_BOT) ) )
	{
		const playerState_t& ps = client->ps_;
		const float speed = VectorLength( ps.velocity );
		const char* odd = nullptr;
		if( pm.ground.touching && pm.ground.pressed > 12.0f ) odd = "SUNK";
		else if( speed > pm.ground.topSpeed * 2.5f + 100.0f ) odd = "FAST";
		else if( !pm.ground.touching && ps.velocity[2] < -400.0f ) odd = "FALLING";
		else if( pm.ground.hit ) odd = "HIT";
		else if( pm.ground.touching && !pm.ground.standing ) odd = "SLIDING";
		static int lastPrint[MAX_CLIENTS + 1];
		int& last = lastPrint[ent->s.number <= MAX_CLIENTS ? ent->s.number : 0];
		if( odd || theLevel.time_ - last >= 100 )
		{
			last = theLevel.time_;
			Common::printf( "%s t %d cl %d veh %d org %.1f %.1f %.1f vel %.0f %.0f %.0f ang %.0f %.0f %.0f touch %d/%d pressed %.1f steep %.2f nz %.2f slope %.2f %.2f stand %d fwd %.0f top %.0f water %d thr %d brake %d hit %d ent %d hnz %.2f by %d\n",
				odd ? va( "GVODD %s", odd ) : "GVTRACE", theLevel.time_, ent->s.number, client->vehicle_, ps.origin[0], ps.origin[1], ps.origin[2], ps.velocity[0], ps.velocity[1], ps.velocity[2],
				ps.vehicleAngles[0], ps.vehicleAngles[1], ps.vehicleAngles[2], pm.ground.touching, pm.ground.points, pm.ground.pressed, pm.ground.steepness, pm.ground.normalZ,
				pm.ground.slopeForward, pm.ground.slopeRight, pm.ground.standing, pm.ground.speedForward, pm.ground.topSpeed, pm.waterlevel, ps.throttle, ( ps.ONOFF & OO_SPEEDBRAKE ) != 0,
				pm.ground.hit, pm.ground.hitEntity, pm.ground.hitNormalZ, pm.ground.hitBy );
		}
	}

	// A ground vehicle that ran into another shoves it: the lighter one gets most of the speed
	if( pm.pushEntity != ENTITYNUM_NONE )
	{
		GameEntity* other = theLevel.getEntity( pm.pushEntity );
		const float otherMass = Game::shovableMass( pm.pushEntity ), ownMass = Game::shovableMass( ent->s.number );
		if( other && otherMass > 0 && ownMass > 0 )
		{
			// how much of a blow comes back between two vehicles
			constexpr float bounce = 0.1f;
			const float closing = pm.pushSpeed - DotProduct( other->client_->ps_.velocity, pm.pushDir );
			if( closing > 0 )
				VectorMA( other->client_->ps_.velocity, ( 1.0f + bounce ) * ownMass / ( ownMass + otherMass ) * closing, pm.pushDir, other->client_->ps_.velocity );
		}
	}

	// execute client events
	ClientEvents( ent, oldEventSequence );

	// link entity now, after any personal teleporters have been used
	GameHost::linkEntity( ent );
	if( !ent->client_->noclip_ ) 
		Game::touchTriggers( ent );

	// NOTE: now copy the exact origin over otherwise clients can be snapped into solid
	VectorCopy( ent->client_->ps_.origin, ent->r.currentOrigin );

	// touch other objects
	ClientImpacts( ent, &pm );

	// save results of triggers and client events
	if( ent->client_->ps_.eventSequence != oldEventSequence ) 
		ent->eventTime_ = theLevel.time_;

	// swap and latch button actions
	client->oldbuttons_ = client->buttons_;
	client->buttons_ = ucmd->buttons;
	client->latched_buttons_ |= client->buttons_ & ~client->oldbuttons_;

	// check for respawning
	if( client->vehicle_ >= 0 && client->ps_.stats[STAT_HEALTH] <= GIB_HEALTH ) 
	{
		// wait for the attack button to be pressed
		if( theLevel.time_ > client->respawnTime_ ) 
		{
			// forcerespawn is to prevent users from waiting out powerups
			if( g_forcerespawn.integer > 0 && 
				( theLevel.time_ - client->respawnTime_ ) > g_forcerespawn.integer * 1000 )
			{
				respawn( ent );
				return;
			}
		
			// pressing attack or use is the normal respawn method
			if ( ucmd->buttons & ( BUTTON_ATTACK|BUTTON_ATTACK_MAIN  ) ) 
				respawn( ent );
		}
		return;
	}

	// a body or wreck that never blows up must not keep its owner out of the game
	if( client->vehicle_ >= 0 && client->ps_.stats[STAT_HEALTH] <= 0 && theLevel.time_ > client->respawnTime_ &&
		( ucmd->buttons & ( BUTTON_ATTACK|BUTTON_ATTACK_MAIN ) ) )
	{
		respawn( ent );
		return;
	}

	// perform once-a-second actions
	ClientTimerActions( ent, msec );
}

/*
==================
ClientThink

A New command has arrived from the client
==================
*/
void ClientThink( int clientNum ) 
{
	GameEntity *ent = theLevel.getEntity(clientNum);
	GameHost::getUsercmd( clientNum, &ent->client_->pers_.cmd_ );

	// mark the time we got info, so we can display the
	// phone jack if they don't get any for a while
	ent->client_->lastCmdTime_ = theLevel.time_;

	if ( !(ent->r.svFlags & SVF_BOT) && !g_synchronousClients.integer ) 
		ClientThink_real( ent );
}

/*
==================
Game::runClient
==================
*/
void Game::runClient( GameEntity *ent ) 
{
	if( !(ent->r.svFlags & SVF_BOT) && !g_synchronousClients.integer ) 
		return;

	ent->client_->pers_.cmd_.serverTime = theLevel.time_;
	ClientThink_real( ent );
}


/*
==================
SpectatorClientEndFrame

==================
*/
static void SpectatorClientEndFrame( GameEntity *ent ) 
{
	// if we are doing a chase cam or a remote view, grab the latest info
	if( ent->client_->sess_.spectatorState_ == GameClient::ClientSession::SPECTATOR_FOLLOW ) 
	{
		int clientNum = ent->client_->sess_.spectatorClient_;

		// team follow1 and team follow2 go to whatever clients are playing
		if( clientNum == -1 ) 
			clientNum = theLevel.follow1_;
		else if( clientNum == -2 ) 
			clientNum = theLevel.follow2_;

		if( clientNum >= 0 ) 
		{
			GameClient* cl = theLevel.getClient(clientNum);
			if( cl && cl->pers_.connected_ == GameClient::ClientPersistant::CON_CONNECTED && 
				cl->sess_.sessionTeam_ != ClientBase::TEAM_SPECTATOR ) 
			{
				int flags = (cl->ps_.eFlags & ~(EF_VOTED | EF_TEAMVOTED)) | (ent->client_->ps_.eFlags & (EF_VOTED | EF_TEAMVOTED));
				ent->client_->ps_ = cl->ps_;
				ent->client_->ps_.pm_flags |= PMF_FOLLOW;
				ent->client_->ps_.eFlags = flags;
				return;
			} 
			else
			{
				// drop them to free spectators unless they are dedicated camera followers
				if( ent->client_->sess_.spectatorClient_ >= 0 ) 
				{
					ent->client_->sess_.spectatorState_ = GameClient::ClientSession::SPECTATOR_FREE;
					MF_ClientBegin( ent->client_->ps_.clientNum );//ent->client_ - theLevel.clients_ );
				}
			}
		}
	}

	if( ent->client_->sess_.spectatorState_ == GameClient::ClientSession::SPECTATOR_SCOREBOARD ) 
		ent->client_->ps_.pm_flags |= PMF_SCOREBOARD;
	else
		ent->client_->ps_.pm_flags &= ~PMF_SCOREBOARD;
}

/*
==============
ClientEndFrame

Called at the end of each server frame for each connected client
A fast client will have multiple ClientThink for each ClientEdFrame,
while a slow client may have multiple ClientEndFrame between ClientThink.
==============
*/
void ClientEndFrame( GameEntity *ent ) 
{
	if( ent->client_->ruseBlown_ && (!ent->client_->sess_.paintTeam_ || theLevel.time_ > ent->client_->ruseSeenTime_ + g_ruseReset.integer * 1000) ) 
	{
		ent->client_->ruseBlown_ = false;
		ClientUserinfoChanged( ent->s.number );
	}

	if( ent->client_->sess_.sessionTeam_ == ClientBase::TEAM_SPECTATOR ) 
	{
		SpectatorClientEndFrame( ent );
		return;
	}

	if( ent->client_->sess_.ridingClient_ >= 0 ) 
	{
		Game::riderEndFrame( ent );
		return;
	}

	ent->s.seatMask = SEATMASK_PILOT;
	// where each gun position points, in the hull's space, so every client turns the turrets the same way
	if( ent->client_->vehicle_ >= 0 && (availableVehicles[ent->client_->vehicle_].flags & VF_GUNSTATIONS) )
	{
		for( int n = 0; n < MAX_VEHICLE_TURRETS; n++ )
		{
			ent->s.turretYaw[n] = ent->client_->stationYaw_[n];
			ent->s.gunPitch[n] = ent->client_->stationPitch_[n];
		}
	}
	ent->s.vehicleEnt = ent->r.ownerNum > 0 ? ent->r.ownerNum : 0;
	ent->s.seat = 0;
	for( int r = 1; r <= theLevel.maxclients_; r++ ) 
	{
		GameClient* rider = theLevel.getClient( r );
		if( rider && rider->pers_.connected_ == GameClient::ClientPersistant::CON_CONNECTED &&
			rider->sess_.ridingClient_ == ent->s.number && rider->sess_.seat_ > 0 && rider->sess_.seat_ < 15 ) 
			ent->s.seatMask |= (1 << rider->sess_.seat_);
	}

	//
	// If the end of unit layout is displayed, don't give
	// the player any normal movement attributes
	//
	if( theLevel.intermissiontime_ ) 
		return;

	// burn from lava, etc
	P_WorldEffects (ent);

	// apply all the damage taken this frame
	P_DamageFeedback (ent);

	// add the EF_CONNECTION flag if we haven't gotten commands recently
	if( theLevel.time_ - ent->client_->lastCmdTime_ > 1000 ) 
		ent->s.eFlags |= EF_CONNECTION;
	else
		ent->s.eFlags &= ~EF_CONNECTION;

	ent->client_->ps_.stats[STAT_HEALTH] = ent->health_;	// FIXME: get rid of ent->health...

	//G_SetClientSound (ent);

	// set the latest infor
	if( g_smoothClients.integer ) 
		GameShared::playerStateToEntityStateExtraPolate( &ent->client_->ps_, &ent->s, ent->client_->ps_.commandTime, true );
	else
		GameShared::playerStateToEntityState( &ent->client_->ps_, &ent->s, true );

	SendPendingPredictableEvents( &ent->client_->ps_ );

	// MFQ3 reset radio targets
	ent->radio_target_ = nullptr;
}


