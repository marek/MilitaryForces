#include "cg_local.h"

namespace {

enum class Cockpit { SILENT, TONES, ENGLISH, RUSSIAN };

struct AircraftCockpit {
	const char	*modelName;
	Cockpit		cockpit;
};

// aircraft not in this list have no cockpit warnings (aircraft before the 1970s had none)
constexpr AircraftCockpit aircraftCockpits[] = {
	{ "a10", Cockpit::ENGLISH },
	{ "b-2", Cockpit::ENGLISH },
	{ "f-15", Cockpit::ENGLISH },
	{ "f-16", Cockpit::ENGLISH },
	{ "f-18", Cockpit::ENGLISH },
	{ "f-22", Cockpit::ENGLISH },
	{ "yf-23", Cockpit::ENGLISH },
	{ "gr7", Cockpit::ENGLISH },
	{ "jas-39", Cockpit::ENGLISH },
	{ "comanche", Cockpit::ENGLISH },
	{ "mi-24", Cockpit::RUSSIAN },
	{ "mi-35", Cockpit::RUSSIAN },
	{ "su-27", Cockpit::RUSSIAN },
	{ "f-14", Cockpit::TONES },
	{ "f-5", Cockpit::TONES },
	{ "uh-1", Cockpit::TONES },
	{ "helo", Cockpit::TONES },
};

// state of the aircraft in one frame, input for the warning conditions below
struct Flight {
	const playerState_t				*ps;
	const completeVehicleData_t		*vehicle;
	bool	flying;
	float	sinkRate;			// units per second
	float	secondsToGround;	// until it hits the ground at the current sink rate
	float	dive;				// sine of the dive angle: 0 = level, 1 = straight down
	int		healthPercent;
	int		fuelPercent;
	int		flares;
	int		maxFlares;
	bool	flareLeft;			// a flare was released in the last FLARE_NEWS msec
	const completeWeaponData_t	*weapon;	// can be null
};

constexpr float GROUND_PROBE = 20000.0f;	// units below the aircraft in which the ground is searched for
constexpr float NEVER = 1000.0f;
constexpr float SINKING = 40.0f;			// units per second, at a slower sink rate secondsToGround is not computed
// flying low is allowed, these two warnings also need a dive
constexpr float PULL_UP_SECONDS = 1.5f;
constexpr float PULL_UP_DIVE = 0.26f;		// sine of 15 degrees
constexpr float ALTITUDE_SECONDS = 3.0f;
constexpr float ALTITUDE_DIVE = 0.5f;		// sine of 30 degrees
constexpr float GEAR_SECONDS = 12.0f;
constexpr float STALL_MARGIN = 1.15f;
constexpr float LANDING_SPEED = 1.6f;		// a plane slower than this many times its stall speed may be landing
constexpr int	LANDING_SPEED_HELO = 3;		// a helicopter slower than 1/3 of its top speed may be landing
constexpr int	CAUTION_PERCENT = 66;
constexpr int	WARNING_PERCENT = 33;
constexpr int	CONTROLS_PERCENT = 15;
constexpr int	BINGO_PERCENT = 25;
constexpr int	FUEL_LOW_PERCENT = 12;
constexpr int	FLARES_LOW_PERCENT = 25;
constexpr int	FLARE_NEWS = 300;			// msec after a flare release in which the "flare" call can start
constexpr int	STALE_AFTER = 2000;			// msec, a ONCE warning that had to wait longer than this is dropped

bool landedOrLanding( const Flight &f ) {
	const int speed = f.ps->speed / 10;
	const bool slow = (f.vehicle->cat & CAT_HELO) ? speed * LANDING_SPEED_HELO < static_cast<int>( f.vehicle->maxspeed ) :
		speed < f.vehicle->stallspeed * LANDING_SPEED;
	const bool gearReady = !(f.vehicle->caps & HC_GEAR) || (f.ps->ONOFF & OO_GEAR);
	return !f.flying || (slow && gearReady);
}

bool pullUp( const Flight &f )		{ return f.secondsToGround < PULL_UP_SECONDS && f.dive > PULL_UP_DIVE && !landedOrLanding( f ); }
bool altitude( const Flight &f )	{ return f.secondsToGround < ALTITUDE_SECONDS && f.dive > ALTITUDE_DIVE && !landedOrLanding( f ); }
bool launch( const Flight &f )		{ return f.ps->stats[STAT_LOCKINFO] & LI_BEING_LAUNCHED; }
bool lockedOn( const Flight &f )	{ return (f.ps->stats[STAT_LOCKINFO] & LI_BEING_LOCKED) && !launch( f ); }
bool locking( const Flight &f )		{ return f.ps->stats[STAT_LOCKINFO] & LI_LOCKING; }
bool radarSees( const Flight &f )	{ return (f.ps->stats[STAT_LOCKINFO] & LI_BEING_TRACKED) && !lockedOn( f ) && !launch( f ); }
bool noRadar( const Flight &f )		{ return !(f.ps->stats[STAT_LOCKINFO] & (LI_BEING_TRACKED|LI_BEING_LOCKED|LI_BEING_LAUNCHED)); }
// only heat seeking missiles have a tone, radar guided ones do not
bool heatSeeker( const Flight &f )	{ return f.flying && (f.ps->ONOFF & OO_RADAR_AIR) && f.weapon && f.weapon->type == WT_ANTIAIRMISSILE && !(f.weapon->flags & WF_RADAR_GUIDED); }
bool seekerLocked( const Flight &f )	{ return heatSeeker( f ) && locking( f ); }
bool seekerLooks( const Flight &f )	{ return heatSeeker( f ) && (f.ps->stats[STAT_LOCKINFO] & LI_TRACKING) && !locking( f ); }
bool stall( const Flight &f ) {
	return f.flying && (f.vehicle->cat & CAT_PLANE) && !(f.ps->ONOFF & OO_HOVER) &&
		( f.ps->speed / 10 <= f.vehicle->stallspeed * STALL_MARGIN || (f.ps->ONOFF & OO_STALLED) );
}
bool gearUp( const Flight &f ) {
	const int speed = f.ps->speed / 10;
	const bool slow = (f.vehicle->cat & CAT_HELO) ? speed * LANDING_SPEED_HELO < static_cast<int>( f.vehicle->maxspeed ) :
		speed < f.vehicle->stallspeed * LANDING_SPEED;
	return f.flying && slow && (f.vehicle->caps & HC_GEAR) && !(f.ps->ONOFF & OO_GEAR) && f.secondsToGround < GEAR_SECONDS;
}
bool fire( const Flight &f )		{ return f.ps->generic1 >= DAMAGE_SHOWN_FLAMES; }
bool badlyHit( const Flight &f )	{ return f.healthPercent < WARNING_PERCENT; }
bool hit( const Flight &f )			{ return f.healthPercent < CAUTION_PERCENT; }
bool controls( const Flight &f )	{ return f.healthPercent < CONTROLS_PERCENT; }
bool fuelLow( const Flight &f )		{ return f.vehicle->maxfuel && f.fuelPercent <= FUEL_LOW_PERCENT; }
bool bingo( const Flight &f )		{ return f.vehicle->maxfuel && f.fuelPercent <= BINGO_PERCENT; }
bool flareLeft( const Flight &f )	{ return f.flareLeft; }
bool flaresOut( const Flight &f )	{ return f.maxFlares && !f.flares; }
bool flaresLow( const Flight &f )	{ return f.maxFlares && f.flares * 100 <= f.maxFlares * FLARES_LOW_PERCENT; }

struct Line {
	const char	*file;		// name in sound/cockpit/ without .wav, null = no sound
	int			length;		// msec
};

enum class Said {
	ONCE,	// played one time when the condition begins
	WHILE,	// repeated until the condition ends
};

struct Warning {
	bool	(*applies)( const Flight &f );
	Said	said;
	int		repeat;		// msec, shortest time from one start of this warning to the next
	Line	english;
	Line	russian;
};

// Most urgent first. A more urgent warning interrupts the current one, a less urgent one waits until it ends
constexpr Warning voices[] = {
	{ pullUp,		Said::WHILE,	2500,	{ "en/pull_up", 1307 },		{ "ru/pull_up", 2459 } },
	{ launch,		Said::WHILE,	5000,	{ "en/missile", 1971 },		{ "ru/missile", 1382 } },
	{ fire,			Said::ONCE,		10000,	{ "en/fire", 2370 },		{ "ru/fire", 1202 } },
	{ altitude,		Said::ONCE,		20000,	{ "en/altitude", 2001 },	{ "ru/altitude", 1373 } },
	{ lockedOn,		Said::ONCE,		8000,	{ nullptr, 0 },				{ "ru/locked_on", 1979 } },
	{ gearUp,		Said::WHILE,	5000,	{ nullptr, 0 },				{ "ru/gear", 1222 } },
	{ controls,		Said::ONCE,		10000,	{ "en/controls", 2508 },	{ nullptr, 0 } },
	{ badlyHit,		Said::ONCE,		10000,	{ "en/warning", 1775 },		{ "ru/warning", 2477 } },
	{ hit,			Said::ONCE,		10000,	{ "en/caution", 1788 },		{ "ru/caution", 1515 } },
	{ fuelLow,		Said::ONCE,		10000,	{ "en/fuel_low", 2609 },	{ nullptr, 0 } },
	{ bingo,		Said::ONCE,		10000,	{ "en/bingo", 1834 },		{ "ru/bingo", 2142 } },
	{ flaresOut,	Said::ONCE,		5000,	{ "en/flare_out", 1157 },	{ nullptr, 0 } },
	{ flaresLow,	Said::ONCE,		5000,	{ "en/flare_low", 1163 },	{ nullptr, 0 } },
	{ flareLeft,	Said::ONCE,		5000,	{ "en/flare", 538 },		{ nullptr, 0 } },
	{ locking,		Said::ONCE,		4000,	{ "en/lock", 1613 },		{ "ru/lock", 1298 } },
};

// most urgent first
constexpr Warning tones[] = {
	{ launch,		Said::WHILE,	1992,	{ "tones/radar_launch", 1992 },	{ "tones/ru_launch", 2000 } },
	{ stall,		Said::WHILE,	2000,	{ "tones/stall_horn", 2000 },	{ nullptr, 0 } },
	{ lockedOn,		Said::WHILE,	2136,	{ "tones/radar_lock", 2136 },	{ "tones/ru_radar_lock", 2000 } },
	{ gearUp,		Said::WHILE,	1936,	{ "tones/gear_horn", 1936 },	{ nullptr, 0 } },
	{ radarSees,	Said::ONCE,		6000,	{ "tones/radar_new", 368 },		{ "tones/ru_radar_new", 2400 } },
	{ fire,			Said::ONCE,		10000,	{ "tones/caution", 980 },		{ nullptr, 0 } },
	{ controls,		Said::ONCE,		10000,	{ "tones/caution", 980 },		{ nullptr, 0 } },
	{ badlyHit,		Said::ONCE,		10000,	{ "tones/caution", 980 },		{ nullptr, 0 } },
	{ hit,			Said::ONCE,		10000,	{ "tones/caution", 980 },		{ nullptr, 0 } },
	{ fuelLow,		Said::ONCE,		10000,	{ "tones/caution", 980 },		{ nullptr, 0 } },
	{ bingo,		Said::ONCE,		10000,	{ "tones/caution", 980 },		{ nullptr, 0 } },
	{ noRadar,		Said::ONCE,		6000,	{ "tones/radar_gone", 880 },	{ nullptr, 0 } },
	{ seekerLocked,	Said::WHILE,	2083,	{ "tones/seeker_lock", 2083 },	{ nullptr, 0 } },
	{ seekerLooks,	Said::WHILE,	2041,	{ "tones/seeker_search", 2041 },	{ nullptr, 0 } },
};

// plays the warnings of one table, one at a time
template <size_t COUNT>
class Speaker {
public:
	explicit constexpr Speaker( const Warning (&table)[COUNT] ) : warnings( table ) { }

	// ONCE warnings whose condition is already true now are not played
	void reset( const Flight &f ) {
		for( size_t i = 0; i < COUNT; i++ ) {
			memory[i] = { .applied = warnings[i].applies( f ), .began = cg.time - STALE_AFTER - 1, .saidAt = cg.time - warnings[i].repeat };
		}
		busyUntil = 0;
		speaking = COUNT;
	}

	// must also be called while sounds are off, or old warnings play when they are turned on
	void run( const Flight &f, bool russian, bool on ) {
		size_t next = COUNT;
		for( size_t i = 0; i < COUNT; i++ ) {
			const Warning &w = warnings[i];
			Memory &m = memory[i];
			const bool applies = w.applies( f );
			if( applies && !m.applied ) {
				m.began = cg.time;
				m.told = false;
			}
			m.applied = applies;
			const bool due = applies && cg.time - m.saidAt >= w.repeat &&
				(w.said == Said::WHILE || (!m.told && cg.time - m.began <= STALE_AFTER));
			if( due && next == COUNT && line( w, russian ).file ) {
				next = i;
			}
		}
		if( next == COUNT || (cg.time < busyUntil && next >= speaking) ) {
			return;
		}
		const Line &say = line( warnings[next], russian );
		if( on ) {
			SoundSystem::startLocalSound( SoundSystem::registerSound( va( "sound/cockpit/%s.wav", say.file ), false ), CHAN_ANNOUNCER );
		}
		if( on && cg_cockpitSounds.integer > 1 ) {
			Common::printf( "COCKPIT %s\n", say.file );
		}
		memory[next].saidAt = cg.time;
		for( size_t i = next; i < COUNT; i++ ) {
			memory[i].told = memory[i].told || memory[i].applied;
		}
		busyUntil = cg.time + say.length;
		speaking = next;
	}

private:
	struct Memory {
		bool	applied;
		bool	told;
		int		began;
		int		saidAt;
	};

	static const Line &line( const Warning &w, bool russian ) { return russian ? w.russian : w.english; }

	const Warning	(&warnings)[COUNT];
	Memory	memory[COUNT] = {};
	int		busyUntil = 0;
	size_t	speaking = COUNT;
};

Speaker	voice( voices );
Speaker	tone( tones );
int		lastVehicle = -1;
int		lastSpawn = -1;
int		lastTime = 0;
int		lastFlares = 0;
int		flareAt = -STALE_AFTER;

Cockpit cockpitOf( const completeVehicleData_t &vehicle ) {
	for( const AircraftCockpit &a : aircraftCockpits ) {
		if( !Q_stricmp( a.modelName, vehicle.modelName ) ) {
			return a.cockpit;
		}
	}
	return Cockpit::SILENT;
}

Flight flightOf( const playerState_t &ps, const completeVehicleData_t &vehicle ) {
	Flight f = { .ps = &ps, .vehicle = &vehicle };
	f.flying = !(ps.ONOFF & (OO_LANDED | OO_LANDEDTERRAIN));
	f.sinkRate = -ps.velocity[2];
	f.secondsToGround = NEVER;
	const float speed = VectorLength( ps.velocity );
	f.dive = speed > 0.0f ? std::max( f.sinkRate / speed, 0.0f ) : 0.0f;
	if( f.flying && f.sinkRate > SINKING ) {
		trace_t	tr;
		Vec3	start, end;
		VectorCopy( ps.origin, start );
		start[2] += vehicle.mins[2];
		end = start;
		end[2] -= GROUND_PROBE;
		CGame::trace( &tr, start, vec3_origin, vec3_origin, end, ps.clientNum, MASK_SOLID|MASK_WATER );
		if( tr.fraction < 1.0f ) {
			f.secondsToGround = tr.fraction * GROUND_PROBE / f.sinkRate;
		}
	}
	f.healthPercent = ps.stats[STAT_MAX_HEALTH] ? 100 * ps.stats[STAT_HEALTH] / ps.stats[STAT_MAX_HEALTH] : 100;
	f.fuelPercent = vehicle.maxfuel ? 100 * ps.stats[STAT_FUEL] / static_cast<int>( vehicle.maxfuel ) : 100;
	f.flares = ps.ammo[WP_FLARE];
	f.maxFlares = ps.ammo[WP_FLARE+8];
	f.weapon = ps.ammo[ps.weaponNum] > 0 ? &availableWeapons[ps.weaponIndex] : nullptr;
	return f;
}

}

// call before the announcer
void CGame::runCockpitWarnings( ) {
	const playerState_t &ps = cg.snap->ps;
	const int vehicle = cgs.clientinfo[ps.clientNum].vehicle;
	if( vehicle < 0 || vehicle >= bg_numberOfVehicles || ps.pm_type == PM_INTERMISSION ||
		cg.intermissionStarted || ps.stats[STAT_HEALTH] <= 0 || ps.persistant[PERS_TEAM] == ClientBase::TEAM_SPECTATOR ) {
		lastVehicle = -1;
		return;
	}
	const Cockpit cockpit = cockpitOf( availableVehicles[vehicle] );
	if( cockpit == Cockpit::SILENT ) {
		lastVehicle = -1;
		return;
	}
	Flight flight = flightOf( ps, availableVehicles[vehicle] );
	const bool entered = vehicle != lastVehicle || ps.persistant[PERS_SPAWN_COUNT] != lastSpawn || cg.time < lastTime;
	if( entered ) {
		flareAt = cg.time - STALE_AFTER;
	} else if( flight.flares < lastFlares ) {
		flareAt = cg.time;
	}
	flight.flareLeft = cg.time - flareAt < FLARE_NEWS;
	lastFlares = flight.flares;
	if( entered ) {
		voice.reset( flight );
		tone.reset( flight );
	}
	lastVehicle = vehicle;
	lastSpawn = ps.persistant[PERS_SPAWN_COUNT];
	lastTime = cg.time;

	const bool russian = cockpit == Cockpit::RUSSIAN;
	if( cockpit != Cockpit::TONES ) {
		voice.run( flight, russian, cg_cockpitVoices.integer );
	}
	tone.run( flight, russian, cg_cockpitSounds.integer );
}
