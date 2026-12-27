#ifndef SND_DISTANCE_H
#define SND_DISTANCE_H

#include "../game/q_shared.h"
#include "../qcommon/qcommon.h"

inline constexpr float UNITS_PER_METRE = 4.35f;
// the real speed of sound. Jets fly at half of it at the game's scale, like real jets at low altitude
inline constexpr float SPEED_OF_SOUND = 340.0f * UNITS_PER_METRE;	// units per second

struct HeardSound
{
	float	gain = 1.0f;		// volume, 1 = as loud as the file
	float	cutoff = 0.0f;		// Hz, higher tones are filtered out
	float	pitch = 1.0f;		// factor on the playback speed
};

class DistantSound
{
public:
	static void init();
	static bool enabled();
	static void clear();

	static void registered( sfxHandle_t sfx, const char* name );
	static void moveListener( int entityNum, const vec3_t origin );
	static void moveEntity( int entityNum, const vec3_t origin );
	static void moveLoop( int entityNum, const vec3_t origin, const vec3_t velocity );

	// true = the sound is delayed or out of reach, do not play it at once
	static bool hold( const float* origin, int entityNum, int channel, sfxHandle_t sfx );
	// calls start for each delayed sound that has reached the listener
	using StartFunction = void (*)( vec3_t origin, int entityNum, int channel, sfxHandle_t sfx );
	static void release( StartFunction start );

	static bool isDistant( const float* origin, int entityNum );
	static float reach( sfxHandle_t sfx );
	static HeardSound hear( sfxHandle_t sfx, const vec3_t origin );
	static bool isDistantLoop( int entityNum, sfxHandle_t sfx );
	// place: where the sound comes from, behind the vehicle when it is fast
	static HeardSound hearLoop( int entityNum, sfxHandle_t sfx, vec3_t place );
};

#endif
