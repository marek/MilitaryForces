#ifndef __BOT_H__
#define __BOT_H__

#include "../q_shared.h"
#include <array>
#include <vector>
#include "behavior/behavior.h"
#include "goals/capabilities.h"
#include "core/skill.h"
#include "core/mistakes.h"

struct GameEntity;
struct GameClient;

class Bots
{
public:
	// called by the game: map start, every frame, adding and removing bots, death of a bot
	static void reset();
	static void runFrame();
	static const std::vector<int>& flying() { return flying_; }
	static int add( int vehicle, const char* team, const char* name );
	static void remove( int clientNum );
	static void removeAll();
	static void onConnect( int clientNum );
	static void onDisconnect( int clientNum );
	static bool isBot( int clientNum );
	static int count();
	static void onDeath( GameEntity* self, GameEntity* attacker, int meansOfDeath );
	// a shot was fired: bots that hear it become suspicious of the shooter
	static void onShot( GameEntity* shooter );

	// console commands
	static void addCommand();
	static void kickCommand();
	static void listCommand();
	static void treeCommand();

	// Role: main task of a vehicle. Goal: what a bot is trying to do at the moment
	enum class Role { Fighter, Bomber, AttackHelo, TransportHelo, Tank, AirDefence, Boat, Infantry };
	enum class Goal { Roam, Attack, Evade, Climb, Hide, Rearm, Capture };

	// Personality of a bot, read from the character file. Traits are 0 to 1, prefer is its liking per vehicle kind
	struct Character
	{
		char		name[32];
		float		aggression;
		float		caution;
		float		patience;
		float		teamwork;
		float		aim;
		float		honour;
		float		cunning;
		float		prefer[5];
		float		reaction;
	};

	// How well a bot has noticed another player: not at all, something revealed it, or seen and watched
	enum class Awareness { Unaware, Suspicious, Aware };

	// where and when another player was last seen, and how aware of it the bot is
	struct Seen
	{
		vec3_t		position = { 0, 0, 0 };
		int			time = 0;
		Awareness	level = Awareness::Unaware;
		int			awareTime = 0;	// last time it was seen while the bot was Aware, in msec
	};

	// one bot's thinking for one frame (core/mind.h)
	struct Mind;

	// Going back to a pad for fuel and ammunition. All times in these structs are level times in msec
	struct Rearm
	{
		int		pad = -1;	// index of the pad it is going to, -1 = none
		int		phase = 0;	// 0 = survey, 1 = approach, 2 = final, 3 = on the ground
		// Pads to skip, each until a time. An occupied pad is skipped for a while and the bot tries the next one.
		// If all pads are occupied, the bot waits instead of circling over them
		static constexpr int mostPads = 32;
		std::array<int, mostPads>	avoidUntil = {};

		void avoid( int which, int until ) { if( which >= 0 && which < mostPads ) avoidUntil[which] = until; }
		bool avoided( int which, int now ) const { return which >= 0 && which < mostPads && now < avoidUntil[which]; }

		void reset() { *this = {}; }
		// forgets the current pad, but keeps the list of pads to skip
		void letGo()
		{
			pad = -1;
			phase = 0;
		}
	};

	// landing of a plane
	struct Landing
	{
		float	dir = 1;	// direction along the runway, 1 or -1
		float	run = 3500;	// length of the approach that the terrain allows, in units
		float	slope = 0.15f;	// steepest descent the terrain requires, as height per distance
		bool	outbound = false;	// flying away from the runway to turn around
		float	ceiling = 800;	// free height above the runway, in units
		float	offset = 45;	// distance from the centre line where it lands, in units
		float	approachHeight = 0;	// height to fly at during the approach
		int		gearTime = 0;	// no gear command before this time
		int		padCheckTime = 0;	// time to look again for a pad this plane can land on
		bool	canLand = true;	// the map has a pad this plane can land on
		int		start = 0;	// time this landing began
		int		giveUp = 0;	// no landing attempt before this time

		void reset() { *this = {}; }
	};

	// take-off of a plane: planning, taxiing, waiting for others
	struct Takeoff
	{
		int		groundTime = 0;	// last time it was on the ground
		float	yaw = 0;	// planned direction of the take-off run, in degrees
		float	departYaw = 0;	// planned direction of the climb after take-off, in degrees
		int		planTime = 0;	// the plan is valid until this time
		int		taxiTime = 0;	// taxiing to a better spot until this time
		int		holdTime = 0;	// waiting before the runway until this time
		int		heldSince = 0;	// time it started to wait for traffic, 0 = not waiting
		int		holds = 0;	// waits in a row because the run is short or blocked by the map, limited so it does not wait forever
		vec3_t	taxiSpot = { 0, 0, 0 };	// where it taxis before the take-off run

		void reset() { *this = {}; }
	};

	// Place a ground vehicle drives to for shooting: in range, in sight of its enemy, at the enemy's side or back.
	// It is kept until reached or too old, then a new one is chosen elsewhere
	struct FiringSpot
	{
		vec3_t	point = { 0, 0, 0 };
		bool	has = false;
		int		enemy = -1;	// client number of the enemy it was chosen for
		int		until = 0;	// given up at this time if not reached
		int		leaveAt = 0;	// once reached, the vehicle shoots from here until this time
		vec3_t	last = { 0, 0, 0 };	// the spot before, the next one must not be close to it
		bool	hasLast = false;

		void reset() { *this = {}; }
	};

	// hiding from enemies, also a helicopter that rises out of cover to shoot
	struct Cover
	{
		vec3_t	point = { 0, 0, 0 };	// the hiding place
		int		time = 0;	// stays in cover, or keeps this hiding place, until this time
		bool	has = false;	// it has a hiding place
		int		popTime = 0;	// a helicopter above cover goes back down at this time
		vec3_t	lastPop = { 0, 0, 0 };	// where a stealth helicopter last rose to shoot, it chooses another place next time
		int		strikeAmmo = 0;	// ammunition when it rose, shows when a missile has been fired
		bool	breakingOff = false;	// leaving a fight at close range
		bool	exposed = false;	// above cover and shooting

		void reset() { *this = {}; }
	};

	// chasing an enemy, and flying on after an attack pass
	struct Pursuit
	{
		int		egressTime = 0;	// flies straight on after a pass until this time
		int		chaseTime = 0;	// keeps the chosen turn until this time
		float	turn = 0;	// the turn chosen towards the enemy
		float	pitch = 0;	// climb or dive of the chosen turn
		Vec3	runIn;	// start point of a bomb run
		int		runInTime = 0;	// a new start point is chosen after this time

		void reset() { *this = {}; }
	};

	// manoeuvre planner that avoids obstacles
	struct Avoidance
	{
		int		time = 0;	// the chosen direction is kept until this time
		float	yaw = 0;
		float	pitch = 0;
		int		probeTime = 0;	// next time the planner looks ahead
		bool	probeBlocked = false;
		int		brakeTime = 0;	// slows down for a tight turn until this time
		float	probeWant = 0;	// free distance in the wanted direction at the last look ahead, in units
		float	probeBest = 0;	// free distance in the chosen direction, in units
		bool	confined = false;	// the terrain is narrower than the turning circle

		void reset() { *this = {}; }
	};

	// a path round an obstacle, from the path finder
	struct Path
	{
		std::vector<Vec3>	points;
		size_t	index = 0;
		int		searchTime = 0;	// next time to search for a path
		int		skipTime = 0;	// next time to check whether the next waypoint can be reached directly
		bool	following = false;	// the path is in use
		bool	cornerAhead = false;	// a sharp turn in the path comes soon

		void reset() { *this = {}; }
	};

	// detects that the vehicle does not move, and drives it backwards out of the spot
	struct Stuck
	{
		vec3_t	lastOrigin = { 0, 0, 0 };	// position at the last check
		int		checkTime = 0;
		int		reverseTime = 0;	// drives backwards until this time
		int		turn = 0;	// steering direction while driving backwards

		void reset() { *this = {}; }
	};

	// everything one bot remembers from frame to frame, all times are level times in msec
	struct State
	{
		bool	active = false;	// this client is a bot
		unsigned int	dice = 1;	// random number state, one per bot because bots think on several threads
		int		roll() { dice = dice * 1103515245u + 12345u; return static_cast<int>( dice >> 16 & 0x7fff ); }
		int		vehicle = -1;	// index of the vehicle it has chosen
		int		enemy = -1;	// client number of its enemy, -1 = none
		int		enemyTime = 0;	// next time to look for an enemy
		vec3_t	home = { 0, 0, 0 };	// first spawn position
		bool	hasHome = false;
		vec3_t	goal = { 0, 0, 0 };	// position it is roaming to
		int		goalTime = 0;	// time that position is given up
		int		spawnTime = 0;	// time of the last spawn
		int		commandTime = 0;	// no client command (enter, radar, respawn) before this time
		float	aimPhase = 0;	// phase of the slow swing of its aiming error
		Vec3	handView;	// view angles last sent, and the time. The view turns from here at a limited speed
		int		handTime = 0;
		bool	wasAlive = false;	// alive in the last frame, a change means a spawn or a death
		int		character = 0;	// index of its character
		Goal	desire = Goal::Roam;	// the goal it follows
		int		goalEvalTime = 0;	// next time to review the goal
		int		commitTime = 0;	// a new goal is kept until this time
		int		lastHealth = 0;
		int		hitTime = 0;	// time of the last hit
		float	breakYaw = 0;	// direction to turn to when hit by an unseen attacker, in degrees
		int		structure = -1;	// building to bomb, or for a supply helicopter the client it supplied last
		int		structureTime = 0;
		int		lifeScore = 0;	// score at the last spawn
		int		badLives = 0;	// lives in a row without scoring
		std::array<int, 5> ownLives = {};	// lives per kind of vehicle
		std::array<int, 5> ownFailures = {};	// how many of those lives scored nothing
		int		goalsReached = 0;
		int		goalsExpired = 0;
		int		leader = -1;	// client number of the leader it follows, -1 = none
		int		leaderTime = 0;
		bool	teamPlayer = false;	// fights alongside a leader in this life
		int		strandedSince = 0;	// time since it has been standing without fuel
		int		stillSince = 0;	// as a passenger: time since the transport has been standing still
		// A lift offered to a teammate on foot: client number, start of the offer, start of the wait beside them, time
		// of last update. passedOver: walker who did not get in, ignored until passedOverUntil, also after a respawn
		struct Lift
		{
			int		walker = -1;
			int		since = 0;
			int		besideSince = 0;
			int		heldAt = 0;
			int		passedOver = -1;
			int		passedOverUntil = 0;
		}		lift;
		vec3_t	trail[6] = {};	// position in each of the last six seconds
		int		trailTime = 0;
		int		logTime = 0;
		std::array<Seen, MAX_CLIENTS + 1> seen;	// where and when each other player was last seen
		int		flareTime = 0;
		int		bombTime = 0;	// time of the last bomb or crate release
		int		reactTime = 0;	// does not shoot at a new enemy before this time
		int		reactEnemy = -1;
		float	breakSide = 1;	// side to turn to when avoiding a missile, 1 or -1
		// state of the single behaviours
		Rearm	rearm;
		Landing	landing;
		Takeoff	takeoff;
		Cover	cover;
		FiringSpot	firing;
		Pursuit	pursuit;
		Avoidance	avoid;
		Path	path;
		Stuck	stuck;
		behavior::Memory tree;	// state of the behaviour tree
		const behavior::Tree<Mind>* treeUsed = nullptr;	// the tree that this state belongs to
		int		turretTime = 0;		// start of the current turret burst, or of the pause after the burst
	};


	// what a bot perceives, worked out again each frame
	struct Sense
	{
		GameEntity*	enemy = nullptr;
		float		enemyDist = 0;	// distance to the point to aim at, which lies ahead of a moving enemy
		vec3_t		enemyDir = { 0, 0, 0 };
		vec3_t		enemyAngles = { 0, 0, 0 };
		bool	enemyAir = false;	// the enemy is an aircraft in the air
		float		height = 0;	// height above ground or water, in units
		bool	enemyVisible = false;
		bool	locked = false;	// an enemy has a lock on it or has launched a missile at it
		bool	launched = false;	// a missile is flying at it
		float		health = 1;	// fraction of full health
		GameEntity*	airThreat = nullptr;	// the nearest enemy aircraft in the air
		float		airThreatDist = 0;
		Role		role = Role::Fighter;
		Capabilities	can;	// what its vehicle can do
		bool	stealth = false;	// its vehicle has stealth
		bool	revealed = false;	// its stealth vehicle is visible on radar at the moment
		bool	underFire = false;	// hit in the last few seconds
		bool	blindsided = false;	// hit by an enemy it is not looking at
		GameEntity*	missile = nullptr;	// the missile that will hit first
		float		missileDist = 0;
		float		missileTime = 0;	// seconds until the missile hits, MissileFlight::NEVER if it does not get here
		bool		missileOutrun = false;	// the missile will not reach it if it flies straight away now
		float		missileYaw = 0;	// direction the missile comes from, in degrees
		bool	duel = false;	// exactly one enemy aircraft and no other enemy near
		bool	outranged = false;	// the enemy can hit it, but its own weapons do not reach the enemy
	};

	// result of a look, made on worker threads at the start of the frame. Check the entities again before use
	struct Look
	{
		Sense				sense;
		std::vector<int>	sighted;	// client numbers of the opponents in sight, reported to the team
		int					enemy = -1, airThreat = -1, missile = -1;
		bool				fresh = false;	// made in this frame and not used yet
	};

	friend struct LandingSteps;
	friend struct PlaneTasks;
	friend struct HeloTasks;
	friend struct SurfaceTasks;
	friend struct InfantryTasks;
	friend struct GoalScoring;
	friend struct Crew;
	friend class BotWeapons;
	friend class BotSenses;
	friend class BotTeam;
	friend class BotOrders;

private:
	// one frame of a bot, then the pilot or driver code for its kind of vehicle
	static void think( GameEntity* ent, State& bot, usercmd_t& cmd );
	static bool settleLife( GameEntity* ent, State& bot );
	static void startLife( GameEntity* ent, State& bot );
	static void turnHand( State& bot, vec3_t view );
	static void chaseFlagThief( GameEntity* ent, State& bot );
	static void followPlan( GameEntity* ent, State& bot );
	static void keepPlaneFuel( GameEntity* ent, State& bot );
	static bool giveUpStranded( GameEntity* ent, State& bot );
	static void pilot( GameEntity* ent, State& bot, usercmd_t& cmd, vec3_t view );
	static void thinkPlane( GameEntity* ent, State& bot, const Sense& sense, usercmd_t& cmd, vec3_t view );
	static void thinkHelo( GameEntity* ent, State& bot, const Sense& sense, usercmd_t& cmd, vec3_t view );
	static void thinkSurface( GameEntity* ent, State& bot, const Sense& sense, usercmd_t& cmd, vec3_t view );
	static void thinkInfantry( GameEntity* ent, State& bot, const Sense& sense, usercmd_t& cmd, vec3_t view );
	static void thinkRider( GameEntity* ent, State& bot, usercmd_t& cmd, vec3_t view );
	static bool leaveStoppedRide( GameEntity* ent, State& bot, GameEntity* pilot );
	static GameEntity* nearestFromSeat( GameEntity* ent, GameEntity* pilot, float reach );

	// senses, weapons, map knowledge and vehicle choice, each described at its definition
	static Goal chooseGoal( GameEntity* ent, State& bot, const Sense& sense );
	static const Character& character( const State& bot );
	static float skill( const State& bot );
	static Handicap handicap( const State& bot );
	static Mistakes mistakes( const State& bot );
	static int memoryTime( const State& bot );
	static bool findHidePoint( GameEntity* ent, State& bot, GameEntity* threat, bool hullDown = false );
	static GameEntity* findStructure( GameEntity* ent, State& bot );
	static bool standing( GameEntity* structure );
	static float structureScore( GameEntity* ent, GameEntity* structure, int team );
	static void loadCharacters();
	static bool replenished( GameEntity* ent );
	static void finishRearm( GameEntity* ent, State& bot );
	static bool runwayBusy( int padIndex, GameEntity* self );
	static bool teamHasSupplier( int team, GameEntity* except = nullptr );
	static bool turnClear( GameEntity* ent, float radius, float degrees, float climb = 0 );
	static void logDeath( GameEntity* self, GameEntity* attacker, int meansOfDeath );
	static void logState( GameEntity* ent, State& bot, const usercmd_t& cmd, const vec3_t view );
	static void pickGoal( GameEntity* ent, State& bot, float radius );
	static GameEntity* nearestQuarry( GameEntity* ent, unsigned int cat );
	static void goalNear( GameEntity* ent, State& bot, GameEntity* quarry, unsigned int cat );
	static void goalAtRoamPoint( GameEntity* ent, State& bot, const std::vector<Vec3>& points, bool air );
	static bool goalAtHint( GameEntity* ent, State& bot, unsigned int cat );
	static void goalAroundHome( GameEntity* ent, State& bot, float radius, unsigned int cat );
	static int pickVehicle( int teamFlag, bool allowInfantry = true, const Character* who = nullptr, const State* memory = nullptr, int teamKind = -1 );
	static float failureSensitivity( const Character& who );
	// input for the choice of a vehicle
	struct Choice
	{
		unsigned int		cats = 0;
		int					teamFlag = 0;
		bool				allowInfantry = true;
		const Character*	who = nullptr;
		const State*		memory = nullptr;
		int					teamKind = -1;
		bool				teamHasSupplier = true;
	};
	static unsigned int allowedCategories();
	static int vehicleWeight( int vehicle, const Choice& choice );
	static bool carriesNuke( int vehicle );
	static float switchDesire( const State& bot, int kind );
	static unsigned int spawnCategories();
	static void fill();
	static void select( GameEntity* ent, State& bot );

	// state per client slot, map data, and counts of lives and early crashes per kind of vehicle
	static std::array<State, MAX_CLIENTS + 1> states_;
	static std::array<Look, MAX_CLIENTS + 1> looks_;
	static std::array<int, MAX_CLIENTS + 1> enemies_;	// client number of each bot's enemy at the start of the frame
	static bool canLook( GameEntity* ent, const State& bot );
	static void lookAll();
	static int fillTime_;
	static std::vector<int> flying_;
	static void listFlying();
	static std::array<int, 5> kindLives_;
	static std::array<int, 5> kindCrashes_;
	// the same per vehicle type, because a single type can be unsuited to a map
	static std::array<int, MAX_VEHICLE_TYPES> typeLives_;
	static std::array<int, MAX_VEHICLE_TYPES> typeCrashes_;
	static bool unfitHere( int type );
	static int kindOf( int vehicle );
	static std::vector<Character> characters_;
};

// What bots know about the map, the same for all bots: pads and their runways, obstacles, free height
// above and below a point, flags, and places to roam to
class BotWorld
{
public:
	// a place to refuel and rearm, with its runway if it has one
	struct Pad
	{
		Vec3			center;	// middle of the runway, or of the pad if there is no runway
		Vec3			spot;	// where to stop for fuel and ammunition
		Vec3			axis;	// direction of the runway
		float			halfLength;	// half the length of the runway in units, 0 = no runway
		float			z;	// height of the surface
		bool		runway;	// long enough for a plane to land on
		unsigned int	category;	// vehicle categories it serves, CAT_ flags
		int				team;	// owning team in a team game
	};

	static bool visible( GameEntity* ent, const vec3_t from, GameEntity* target );
	static float ceilingAbove( const vec3_t origin, int passEntity );
	static void buildPads();
	static bool flagPosition( int team, vec3_t out );
	static void buildRoamPoints();
	static void spreadRoamPoints( const Vec3& centre, const float reach[4], float sky );
	static void dropRoamPoint( const Vec3& point, float sky );
	static bool runwayAt( const vec3_t point, float* surface = nullptr );
	static float runwayRun( const vec3_t origin, float yaw, float maxDist );
	// distance of the touchdown point from the runway's end, shorter on a short runway to leave more room to roll
	static float thresholdInset( const Pad& pad ) { return pad.halfLength < 600.0f ? 60.0f : 150.0f; }
	static float approachSlope( const Pad& pad, float dir );
	// the nearest pad this vehicle can use, skips pads that the rearm state says to avoid
	static int findPad( GameEntity* ent, const Bots::Rearm* rearm = nullptr );
	static float heightAboveGround( const vec3_t origin, int passEntity );
	// distance to the nearest pad of any kind, where an LQM can take a vehicle
	static float padDistance( const vec3_t point );
	static bool pathBlocked( const vec3_t origin, const vec3_t dir, float dist, int passEntity, trace_t& tr, float halfWidth = 0 );
	static std::vector<Pad> pads_;
	static bool padsBuilt_;
	static std::vector<Vec3> roamPoints_;	// places for aircraft to roam to: pads and points spread over the map
	static std::vector<Vec3> landPoints_;	// the spread points that are on land, at ground height
	static std::vector<Vec3> waterPoints_;	// the spread points that are on water
};

// How a bot uses its weapons: choice of weapon, when to fire, flares, bombs, and which supplies a vehicle needs.
// The bot's character and skill decide reaction time, allowed aiming error and care for teammates.
class BotWeapons
{
public:
	static bool hasWeaponType( int vehicle, const playerState_t& ps, int type );
	static void bomb( GameEntity* ent, Bots::State& bot, const vec3_t target, usercmd_t& cmd, vec3_t view );
	static void flares( GameEntity* ent, Bots::State& bot, const Bots::Sense& sense, usercmd_t& cmd );
	static bool friendlyNear( GameEntity* ent, const vec3_t point, float radius );
	static int supplyNeed( GameEntity* who, bool urgentOnly = false );
	static bool carriesSupplies( int vehicle );
	static void fireWeapons( GameEntity* ent, Bots::State& bot, const Bots::Sense& sense, usercmd_t& cmd, float aimError );
	static int findWeaponSlot( int vehicle, const playerState_t& ps, bool air, float dist, bool& guided );
	static bool outOfAmmo( int vehicle, const playerState_t& ps );
	static void setRadar( GameEntity* ent, Bots::State& bot, bool air );
};

// What a bot perceives: enemies worth fighting and where they were last seen, its leader, its passengers and
// walkers who want a lift. The results are stored in the bot's state.
class BotSenses
{
public:
	static GameEntity* findEnemy( GameEntity* ent, Bots::State& bot, const Capabilities& can );
	static bool outranged( GameEntity* ent, const Bots::Sense& out );
	static void chooseLeader( GameEntity* ent, Bots::State& bot );
	static GameEntity* leaderOf( const Bots::State& bot );
	static int targetOf( GameEntity* leader );
	static Bots::Role roleOf( int vehicle );
	static float turnOnAttacker( GameEntity* ent, const Bots::State& bot, int attacker );
	// A teammate on foot within range who wants a lift, a real player first, or null. The bot offers a lift to one
	// walker at a time, and each walker gets one offer. If they do not get in in time, the offer ends and
	// the walker is ignored for a while. beside: distance that counts as waiting next to them, in units
	static GameEntity* walkerNear( GameEntity* ent, Bots::State& bot, float range, float beside );
	// a walker within range who wants a lift and has not ignored this vehicle lately, makes no offer
	static GameEntity* liftSeeker( GameEntity* ent, const Bots::State& bot, float range );
	static int ridersOf( GameEntity* ent );
	// runs on worker threads, may change only bot and out
	static void look( GameEntity* ent, Bots::State& bot, Bots::Look& out );
	static void act( GameEntity* ent, Bots::State& bot, Bots::Look& look );
	static void tellTeam( GameEntity* ent, Bots::Look& look );

private:
	// msec a contact stays watched after it was last seen
	static constexpr int trackingTime = 3000;
	// how many contacts the bot is watching, the limit, and the distance of the farthest in units
	struct Attention
	{
		int		tracked = 0;
		int		limit = 3;
		float	furthest = 0;
	};
	// an opponent as seen by the bot in this frame
	struct Contact
	{
		float	dist = 0;
		bool	attackedBy = false;
		bool	harassing = false;
	};
	static void findHarassers( GameEntity* ent, const Capabilities& can, bool* harassing );
	static void trackEnemy( GameEntity* ent, Bots::State& bot, const Capabilities& can, Bots::Sense& out );
	static void aimAt( GameEntity* ent, Bots::State& bot, const Capabilities& can, Bots::Sense& out );
	static bool turretFlank( GameEntity* ent, const Bots::State& bot, const Bots::Sense& out, bool fighter, float dist, Vec3& target );
	static bool thinnestSide( GameEntity* ent, GameEntity* bomber, Vec3& side );
	static bool teamFlank( GameEntity* ent, const Bots::Sense& out, float dist, Vec3& target );
	static void cunningApproach( GameEntity* ent, const Bots::State& bot, const Bots::Sense& out, bool fighter, float dist, Vec3& target );
	static void recordTrail( GameEntity* ent, Bots::State& bot );
	static void ownState( GameEntity* ent, const Capabilities& can, Bots::Sense& out );
	static void noticeHits( GameEntity* ent, Bots::State& bot, Bots::Sense& out );
	static void findMissile( GameEntity* ent, Bots::Sense& out );
	static void findAirThreat( GameEntity* ent, Bots::Sense& out );
	static int foesNear( GameEntity* ent );
	static void reviewGoal( GameEntity* ent, Bots::State& bot, const Bots::Sense& out );
	static bool isOpponent( GameEntity* ent, GameEntity* other );
	static Attention attentionOf( GameEntity* ent, const Bots::State& bot );
	static bool locate( GameEntity* ent, Bots::State& bot, GameEntity* other, const Attention& attention, Contact& contact );
	static bool inSight( GameEntity* ent, GameEntity* other, float dist, float sightShare );
	static bool onRadar( GameEntity* ent, GameEntity* other, float dist );
	static bool noticed( GameEntity* ent, const Bots::State& bot, const Bots::Seen& seen, const vec3_t where, float dist, const Attention& attention );
	static bool ahead( GameEntity* ent, const vec3_t point );
	static bool lookingRound( GameEntity* ent, const Bots::State& bot );
	static float targetScore( GameEntity* ent, Bots::State& bot, const Capabilities& can, GameEntity* other, const Contact& contact );
};

#endif
