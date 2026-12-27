#include "client.h"
#include "snd_local.h"
#include "snd_distance.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	enum class Carry : byte { Small, Gun, BigGun, Explosion, Nuke, Missile, Jet, Rotor, Ground };

	struct CarryLimits
	{
		float	quieterDistance;			// units beyond "beside" at which the sound is 4 dB quieter
		float	reach;		// units, not heard farther away
	};

	constexpr CarryLimits carryLimits( Carry carry )
	{
		switch( carry )
		{
		case Carry::Gun:		return { 65.0f, 6000.0f };
		case Carry::BigGun:		return { 75.0f, 10000.0f };
		case Carry::Explosion:	return { 100.0f, 14000.0f };
		case Carry::Nuke:		return { 2000.0f, 60000.0f };
		case Carry::Missile:	return { 50.0f, 3000.0f };
		case Carry::Jet:		return { 75.0f, 9000.0f };
		case Carry::Rotor:		return { 65.0f, 6000.0f };
		case Carry::Ground:		return { 50.0f, 3000.0f };
		default:				return { 50.0f, 1500.0f };
		}
	}

	struct CarryOfFile
	{
		const char*	start;
		Carry		carry;
	};
	// kind of sound by the start of the file name, the first match counts
	constexpr CarryOfFile carryOfFiles[] = {
		{ "sound/explosions/", Carry::Explosion },
		{ "sound/death/planedeath", Carry::Explosion },
		{ "sound/items/kam_", Carry::Nuke },
		{ "sound/weapons/rocket/rocklx", Carry::Explosion },
		{ "sound/weapons/rocket/rockfly", Carry::Missile },
		{ "sound/weapons/rocket/rocketfly", Carry::Missile },
		{ "sound/weapons/rocket/", Carry::BigGun },
		{ "sound/weapons/machinegun/ric", Carry::Small },
		{ "sound/weapons/", Carry::Gun },
		{ "sound/engines/jet", Carry::Jet },
		{ "sound/engines/afterburner", Carry::Jet },
		{ "sound/engines/burner_light", Carry::Jet },
		{ "sound/engines/prop", Carry::Rotor },
		{ "sound/engines/rotary", Carry::Rotor },
		{ "sound/engines/inlineaero", Carry::Rotor },
		{ "sound/engines/radial", Carry::Rotor },
		{ "sound/engines/helo", Carry::Rotor },
		{ "sound/engines/rotor", Carry::Rotor },
		{ "sound/vehicles/", Carry::Rotor },
		{ "sound/engines/", Carry::Ground },
	};

	constexpr float beside = 80.0f;				// units, full volume up to this distance
	constexpr float levelFall = 0.7f;			// exponent of the volume loss, low so that your own engine does not hide distant explosions
	constexpr float fadeFrom = 0.7f;			// fraction of reach at which the sound starts to fade to silence
	constexpr float openTone = 20000.0f;		// Hz, highest tone heard up close
	constexpr float clearDistance = 400.0f;		// units, distance at which the highest tone heard is halved
	constexpr float toneFall = 1.5f;			// exponent, how fast high tones are lost with distance
	constexpr float lowestTone = 150.0f;		// Hz, the highest tone heard never drops below this

	constexpr float unnoticedDelay = 0.05f;		// seconds, a sound with a shorter delay is played at once
	constexpr float missedAfter = 0.25f;		// seconds, a delayed sound that is later than this is dropped
	constexpr int	maxWaiting = 256;			// most delayed sounds, the quietest one is dropped when full

	constexpr float longestLag = 1.0f;			// seconds, longest delay of an engine's sound
	constexpr float fastest = 0.6f * SPEED_OF_SOUND;	// units per second, limits the change of pitch by speed (Doppler)
	constexpr float jumpSpeed = 4000.0f;		// units per second, faster movement is a teleport
	constexpr float settleTime = 0.1f;			// seconds to smooth speeds over, snapshots change them in steps
	constexpr int	staleAfter = 250;			// msec without an update after which a position is not used

	constexpr float jetAhead = 0.5f;			// volume of a jet from the front, as a fraction of its volume from behind
	constexpr float jetBehindTone = 0.5f;		// factor on the highest tone heard from behind a jet
	constexpr float jetDirectedSpeed = 200.0f;	// units per second, from this speed on front and back differ fully

	constexpr int maxSounds = 4096;
	std::array<Carry, maxSounds> carries;

	struct Moving
	{
		Vec3	origin;
		Vec3	velocity;
		int		time;
		bool	known;
	};
	std::array<Moving, MAX_GENTITIES> loops;
	std::array<Vec3, MAX_GENTITIES> places;
	Moving ownVehicle;
	Moving listener;
	int listenerEntity = -1;

	struct WaitingSound
	{
		Vec3		origin;
		int			entityNum;
		int			channel;
		sfxHandle_t	sfx;
		int			started;
	};
	std::array<WaitingSound, maxWaiting> waiting;
	int numWaiting = 0;
	int lastRelease = 0;

	cvar_t* s_distance;

	bool validSound( sfxHandle_t sfx ) { return sfx >= 0 && sfx < maxSounds; }
	bool validEntity( int entityNum ) { return entityNum >= 0 && entityNum < MAX_GENTITIES; }
	Carry carryOf( sfxHandle_t sfx ) { return validSound( sfx ) ? carries[sfx] : Carry::Small; }

	// in third person the camera is behind the vehicle, so use the closer of the two
	float distanceToListener( const vec3_t origin )
	{
		float distance = Distance( origin, listener.origin );
		if( ownVehicle.known && cls.realtime - ownVehicle.time < staleAfter )
			distance = std::min( distance, Distance( origin, ownVehicle.origin ) );
		return distance;
	}

	HeardSound over( Carry carry, float distance )
	{
		const CarryLimits limits = carryLimits( carry );
		HeardSound heard;
		heard.gain = powf( 1.0f + std::max( 0.0f, distance - beside ) / limits.quieterDistance, -levelFall );
		const float edge = limits.reach * fadeFrom;
		if( distance > edge )
			heard.gain *= std::max( 0.0f, 1.0f - ( distance - edge ) / ( limits.reach - edge ) );
		heard.cutoff = std::max( lowestTone, openTone / ( 1.0f + powf( distance / clearDistance, toneFall ) ) );
		return heard;
	}

	void followVelocity( Moving& moving, const Vec3& velocity, float seconds )
	{
		const float share = std::min( 1.0f, seconds / settleTime );
		for( int i = 0; i < 3; i++ )
			moving.velocity[i] += ( velocity[i] - moving.velocity[i] ) * share;
	}
}

void DistantSound::init()
{
	s_distance = CvarSystem::get( "s_distance", "1", CVAR_ARCHIVE );
	clear();
}

bool DistantSound::enabled()
{
	return s_distance && s_distance->asInt();
}

void DistantSound::clear()
{
	numWaiting = 0;
	listener.known = false;
	ownVehicle.known = false;
	for( Moving& loop : loops )
		loop.known = false;
}

void DistantSound::registered( sfxHandle_t sfx, const char* name )
{
	if( !validSound( sfx ) )
		return;
	carries[sfx] = Carry::Small;
	for( const CarryOfFile& file : carryOfFiles )
	{
		if( !Q_stricmpn( name, file.start, static_cast<int>( strlen( file.start ) ) ) )
		{
			carries[sfx] = file.carry;
			break;
		}
	}
}

void DistantSound::moveListener( int entityNum, const vec3_t origin )
{
	const int elapsed = cls.realtime - listener.time;
	if( !listener.known || entityNum != listenerEntity )
	{
		VectorClear( listener.velocity );
	}
	else if( elapsed > 0 )
	{
		Vec3 velocity;
		VectorSubtract( origin, listener.origin, velocity );
		VectorScale( velocity, 1000.0f / elapsed, velocity );
		if( VectorLength( velocity ) > jumpSpeed )
			VectorClear( listener.velocity );
		else
			followVelocity( listener, velocity, elapsed * 0.001f );
	}
	VectorCopy( origin, listener.origin );
	listener.time = cls.realtime;
	listener.known = true;
	listenerEntity = entityNum;
}

void DistantSound::moveEntity( int entityNum, const vec3_t origin )
{
	if( !validEntity( entityNum ) )
		return;
	VectorCopy( origin, places[entityNum] );
	if( entityNum == listenerEntity )
	{
		VectorCopy( origin, ownVehicle.origin );
		ownVehicle.time = cls.realtime;
		ownVehicle.known = true;
	}
}

void DistantSound::moveLoop( int entityNum, const vec3_t origin, const vec3_t velocity )
{
	if( !validEntity( entityNum ) )
		return;
	Moving& loop = loops[entityNum];
	const int elapsed = cls.realtime - loop.time;
	const bool goesOn = loop.known && elapsed < staleAfter && Distance( origin, loop.origin ) <= jumpSpeed * staleAfter * 0.001f;
	Vec3 speed;
	VectorCopy( velocity, speed );
	if( goesOn )
		followVelocity( loop, speed, elapsed * 0.001f );
	else
		VectorCopy( speed, loop.velocity );
	VectorCopy( origin, loop.origin );
	loop.time = cls.realtime;
	loop.known = true;
}

bool DistantSound::hold( const float* origin, int entityNum, int channel, sfxHandle_t sfx )
{
	if( !listener.known || channel == CHAN_ANNOUNCER || channel == CHAN_LOCAL || channel == CHAN_LOCAL_SOUND )
		return false;
	if( !isDistant( origin, entityNum ) || ( !origin && !validEntity( entityNum ) ) )
		return false;

	WaitingSound sound;
	VectorCopy( origin ? origin : static_cast<const float*>( places[entityNum] ), sound.origin );
	const float distance = distanceToListener( sound.origin );
	if( distance < unnoticedDelay * SPEED_OF_SOUND )
		return false;
	if( distance > reach( sfx ) )
		return true;

	sound.entityNum = entityNum;
	sound.channel = channel;
	sound.sfx = sfx;
	sound.started = cls.realtime;
	if( numWaiting < maxWaiting )
	{
		waiting[numWaiting++] = sound;
		return true;
	}
	const auto level = []( const WaitingSound& s ) { return DistantSound::hear( s.sfx, s.origin ).gain; };
	WaitingSound* faintest = &waiting[0];
	for( WaitingSound& other : waiting )
	{
		if( level( other ) < level( *faintest ) )
			faintest = &other;
	}
	if( level( *faintest ) < level( sound ) )
		*faintest = sound;
	return true;
}

void DistantSound::release( StartFunction start )
{
	const float sinceLast = ( cls.realtime - lastRelease ) * 0.001f;
	lastRelease = cls.realtime;
	if( !enabled() )
		numWaiting = 0;

	int kept = 0;
	for( int i = 0; i < numWaiting; i++ )
	{
		WaitingSound sound = waiting[i];
		const float travelled = ( cls.realtime - sound.started ) * 0.001f * SPEED_OF_SOUND;
		const float past = travelled - distanceToListener( sound.origin );
		if( past < 0 )
		{
			if( travelled < reach( sound.sfx ) )
				waiting[kept++] = sound;
		}
		else if( past < ( missedAfter + sinceLast ) * SPEED_OF_SOUND )
		{
			start( sound.origin, sound.entityNum, sound.channel, sound.sfx );
		}
	}
	numWaiting = kept;
}

bool DistantSound::isDistant( const float* origin, int entityNum )
{
	return enabled() && ( origin || entityNum != listenerEntity );
}

float DistantSound::reach( sfxHandle_t sfx )
{
	return carryLimits( carryOf( sfx ) ).reach;
}

HeardSound DistantSound::hear( sfxHandle_t sfx, const vec3_t origin )
{
	return over( carryOf( sfx ), Distance( origin, listener.origin ) );
}

bool DistantSound::isDistantLoop( int entityNum, sfxHandle_t sfx )
{
	return enabled() && listener.known && entityNum != listenerEntity && validEntity( entityNum ) &&
		loops[entityNum].known && carryOf( sfx ) >= Carry::Missile;
}

HeardSound DistantSound::hearLoop( int entityNum, sfxHandle_t sfx, vec3_t place )
{
	const Moving& loop = loops[entityNum];
	const Carry carry = carryOf( sfx );

	// the sound comes from where the engine was when it made it
	float distance = Distance( loop.origin, listener.origin );
	constexpr int lagSteps = 3;
	for( int i = 0; i < lagSteps; i++ )
	{
		const float lag = std::min( distance / SPEED_OF_SOUND, longestLag );
		VectorMA( loop.origin, -lag, loop.velocity, place );
		distance = Distance( place, listener.origin );
	}

	HeardSound heard = over( carry, distance );
	Vec3 toListener;
	VectorSubtract( listener.origin, place, toListener );
	VectorNormalize( toListener );

	if( s_doppler->asInt() )
	{
		const float engineNears = std::clamp( DotProduct( loop.velocity, toListener ), -fastest, fastest );
		const float listenerNears = std::clamp( -DotProduct( listener.velocity, toListener ), -fastest, fastest );
		heard.pitch = ( SPEED_OF_SOUND + listenerNears ) / ( SPEED_OF_SOUND - engineNears );
	}

	const float speed = VectorLength( loop.velocity );
	if( carry == Carry::Jet && speed > 0.0f )
	{
		const float directed = std::min( 1.0f, speed / jetDirectedSpeed );
		const float behind = 0.5f - 0.5f * DotProduct( loop.velocity, toListener ) / speed;	// 0 = ahead, 1 = behind
		const float eased = behind * behind * ( 3.0f - 2.0f * behind );
		heard.gain *= 1.0f + directed * ( jetAhead + ( 1.0f - jetAhead ) * eased - 1.0f );
		heard.cutoff *= 1.0f + directed * eased * ( jetBehindTone - 1.0f );
	}
	return heard;
}
