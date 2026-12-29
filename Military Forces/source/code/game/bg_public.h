/*
 * $Id: bg_public.h,v 1.18 2006-01-29 14:03:41 thebjoern Exp $
*/

// Copyright (C) 1999-2000 Id Software, Inc.
//
// bg_public.h -- definitions shared by both the server game and client game modules

// because games can change separately from the main system version, we need a
// second version that must match between game and cgame

#ifndef __BG_PUBLIC_H__
#define __BG_PUBLIC_H__

#include <limits>
#include <ranges>
#include "../qcommon/qfiles.h"
#include "bg_missileflight.h"


//#define	GAME_VERSION		"v0.9"
#define	GAME_IDENTIFIER		"mfgame"			// use to identify mfq3 servers

inline constexpr float DEFAULT_GRAVITY = 800.0f;

inline constexpr int GIB_HEALTH = -50;

// Visible damage of a vehicle, 0 = none. Sent in generic1 for players, in objectives for empty vehicles
inline constexpr int DAMAGE_SHOWN_MOST = 30;	// highest value
inline constexpr float DAMAGE_SHOWS_BELOW = 0.66f;		// fraction of full health, damage is visible below it
inline constexpr int DAMAGE_SHOWN_FLAMES = 17;			// from this value on the vehicle burns, that is below about 30 % of its health

inline constexpr int MAX_ITEMS = 256;

inline constexpr int RANK_TIED_FLAG = 0x4000;

inline constexpr int ITEM_RADIUS = 15; // item sizes are needed for client side pickup detection

inline constexpr int SCORE_NOT_PRESENT = -9999; // for the CS_SCORES[12] when only one player is present

inline constexpr int VOTE_TIME = 30000; // 30 seconds before vote times out

//
// config strings are a general means of communicating variable length strings
// from the server to all connected clients.
//

// CS_SERVERINFO and CS_SYSTEMINFO are defined in q_shared.h
inline constexpr int CS_MUSIC = 2;
inline constexpr int CS_MESSAGE = 3; // from the map worldspawn's message field
inline constexpr int CS_MOTD = 4; // g_motd string for server message of the day
inline constexpr int CS_WARMUP = 5; // server time when the match will be restarted
inline constexpr int CS_SCORES1 = 6;
inline constexpr int CS_SCORES2 = 7;
inline constexpr int CS_VOTE_TIME = 8;
inline constexpr int CS_VOTE_STRING = 9;
inline constexpr int CS_VOTE_YES = 10;
inline constexpr int CS_VOTE_NO = 11;

inline constexpr int CS_TEAMVOTE_TIME = 12;
inline constexpr int CS_TEAMVOTE_STRING = 14;
inline constexpr int CS_TEAMVOTE_YES = 16;
inline constexpr int CS_TEAMVOTE_NO = 18;

inline constexpr int CS_LEVEL_START_TIME = 21; // so the timer only shows the current level
inline constexpr int CS_INTERMISSION = 22; // when 1, fraglimit/timelimit has been hit and intermission will start in a second or two
inline constexpr int CS_FLAGSTATUS = 23; // string indicating flag status in CTF
inline constexpr int CS_SHADERSTATE = 24;
inline constexpr int CS_BOTINFO = 25;
inline constexpr int CS_MISSION = 26; // info string: mission title, state, lives, clock, next checkpoint
inline constexpr int CS_MISSION_TEXT = 28; // the briefing while the mission runs, the success or failure text after it
inline constexpr int CS_MISSION_OBJECTIVES = 29; // one entry per objective, MISSION_LIST_SEPARATOR between them

inline constexpr int CS_WIND = 30; // "yaw speed": direction the wind blows to in degrees / speed in m/s at 10 metres height

inline constexpr int CS_ITEMS = 27; // string of 0's and 1's that tell which items are present

inline constexpr int CS_WEATHER = 31; // info string of the map's atmospherics, empty = clear
inline constexpr const char *weatherKeys[] = { "weather", "weather_strength", "weather_color", "weather_sight",
	"weather_every", "weather_lasts", "weather_peak", "weather_varies", "weather_seed",
	"drift", "drift_strength", "drift_every", "drift_lasts", "drift_peak", "drift_varies" };

inline constexpr int CS_ANNOUNCER = 32; // 0 = male for FFA and red, female for blue. 1 = the other way around

inline constexpr int CS_MODELS = 33;
#define	CS_SOUNDS				(CS_MODELS+MAX_MODELS)
#define	CS_PLAYERS				(CS_SOUNDS+MAX_SOUNDS)
#define CS_LOCATIONS			(CS_PLAYERS+MAX_CLIENTS)

#define CS_MAX					(CS_LOCATIONS+MAX_LOCATIONS)

#if (CS_MAX) > MAX_CONFIGSTRINGS
#error overflow: (CS_MAX) > MAX_CONFIGSTRINGS
#endif

enum gametype_t {
	GT_FFA,				// free for all
	GT_TOURNAMENT,		// one on one tournament
	GT_SINGLE_PLAYER,	// single player ffa
	GT_MISSION_EDITOR,	// editing MFQ3 missions

	//-- team games go after this --

	GT_TEAM,			// team deathmatch
	GT_CTF,				// capture the flag
	GT_MAX_GAME_TYPE
};

// short names of the game types, in the order of the enum
inline constexpr const char* gametypeNames[GT_MAX_GAME_TYPE] = { "ffa", "tournament", "single", "editor", "team", "ctf" };

// returns the game type for a number or a short name, -1 if there is none
inline int gametypeFromString( const char* text )
{
	if( !text || !text[0] )
		return -1;
	bool digits = true;
	for( const char* c = text; *c; c++ )
		if( *c < '0' || *c > '9' ) digits = false;
	if( digits )
	{
		const int number = atoi( text );
		return number < GT_MAX_GAME_TYPE ? number : -1;
	}
	for( int i = 0; i < GT_MAX_GAME_TYPE; i++ )
		if( !Q_stricmp( text, gametypeNames[i] ) )
			return i;
	return -1;
}

enum class gender_t { GENDER_MALE, GENDER_FEMALE, GENDER_NEUTER };

using enum gender_t;

/*
===================================================================================

PMOVE MODULE

The pmove code takes a player_state_t and a usercmd_t and generates a New player_state_t
and some other output data.  Used for local prediction on the client game and true
movement on the server game.
===================================================================================
*/

enum pmtype_t {
	PM_NORMAL,		// can accelerate and turn
	PM_VEHICLE,		// MFQ3
	PM_NOCLIP,		// noclip movement
	PM_SPECTATOR,	// still run into walls
	PM_DEAD,		// no acceleration or turning, but free falling
	PM_FREEZE,		// stuck in place with no control
	PM_INTERMISSION	// no movement or status bar
};

// pmove->pm_flags
inline constexpr int PMF_MFQ3_FREE1 = 1;
inline constexpr int PMF_RECHARGING = 2; // set when recharging
inline constexpr int PMF_VEHICLESPAWN = 4; // spawning vehicle
inline constexpr int PMF_ME_FREEZE = 8; // mission editor freeze (when manipulating objects)
inline constexpr int PMF_GEAR_HELD = 16; // gear key has acted and is still down
inline constexpr int PMF_BAY_HELD = 32; // bay key has acted and is still down
inline constexpr int PMF_TIME_KNOCKBACK = 64; // pm_time is an air-accelerate only time
inline constexpr int PMF_MFQ3_FREE6 = 256; // --- unused ---
inline constexpr int PMF_RESPAWNED = 512; // clear after attack and jump buttons come up
inline constexpr int PMF_USE_ITEM_HELD = 1024;
inline constexpr int PMF_MFQ3_FREE = 2048; // --- unused ---
inline constexpr int PMF_FOLLOW = 4096; // spectate following another player
inline constexpr int PMF_SCOREBOARD = 8192; // spectate as a scoreboard
inline constexpr int PMF_VEHICLESELECT = 16384; // selecting vehicle
//#define PMF_INVULEXPAND		16384	// invulnerability sphere set to full size

#define	PMF_ALL_TIMES	(PMF_TIME_KNOCKBACK)

inline constexpr int MAXTOUCH = 32;
struct pmove_t {
	// state (in / out)
	playerState_t	*ps;

	// command (in)
	usercmd_t	cmd;
	int			tracemask;			// collide against these types of surfaces
	int			debugLevel;			// if set, diagnostic output will be printed

	int			framecount;

	// results (out)
	int			numtouch;
	int			touchents[MAXTOUCH];

	vec3_t		mins, maxs;			// bounding box size

	int			watertype;
	int			waterlevel;

	// for fixed msec Pmove
	int			pmove_msec;
	int			pmove_fixed;

	int			vehicle;		// MFQ3
	bool	updateGear;
	bool	updateBay;
	float		*gunnerAngles;
	unsigned	stationsLagging;	// bit mask of the gun positions that are still turning to the aim and cannot fire yet

	// ground contact of a ground vehicle in this frame, for the server's debug output (out)
	struct GroundReport
	{
		bool	valid;
		int		touching, points;
		float	pressed, steepness, normalZ, slopeForward, slopeRight, speedForward, topSpeed;
		bool	standing;
		bool	hit;
		int		hitEntity;
		float	hitNormalZ;
		int		hitBy;			// which check hit something: 1 = path of a wheel, 2 = core box, 3 = another vehicle, 4 = hull probe
	} ground;

	// speed at which a ground vehicle hit the ground in this frame, minus what its springs absorb (out)
	float		landingSpeed;

	// vehicle that a ground vehicle ran into, with speed and direction, the game then pushes it (out)
	int			pushEntity;
	float		pushSpeed;
	vec3_t		pushDir;

	int			advancedControls;	// MFQ3

	// callbacks to test the world
	// these will be different functions during game and cgame
	void		(*trace)( trace_t *results, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int passEntityNum, int contentMask, bool capsule );
	int			(*pointcontents)( const vec3_t point, int passEntityNum );
	// returns the weight in tonnes of a vehicle that can be pushed, 0 for anything else. May be null
	float		(*entityMass)( int entityNum );
};

// if a full pmove isn't done on the client, you can just update the angles
void PM_UpdateViewAngles( playerState_t *ps, const usercmd_t *cmd );
void Pmove (pmove_t *pmove);

//===================================================================================

// 3rd person camera vector interpretations

enum {
	CAMERA_V_MIN,
	CAMERA_V_MAX,
	CAMERA_V_DEFAULT
};

// player_state->stats[] indexes
// NOTE: may not have more than 16
enum statIndex_t {
	STAT_HEALTH,
	STAT_CLIENTS_READY,				// bit mask of clients wishing to exit the intermission (FIXME: configstring?)
	STAT_MAX_HEALTH,				// health limit, changable by handicap
	STAT_FUEL,
	STAT_MAX_FUEL,
	STAT_LOCKINFO,
};

enum timerIndex_t {
	TIMER_FUEL,
	TIMER_THROTTLE,
	TIMER_GEAR,
	TIMER_GEARANIM,
	TIMER_BRAKE,
	TIMER_MACHINEGUN,
	TIMER_WEAPON,
	TIMER_BAY,
	TIMER_BAYANIM,
	TIMER_BAYCLOSE,
	TIMER_FLARE,
	TIMER_REVEAL
};

// player_state->persistant[] indexes
// these fields are the only part of player_state that isn't
// cleared on respawn
// NOTE: may not have more than 16
enum persEnum_t {
	PERS_SCORE,						// !!! MUST NOT CHANGE, SERVER AND GAME BOTH REFERENCE !!!
	PERS_HITS,						// total points damage inflicted so damage beeps can sound on change
	PERS_RANK,						// player rank or team rank
	PERS_TEAM,						// player team
	PERS_SPAWN_COUNT,				// incremented every respawn
	PERS_PLAYEREVENTS,				// 16 bits that can be flipped for events
	PERS_ATTACKER,					// clientnum of last damage inflicter
	PERS_KILLED,					// count of the number of times you died
	PERS_CAPTURES,					// captures
	PERS_DEATHS						// deaths
};


// entityState_t->eFlags
inline constexpr int EF_DEAD = 0x00000001; // don't draw a foe marker over players with EF_DEAD
inline constexpr int EF_TELEPORT_BIT = 0x00000004; // toggled every time the origin abruptly changes
inline constexpr int EF_PLAYER_EVENT = 0x00000010;
inline constexpr int EF_BOUNCE = 0x00000010; // for missiles
inline constexpr int EF_BOUNCE_HALF = 0x00000020; // for missiles
inline constexpr int EF_PILOT_ONBOARD = 0x00000040; // MFQ3 to see if pilots are in this vehicle
inline constexpr int EF_NODRAW = 0x00000080; // may have an event, but no model (unspawned items)
inline constexpr int EF_MFQ3_FREE2 = 0x00000100; // --- not used ---
inline constexpr int EF_MFQ3_FREE3 = 0x00000200; // --- not used ---
inline constexpr int EF_MOVER_STOP = 0x00000400; // will push otherwise
inline constexpr int EF_CONNECTION = 0x00002000; // draw a connection trouble sprite
inline constexpr int EF_VOTED = 0x00004000; // already cast a vote
inline constexpr int EF_TEAMVOTED = 0x00080000; // already cast a team vote

// NOTE: may not have more than 16
enum objective_t {	// NOTE: these are BITS to set and not a normal enum!!
	OB_REDFLAG = 1,
	OB_BLUEFLAG = 2

};


enum weapon_t {
	WP_MACHINEGUN,
	WP_WEAPON1,
	WP_WEAPON2,
	WP_WEAPON3,
	WP_WEAPON4,
	WP_WEAPON5,
	WP_WEAPON6,
	WP_FLARE
};

inline constexpr auto secondaryWeaponSlots = std::views::iota( static_cast<int>( WP_WEAPON1 ), static_cast<int>( WP_FLARE ) );
inline constexpr auto allWeaponSlots = std::views::iota( static_cast<int>( WP_MACHINEGUN ), static_cast<int>( WP_FLARE ) + 1 );

// entityState_t->event values
// entity events are for effects that take place reletive
// to an existing entities origin.  Very network efficient.

// two bits at the top of the entityState->event field
// will be incremented with each change in the event so
// that an identical event started twice in a row can
// be distinguished.  And off the value with ~EV_EVENT_BITS
// to retrieve the actual event number
inline constexpr int EV_EVENT_BIT1 = 0x00000100;
inline constexpr int EV_EVENT_BIT2 = 0x00000200;
#define	EV_EVENT_BITS		(EV_EVENT_BIT1|EV_EVENT_BIT2)

inline constexpr int EVENT_VALID_MSEC = 300;

enum entity_event_t {
	EV_NONE,

	EV_WATER_TOUCH,	// foot touches
	EV_WATER_LEAVE,	// foot leaves
	EV_WATER_UNDER,	// head touches
	EV_WATER_CLEAR,	// head leaves

	EV_ITEM_PICKUP,			// normal item pickups are predictable
	EV_GLOBAL_ITEM_PICKUP,	// powerup / team sounds are broadcast to everyone

	EV_FIRE_WEAPON,
	EV_FIRE_MG,
	EV_FIRE_FLARE,

	EV_ITEM_RESPAWN,
	EV_ITEM_POP,

	EV_GENERAL_SOUND,
	EV_GLOBAL_SOUND,		// no attenuation
	EV_GLOBAL_TEAM_SOUND,

	EV_MISSILE_HIT,
	EV_MISSILE_MISS,
	EV_MISSILE_MISS_METAL,
	EV_BULLET,				// otherEntity is the shooter

	EV_PAIN,
	EV_DEATH1,
	EV_DEATH2,
	EV_DEATH3,
	EV_OBITUARY,

	// MFQ3
	EV_VEHICLE_HIT,			// smoke puff when hit
	EV_VEHICLE_DIE,			// explosion when dying
	EV_VEHICLE_GIB,			// even bigger explosion when gibbed

	EV_BUILDING_EXPLODE,	// building explosion

	EV_GEAR_UP,				// start gear up anim
	EV_GEAR_DOWN,			// start gear down anim
	EV_GEAR_UP_FULL,		// bring gear up fully
	EV_GEAR_DOWN_FULL,		// bring gear down fully
	EV_GEAR_STOP,			// stop gear anim as it is

	EV_BAY_UP,				// start open anim
	EV_BAY_DOWN,			// start close anim
	EV_BAY_UP_FULL,			// close fully
	EV_BAY_DOWN_FULL,		// open fully
	EV_BAY_STOP,			// stop bay anim as it is

	EV_NUKE,

	EV_FLAK,

	EV_DEBUG_LINE

};


enum global_team_sound_t {
	GTS_RED_CAPTURE,
	GTS_BLUE_CAPTURE,
	GTS_RED_RETURN,
	GTS_BLUE_RETURN,
	GTS_RED_TAKEN,
	GTS_BLUE_TAKEN,
	GTS_REDTEAM_SCORED,
	GTS_BLUETEAM_SCORED,
	GTS_REDTEAM_TOOK_LEAD,
	GTS_BLUETEAM_TOOK_LEAD,
	GTS_TEAMS_ARE_TIED,
	GTS_NUKE				// come on a nuke just has to be a global sound
};


// animations
enum LQManimNumber_t {
	BOTH_DEATH1,
	BOTH_DEAD1,
	BOTH_DEATH2,
	BOTH_DEAD2,
	BOTH_DEATH3,
	BOTH_DEAD3,

	TORSO_GESTURE,

	TORSO_ATTACK,
	TORSO_ATTACK2,

	TORSO_DROP,
	TORSO_RAISE,

	TORSO_STAND,
	TORSO_STAND2,

	LEGS_WALKCR,
	LEGS_WALK,
	LEGS_RUN,
	LEGS_BACK,
	LEGS_SWIM,

	LEGS_JUMP,
	LEGS_LAND,

	LEGS_JUMPB,
	LEGS_LANDB,

	LEGS_IDLE,
	LEGS_IDLECR,

	LEGS_TURN,

	TORSO_GETFLAG,
	TORSO_GUARDBASE,
	TORSO_PATROL,
	TORSO_FOLLOWME,
	TORSO_AFFIRMATIVE,
	TORSO_NEGATIVE,

	// not in Quake III. Models without these animations keep the weapon in hand
	LEGS_CHUTE,			// hanging under the open parachute

	// same order as LEGS_RUN, LEGS_BACK, LEGS_WALKCR
	TORSO_RUN2,
	TORSO_BACK2,
	TORSO_WALKCR2,
	TORSO_CHUTE,		// reaching up to the parachute straps, then holding them

	MAX_ANIMATIONS,

	LEGS_BACKCR,
	LEGS_BACKWALK,
	FLAG_RUN,
	FLAG_STAND,
	FLAG_STAND2RUN,

	MAX_TOTALANIMATIONS
};


struct animation_s {
	int		firstFrame;
	int		numFrames;
	int		loopFrames;			// 0 to numFrames
	int		frameLerp;			// msec between frames
	int		initialLerp;		// msec to get to first frame
	int		reversed;			// true if animation is reversed
	int		flipflop;			// true if animation should flipflop back to base
};
using animation_t = animation_s;

//typedef enum {
//	TEAM_FREE,
//	TEAM_RED,
//	TEAM_BLUE,
//	TEAM_SPECTATOR,
//
//	TEAM_NUM_TEAMS
//} team_t;

// Time between location updates
inline constexpr int TEAM_LOCATION_UPDATE_TIME = 1000;

// How many players on the overlay
inline constexpr int TEAM_MAXOVERLAY = 32;

//team task
enum class teamtask_t {
	TEAMTASK_NONE,
	TEAMTASK_OFFENSE, 
	TEAMTASK_DEFENSE,
	TEAMTASK_PATROL,
	TEAMTASK_FOLLOW,
	TEAMTASK_RETRIEVE,
	TEAMTASK_ESCORT,
	TEAMTASK_CAMP
};
using enum teamtask_t;

// means of death
enum meansOfDeath_t {
	MOD_UNKNOWN,
	MOD_WATER,
	MOD_SLIME,
	MOD_LAVA,
	MOD_CRUSH,
	MOD_TELEFRAG,
	MOD_FALLING,
	MOD_SUICIDE,
	// now MFQ3 stuff (note grappling was removed!)
	MOD_FFAR,
	MOD_FFAR_SPLASH,
	MOD_IRONBOMB,
	MOD_IRONBOMB_SPLASH,
	MOD_AUTOCANNON,
	MOD_MAINGUN,
	MOD_VEHICLEEXPLOSION,
	MOD_CRASH,
	MOD_NUKE
};


//---------------------------------------------------------

// gitem_t->type
enum itemType_t {
	IT_BAD,
	IT_AMMO,				// EFX: rotate
	IT_HEALTH,				// EFX: static external sphere + rotating internal
	IT_FUEL,
	IT_TEAM
};

struct gitem_s {
	const char		*classname;	// spawning name
	const char		*pickup_sound;
	char		*world_model;

	const char		*icon;
	const char		*pickup_name;	// for printing on pickup

	int			quantity;		// for ammo how much, or duration of powerup
	itemType_t  giType;			// IT_* flags

	int			giTag;

	const char		*precaches;		// string of all models and images this item will use
	const char		*sounds;		// string of all sounds this item will use
};
using gitem_t = gitem_s;

// included in both the game dll and the client
extern	gitem_t	bg_itemlist[];
extern	int		bg_numItems;

class GameShared
{
public:
	static gitem_t *findItem( const char *pickupName );
	static gitem_t *findItemForPowerup( objective_t pw );
	static bool canItemBeGrabbed( int gametype, const entityState_t *ent, const playerState_t *ps, int idx );
	static void evaluateTrajectory( const trajectory_t *tr, int atTime, vec3_t result );
	static void evaluateTrajectoryDelta( const trajectory_t *tr, int atTime, vec3_t result );
	static void addPredictableEventToPlayerstate( int newEvent, int eventParm, playerState_t *ps );
	static int damageShown( int health, int full );
	static void playerStateToEntityState( playerState_t *ps, entityState_t *s, bool snap );
	static void playerStateToEntityStateExtraPolate( playerState_t *ps, entityState_t *s, int time, bool snap );
	static bool playerTouchesItem( playerState_t *ps, entityState_t *item, int atTime );
};
// position of an item in the item list
inline int ITEM_INDEX( const gitem_t *item ) { return static_cast<int>( item - bg_itemlist ); }



// g_dmflags->integer flags
inline constexpr int DF_NO_FALLING = 8;
inline constexpr int DF_FIXED_FOV = 16;
inline constexpr int DF_NO_FOOTSTEPS = 32;

// content masks
inline constexpr int MASK_ALL = (-1);
#define	MASK_SOLID				(CONTENTS_SOLID)
#define	MASK_PLAYERSOLID		(CONTENTS_SOLID|CONTENTS_PLAYERCLIP|CONTENTS_BODY)
#define	MASK_DEADSOLID			(CONTENTS_SOLID|CONTENTS_PLAYERCLIP)
#define	MASK_WATER				(CONTENTS_WATER|CONTENTS_LAVA|CONTENTS_SLIME)
#define	MASK_OPAQUE				(CONTENTS_SOLID|CONTENTS_SLIME|CONTENTS_LAVA)
#define	MASK_SHOT				(CONTENTS_SOLID|CONTENTS_BODY|CONTENTS_CORPSE)


//
// entityState_t->eType
//
enum entityType_t {
	ET_GENERAL,
	ET_PLAYER,
	ET_ITEM,
	ET_MISSILE,
	ET_BULLET,
	ET_MOVER,
	ET_BEAM,
	ET_PORTAL,
	ET_SPEAKER,
	ET_TELEPORT_TRIGGER,
	ET_INVISIBLE,
	ET_VEHICLE,				// MFQ3
	ET_MISC_VEHICLE,		// MFQ3 // hmmm is this really necessary ?
	ET_EXPLOSIVE,			// func_runways and func_explosives

	ET_EVENTS				// any of the EV_* events can be added freestanding
							// by setting eType to ET_EVENTS + eventNum
							// this avoids having to set eFlags and eventNum
};








inline constexpr int ARENAS_PER_TIER = 4;
inline constexpr int MAX_ARENAS = 1024;
inline constexpr int MAX_SCRIPTS = 1024;
inline constexpr int MAX_ARENAS_TEXT = 8192;

inline constexpr int MAX_BOTS = 1024;
inline constexpr int MAX_BOTS_TEXT = 8192;
inline constexpr int MAX_MISSION_TEXT = 32000;

// MFQ3 
// (everything below)

// number of sounds for things
inline constexpr int NUM_HELOSOUNDS = 1;
inline constexpr int NUM_EXPLOSION_SOUNDS = 4;

// modelname strings
inline constexpr int MF_MAX_MODELNAME = 128;

inline constexpr int MF_MAX_GAMESETS = 8;
inline constexpr int MF_MAX_TEAMS = 8;
inline constexpr int MF_MAX_CATEGORIES = 8;
inline constexpr int MF_MAX_CLASSES = 8;

// Which "ui_vehicleCat" are ground installtions
inline constexpr int UI_CAT_GI = 5;

// can now be any number of gamesets (full 8 byte)
// just expand list as needed and make sure ANY is set properly
inline constexpr int MF_GAMESET_MIN = 0x0001;
inline constexpr int MF_GAMESET_MODERN = 0x0001;
inline constexpr int MF_GAMESET_WW2 = 0x0002;
inline constexpr int MF_GAMESET_WW1 = 0x0004;
inline constexpr int MF_GAMESET_MAX = 0x0004;
inline constexpr int MF_GAMESET_ANY = 0xFFFF;

inline constexpr int MF_TEAM_MIN = 0x0001;
inline constexpr int MF_TEAM_1 = 0x0001;
inline constexpr int MF_TEAM_2 = 0x0002;
inline constexpr int MF_TEAM_MAX = 0x0002;
inline constexpr int MF_TEAM_ANY = 0xFFFF;

inline constexpr int CAT_MIN = 0x0001;
inline constexpr int CAT_PLANE = 0x0001;
inline constexpr int CAT_GROUND = 0x0002;
inline constexpr int CAT_HELO = 0x0004;
inline constexpr int CAT_LQM = 0x0008;
inline constexpr int CAT_BOAT = 0x0010;
inline constexpr int CAT_NPC = 0x0020;
inline constexpr int CAT_MAX = 0x0020;
inline constexpr int CAT_ANY = 0xFFFF;

inline constexpr int CLASS_MIN = 0x0001;
inline constexpr int CLASS_MAX = 0x0002;
inline constexpr int CLASS_ANY = 0xFFFF;

// plane classes				
inline constexpr int CLASS_PLANE_FIGHTER = 0x0001;
inline constexpr int CLASS_PLANE_BOMBER = 0x0002;
inline constexpr int CLASS_PLANE_TRANSPORT = 0x0004;
inline constexpr int CLASS_PLANE_MAX = 0x0004;

// helo classes					
inline constexpr int CLASS_HELO_ATTACK = 0x0001;
inline constexpr int CLASS_HELO_RECON = 0x0002;
inline constexpr int CLASS_HELO_TRANSPORT = 0x0004;
inline constexpr int CLASS_HELO_MAX = 0x0004;

// ground vehicle classes		
inline constexpr int CLASS_GROUND_MBT = 0x0001;
inline constexpr int CLASS_GROUND_RECON = 0x0002;
inline constexpr int CLASS_GROUND_APC = 0x0004;
inline constexpr int CLASS_GROUND_SAM = 0x0008;
inline constexpr int CLASS_GROUND_ARTY = 0x0010;
inline constexpr int CLASS_GROUND_MAX = 0x0010;

// LQM classes					
inline constexpr int CLASS_LQM_SPECIAL = 0x0001;
inline constexpr int CLASS_LQM_INFANTRY = 0x0002;
inline constexpr int CLASS_LQM_MAX = 0x0002;

// boat classes					
inline constexpr int CLASS_BOAT_PATROL = 0x0001;
inline constexpr int CLASS_BOAT_TRANSPORT = 0x0002;
inline constexpr int CLASS_BOAT_MAX = 0x0002;

// strings for categories and classes etc..
extern const char *gameset_items[MF_MAX_GAMESETS+1];
extern const char *gameset_codes[MF_MAX_GAMESETS+1];
extern const char *team_items[MF_MAX_GAMESETS][MF_MAX_TEAMS+1];
extern const char *cat_fileRef[MF_MAX_CATEGORIES+1];
extern const char *cat_items[MF_MAX_CATEGORIES+1];
extern const char *class_items[MF_MAX_CATEGORIES][MF_MAX_CLASSES+1];

// Vehicle flags
inline constexpr int VF_NOTSELECTABLE = 1; // cannot be selected (turrets, etc)
inline constexpr int VF_STEALTH = 2;
inline constexpr int VF_COOKOFF = 4;
inline constexpr int VF_TESTONLY = 16;	// offered only when the server sets g_testVehicles
inline constexpr int VF_SMALLTARGET = 64;	// harder to find on radar
inline constexpr int VF_DEEPSTEALTH = 128;	// better stealth
inline constexpr int VF_FRONTARMOUR = 256;	// strong front, weak rear
inline constexpr int VF_QUICKREFILL = 512;	// refuels and rearms twice as fast
inline constexpr int VF_TEAMRADAR = 1024;	// sees what team radars see
inline constexpr int VF_SPOTTER = 2048;	// shares its radar with the team
inline constexpr int VF_GUNSTATIONS = 32;	// several gun positions share the machine gun. Each one that can reach the aim fires
inline constexpr int VF_DOORGUNS = 8;	// one gun in each door, both use the same weapon. Each covers its own side

// Door guns cannot turn all the way forward or back. Both fire only if the aim is close to one of these
inline constexpr float DOORGUN_STOP = 2.0f;	// degrees from straight ahead or behind where a door gun stops
inline constexpr float DOORGUN_BOTH = 8.0f;	// degrees past its stop at which a door gun still fires. Both fire within 10 degrees of ahead or behind
// position of the Huey's door guns in units, from the turret tags of its model
inline constexpr float DOORGUN_FORWARD = 4.1f;
inline constexpr float DOORGUN_SIDE = 6.6f;
inline constexpr float DOORGUN_UP = -1.7f;

// Yaw of a door gun for a wanted aim yaw (-180 to 180, left is positive). The gun stays on its own side
inline float doorGunYaw( bool leftGun, float aim )
{
	const float side = leftGun ? aim : -aim;
	if( side >= DOORGUN_STOP && side <= 180.0f - DOORGUN_STOP )
		return aim;
	const float stop = (side > 90.0f || side < -90.0f) ? 180.0f - DOORGUN_STOP : DOORGUN_STOP;
	return leftGun ? stop : -stop;
}

// true if the door gun points close enough to the aim to fire
inline bool doorGunBears( bool leftGun, float aim )
{
	float off = doorGunYaw( leftGun, aim ) - aim;
	if( off > 180.0f ) off -= 360.0f;
	else if( off < -180.0f ) off += 360.0f;
	return off <= DOORGUN_BOTH + DOORGUN_STOP && off >= -(DOORGUN_BOTH + DOORGUN_STOP);
}

// how many of the Huey's two door guns can fire at an aim yaw
inline int doorGunsBearing( float aim )
{
	return ( doorGunBears( false, aim ) ? 1 : 0 ) + ( doorGunBears( true, aim ) ? 1 : 0 );
}

// One solid box of a vehicle that LQMs can stand on or walk into: centre and half size, in the hull's axes
inline constexpr int MAX_CLIP_BOXES = 12;
struct ClipBox
{
	vec3_t	centre;
	vec3_t	half;
};

// One of several gun positions that share the vehicle's machine gun, in the hull's axes: its position,
// the direction of the middle of its field of fire, and how many degrees it can aim away from that direction
struct GunStation
{
	float	forward, right, up;
	float	axisForward, axisRight, axisUp;
	float	arc;
	float	barrelSpacing;	// distance of each of its two barrels from the middle of the gun, in units
	float	traverse;		// max turn speed in degrees per second
};

inline constexpr int SEATMASK_PILOT = 0x0001;
inline constexpr int SEATMASK_ENTERABLE = 0x8000;
inline constexpr int SEATMASK_DECK = 0x4000;

inline constexpr float STEALTH_RANGE_FACTOR = 0.25f;
inline constexpr float DEEP_STEALTH_FACTOR = 0.6f;	// of the stealth range
inline constexpr float SMALL_TARGET_FACTOR = 0.6f;

// border speeds
inline constexpr float SPEED_YELLOW_ARC = 1.3f;
inline constexpr float SPEED_GREEN_ARC = 2.0f;
// for vehicles with retractable gear: fraction of top speed and of turn rate that is left with the gear down
inline constexpr float GEAR_DOWN_SPEED = 0.8f;
inline constexpr float GEAR_DOWN_TURN = 0.75f;

// body part defines
// planes
inline constexpr int BP_PLANE_BODY = 0;
inline constexpr int BP_PLANE_CONTROLS = 1;
inline constexpr int BP_PLANE_COCKPIT = 2;
inline constexpr int BP_PLANE_GEAR = 3;
inline constexpr int BP_PLANE_BRAKES = 4;
inline constexpr int BP_PLANE_BAY = 5;
inline constexpr int BP_PLANE_WINGLEFT = 6;
inline constexpr int BP_PLANE_WINGRIGHT = 7;
inline constexpr int BP_PLANE_SPECIAL = 8;
inline constexpr int BP_PLANE_PROP = 9;
inline constexpr int BP_PLANE_MAX_PARTS = 10;
// gun positions that turn. Each has two parts: one that only turns, and one that turns and elevates
inline constexpr int BP_PLANE_TURRETS = 10;


// ground vehicles
inline constexpr int BP_GV_BODY = 0;
inline constexpr int BP_GV_TURRET = 1;
inline constexpr int BP_GV_GUNBARREL = 2;
inline constexpr int BP_GV_WHEEL = 3;
inline constexpr int BP_GV_WHEEL2 = 4;
inline constexpr int BP_GV_WHEEL3 = 5;
inline constexpr int BP_GV_WHEEL4 = 6;
inline constexpr int BP_GV_WHEEL5 = 7;
inline constexpr int BP_GV_WHEEL6 = 8;
inline constexpr int BP_GV_MAX_PARTS = 9;

// LQM
inline constexpr int BP_LQM_LEGS = 0;
inline constexpr int BP_LQM_TORSO = 1;
inline constexpr int BP_LQM_HEAD = 2;
//#define BP_LQM_WEAP			3
//#define BP_LQM_GUNBARREL		4
inline constexpr int BP_LQM_MAX_PARTS = 3;


// boats
inline constexpr int BP_BOAT_BODY = 0;
inline constexpr int BP_BOAT_TURRET = 1;
inline constexpr int BP_BOAT_GUNBARREL = 2;
inline constexpr int BP_BOAT_TURRET2 = 3;
inline constexpr int BP_BOAT_GUNBARREL2 = 4;
inline constexpr int BP_BOAT_TURRET3 = 5;
inline constexpr int BP_BOAT_GUNBARREL3 = 6;
inline constexpr int BP_BOAT_TURRET4 = 7;
inline constexpr int BP_BOAT_GUNBARREL4 = 8;
inline constexpr int BP_BOAT_MAX_PARTS = 9;

// helos
inline constexpr int BP_HELO_BODY = 0;
inline constexpr int BP_HELO_MAINROTOR = 1;
inline constexpr int BP_HELO_TAILROTOR = 2;
inline constexpr int BP_HELO_TURRET = 3;
inline constexpr int BP_HELO_GUNBARREL = 4;
inline constexpr int BP_HELO_TURRET2 = 5;
inline constexpr int BP_HELO_GUNBARREL2 = 6;
inline constexpr int BP_HELO_GEAR = 7;
inline constexpr int BP_HELO_BAY = 8;
inline constexpr int BP_HELO_PARTS = 9;
inline constexpr int BP_HELO_MAX_PARTS = 10;


// ground installations
inline constexpr int BP_GI_BODY = 0;
inline constexpr int BP_GI_TURRET = 1;
inline constexpr int BP_GI_GUNBARREL = 2;
inline constexpr int BP_GI_UPGRADE = 3;
inline constexpr int BP_GI_UPGRADE2 = 4;
inline constexpr int BP_GI_UPGRADE3 = 5;
inline constexpr int BP_GI_MAX_PARTS = 6;


// total max parts (no cat may exceed this!)
inline constexpr int BP_MAX_PARTS = 18;

// fallback modes if no custom shader can be found for a vehicle
inline constexpr int SHADOW_DEFAULT = -1;
inline constexpr int SHADOW_NONE = -2;

enum ShadowCoords {
	SHC_XOFFSET,
	SHC_YOFFSET,
	SHC_XADJUST,
	SHC_YADJUST
};

enum ShadowOrientationAdjusts {
	SHO_PITCHMAX,
	SHO_ROLLMAX,
	SHO_PITCHMOD,
	SHO_ROLLMOD
};


// pylon flags
inline constexpr int PF_NA = 0x0000; // nothing
inline constexpr int PF_AA_LT = 0x0001; // sidewinder, stinger
inline constexpr int PF_AA_MED = 0x0002; // amraam
inline constexpr int PF_AA_HVY = 0x0004; // sparrow
inline constexpr int PF_AA_PHX = 0x0008; // phoenix
inline constexpr int PF_AG_LT = 0x0010; // light bombs 500lb, stinger
inline constexpr int PF_AG_MED = 0x0020; // 800 lb
inline constexpr int PF_AG_HVY = 0x0040; // 1000lb, 2000lb
inline constexpr int PF_AG_GDA = 0x0080; // can carry guided bombs
inline constexpr int PF_FFAR = 0x0100; // FFAR
inline constexpr int PF_TANK_LT = 0x0200; // droptank
inline constexpr int PF_TANK_HVY = 0x0400; // droptank big
inline constexpr int PF_JAMMER = 0x0800; // jammer
inline constexpr int PF_GUNPOD = 0x1000; // gunpod
inline constexpr int PF_FLAREPOD = 0x2000; // extra flares
inline constexpr int PF_DONT_DROP = 0x4000; // dont drop on launch (wingtip)
inline constexpr int PF_HARM = 0x8000; // harm

inline constexpr int PF_DONT_REMOVE = 0x3900;

inline constexpr int MAX_LOADOUTS = 100;
inline constexpr int MAX_MOUNTS_PER_VEHICLE = 32;

struct mountInfo_t
{
	int			pos;	// pos on the wing
	int			group;	// group if any
	int			left;	// left or right side
	int			flags;	// what can it carry
	md3Tag_t	tag;	// tag
	int			weapon;	// what is actually on
	int			num;	// how many are actually on
};

struct completeLoadout_t
{
	mountInfo_t	mounts[MAX_MOUNTS_PER_VEHICLE];
	int			usedMounts;
	bool		mountsOnBay;
	animation_t	animations[MAX_TOTALANIMATIONS];
};


// Type of engine. Selects the sound (cg_enginesound.cpp) and the look of the exhaust (cg_exhaust.cpp)
enum class EngineKind
{
	None,
	// vehicles and boats
	GasTurbine,		// a tank's turbine: a whine over a low roar
	TankDiesel,		// a big V12
	HeavyDiesel,	// a turbocharged truck V8
	LightDiesel,	// a car's V8 diesel
	PetrolV8,		// a truck's petrol V8
	FlatFour,		// an air-cooled car engine
	TankPetrol,		// a wartime tank's petrol engine
	BoatDiesel,		// a pair of two-stroke diesels
	// propeller aircraft
	Rotary,			// rotary engine, its cylinders turn with the propeller
	InlineAero,		// a liquid-cooled V12
	RadialAero,
	RadialFour,		// four radial engines
	// jets
	JetFighter,		// a big afterburning turbofan
	JetLight,		// a small jet engine with a shrill sound
	JetAttack,		// a high-bypass turbofan that howls
	JetBomber,		// engines inside the airframe, more rumble than whine
	JetClassic,		// has no sounds of its own, plays the one jet sound of the earlier releases
	// helicopters
	RotorTwoBlade,	// two blades, a slapping sound
	RotorFiveBlade,	// a heavy five-blade rotor
	RotorQuiet,		// a five-blade rotor made to be quiet
	Count
};

// how the exhaust of a kind of engine looks
enum class ExhaustLook { None, Diesel, Petrol, Turbine, Count };

struct EngineType
{
	const char	*name;		// sound/engines/<name>_idle.wav etc
	ExhaustLook	exhaust;
};
const EngineType& engineType( EngineKind kind );

// where exhaust leaves a model, in model units: forward, left, up
struct exhaustPort_t
{
	vec3_t	pos;
	vec3_t	dir;		// direction of the exhaust, length about 1
	float	width;		// grille width, 0 = pipe
};
inline constexpr int MAX_EXHAUSTS = 2;

// lamps of an aircraft, in model units: forward, left, up. The right wing mirrors the left
inline constexpr int MAX_BEACONS = 2;
struct AircraftLamps
{
	vec3_t	wing;		// left wingtip, 0 = no lamps
	vec3_t	tail;
	int		numBeacons;
	vec3_t	beacons[MAX_BEACONS];
};

// warnings the pilot hears in the cockpit
enum class CockpitWarnings { None, Tones, English, Russian };

// all vehicle speeds are tuned for this
inline constexpr float GROUND_SPEED_SCALE = 2.0f;

// flight of HC_VECTORED_THRUST planes while they hover, speeds in units per second, rates in degrees per second
struct HoverData
{
	float	forwardSpeed;	// max speed with the gear down. With the gear up the plane accelerates until its wings carry it
	float	backSpeed;
	float	sideSpeed;
	float	climbStep;		// climb speed per throttle step
	float	sinkStep;
	float	pull;			// acceleration and braking, in units per second squared
	float	turnRate;
	float	tiltRate;
	float	maxTilt;		// degrees
	int		fuelInterval;	// msec per unit of fuel
};

// list of vehicles (data)
struct completeVehicleData_t
{
    const char		    *descriptiveName;	// long descriptive name
	const char			*tinyName;			// small ident name
    const char		    *modelName;			// just the directory of the model
	qhandle_t		shadowShader;	// the shadow shader (use SHADOW_DEFAULT to use the default shader or SHADOW_NONE for no shadow)
//    unsigned long   id;				// gameset, team, cat and class
	unsigned int	gameset;		// gameset 
	unsigned int	team;			// team 
	unsigned int	cat;			// category bits
	unsigned int	cls;			// class bits
	unsigned int	flags;			// special flags
	unsigned int	caps;			// capabilities
    qhandle_t	    handle[BP_MAX_PARTS];// ditto
    vec3_t		    mins;
    vec3_t		    maxs;
    vec3_t		    turnspeed;	    // how fast can it turn around the three axis
	vec3_t			cam_dist;		// how far away is the camera {min, max, defualt}
	vec3_t			cam_height;		// how high is the default {min, max, default}
    unsigned int    stallspeed;	
	float			mass;			// ground vehicles: weight in tonnes (0 means a medium vehicle)
    unsigned int    maxspeed;	    // max speed at military thrust
    int			    minthrottle;    // can be less than 0 for ground vehicles
    int			    maxthrottle;    // if > 10 means afterburner
	int				engines;		// how many engines does it actually have
	EngineKind		engineKind;		// type of the engines
	int				wheels;			// how many wheels does it have 
	float			wheelCF;		// circumference
	vec3_t			wheelPos[6];	// where the body model mounts each wheel (forward, left, up), read from the model
	float			wheelRadius;	// of the wheel model
	float			trackLink;		// tracked vehicles: length of one track link in metres
    unsigned int    accel;			// vehicle dependent acceleration
    unsigned int    maxhealth;	    // health
	vec3_t			gunoffset;		// guntag
	unsigned int	maxfuel;		// maximum fuel
	float			gearheight;		// height of gear
	float				tailangle;		// for taildraggers on ground
	unsigned int	weapons[MAX_WEAPONS_PER_VEHICLE];// use index from available Weapons
	unsigned int	ammo[MAX_WEAPONS_PER_VEHICLE];// how much of them (is also max_ammo)
	unsigned int	turret[MAX_WEAPONS_PER_VEHICLE];// on which turret is this weapon
	vec3_t			cockpitview;	// to place the camera
	unsigned int	effectModel;	// num of afterburner model (for planes)
	unsigned int	radarRange;		// how far goes the radar AIR
	unsigned int	radarRange2;	// how far goes the radar GV
	float			trackCone;		// how can radar track it
	float			trackCone2;		// how can ground radar track it
	float			swingangle;		// for swing wings
	unsigned int	gearTime;		// time it takes gear to operate
	unsigned int	maxGearFrame;	// number of gear animation frames - SET AUTOMATICALLY!
	unsigned int	bayTime;		// time it takes bay to operate
	unsigned int	maxBayFrame;	// number of bay animation frames - SET AUTOMATICALLY!
	unsigned int	renderFlags;	// special stuff for rendering only
	vec4_t			shadowCoords;	// shadow apply coords { offsetX, offsetY, xAdjust, yAdjust }
	vec4_t			shadowAdjusts;	// shadow apply adjustments { pitchMax, rollMax, pitchMod, rollMod }
	animation_t		*animations;	// Animation pointer
	bool			hasDeck;
	vec3_t			deckPos;
	int				numClipBoxes;	// number of solid boxes that LQMs can stand on and walk into
	ClipBox			clipBoxes[MAX_CLIP_BOXES];
	int				seats;
	float			liftRate;		// helicopters: climb and sink speed as a multiple of the normal one, 0 = normal
	bool			engineInFront;	// true = engine in the front of the hull, false = in the rear
	int				numExhausts;	// 0 = no smoke
	exhaustPort_t	exhausts[MAX_EXHAUSTS];	// read from the model
	float			rotorDiameter;	// main rotor or jet downwash, model bounds are unreliable
	HoverData		hover;
	AircraftLamps	lamps;
	CockpitWarnings	cockpitWarnings;
};

// max entries in the vehicle table. Network messages and saved missions use the index of an entry
inline constexpr int MAX_VEHICLE_TYPES = 128;
extern completeVehicleData_t availableVehicles[];


// number of available vehicles
extern int bg_numberOfVehicles;

extern completeLoadout_t availableLoadouts[MAX_LOADOUTS];

// types of weapons
enum weaponType_t {
	WT_NONE = -1,
	WT_MACHINEGUN,
	WT_BALLISTICGUN,
	WT_ROCKET,
	WT_IRONBOMB,
	WT_GUIDEDBOMB,
	WT_ANTIAIRMISSILE,
	WT_ANTIGROUNDMISSILE,
	WT_ANTIRADARMISSILE,
	WT_FUELTANK,
	WT_FLARE,
	WT_FLAK,
	WT_NUKEBOMB,
	WT_NUKEMISSILE,
	WT_FUELCRATE,
	WT_AMMOCRATE,
	WT_HEALTHCRATE
};

// weaponflags
inline constexpr int WF_NONE = 0;
inline constexpr int WF_HAS_FIRE_FRAME = 1; // for missiles
inline constexpr int WF_FIRE_IN_PAIRS = 2; // for bombs, tanks etc
inline constexpr int WF_RADAR_GUIDED = 4;
inline constexpr int WF_LEADS_TARGET = 8; // aims ahead of a moving target
inline constexpr int WF_AIMED_AT_GROUND = 16; // rockets that land where the gun points, see bg_rocketstrike.h


// list of ground installations
struct groundInstallationData_t
{
    const char		    *descriptiveName;	// long descriptive name
	const char			*tinyName;			// small ident name
    const char		    *modelName;			// just the directory of the model
	unsigned int	gameset;		// gameset 
    qhandle_t	    handle[BP_MAX_PARTS];// ditto
    vec3_t		    mins;
    vec3_t		    maxs;
    vec3_t		    turnspeed;	    // how fast can it turn around the three axis
	float			maxpitch;		// how far can it look up
	float			minpitch;		// how far can it look down
    unsigned int    maxhealth;	    // health
	unsigned int	weapon;
	unsigned int	ammo;
	unsigned int	radarRange;		// how far goes the radar AIR
	unsigned int	radarRange2;	// how far goes the radar GV
	float			trackCone;		// how can radar track it
	float			trackCone2;		// how can ground radar track it
	unsigned int	upgrades;		// for larger models (for double, triple etc load);
	int				reloadTime;		// how long after last firing it takes to reload a weapon
};

extern groundInstallationData_t availableGroundInstallations[];

// number of available vehicles
extern int bg_numberOfGroundInstallations;


// smoke trail of a missile or rocket, lifetime 0 = no trail
struct SmokeTrail
{
	float	width;			// width at the nozzle, in units
	float	endWidth;		// width at the end of its lifetime, in units
	float	density;		// opacity of fresh smoke, 0 to 1
	int		lifetime;		// msec until the smoke is gone
};

// shape of the empty case that a gun ejects
enum class SpentCase { None, Rifle, Cannon };

// list of weapons
struct completeWeaponData_t
{
	weaponType_t	type;				// behaviour
	unsigned int	gameset;			// in which epoche can it appear
	const char			*descriptiveName;	// displayed in-game
	const char			*shortName;			// displayed in-game, short form
	const char			*shortName2;		// displayed in-game, short form, but for GVs
	const char			*modelName;			// model
	qhandle_t		modelHandle;		// handle
	const char			*vwepName;			// vwep model
	qhandle_t		vwepHandle;			// vwep handle
	const char			*iconName;			// icon for HUD
	qhandle_t		iconHandle;			// handle for icon
	unsigned int	category;			// which category can it damage
	float			noncatmod;			// modifier for hitting wrong category
	unsigned int	muzzleVelocity;		// weapons with a motor start at launcher speed
	float			range;				// target acquiring range
	unsigned int	fuelrange;			// max msec a missile is guided, or max flight time of a rocket
	unsigned int	fireInterval;		// time between two shots
	unsigned int	damage;				// damage done to target
	unsigned int	damageRadius;		// radius that damage is applied to
	unsigned int	spread;				// how far off the target direction
	unsigned int	barrels;			// mainly for guns
	SpentCase		caseShape;
	float			caseLength;			// length of the real case in millimetres, cg_casings.cpp sets the drawn size
	float			barrelDistance;		// how far off the center
	float			lockcone;			// degrees of half cone to lock
	float			followcone;			// degrees of half cone to follow
	int				lockdelay;			// how long does it take to lock on
	unsigned int	crosshair;			// which crosshair to use when this weapon is selected
	unsigned int	crosshairtrack;		// which crosshair to use when this weapon is tracking
	unsigned int	crosshairlock;		// which crosshair to use when this weapon is locked
	unsigned int	turret;				// is it a turret
	vec3_t			maxturns;			// max turn angles if turret
	vec3_t			minturns;			// min turn angles if turret
	unsigned int	numberPerPackage;	// for example how many rockets in FFAR etc (per mount)
	unsigned int	fitsCategory;		// which vehicle can carry this weapon
	unsigned int	fitsPylon;			// on which type of pylon does this go 
	unsigned int	basicECMVulnerability;// how likely in percent to be distracted
	unsigned int	flags;
	SmokeTrail		smoke;
	float			burst;				// metres, 0 = none
	MissileMotor	motor;
};


// list of weapons...
extern completeWeaponData_t	availableWeapons[];

// number of available vehicles
extern int bg_numberOfWeapons;

// ...and their index (make sure in symc with availableWeapons[] !!
enum weaponIndex_t
{
	WI_NONE,			// 0
	WI_MG_2XCAL303,
	WI_MG_2XCAL312,
	WI_MG_8XCAL50,
	WI_MG_6XCAL50,
	WI_MG_12_7MM,
	WI_MG_14_5MM,
	WI_MG_4X23MM,
	WI_MG_20MM,
	WI_MG_30MM,
	WI_MG_2X20MM,
	WI_MG_M4A1,
	WI_MGT_2X30MM,		// 10
	WI_MGT_7_62MM,
	WI_MGT_12_7MM,
	WI_FFAR,
	WI_FFAR_SMALL,
	WI_FFAR_LARGE,
	WI_100MM_GUN,
	WI_125MM_GUN,
	WI_MK82,
	WI_MK82R,
	WI_MK83,
	WI_MK83R,			// 20
	WI_MK84,
	WI_GBU15,			
	WI_DURANDAL,		
	WI_SIDEWINDER,
	WI_AMRAAM,
	WI_SPARROW,
	WI_PHOENIX,
	WI_STINGER,
	WI_ATOLL,			
	WI_ARCHER,			// 30
	WI_ALAMO,
	WI_HELLFIRE,	
	WI_MAVERICK,
	WI_HARM,
	WI_AASAM,
	WI_ECM,
	WI_LASE,
	WI_CM,				//This is like WI_FLARE, but will show up on a pylon instead of just being a value concerning the internal flare count
	WI_DROPTANK,
	WI_DROPTANK_PAIR,	// 40
	WI_DROPTANK_SMALL,	
	WI_DROPTANK_SMALL_PAIR,
	WI_FUELCRATE,
	WI_HEALTHCRATE,
	WI_AMMOCRATE,
	WI_FLARE,	
	WI_CFLARE,
	WI_BURNINGMAN,
	WI_NB10MT,
	WI_NB5MT,
	WI_NB1MT,
	WI_NM10MT,
	WI_NM5MT,
	WI_NM1MT,
	WI_FLAK,
	WI_S8,
	WI_S5,
	WI_AT6,
	WI_MGT_20MM,
	WI_MGT_YAKB,
	WI_STINGER_PAIR,
	WI_GUNPOD_23MM,
	WI_HELLFIRE_L,
	WI_M26,
	WI_MAX
};


// IGME
inline constexpr int IGME_MAX_VEHICLES = 64;
inline constexpr int IGME_MAX_WAYPOINTS = 32;

struct mission_waypoint_t {
	bool		used;
	vec3_t			origin;
};

inline constexpr int MISSION_LINE_LENGTH = 128;
inline constexpr int MISSION_TEXT_LENGTH = 512;
inline constexpr int MISSION_MAX_STARTS = 16;
inline constexpr int MISSION_MAX_CHECKPOINTS = 64;
inline constexpr int MISSION_MAX_OBJECTIVES = 8;
inline constexpr char MISSION_LIST_SEPARATOR = '|';

enum class MissionState { None, Running, Complete, Failed };

// Health of a placed vehicle or installation that belongs to a mission objective is sent in otherEntityNum2,
// as a percentage plus one. All other placed entities send this value
inline constexpr int OBJECTIVE_HEALTH_UNTOLD = 0;
enum class ObjectiveState { Open, Done, Failed };
enum class ObjectiveType { Destroy, Checkpoints, Survive, Protect };
enum class CheckpointKind { Air, Land, Sea };

// mission scripts
struct mission_overview_t {
	char			mapname[MAX_NAME_LENGTH];
	int				gameset;
	int				gametype;			
	char			missionname[MAX_NAME_LENGTH];
	char			objective[MAX_NAME_LENGTH];
	bool		valid;
	int				order;
	char			description[MISSION_LINE_LENGTH];
	char			briefing[MISSION_TEXT_LENGTH];
	char			success[MISSION_TEXT_LENGTH];
	char			failure[MISSION_TEXT_LENGTH];
	int				lives;
	int				timelimit;			// seconds, 0: none
};

struct mission_groundInstallation_t {
	bool		used;
	int				index;
	char			objectname[MAX_NAME_LENGTH];
	char			descriptivename[MAX_QPATH];
	char			teamname[MAX_NAME_LENGTH];
	vec3_t			origin;
	vec3_t			angles;
	char			tag[MAX_NAME_LENGTH];
};


struct mission_vehicle_t {
	bool		used;
	int				index;
	char			objectname[MAX_NAME_LENGTH];
	char			descriptivename[MAX_QPATH];
	int				team;
	char			side[MAX_NAME_LENGTH];
	vec3_t			origin;
	vec3_t			angles;
	mission_waypoint_t waypoints[IGME_MAX_WAYPOINTS];
	char			tag[MAX_NAME_LENGTH];
};

struct mission_playerstart_t {
	int				index;				// vehicle, -1: the player's own choice
	char			objectname[MAX_NAME_LENGTH];
	char			descriptivename[MAX_QPATH];
	char			teamname[MAX_NAME_LENGTH];
	vec3_t			origin;
	vec3_t			angles;
	int				speed;				// -1: what a spawn there gives
	int				throttle;
};

struct mission_checkpoint_t {
	vec3_t			origin;
	float			radius;
	CheckpointKind	kind;
};

struct mission_objective_t {
	ObjectiveType	type;
	char			tag[MAX_NAME_LENGTH];
	int				count;				// 0: all
	int				seconds;
	char			text[MISSION_LINE_LENGTH];
	bool			bonus;
};

struct mission_rules_t {
	int						numStarts;
	mission_playerstart_t	starts[MISSION_MAX_STARTS];
	int						numCheckpoints;
	mission_checkpoint_t	checkpoints[MISSION_MAX_CHECKPOINTS];
	int						numObjectives;
	mission_objective_t		objectives[MISSION_MAX_OBJECTIVES];
};












// bounding box of one frame of a model file
struct ModelBounds
{
	vec3_t	mins;
	vec3_t	maxs;
};

// area where a vehicle model touches the ground, in model units, left is positive
struct GroundContact
{
	struct Side
	{
		float	from = std::numeric_limits<float>::max(), to = -std::numeric_limits<float>::max();
		bool	found() const { return from < to; }
	};
	Side	left, right;
	float	back = std::numeric_limits<float>::max(), front = -std::numeric_limits<float>::max();
	float	lowest = 0;
};

class VehicleData
{
public:
	static inline bool testVehicles_ = false;
	static bool selectable( int vehicle );
	static bool stealthHidden( int vehicle, int revealTime, int time, float dist, float radarRange );
	static bool vehicleHasTurret( int vehicle );
	// limits of a ground vehicle: highest step it can climb in units, steepest slope it can climb in degrees
	static float stepHeight( int vehicle );
	static float climbAngle( int vehicle );
	static void registerVehicles();
	static int firstMainWeapon( int vehicle );
	static bool switchesWeapon( int vehicle, int current, int wanted );
	static std::span<const GunStation> gunStations( int vehicle );
	static unsigned gunStationsBearing( int vehicle, const vec3_t hullAngles, const vec3_t aimAngles );
	static void gunStationAngles( int vehicle, int index, const vec3_t hullAngles, const vec3_t aimAngles, vec3_t out );
	static unsigned gunStationsTrack( int vehicle, const vec3_t hullAngles, const vec3_t aimAngles, float seconds, float* pitch, float* yaw );
	static void parseMissionScripts( char *buf, mission_overview_t* overview, mission_vehicle_t* vehs, mission_groundInstallation_t* gis, mission_rules_t* rules = nullptr );
	static void parseMissionOverview( char *buf, mission_overview_t* overview );
	static void formatMissionOverviewKeys( const mission_overview_t& overview, char* out, int size );
	static void formatMissionStarts( const mission_rules_t& rules, char* out, int size );
	static void formatMissionRules( const mission_rules_t& rules, char* out, int size );
	static const char* checkpointKindName( CheckpointKind kind );
	static const char* objectiveTypeName( ObjectiveType type );
	static void checkMissionScriptOverviewValid( mission_overview_t* overview, bool updateFormat );
	static void setMissionScriptOverviewDefaults( mission_overview_t* overview );
	static int getIndexOfVehicle( int start, int gameset, int team, int cat, int cls, int vehicleType, int change_vehicle, bool allowNukes );
	static int getIndexOfVehicleEx( int start, int gameset, int team, int cat, int cls, int vehicleType, int change_vehicle, bool allowNukes );
	static char * createModelPathname( int vehicle, char * pFormatString );
	static char * createGIPathname( int vehicle, char * pFormatString );
	static void limitFloat( float * value, float min, float max );
	static int extractEnumFromId( int vehicle, unsigned int op );
	static std::optional<md3Tag_t> findTag(const char* fileName, const char* tagname);
	static bool distributeWeaponsOnPylons( int idx, completeLoadout_t* loadout );
	static void calculateAllDefaultLoadouts();
	static void getDefaultLoadoutForVehicle( int idx, completeLoadout_t* loadout, playerState_t* ps );
	static bool removeWeaponFromLoadout( int weaponIndex, completeLoadout_t* loadout, playerState_t* ps, bool* wingtip, vec3_t pos, int launchPos );
	static int addWeaponToLoadout( int weaponIndex, completeLoadout_t* loadout, playerState_t* ps );
	static std::optional<int> getNumberOfFrames(const char* fileName);
	static int getTagsContaining(const char* fileName, const char* str, md3Tag_t* tags, int num);
	static std::optional<ModelBounds> getDimensions(const char* fileName, int frame);
	static std::optional<GroundContact> getGroundContact(const char* fileName);
	static void completeEngineKinds();
	static void loadAllVehicleData();
	static int findWeaponsOfType( int weaponIndex, completeLoadout_t* loadout );
	static int packagesOfType( int weaponIndex, completeLoadout_t* loadout );
	static int roundsPerMount( int weaponIndex );

private:
	static void parseOverview( char **buf, mission_overview_t* overview );
	static void parseWaypoints( char **buf, mission_vehicle_t* veh );
	static void parseVehicle( char **buf, mission_vehicle_t* veh );
	static void parseGroundInstallation( char **buf, mission_groundInstallation_t* gi );
	static void resolveMissionVehicle( mission_vehicle_t* veh );
	static void resolveMissionGroundInstallation( mission_groundInstallation_t* gi );
	static void parseEntities( char **buf, mission_vehicle_t* vehs, mission_groundInstallation_t* gis, mission_rules_t* rules );
	static void parsePlayerStart( char **buf, mission_rules_t* rules );
	static void parseCheckpoints( char **buf, mission_rules_t* rules );
	static void parseObjectives( char **buf, mission_rules_t* rules );
	static void findDeck( const char *name, completeVehicleData_t *veh );
	static void findClipBoxes( const char *clipModel, completeVehicleData_t *veh );
	static int QDECL posCompare( const void* a, const void* b );
};

inline constexpr int MF_THROTTLE_REVERSE = -5;
inline constexpr int MF_THROTTLE_IDLE = 0;
inline constexpr int MF_THROTTLE_MILITARY = 10;
inline constexpr int MF_THROTTLE_AFTERBURNER = 15;

// this is for the PW_HASCAN_FLAGS
inline constexpr int HC_NOTHING = 0;
inline constexpr int HC_GEAR = 1;
inline constexpr int HC_SPEEDBRAKE = 2;
inline constexpr int HC_PROP = 4;
inline constexpr int HC_VAPOR = 8;
inline constexpr int HC_TAILDRAGGER = 16;
inline constexpr int HC_DUALGUNS = 32; // will be removed
inline constexpr int HC_SWINGWING = 64;
inline constexpr int HC_AMPHIBIOUS = 128;
inline constexpr int HC_WHEELS = 256; // vehicle has wheels (rather than tracks)
inline constexpr int HC_WEAPONBAY = 512;
inline constexpr int HC_VECTORED_THRUST = 1024; // a plane that can turn its nozzles down and hover, see HoverData

// LQM Animations (replace instead of using frame index, and let CG read animation.cfg)
inline constexpr float LQM_SCALE = 0.14f;
inline constexpr int A_LQM_STAND = 0;
inline constexpr int A_LQM_FORWARD = 1;
inline constexpr int A_LQM_BACKWARD = 2;
inline constexpr int A_LQM_CROUCH = 4;
inline constexpr int A_LQM_LEFT = 8;
inline constexpr int A_LQM_RIGHT = 16;
inline constexpr int A_LQM_EJECT = 32;
inline constexpr int A_LQM_FLY = 64;
inline constexpr int A_LQM_DIE = 128;
inline constexpr int A_LQM_CHUTE = 256;			// parachute open
inline constexpr int A_LQM_NO_AMMO = 512;		// out of ammo, the weapon is put away

// LQM parachute: opens by itself in a long fall
inline constexpr float LQM_CHUTE_OPEN_SPEED = 260.0f;	// units per second, opens when falling faster than this
inline constexpr float LQM_CHUTE_MIN_HEIGHT = 140.0f;	// in units, does not open below this height above the ground
inline constexpr float LQM_CHUTE_DESCENT = 110.0f;		// units per second, sink speed with the open parachute
inline constexpr float LQM_SAFE_LANDING = 320.0f;		// units per second, landing faster than this causes damage
#define A_LQM_JUMP				(A_LQM_CROUCH|A_LQM_EJECT)

// this is for the PW_ONOFF_FLAGS
inline constexpr int OO_NOTHING_ON = 0;
inline constexpr int OO_STALLED = 1;
inline constexpr int OO_LANDED = 2;
inline constexpr int OO_SPEEDBRAKE = 4;
inline constexpr int OO_GEAR = 8;
inline constexpr int OO_VAPOR = 16;
inline constexpr int OO_WEAPONBAY = 32;
inline constexpr int OO_RADAR_AIR = 64;
inline constexpr int OO_RADAR_GROUND = 128;
inline constexpr int OO_RADAR = 192; // OO_RADAR_GROUND|OO_RADAR_AIR
inline constexpr int OO_LANDEDTERRAIN = 256;
inline constexpr int OO_HOVER = 512; // the plane hovers on its nozzles

inline constexpr float NOZZLES_DOWN = 90.0f; // nozzle angle in degrees when fully down, the current angle is in gunAngle

// afterburners
inline constexpr int AB_BALL = 0;
inline constexpr int AB_BLUE = 1;
inline constexpr int AB_RED = 2;
inline constexpr int AB_RED_SMALL = 3;
inline constexpr int AB_MAX = 4;

// render flags
inline constexpr int MFR_DUALPILOT = 1;
inline constexpr int MFR_BIGVAPOR = 2;
inline constexpr int MFR_VWEP = 4;

// misc
inline constexpr int MAX_MUZZLEFLASHES = 8;
inline constexpr int MAX_PILOTS = 2;

// crosshairs
enum CrossHairs_t {
	CH_DEFAULT,
	CH_GUNMODE,
	CH_BOMBMODE,
	CH_ROCKETMODE,
	CH_MISSILEMODE,
	CH_MISSILEMODETRACK,
	CH_MISSILEMODELOCK,
	CH_NUMCROSSHAIRS
};

// lock flags
inline constexpr int LI_NOLOCK = 0;
inline constexpr int LI_TRACKING = 1;
inline constexpr int LI_LOCKING = 2;
inline constexpr int LI_BEING_LOCKED = 4;
inline constexpr int LI_BEING_LAUNCHED = 8;
inline constexpr int LI_BEING_TRACKED = 16;	// an enemy radar sees this vehicle, with or without a lock

// gear anim frames
inline constexpr int GEAR_UP = 0;
inline constexpr int GEAR_DOWN_DEFAULT = 47;
inline constexpr int GEAR_DOWN_MAX = 200;

inline constexpr int GEAR_ANIM_STOP = 0;
inline constexpr int GEAR_ANIM_UP = 1;
inline constexpr int GEAR_ANIM_DOWN = 2;

// bay anim frames
inline constexpr int BAY_UP = 0;
inline constexpr int BAY_DOWN_DEFAULT = 47;
inline constexpr int BAY_DOWN_MAX = 200;

inline constexpr int BAY_ANIM_STOP = 0;
inline constexpr int BAY_ANIM_UP = 1;
inline constexpr int BAY_ANIM_DOWN = 2;

/////////////////////
// Nuke
/////////////////////
// 1st shockwave times
inline constexpr int NUKE_SHOCKWAVE_STARTTIME = 0;
inline constexpr int NUKE_SHOCKWAVEFADE_STARTTIME = 1500;
inline constexpr int NUKE_SHOCKWAVE_ENDTIME = 2000;
// explosion/implosion times
inline constexpr int NUKE_EXPLODE_STARTTIME = 250;
inline constexpr int NUKE_IMPLODE_STARTTIME = 2000;
inline constexpr int NUKE_IMPLODE_ENDTIME = 2250;
// 2nd shockwave times
inline constexpr int NUKE_SHOCKWAVE2_STARTTIME = 2000;
inline constexpr int NUKE_SHOCKWAVE2FADE_STARTTIME = 2500;
inline constexpr int NUKE_SHOCKWAVE2_ENDTIME = 3000;
// nuke cloud times
inline constexpr int NUKE_CLOUD_FRAMES = 101;
inline constexpr int NUKE_CLOUD_STARTTIME = 2500;
inline constexpr int NUKE_CLOUD_FADETIME = 20000;
inline constexpr int NUKE_CLOUD_ENDTIME = 30000;

// radius of the models without scaling
inline constexpr int NUKE_SHOCKWAVEMODEL_RADIUS = 88;
inline constexpr int NUKE_BOOMSPHEREMODEL_RADIUS = 72;
// maximum radius of the models during the effect
inline constexpr int NUKE_SHOCKWAVE_MAXRADIUS = 1000;
inline constexpr int NUKE_SHOCKWAVE2_MAXRADIUS = 1000;



#endif // __BG_PUBLIC_H__
