/*
 * $Id: g_items.c,v 1.7 2007-06-17 17:11:13 minkis Exp $
*/

// Copyright (C) 1999-2000 Id Software, Inc.
//
#include "g_local.h"
#include <algorithm>
#include "g_entity.h"
#include "g_level.h"
#include "g_item.h"

namespace
{
	constexpr int resupplyScore = 1;
}

/*

  Items are any object that a player can touch to gain some effect.

  Pickup will return the number of seconds until they should respawn.

  all items should pop when dropped in lava or slime

  Respawnable items don't actually go away when picked up, they are
  just made invisible and untouchable.  This allows them to ride
  movers and respawn apropriately.
*/


constexpr int RESPAWN_HEALTH = 35;
constexpr int RESPAWN_AMMO = 40;
constexpr int RESPAWN_MEGAHEALTH = 35; //120
constexpr int RESPAWN_FUEL = 35;

//======================================================================

static int refillShare( const GameEntity* other )
{
	return other->client_->vehicle_ >= 0 && (availableVehicles[other->client_->vehicle_].flags & VF_QUICKREFILL) ? 2 : 1;
}

static int Pickup_Ammo( GameEntity *ent, GameEntity *other )
{
	int		quantity;

	if( ent->count_ ) 
		quantity = ent->count_;
	else 
		quantity = ent->item_->quantity;

	for( int i : allWeaponSlots )
	{
		if( availableWeapons[availableVehicles[other->client_->vehicle_].weapons[i]].type == ent->item_->giTag )
		{
			other->client_->ps_.ammo[i] += quantity * refillShare( other );
			if( other->client_->ps_.ammo[i] > other->client_->ps_.ammo[i+8] ) 
				other->client_->ps_.ammo[i] = other->client_->ps_.ammo[i+8];
			break;
		}
	}

	return RESPAWN_AMMO;
}

//======================================================================

static int Pickup_Health( GameEntity *ent, GameEntity *other )
{
	int			max;
	int			quantity;

	// small and mega healths will go over the max
	if( ent->item_->quantity != 5 && ent->item_->quantity != 100 ) 
		max = other->client_->ps_.stats[STAT_MAX_HEALTH];
	else 
		max = other->client_->ps_.stats[STAT_MAX_HEALTH] * 2;

	if( ent->count_ ) 
		quantity = ent->count_;
	else 
		quantity = ent->item_->quantity;

	other->health_ += (other->client_->ps_.stats[STAT_MAX_HEALTH] * quantity / 100);

	if( other->health_ > max ) 
		other->health_ = max;

	other->client_->ps_.stats[STAT_HEALTH] = other->health_;

	if( ent->item_->quantity == 100 ) 		// mega health respawns slow
		return RESPAWN_MEGAHEALTH;

	return RESPAWN_HEALTH;
}


//======================================================================

static int Pickup_Fuel( GameEntity *ent, GameEntity *other ) 
{
	int			max;
	int			quantity;

	max = other->client_->ps_.stats[STAT_MAX_FUEL] ;

	if( ent->count_ )
		quantity = ent->count_;
	else 
		quantity = ent->item_->quantity;

	other->client_->ps_.stats[STAT_FUEL] = std::min(other->client_->ps_.stats[STAT_FUEL] + quantity * refillShare( other ),max);

	return RESPAWN_FUEL;
}


//======================================================================

/*
===============
RespawnItem
===============
*/
void RespawnItem( GameEntity *ent ) 
{
	// randomly select from teamed entities
	if( ent->team_ ) 
	{
		GameEntity	*master;
		int	count;
		int choice;

		if( !ent->teammaster_ ) 
			Common::error( ERR_DROP, "RespawnItem: bad teammaster");

		master = ent->teammaster_;

		for( count = 0, ent = master; ent; ent = ent->teamchain_, count++ )
			;

		choice = rand() % count;

		for( count = 0, ent = master; count < choice; ent = ent->teamchain_, count++ )
			;
	}

	ent->r.contents = CONTENTS_TRIGGER;
	ent->s.eFlags &= ~EF_NODRAW;
	ent->r.svFlags &= ~SVF_NOCLIENT;
	GameHost::linkEntity(ent);

	// play the normal respawn sound only to nearby clients
	Game::addEvent( ent, EV_ITEM_RESPAWN, 0, true );

	ent->nextthink_ = 0;
}


struct Think_RespawnItem : public GameEntity::EntityFunc_Think
{
	void execute() override
	{
		RespawnItem(self_);
	}
};

/*
===============
Touch_Item
===============
*/

struct Touch_ItemTouch : public GameEntity::EntityFunc_Touch
{
	void execute( GameEntity *other, trace_t *trace ) override 
	{
		int		respawn;
		bool	predict;
		GameEntity*	self = self_;  // Since we may delete our current think()

		if( !other->client_ )
			return;
		if( other->health_ < 1 )
			return;		// dead people can't pickup
		if( other->client_->ps_.pm_type == PM_SPECTATOR )
			return;

		// the same pickup rules are used for client side and server side
		if ( !GameShared::canItemBeGrabbed( g_gametype.integer, &self->s, &other->client_->ps_, other->client_->vehicle_ ) ) 
			return;

		Game::logPrintf( "Item: %i %s\n", other->s.number, self->item_->classname );

		predict = other->client_->pers_.predictItemPickup_;

		// call the item-specific pickup function
		switch( self->item_->giType )
		{
		case IT_AMMO:
			respawn = Pickup_Ammo(self, other);
			break;
		case IT_HEALTH:
			respawn = Pickup_Health(self, other);
			break;
		case IT_FUEL:
			respawn = Pickup_Fuel(self, other);
			break;
		case IT_TEAM:
			respawn = Pickup_Team(self, other);
			break;
		default:
			return;
		}

		if ( !respawn ) 
			return;

		// supplies dropped by a team mate and actually used: a point for whoever brought them
		GameEntity* supplier = self->parent_;
		if( supplier && supplier != other && supplier->inuse_ && supplier->client_ && g_gametype.integer >= GT_TEAM && OnSameTeam( supplier, other ) )
		{
			AddScore( supplier, self->r.currentOrigin, resupplyScore );
			Game::logPrintf( "Resupply: %i %i %s\n", supplier->s.number, other->s.number, self->item_->classname );
		}

		// play the normal pickup sound
		if( predict ) 
			Game::addPredictableEvent( other, EV_ITEM_PICKUP, self->s.modelindex );
		else 
			Game::addEvent( other, EV_ITEM_PICKUP, self->s.modelindex, true );

		// powerup pickups are global broadcasts
		if( self->item_->giType == IT_TEAM) 
		{
			// if we want the global sound to play
			if( !self->speed_ ) 
			{
				GameEntity	*te;
				te = Game::tempEntity( self->s.pos.trBase, EV_GLOBAL_ITEM_PICKUP );
				te->s.eventParm = self->s.modelindex;
				te->r.svFlags |= SVF_BROADCAST;
			} 
			else 
			{
				GameEntity	*te;
				te = Game::tempEntity( self->s.pos.trBase, EV_GLOBAL_ITEM_PICKUP );
				te->s.eventParm = self->s.modelindex;
				// only send this temp entity to a single client
				te->r.svFlags |= SVF_SINGLECLIENT;
				te->r.singleClient = other->s.number;
			}
		}

		// fire item targets
		Game::useTargets (self, other);

		// wait of -1 will not respawn
		if( self->wait_ == -1 ) 
		{
			self->r.svFlags |= SVF_NOCLIENT;
			self->s.eFlags |= EF_NODRAW;
			self->r.contents = 0;
			self->unlinkAfterEvent_ = true;
			return;
		}

		// non zero wait overrides respawn time
		if( self->wait_ ) 
			respawn = self->wait_;

		// random can be used to vary the respawn time
		if( self->random_ ) 
		{
			respawn += crandom() * self->random_;
			if ( respawn < 1 ) 
				respawn = 1;
		}

		// dropped items will not respawn
		if( self->flags_ & FL_DROPPED_ITEM ) 
			self->freeAfterEvent_ = true;

		// picked up items still stay around, they just don't
		// draw anything.  This allows respawnable items
		// to be placed on movers.
		self->r.svFlags |= SVF_NOCLIENT;
		self->s.eFlags |= EF_NODRAW;
		self->r.contents = 0;

		// ZOID
		// A negative respawn times means to never respawn this item (but don't 
		// delete it).  This is used by items that are respawned by third party 
		// events such as ctf flags
		if( respawn <= 0 ) 
		{
			self->nextthink_ = 0;
			self->setThink(nullptr);
		} 
		else 
		{
			self->nextthink_ = theLevel.time_ + respawn * 1000;
			self->setThink( std::make_unique<Think_RespawnItem>());
		}
		GameHost::linkEntity( self );
	}
};

//======================================================================

struct Think_Team_DroppedFlagThink : public GameEntity::EntityFunc_Think
{
	void execute() override
	{
		Team_DroppedFlagThink(self_);
	}
};

/*
================
LaunchItem

Spawns an item and tosses it forward
================
*/
GameEntity *LaunchItem( gitem_t *item, vec3_t origin, vec3_t velocity ) 
{
	GameEntity	*dropped;

	dropped = theLevel.spawnEntity();

	dropped->s.eType = ET_ITEM;
	dropped->s.modelindex = item - bg_itemlist;	// store item number in modelindex
	dropped->s.modelindex2 = 1; // This is non-zero is it's a dropped item

	dropped->classname_ = item->classname;
	dropped->item_ = item;
	VectorSet( dropped->r.mins, -ITEM_RADIUS, -ITEM_RADIUS, -ITEM_RADIUS );
	VectorSet( dropped->r.maxs, ITEM_RADIUS, ITEM_RADIUS, ITEM_RADIUS );
	dropped->r.contents = CONTENTS_TRIGGER;

	dropped->setTouch( std::make_unique<Touch_ItemTouch>());

	Game::setOrigin( dropped, origin );
	dropped->s.pos.trType = TR_GRAVITY;
	dropped->s.pos.trTime = theLevel.time_;
	VectorCopy( velocity, dropped->s.pos.trDelta );

	dropped->s.eFlags |= EF_BOUNCE_HALF;

	if( g_gametype.integer == GT_CTF && item->giType == IT_TEAM) 
	{ 
		// Special case for CTF flags
		dropped->setThink( std::make_unique<Think_Team_DroppedFlagThink>());
		dropped->nextthink_ = theLevel.time_ + 180000;
		Team_CheckDroppedItem( dropped );
	} 
	else
	{
		// auto-remove after 30 seconds
		dropped->setThink( std::make_unique<GameEntity::EntityFunc_Free>());
		dropped->nextthink_ = theLevel.time_ + 30000;
	}

	dropped->flags_ = FL_DROPPED_ITEM;

	GameHost::linkEntity( dropped );

	return dropped;
}

/*
================
Drop_Item

Spawns an item and tosses it forward
================
*/
GameEntity *Drop_Item( GameEntity *ent, gitem_t *item, float angle ) 
{
	Vec3	velocity;
	Vec3	angles;

	VectorCopy( ent->s.apos.trBase, angles );
	angles[YAW] += angle;
	angles[PITCH] = 0;	// always forward

	AngleVectors( angles, velocity, nullptr, nullptr );
	velocity = velocity * ( 150 );
	velocity[2] += 200 + crandom() * 50;
	
	return LaunchItem( item, ent->s.pos.trBase, velocity );
}


/*
================
Use_Item

Respawn the item
================
*/
struct Use_ItemUse : public GameEntity::EntityFunc_Use
{
	void execute( GameEntity *other, GameEntity *activator ) override
	{
		RespawnItem( self_ );
	}
};

//======================================================================

/*
================
FinishSpawningItem

Traces down to find where an item should rest, instead of letting them
free fall from their spawn points
================
*/
void GameItem::Think_FinishSpawningItem::execute() 
{
	trace_t		tr;
	Vec3		dest;

	VectorSet( self_->r.mins, -ITEM_RADIUS, -ITEM_RADIUS, -ITEM_RADIUS );
	VectorSet( self_->r.maxs, ITEM_RADIUS, ITEM_RADIUS, ITEM_RADIUS );

	self_->s.eType = ET_ITEM;
	self_->s.modelindex = self_->item_ - bg_itemlist;		// store item number in modelindex
	self_->s.modelindex2 = 0; // zero indicates this isn't a dropped item

	self_->r.contents = CONTENTS_TRIGGER;
	self_->setTouch( std::make_unique<Touch_ItemTouch>());

	// useing an item causes it to respawn
	self_->setUse( std::make_unique<Use_ItemUse>());

	if( self_->spawnflags_ & 1 ) 
	{
		// suspended
		Game::setOrigin( self_, self_->s.origin );
	} 
	else 
	{
		// drop to floor
		dest = Vec3( self_->s.origin[0], self_->s.origin[1], self_->s.origin[2] - 4096 );
		GameHost::trace( &tr, self_->s.origin, self_->r.mins, self_->r.maxs, dest, self_->s.number, MASK_SOLID, false );
		if( tr.startsolid ) 
		{
			Common::printf ("FinishSpawningItem: %s startsolid at %s\n", self_->classname_, vtos(self_->s.origin));
			//theLevel.removeEntity(self_);
			self_->freeUp();
			return;
		}

		// allow to ride movers
		self_->s.groundEntityNum = tr.entityNum;

		Game::setOrigin( self_, tr.endpos );
	}

	// team slaves and targeted items aren't present at start
	if( ( self_->flags_ & FL_TEAMSLAVE ) || self_->targetname_ ) 
	{
		self_->s.eFlags |= EF_NODRAW;
		self_->r.contents = 0;
		return;
	}

	GameHost::linkEntity( self_ );
}

static bool	itemRegistered[MAX_ITEMS];

/*
==================
Game::checkTeamItems
==================
*/
void Game::checkTeamItems() 
{

	// Set up team stuff
	Team_InitGame();

	if( g_gametype.integer == GT_CTF ) {
		gitem_t	*item;

		// check for the two flags
		item = GameShared::findItem( "Red Flag" );
		if ( !item || !itemRegistered[ item - bg_itemlist ] ) {
			Common::printf( S_COLOR_YELLOW "WARNING: No team_CTF_redflag in map" );
		}
		item = GameShared::findItem( "Blue Flag" );
		if ( !item || !itemRegistered[ item - bg_itemlist ] ) {
			Common::printf( S_COLOR_YELLOW "WARNING: No team_CTF_blueflag in map" );
		}
	}
}

/*
==============
ClearRegisteredItems
==============
*/
void ClearRegisteredItems() 
{
	memset( itemRegistered, 0, sizeof( itemRegistered ) );
	// Always load health/ammo/fuel pickups
	RegisterItem( GameShared::findItem( "5 Health" ) );
	RegisterItem( GameShared::findItem( "25 Health" ) );
	RegisterItem( GameShared::findItem( "50 Health" ) );
	RegisterItem( GameShared::findItem( "Some Fuel" ) );
	RegisterItem( GameShared::findItem( "More Fuel" ) );
	RegisterItem( GameShared::findItem( "Shells" ) );
	RegisterItem( GameShared::findItem( "Bullets" ) );
	RegisterItem( GameShared::findItem( "Slugs" ) );
	RegisterItem( GameShared::findItem( "Rockets" ) );
}

/*
===============
RegisterItem

The item will be added to the precache list
===============
*/
void RegisterItem( gitem_t *item )
{
	if ( !item ) {
		Common::error( ERR_DROP, "RegisterItem: NULL" );
	}
	itemRegistered[ item - bg_itemlist ] = true;
}


/*
===============
SaveRegisteredItems

Write the needed items to a config string
so the client will know which ones to precache
===============
*/
void SaveRegisteredItems()
{
	char	string[MAX_ITEMS+1];
	int		i;
	int		count;

	count = 0;
	for ( i = 0 ; i < bg_numItems ; i++ )
	{
		if ( itemRegistered[i] )
		{
			count++;
			string[i] = '1';
		} 
		else 
		{
			string[i] = '0';
		}
	}
	string[ bg_numItems ] = 0;

	Common::printf( "%i items registered\n", count );
	GameHost::setConfigstring(CS_ITEMS, string);
}

///*
//============
//G_SpawnItem
//
//Sets the clipping size and plants the object on the floor.
//
//Items can't be immediately dropped to floor, because they might
//be on an entity that hasn't spawned yet.
//============
//*/
//void G_SpawnItem( SpawnFieldHolder *sfh, gitem_t *item ) 
//{
//	Game::spawnFloat( "random", "0", &ent->random_ );
//	Game::spawnFloat( "wait", "0", &ent->wait_ );
//
//	RegisterItem( item );
////	if ( G_ItemDisabled(item) )		// MFQ3
////		return;
//
//	ent->item_ = item;
//	// some movers spawn on the second frame, so delay item
//	// spawns until the third frame so they can ride trains
//	ent->nextthink_ = theLevel.time_ + FRAMETIME * 2;
//	ent->setThink( std::make_unique<Think_FinishSpawningItem>());
//
//	ent->physicsBounce_ = 0.50;		// items are bouncy
//}


/*
================
G_BounceItem

================
*/
static void G_BounceItem( GameEntity *ent, trace_t *trace ) 
{
	Vec3	velocity;
	float	dot;
	int		hitTime;

	// reflect the velocity on the trace plane
	hitTime = theLevel.previousTime_ + ( theLevel.time_ - theLevel.previousTime_ ) * trace->fraction;
	GameShared::evaluateTrajectoryDelta( &ent->s.pos, hitTime, velocity );
	dot = DotProduct( velocity, trace->plane.normal );
	VectorMA( velocity, -2*dot, trace->plane.normal, ent->s.pos.trDelta );

	// cut the velocity to keep from bouncing forever
	VectorScale( ent->s.pos.trDelta, ent->physicsBounce_, ent->s.pos.trDelta );

	// check for stop
	if( trace->plane.normal[2] > 0 && ent->s.pos.trDelta[2] < 40 )
	{
		trace->endpos[2] += 1.0;	// make sure it is off ground
		SnapVector( trace->endpos );
		Game::setOrigin( ent, trace->endpos );
		ent->s.groundEntityNum = trace->entityNum;
		return;
	}

	VectorAdd( ent->r.currentOrigin, trace->plane.normal, ent->r.currentOrigin);
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trTime = theLevel.time_;
}


/*
================
Game::runItem

================
*/
void Game::runItem( GameEntity *ent )
{
	Vec3		origin;
	trace_t		tr;
	int			contents;
	int			mask;

	// if groundentity has been set to -1, it may have been pushed off an edge
	if ( ent->s.groundEntityNum == -1 ) 
	{
		if ( ent->s.pos.trType != TR_GRAVITY )
		{
			ent->s.pos.trType = TR_GRAVITY;
			ent->s.pos.trTime = theLevel.time_;
		}
	}

	if ( ent->s.pos.trType == TR_STATIONARY )
	{
		// check think function
		Game::runThink( ent );
		return;
	}

	// get current position
	GameShared::evaluateTrajectory( &ent->s.pos, theLevel.time_, origin );

	// trace a line from the previous position to the current position
	if ( ent->clipmask_ ) 
		mask = ent->clipmask_;
	else 
		mask = MASK_PLAYERSOLID & ~CONTENTS_BODY;//MASK_SOLID;

	GameHost::trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, origin, 
		ent->r.ownerNum, mask, false );

	VectorCopy( tr.endpos, ent->r.currentOrigin );

	if ( tr.startsolid ) 
		tr.fraction = 0;

	GameHost::linkEntity( ent );	// FIXME: avoid this for stationary?

	// check think function
	Game::runThink( ent );

	if ( tr.fraction == 1 ) 
		return;

	// if it is in a nodrop volume, remove it
	contents = GameHost::pointContents( ent->r.currentOrigin, -1 );
	if ( contents & CONTENTS_NODROP ) 
	{
		if (ent->item_ && ent->item_->giType == IT_TEAM) 
			Team_FreeEntity(ent);
		else 
			ent->freeUp();
		return;
	}

	G_BounceItem( ent, &tr );
}

