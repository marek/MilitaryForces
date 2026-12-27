/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 2005 Stuart Dalton (badcdev@gmail.com)

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "snd_local.h"
#include "snd_codec.h"
#include "client.h"

#ifdef USE_OPENAL

#include "qal.h"
#include "qal_lowpass.h"

#include <algorithm>

// Console variables specific to OpenAL
static cvar_t *s_alPrecache;
static cvar_t *s_alGain;
// speaker setup: "auto" (use the setting of the device), "stereo", "headphones" (3D sound), "5.1", "7.1"
static cvar_t *s_alOutput;
static cvar_t *s_alSources;
static cvar_t *s_alDopplerFactor;
static cvar_t *s_alDopplerSpeed;
static cvar_t *s_alMinDistance;
static cvar_t *s_alMaxDistance;
static cvar_t *s_alRolloff;
static cvar_t *s_alGraceDistance;
static cvar_t *s_alDriver;
static cvar_t *s_alDevice;
static cvar_t *s_alInputDevice;
static cvar_t *s_alAvailableDevices;
static cvar_t *s_alAvailableInputDevices;

static bool enumeration_ext = false;
static bool enumeration_all_ext = false;
#ifdef USE_VOIP
static bool capture_ext = false;
#endif

/*
=================
S_AL_Format
=================
*/
static ALuint S_AL_Format(int width, int channels)
{
	ALuint format = AL_FORMAT_MONO16;

	// Work out format
	if(width == 1)
	{
		if(channels == 1)
			format = AL_FORMAT_MONO8;
		else if(channels == 2)
			format = AL_FORMAT_STEREO8;
	}
	else if(width == 2)
	{
		if(channels == 1)
			format = AL_FORMAT_MONO16;
		else if(channels == 2)
			format = AL_FORMAT_STEREO16;
	}

	return format;
}

/*
=================
S_AL_ErrorMsg
=================
*/
static const char *S_AL_ErrorMsg(ALenum error)
{
	switch(error)
	{
		case AL_NO_ERROR:
			return "No error";
		case AL_INVALID_NAME:
			return "Invalid name";
		case AL_INVALID_ENUM:
			return "Invalid enumerator";
		case AL_INVALID_VALUE:
			return "Invalid value";
		case AL_INVALID_OPERATION:
			return "Invalid operation";
		case AL_OUT_OF_MEMORY:
			return "Out of memory";
		default:
			return "Unknown error";
	}
}

/*
=================
S_AL_ClearError
=================
*/
static void S_AL_ClearError( bool quiet )
{
	int error = qalGetError();

	if( quiet )
		return;
	if(error != AL_NO_ERROR)
	{
		Common::printf(S_COLOR_YELLOW "WARNING: unhandled AL error: %s\n",
			S_AL_ErrorMsg(error));
	}
}


//===========================================================================


struct alSfx_s
{
	char			filename[MAX_QPATH];
	ALuint		buffer;					// OpenAL buffer
	snd_info_t	info;					// information for this sound like rate, sample count..

	bool	isDefault;				// Couldn't be loaded - use default FX
	bool	isDefaultChecked;		// Sound has been check if it isDefault
	bool	inMemory;				// Sound is stored in memory
	bool	isLocked;				// Sound is locked (can not be unloaded)
	int				lastUsedTime;		// Time last used

	int				loopCnt;		// number of loops using this sfx
	int				loopActiveCnt;		// number of playing loops using this sfx
	int				masterLoopSrc;		// All other sources looping this buffer are synced to this master src
};
using alSfx_t = alSfx_s;

static bool alBuffersInitialised = false;

// Sound effect storage, data structures
#define MAX_SFX 4096
static alSfx_t knownSfx[MAX_SFX];
static sfxHandle_t numSfx = 0;

static sfxHandle_t default_sfx;

/*
=================
S_AL_BufferFindFree

Find a free handle
=================
*/
static sfxHandle_t S_AL_BufferFindFree( )
{
	int i;

	for(i = 0; i < MAX_SFX; i++)
	{
		// Got one
		if(knownSfx[i].filename[0] == '\0')
		{
			if(i >= numSfx)
				numSfx = i + 1;
			return i;
		}
	}

	// Shit...
	Common::error(ERR_FATAL, "S_AL_BufferFindFree: No free sound handles");
	return -1;
}

/*
=================
S_AL_BufferFind

Find a sound effect if loaded, set up a handle otherwise
=================
*/
static sfxHandle_t S_AL_BufferFind(const char *filename)
{
	// Look it up in the table
	sfxHandle_t sfx = -1;
	int i;

	if ( !filename ) {
		Common::error( ERR_FATAL, "Sound name is NULL" );
	}

	if ( !filename[0] ) {
		Common::printf( S_COLOR_YELLOW "WARNING: Sound name is empty\n" );
		return 0;
	}

	if ( strlen( filename ) >= MAX_QPATH ) {
		Common::printf( S_COLOR_YELLOW "WARNING: Sound name is too long: %s\n", filename );
		return 0;
	}

	if ( filename[0] == '*' ) {
		Common::printf( S_COLOR_YELLOW "WARNING: Tried to load player sound directly: %s\n", filename );
		return 0;
	}

	for(i = 0; i < numSfx; i++)
	{
		if(!Q_stricmp(knownSfx[i].filename, filename))
		{
			sfx = i;
			break;
		}
	}

	// Not found in table?
	if(sfx == -1)
	{
		alSfx_t *ptr;

		sfx = S_AL_BufferFindFree();

		// Clear and copy the filename over
		ptr = &knownSfx[sfx];
		memset(ptr, 0, sizeof(*ptr));
		ptr->masterLoopSrc = -1;
		strcpy(ptr->filename, filename);
	}

	// Return the handle
	return sfx;
}

/*
=================
S_AL_BufferUseDefault
=================
*/
static void S_AL_BufferUseDefault(sfxHandle_t sfx)
{
	if(sfx == default_sfx)
		Common::error(ERR_FATAL, "Can't load default sound effect %s", knownSfx[sfx].filename);

	Common::printf( S_COLOR_YELLOW "WARNING: Using default sound for %s\n", knownSfx[sfx].filename);
	knownSfx[sfx].isDefault = true;
	knownSfx[sfx].buffer = knownSfx[default_sfx].buffer;
}

/*
=================
S_AL_BufferUnload
=================
*/
static void S_AL_BufferUnload(sfxHandle_t sfx)
{
	if(knownSfx[sfx].filename[0] == '\0')
		return;

	if(!knownSfx[sfx].inMemory)
		return;

	// Delete it 
	S_AL_ClearError( false );
	qalDeleteBuffers(1, &knownSfx[sfx].buffer);
	if(qalGetError() != AL_NO_ERROR)
		Common::printf( S_COLOR_RED "ERROR: Can't delete sound buffer for %s\n",
				knownSfx[sfx].filename);

	knownSfx[sfx].inMemory = false;
}

/*
=================
S_AL_BufferEvict
=================
*/
static bool S_AL_BufferEvict( )
{
	int	i, oldestBuffer = -1;
	int	oldestTime = System::milliseconds( );

	for( i = 0; i < numSfx; i++ )
	{
		if( !knownSfx[ i ].filename[ 0 ] )
			continue;

		if( !knownSfx[ i ].inMemory )
			continue;

		if( knownSfx[ i ].lastUsedTime < oldestTime )
		{
			oldestTime = knownSfx[ i ].lastUsedTime;
			oldestBuffer = i;
		}
	}

	if( oldestBuffer >= 0 )
	{
		S_AL_BufferUnload( oldestBuffer );
		return true;
	}
	else
		return false;
}

/*
=================
S_AL_GenBuffers
=================
*/
static bool S_AL_GenBuffers(ALsizei numBuffers, ALuint *buffers, const char *name)
{
	ALenum error;

	S_AL_ClearError( false );
	qalGenBuffers( numBuffers, buffers );
	error = qalGetError();

	// If we ran out of buffers, start evicting the least recently used sounds
	while( error == AL_INVALID_VALUE )
	{
		if( !S_AL_BufferEvict( ) )
		{
			Common::printf( S_COLOR_RED "ERROR: Out of audio buffers\n");
			return false;
		}

		// Try again
		S_AL_ClearError( false );
		qalGenBuffers( numBuffers, buffers );
		error = qalGetError();
	}

	if( error != AL_NO_ERROR )
	{
		Common::printf( S_COLOR_RED "ERROR: Can't create a sound buffer for %s - %s\n",
				    name, S_AL_ErrorMsg(error));
		return false;
	}

	return true;
}

/*
=================
S_AL_BufferLoad
=================
*/
static void S_AL_BufferLoad(sfxHandle_t sfx, bool cache)
{
	ALenum error;
	ALuint format;

	void *data;
	snd_info_t info;
	alSfx_t *curSfx = &knownSfx[sfx];

	// Nothing?
	if(curSfx->filename[0] == '\0')
		return;

	// Already done?
	if((curSfx->inMemory) || (curSfx->isDefault) || (!cache && curSfx->isDefaultChecked))
		return;

	// Try to load
	data = S_CodecLoad(curSfx->filename, &info);
	if(!data)
	{
		S_AL_BufferUseDefault(sfx);
		return;
	}

	curSfx->isDefaultChecked = true;

	if (!cache)
	{
		// Don't create AL cache
		Hunk::freeTempMemory(data);
		return;
	}

	format = S_AL_Format(info.width, info.channels);

	// Create a buffer
	if (!S_AL_GenBuffers(1, &curSfx->buffer, curSfx->filename))
	{
		S_AL_BufferUseDefault(sfx);
		Hunk::freeTempMemory(data);
		return;
	}

	// Fill the buffer
	if( info.size == 0 )
	{
		// We have no data to buffer, so buffer silence
		byte dummyData[ 2 ] = { 0 };

		qalBufferData(curSfx->buffer, AL_FORMAT_MONO16, (void *)dummyData, 2, 22050);
	}
	else
		qalBufferData(curSfx->buffer, format, data, info.size, info.rate);

	error = qalGetError();

	// If we ran out of memory, start evicting the least recently used sounds
	while(error == AL_OUT_OF_MEMORY)
	{
		if( !S_AL_BufferEvict( ) )
		{
			qalDeleteBuffers(1, &curSfx->buffer);
			S_AL_BufferUseDefault(sfx);
			Hunk::freeTempMemory(data);
			Common::printf( S_COLOR_RED "ERROR: Out of memory loading %s\n", curSfx->filename);
			return;
		}

		// Try load it again
		qalBufferData(curSfx->buffer, format, data, info.size, info.rate);
		error = qalGetError();
	}

	// Some other error condition
	if(error != AL_NO_ERROR)
	{
		qalDeleteBuffers(1, &curSfx->buffer);
		S_AL_BufferUseDefault(sfx);
		Hunk::freeTempMemory(data);
		Common::printf( S_COLOR_RED "ERROR: Can't fill sound buffer for %s - %s\n",
				curSfx->filename, S_AL_ErrorMsg(error));
		return;
	}

	curSfx->info = info;
	
	// Free the memory
	Hunk::freeTempMemory(data);

	// Woo!
	curSfx->inMemory = true;
}

/*
=================
S_AL_BufferUse
=================
*/
static void S_AL_BufferUse(sfxHandle_t sfx)
{
	if(knownSfx[sfx].filename[0] == '\0')
		return;

	if((!knownSfx[sfx].inMemory) && (!knownSfx[sfx].isDefault))
		S_AL_BufferLoad(sfx, true);
	knownSfx[sfx].lastUsedTime = System::milliseconds();
}

/*
=================
S_AL_BufferInit
=================
*/
static bool S_AL_BufferInit( )
{
	if(alBuffersInitialised)
		return true;

	// Clear the hash table, and SFX table
	memset(knownSfx, 0, sizeof(knownSfx));
	numSfx = 0;

	// Load the default sound, and lock it
	default_sfx = S_AL_BufferFind("sound/feedback/hit.wav");
	S_AL_BufferUse(default_sfx);
	knownSfx[default_sfx].isLocked = true;

	// All done
	alBuffersInitialised = true;
	return true;
}

/*
=================
S_AL_BufferShutdown
=================
*/
static void S_AL_BufferShutdown( )
{
	int i;

	if(!alBuffersInitialised)
		return;

	// Unlock the default sound effect
	knownSfx[default_sfx].isLocked = false;

	// Free all used effects
	for(i = 0; i < numSfx; i++)
		S_AL_BufferUnload(i);

	// Clear the tables
	numSfx = 0;

	// All undone
	alBuffersInitialised = false;
}

/*
=================
S_AL_RegisterSound
=================
*/
static sfxHandle_t S_AL_RegisterSound( const char *sample, bool compressed )
{
	sfxHandle_t sfx = S_AL_BufferFind(sample);

	if((!knownSfx[sfx].inMemory) && (!knownSfx[sfx].isDefault))
		S_AL_BufferLoad(sfx, s_alPrecache->asInt());
	knownSfx[sfx].lastUsedTime = Common::milliseconds();

	if (knownSfx[sfx].isDefault) {
		return 0;
	}

	return sfx;
}

/*
=================
S_AL_BufferGet

Return's a sfx's buffer
=================
*/
static ALuint S_AL_BufferGet(sfxHandle_t sfx)
{
	return knownSfx[sfx].buffer;
}


//===========================================================================


struct src_s
{
	ALuint		alSource;		// OpenAL source object
	sfxHandle_t	sfx;			// Sound effect in use

	int		lastUsedTime;		// Last time used
	alSrcPriority_t	priority;		// Priority
	int		entity;			// Owning entity (-1 if none)
	int		channel;		// Associated channel (-1 if none)

	bool	isActive;		// Is this source currently in use?
	bool	isPlaying;		// Is this source currently playing, or stopped?
	bool	isLocked;		// This is locked (un-allocatable)
	bool	isLooping;		// Is this a looping effect (attached to an entity)
	bool	isTracking;		// Is this object tracking its owner
	bool	isStream;		// Is this source a stream

	float		curGain;		// gain employed if source is within maxdistance.
	float		scaleGain;		// Last gain value for this source. 0 if muted.
	
	float		lastTimePos;		// On stopped loops, the last position in the buffer
	int		lastSampleTime;		// Time when this was stopped
	vec3_t		loopSpeakerPos;		// Origin of the loop speaker
	
	bool	local;			// Is this local (relative to the cam)
	vec3_t		shotPos;		// where a one-shot sound started, used by the limit per kind of sound

	bool	distant;		// the game sets volume and pitch, not OpenAL
	float		fade;			// fade-in and fade-out of a distant loop: 0 = silent, 1 = full volume
};
using src_t = src_s;

// the default limit of OpenAL Soft. A library that has fewer (Apple's has 64) gives us only those
#define MAX_SRC 256
static src_t srcList[MAX_SRC];
static int srcCount = 0;
static int srcActiveCnt = 0;
static bool alSourcesInitialised = false;
static int lastListenerNumber = -1;
static vec3_t lastListenerOrigin = { 0.0f, 0.0f, 0.0f };

// sounds that got no source since the last report (s_alVoiceStats 1 prints it once a second)
static cvar_t *s_alVoiceStats;
static struct
{
	int loopsDenied;		// loops that found no source
	int loopsStolen;		// playing loops within earshot that lost their source to another sound
	int shotsDenied;		// one-shot sounds that found no source
	int shotsOverLimit;		// one-shots not started because their kind was at its limit and nearer ones were playing
	int shotsReplaced;		// farther one-shots of a kind stopped for a nearer one of the same kind
	int localDenied;		// the player's own sounds that found no source: should never happen
	int lastReport;
} voiceStats;

// Kinds of one-shot sounds that come in bursts. When 3/4 of the sources are in use, each kind is limited
// to a part of them, so that many guns or explosions cannot take every source. Within a kind the nearest
// sounds are kept.
enum class ShotKind { Gun, Explosion, Other };

static ShotKind S_AL_ShotKind( sfxHandle_t sfx )
{
	const char* name = knownSfx[sfx].filename;
	if( !Q_stricmpn( name, "sound/weapons/", 14 ) )
		return ShotKind::Gun;
	if( !Q_stricmpn( name, "sound/explosions/", 17 ) )
		return ShotKind::Explosion;
	return ShotKind::Other;
}

// max sources that a kind may use. Other kinds are only limited by the number of sources
static int S_AL_ShotLimit( ShotKind kind, int sources )
{
	switch( kind )
	{
	case ShotKind::Gun:			return sources * 5 / 16;	// 20 of 64
	case ShotKind::Explosion:	return sources * 3 / 16;	// 12 of 64
	default:					return sources;
	}
}

struct sentity_s
{
	vec3_t					origin;

	bool						srcAllocated; // If a src_t has been allocated to this entity
	int							srcIndex;

	bool				loopAddedThisFrame;
	alSrcPriority_t	loopPriority;
	sfxHandle_t			loopSfx;
	bool				startLoopingSound;
	float				loopPitch, loopVolume;
};
using sentity_t = sentity_s;

// index = layer * MAX_GENTITIES + entity
static sentity_t entityList[MAX_GENTITIES * SoundSystem::maxLoopLayers];

static LowPassFilter lowPass;
constexpr float LOOP_FADE_TIME = 0.15f;	// seconds a distant loop takes to fade in or out

/*
=================
S_AL_SanitiseVector
=================
*/
#define S_AL_SanitiseVector(v) _S_AL_SanitiseVector(v,__LINE__)
static void _S_AL_SanitiseVector( vec3_t v, int line )
{
	if( Q_isnan( v[ 0 ] ) || Q_isnan( v[ 1 ] ) || Q_isnan( v[ 2 ] ) )
	{
		Common::dPrintf( S_COLOR_YELLOW "WARNING: vector with one or more NaN components "
				"being passed to OpenAL at %s:%d -- zeroing\n", __FILE__, line );
		VectorClear( v );
	}
}

/*
=================
S_AL_Gain
Set gain to 0 if muted, otherwise set it to given value.
=================
*/

static void S_AL_Gain(ALuint source, float gainval)
{
	if(s_muted->asInt())
		qalSourcef(source, AL_GAIN, 0.0f);
	else
		qalSourcef(source, AL_GAIN, gainval);
}

/*
=================
S_AL_ScaleGain
Adapt the gain if necessary to get a quicker fadeout when the source is too far away.
=================
*/

static void S_AL_ScaleGain(src_t *chksrc, vec3_t origin)
{
	float distance = 0.0f;
	
	if(!chksrc->local)
		distance = Distance(origin, lastListenerOrigin);
		
	// If we exceed a certain distance, scale the gain linearly until the sound
	// vanishes into nothingness.
	if(!chksrc->local && (distance -= s_alMaxDistance->asFloat()) > 0)
	{
		float scaleFactor;

		if(distance >= s_alGraceDistance->asFloat())
			scaleFactor = 0.0f;
		else
			scaleFactor = 1.0f - distance / s_alGraceDistance->asFloat();
		
		scaleFactor *= chksrc->curGain;
		
		if(chksrc->scaleGain != scaleFactor)
		{
			chksrc->scaleGain = scaleFactor;
			S_AL_Gain(chksrc->alSource, chksrc->scaleGain);
		}
	}
	else if(chksrc->scaleGain != chksrc->curGain)
	{
		chksrc->scaleGain = chksrc->curGain;
		S_AL_Gain(chksrc->alSource, chksrc->scaleGain);
	}
}

static void S_AL_SetDistant(src_t *curSource, bool distant)
{
	curSource->distant = distant;
	curSource->fade = 0.0f;
	if(!distant)
	{
		lowPass.clear(curSource->alSource);
		qalSourcef(curSource->alSource, AL_PITCH, 1.0f);
	}
	if(!curSource->local)
		qalSourcef(curSource->alSource, AL_ROLLOFF_FACTOR, distant ? 0.0f : s_alRolloff->asFloat());
}

/*
=================
S_AL_HearDistant
=================
*/
static void S_AL_HearDistant(src_t *curSource, const HeardSound &heard, const vec3_t place, float level, float pitch = 1.0f)
{
	curSource->scaleGain = curSource->curGain * heard.gain * level;
	S_AL_Gain(curSource->alSource, curSource->scaleGain);
	lowPass.set(curSource->alSource, heard.cutoff);
	qalSourcef(curSource->alSource, AL_PITCH, heard.pitch * pitch);
	qalSourcefv(curSource->alSource, AL_POSITION, place);
}

static void S_AL_UpdateLoopLevel(src_t *curSource, float frameTime)
{
	const float ownPitch = entityList[curSource->entity].loopPitch;
	const int entityNum = curSource->entity % MAX_GENTITIES;
	const bool distant = !curSource->local && curSource->priority == SRCPRI_ENTITY &&
		DistantSound::isDistantLoop(entityNum, curSource->sfx);
	if(distant != curSource->distant)
		S_AL_SetDistant(curSource, distant);
	if(!distant)
	{
		qalSourcef(curSource->alSource, AL_PITCH, ownPitch);
		S_AL_ScaleGain(curSource, curSource->loopSpeakerPos);
		return;
	}

	vec3_t place;
	const HeardSound heard = DistantSound::hearLoop(entityNum, curSource->sfx, place);
	curSource->fade = std::min(1.0f, curSource->fade + frameTime / LOOP_FADE_TIME);
	S_AL_HearDistant(curSource, heard, place, curSource->fade, ownPitch);
	// pitch is already changed by speed
	qalSourcefv(curSource->alSource, AL_VELOCITY, vec3_origin);
}

static bool S_AL_FadeOutLoop(src_t *curSource, float frameTime)
{
	if(!curSource->distant || !curSource->isPlaying)
		return false;
	const float before = curSource->fade;
	curSource->fade -= frameTime / LOOP_FADE_TIME;
	if(curSource->fade <= 0.0f || before <= 0.0f)
		return false;
	curSource->scaleGain *= curSource->fade / before;
	S_AL_Gain(curSource->alSource, curSource->scaleGain);
	return true;
}

/*
=================
S_AL_HearingThroughEntity

Also see S_Base_HearingThroughEntity
=================
*/
static bool S_AL_HearingThroughEntity( int entityNum )
{
	float	distanceSq;

	if( lastListenerNumber == entityNum )
	{
		// This is an outrageous hack to detect
		// whether or not the player is rendering in third person or not. We can't
		// ask the renderer because the renderer has no notion of entities and we
		// can't ask cgame since that would involve changing the API and hence mod
		// compatibility. I don't think there is any way around this, but I'll leave
		// the FIXME just in case anyone has a bright idea.
		distanceSq = DistanceSquared(
				entityList[ entityNum ].origin,
				lastListenerOrigin );

		if( distanceSq > THIRD_PERSON_THRESHOLD_SQ )
			return false; //we're the player, but third person
		else
			return true;  //we're the player
	}
	else
		return false; //not the player
}

/*
=================
S_AL_SrcInit
=================
*/
static bool S_AL_SrcInit( )
{
	int i;
	int limit;

	// Clear the sources data structure
	memset(srcList, 0, sizeof(srcList));
	srcCount = 0;
	srcActiveCnt = 0;

	// Cap s_alSources to MAX_SRC
	limit = s_alSources->asInt();
	if(limit > MAX_SRC)
		limit = MAX_SRC;
	else if(limit < 16)
		limit = 16;
 
	S_AL_ClearError( false );
	// Allocate as many sources as possible
	for(i = 0; i < limit; i++)
	{
		qalGenSources(1, &srcList[i].alSource);
		if(qalGetError() != AL_NO_ERROR)
			break;
		srcCount++;
	}

	// All done. Print this for informational purposes
	Common::printf( "Allocated %d sources.\n", srcCount);
	alSourcesInitialised = true;
	return true;
}

/*
=================
S_AL_SrcShutdown
=================
*/
static void S_AL_SrcShutdown( )
{
	int i;
	src_t *curSource;

	if(!alSourcesInitialised)
		return;

	// Destroy all the sources
	for(i = 0; i < srcCount; i++)
	{
		curSource = &srcList[i];
		
		if(curSource->isLocked)
			Common::dPrintf( S_COLOR_YELLOW "WARNING: Source %d is locked\n", i);

		if(curSource->entity > 0)
			entityList[curSource->entity].srcAllocated = false;

		qalSourceStop(srcList[i].alSource);
		qalDeleteSources(1, &srcList[i].alSource);
	}

	memset(srcList, 0, sizeof(srcList));

	alSourcesInitialised = false;
}

/*
=================
S_AL_SrcSetup
=================
*/
static void S_AL_SrcSetup(srcHandle_t src, sfxHandle_t sfx, alSrcPriority_t priority,
		int entity, int channel, bool local)
{
	src_t *curSource;

	// Set up src struct
	curSource = &srcList[src];
	
	curSource->lastUsedTime = System::milliseconds();
	curSource->sfx = sfx;
	curSource->priority = priority;
	curSource->entity = entity;
	curSource->channel = channel;
	curSource->isPlaying = false;
	curSource->isLocked = false;
	curSource->isLooping = false;
	curSource->isTracking = false;
	curSource->isStream = false;
	curSource->curGain = s_alGain->asFloat() * s_volume->asFloat() * S_BusLevel( knownSfx[sfx].filename );
	curSource->scaleGain = curSource->curGain;
	curSource->local = local;
	curSource->distant = false;
	curSource->fade = 0.0f;
	lowPass.clear(curSource->alSource);

	// Set up OpenAL source
	if(sfx >= 0)
	{
        	// Mark the SFX as used, and grab the raw AL buffer
        	S_AL_BufferUse(sfx);
        	qalSourcei(curSource->alSource, AL_BUFFER, S_AL_BufferGet(sfx));
	}

	qalSourcef(curSource->alSource, AL_PITCH, 1.0f);
	qalSourcef(curSource->alSource, AL_MAX_GAIN, 1.0f);
	S_AL_Gain(curSource->alSource, curSource->curGain);
	qalSourcefv(curSource->alSource, AL_POSITION, vec3_origin);
	qalSourcefv(curSource->alSource, AL_VELOCITY, vec3_origin);
	qalSourcei(curSource->alSource, AL_LOOPING, AL_FALSE);
	qalSourcef(curSource->alSource, AL_REFERENCE_DISTANCE, s_alMinDistance->asFloat());

	if(local)
	{
		qalSourcei(curSource->alSource, AL_SOURCE_RELATIVE, AL_TRUE);
		qalSourcef(curSource->alSource, AL_ROLLOFF_FACTOR, 0.0f);
	}
	else
	{
		qalSourcei(curSource->alSource, AL_SOURCE_RELATIVE, AL_FALSE);
		qalSourcef(curSource->alSource, AL_ROLLOFF_FACTOR, s_alRolloff->asFloat());
	}
}

/*
=================
S_AL_SaveLoopPos
Remove given source as loop master if it is the master and hand off master status to another source in this case.
=================
*/

static void S_AL_SaveLoopPos(src_t *dest, ALuint alSource)
{
	int error;
	
	S_AL_ClearError(false);
	
	qalGetSourcef(alSource, AL_SEC_OFFSET, &dest->lastTimePos);
	if((error = qalGetError()) != AL_NO_ERROR)
	{
		// Old OpenAL implementations don't support AL_SEC_OFFSET

		if(error != AL_INVALID_ENUM)
		{
			Common::printf(S_COLOR_YELLOW "WARNING: Could not get time offset for alSource %d: %s\n",
				   alSource, S_AL_ErrorMsg(error));
		}
		
		dest->lastTimePos = -1;
	}
	else
		dest->lastSampleTime = System::milliseconds();
}

/*
=================
S_AL_NewLoopMaster
Remove given source as loop master if it is the master and hand off master status to another source in this case.
=================
*/

static void S_AL_NewLoopMaster(src_t *rmSource, bool iskilled)
{
	int index;
	src_t *curSource = nullptr;
	alSfx_t *curSfx;
	
	curSfx = &knownSfx[rmSource->sfx];

	if(rmSource->isPlaying)
		curSfx->loopActiveCnt--;
	if(iskilled)
		curSfx->loopCnt--;
	
	if(curSfx->loopCnt)
	{
		if(rmSource->priority == SRCPRI_ENTITY)
		{
			if(!iskilled && rmSource->isPlaying)
			{
				// only sync ambient loops...
				// It makes more sense to have sounds for weapons/projectiles unsynced
				S_AL_SaveLoopPos(rmSource, rmSource->alSource);
			}
		}
		else if(curSfx->masterLoopSrc != -1 &&
		        rmSource == &srcList[curSfx->masterLoopSrc])
		{
			int firstInactive = -1;

			// Only if rmSource was the master and if there are still playing loops for
			// this sound will we need to find a new master.
	
			if(iskilled || curSfx->loopActiveCnt)
			{
				for(index = 0; index < srcCount; index++)
				{
					curSource = &srcList[index];
	
					if(curSource->sfx == rmSource->sfx && curSource != rmSource &&
					   curSource->isActive && curSource->isLooping && curSource->priority == SRCPRI_AMBIENT)
					{
						if(curSource->isPlaying)
						{
							curSfx->masterLoopSrc = index;
							break;
						}
						else if(firstInactive < 0)
							firstInactive = index;
					}
				}
			}
		
			if(!curSfx->loopActiveCnt)
			{
				if(firstInactive < 0)
				{
					if(iskilled)
					{
						curSfx->masterLoopSrc = -1;
						return;
					}
					else
						curSource = rmSource;
				}
				else
					curSource = &srcList[firstInactive];

				if(rmSource->isPlaying)
				{
					// this was the last not stopped source, save last sample position + time
					S_AL_SaveLoopPos(curSource, rmSource->alSource);
				}
				else
				{
					// second case: all loops using this sound have stopped due to listener being of of range,
					// and now the inactive master gets deleted. Just move over the soundpos settings to the
					// new master.
					curSource->lastTimePos = rmSource->lastTimePos;
					curSource->lastSampleTime = rmSource->lastSampleTime;
				}
			}
		}
	}
	else
		curSfx->masterLoopSrc = -1;
}

/*
=================
S_AL_SrcKill
=================
*/
static void S_AL_SrcKill(srcHandle_t src)
{
	src_t *curSource = &srcList[src];
	
	// I'm not touching it. Unlock it first.
	if(curSource->isLocked)
		return;

	// Remove the entity association and loop master status
	if(curSource->isLooping)
	{
		curSource->isLooping = false;

		if(curSource->entity != -1)
		{
			sentity_t *curEnt = &entityList[curSource->entity];
			
			curEnt->srcAllocated = false;
			curEnt->srcIndex = -1;
			curEnt->loopAddedThisFrame = false;
			curEnt->startLoopingSound = false;
		}
		
		S_AL_NewLoopMaster(curSource, true);
	}

	// Stop it if it's playing
	if(curSource->isPlaying)
	{
		qalSourceStop(curSource->alSource);
		curSource->isPlaying = false;
	}

	// Detach any buffers
	qalSourcei(curSource->alSource, AL_BUFFER, 0);
	if(curSource->distant)
		S_AL_SetDistant(curSource, false);

	curSource->sfx = 0;
	curSource->lastUsedTime = 0;
	curSource->priority = static_cast<alSrcPriority_t>(0);
	curSource->entity = -1;
	curSource->channel = -1;
	if(curSource->isActive)
	{
		curSource->isActive = false;
		srcActiveCnt--;
	}
	curSource->isLocked = false;
	curSource->isTracking = false;
	curSource->local = false;
}

/*
=================
S_AL_SrcAlloc
=================
*/
// A loop may take the source of another loop that is this many times farther from the listener.
// The margin prevents two loops at similar distance from taking the source from each other all the time
static constexpr float loopTakeover = 1.5f;

// loopDistance: distance of a looping sound from the listener, negative for other sounds
static srcHandle_t S_AL_SrcAlloc( alSrcPriority_t priority, int entnum, int channel, float loopDistance = -1.0f )
{
	int i;
	int empty = -1;
	int weakest = -1;
	int weakest_time = System::milliseconds();
	int weakest_pri = 999;
	float weakest_gain = 1000.0;
	float weakest_dist = -1.0f;
	bool weakest_isplaying = true;
	int weakest_numloops = 0;
	src_t *curSource;

	for(i = 0; i < srcCount; i++)
	{
		curSource = &srcList[i];
		
		// If it's locked, we aren't even going to look at it
		if(curSource->isLocked)
			continue;

		// Is it empty or not?
		if(!curSource->isActive)
		{
			empty = i;
			break;
		}

		// the loop of the vehicle the listener sits in is never given up: it is the sound the player notices missing
		if(curSource->isLooping && curSource->local)
			continue;

		if(curSource->isPlaying)
		{
			const float dist = curSource->isLooping ? Distance(curSource->loopSpeakerPos, lastListenerOrigin) : 0.0f;
			const bool fartherLoop = loopDistance >= 0.0f && curSource->isLooping && curSource->priority == priority &&
				dist > loopDistance * loopTakeover;

			if(weakest_isplaying && (curSource->priority < priority || fartherLoop) &&
			   (curSource->priority < weakest_pri ||
			   (curSource->isLooping && curSource->priority == weakest_pri && dist > weakest_dist) ||
			   (!curSource->isLooping && (curSource->scaleGain < weakest_gain || curSource->lastUsedTime < weakest_time))))
			{
				// of several loops that could go, the farthest goes
				weakest_dist = dist;
				// If it has lower priority, is fainter or older, flag it as weak
				// the last two values are only compared if it's not a looping sound, because we want to prevent two
				// loops (loops are added EVERY frame) fighting for a slot
				weakest_pri = curSource->priority;
				weakest_time = curSource->lastUsedTime;
				weakest_gain = curSource->scaleGain;
				weakest = i;
			}
		}
		else
		{
			weakest_isplaying = false;
			
			if(weakest < 0 ||
			   knownSfx[curSource->sfx].loopCnt > weakest_numloops ||
			   curSource->priority < weakest_pri ||
			   curSource->lastUsedTime < weakest_time)
			{
				// Sources currently not playing of course have lowest priority
				// also try to always keep at least one loop master for every loop sound
				weakest_pri = curSource->priority;
				weakest_time = curSource->lastUsedTime;
				weakest_numloops = knownSfx[curSource->sfx].loopCnt;
				weakest = i;
			}
		}

		// The channel system is not actually adhered to by baseq3, and not
		// implemented in snd_dma.c, so while the following is strictly correct, it
		// causes incorrect behaviour versus defacto baseq3
#if 0
		// Is it an exact match, and not on channel 0?
		if((curSource->entity == entnum) && (curSource->channel == channel) && (channel != 0))
		{
			S_AL_SrcKill(i);
			return i;
		}
#endif
	}

	if(empty == -1)
		empty = weakest;
	
	if(empty >= 0)
	{
		if(srcList[empty].isActive && srcList[empty].isLooping && srcList[empty].isPlaying && srcList[empty].scaleGain > 0.0f)
			voiceStats.loopsStolen++;

		S_AL_SrcKill(empty);
		srcList[empty].isActive = true;
		srcActiveCnt++;
	}

	return empty;
}

/*
=================
S_AL_SrcFind

Finds an active source with matching entity and channel numbers
Returns -1 if there isn't one
=================
*/
#if 0
static srcHandle_t S_AL_SrcFind(int entnum, int channel)
{
	int i;
	for(i = 0; i < srcCount; i++)
	{
		if(!srcList[i].isActive)
			continue;
		if((srcList[i].entity == entnum) && (srcList[i].channel == channel))
			return i;
	}
	return -1;
}
#endif

/*
=================
S_AL_SrcLock

Locked sources will not be automatically reallocated or managed
=================
*/
static void S_AL_SrcLock(srcHandle_t src)
{
	srcList[src].isLocked = true;
}

/*
=================
S_AL_SrcUnlock

Once unlocked, the source may be reallocated again
=================
*/
static void S_AL_SrcUnlock(srcHandle_t src)
{
	srcList[src].isLocked = false;
}

/*
=================
S_AL_UpdateEntityPosition
=================
*/
static void S_AL_UpdateEntityPosition( int entityNum, const vec3_t origin )
{
	vec3_t sanOrigin;

	VectorCopy( origin, sanOrigin );
	S_AL_SanitiseVector( sanOrigin );
	if ( entityNum < 0 || entityNum >= MAX_GENTITIES )
		Common::error( ERR_DROP, "SoundSystem::updateEntityPosition: bad entitynum %i", entityNum );
	VectorCopy( sanOrigin, entityList[entityNum].origin );
}

/*
=================
S_AL_CheckInput
Check whether input values from mods are out of range.
Necessary for i.g. Western Quake3 mod which is buggy.
=================
*/
static bool S_AL_CheckInput(int entityNum, sfxHandle_t sfx)
{
	if (entityNum < 0 || entityNum >= MAX_GENTITIES)
		Common::error(ERR_DROP, "ERROR: S_AL_CheckInput: bad entitynum %i", entityNum);

	if (sfx < 0 || sfx >= numSfx)
	{
		Common::printf(S_COLOR_RED "ERROR: S_AL_CheckInput: handle %i out of range\n", sfx);
		return true;
	}

	return false;
}

/*
=================
S_AL_StartLocalSound

Play a local (non-spatialized) sound effect
=================
*/
static void S_AL_StartLocalSound(sfxHandle_t sfx, int channel)
{
	srcHandle_t src;
	
	if(S_AL_CheckInput(0, sfx))
		return;

	// Try to grab a source
	src = S_AL_SrcAlloc(SRCPRI_LOCAL, -1, channel);
	
	if(src == -1)
	{
		voiceStats.localDenied++;
		return;
	}

	// Set up the effect
	S_AL_SrcSetup(src, sfx, SRCPRI_LOCAL, -1, channel, true);

	// Start it playing
	srcList[src].isPlaying = true;
	qalSourcePlay(srcList[src].alSource);
}

/*
=================
S_AL_StartSound

Play a one-shot sound effect
=================
*/
static void S_AL_StartSound( vec3_t origin, int entnum, int entchannel, sfxHandle_t sfx )
{
	vec3_t sorigin;
	srcHandle_t src;
	src_t *curSource;

	if(origin)
	{
		if(S_AL_CheckInput(0, sfx))
			return;
		
		VectorCopy(origin, sorigin);
	}
	else
	{
		if(S_AL_CheckInput(entnum, sfx))
			return;

		if(S_AL_HearingThroughEntity(entnum))
		{
			S_AL_StartLocalSound(sfx, entchannel);
			return;
		}
		
		VectorCopy(entityList[entnum].origin, sorigin);
	}
	
	S_AL_SanitiseVector(sorigin);
	
	const bool distant = DistantSound::isDistant(origin, entnum);
	const float hearing = distant ? DistantSound::reach(sfx) : s_alMaxDistance->asFloat() + s_alGraceDistance->asFloat();
	if((srcActiveCnt > 2 * srcCount / 3) && (DistanceSquared(sorigin, lastListenerOrigin) >= hearing * hearing))
	{
		// two thirds of the sources are in use and this one is out of hearing: don't add it
		return;
	}

	// When its kind is at its limit, this sound only gets a source if it is nearer than the farthest playing sound
	// of that kind, which is then stopped
	const ShotKind kind = S_AL_ShotKind( sfx );
	const int limit = S_AL_ShotLimit( kind, srcCount );
	// the limit only applies when less than a quarter of the sources are free
	if( limit < srcCount && srcActiveCnt > srcCount * 3 / 4 )
	{
		int playing = 0, farthest = -1;
		float farthestDist = -1.0f;
		for( int i = 0; i < srcCount; i++ )
		{
			const src_t& other = srcList[i];
			if( !other.isActive || other.isLooping || other.local || other.isStream || other.priority != SRCPRI_ONESHOT || S_AL_ShotKind( other.sfx ) != kind )
				continue;
			playing++;
			const float dist = DistanceSquared( other.shotPos, lastListenerOrigin );
			if( dist > farthestDist )
			{
				farthestDist = dist;
				farthest = i;
			}
		}
		if( playing >= limit )
		{
			if( farthest < 0 || DistanceSquared( sorigin, lastListenerOrigin ) >= farthestDist )
			{
				voiceStats.shotsOverLimit++;
				return;
			}
			S_AL_SrcKill( farthest );
			voiceStats.shotsReplaced++;
		}
	}

	// Try to grab a source
	src = S_AL_SrcAlloc(SRCPRI_ONESHOT, entnum, entchannel);
	if(src == -1)
	{
		voiceStats.shotsDenied++;
		return;
	}

	S_AL_SrcSetup(src, sfx, SRCPRI_ONESHOT, entnum, entchannel, false);
	
	curSource = &srcList[src];
	VectorCopy( sorigin, curSource->shotPos );

	if(!origin)
		curSource->isTracking = true;
		
	qalSourcefv(curSource->alSource, AL_POSITION, sorigin );
	if(distant)
	{
		S_AL_SetDistant(curSource, true);
		S_AL_HearDistant(curSource, DistantSound::hear(sfx, sorigin), sorigin, 1.0f);
	}
	else
		S_AL_ScaleGain(curSource, sorigin);

	// Start it playing
	curSource->isPlaying = true;
	qalSourcePlay(curSource->alSource);
}

/*
=================
S_AL_ClearLoopingSounds
=================
*/
static void S_AL_ClearLoopingSounds( bool killall )
{
	int i;
	for(i = 0; i < srcCount; i++)
	{
		if((srcList[i].isLooping) && (srcList[i].entity != -1))
			entityList[srcList[i].entity].loopAddedThisFrame = false;
	}
}

/*
=================
S_AL_SrcLoop
=================
*/
static void S_AL_SrcLoop( alSrcPriority_t priority, sfxHandle_t sfx,
		const vec3_t origin, const vec3_t velocity, int entityNum, int layer = 0, float pitch = 1.0f, float volume = 1.0f )
{
	int				src;
	const int		slot = entityNum + layer * MAX_GENTITIES;
	sentity_t	*sent = &entityList[ slot ];
	src_t		*curSource;
	vec3_t		sorigin, svelocity;

	if(S_AL_CheckInput(entityNum, sfx))
		return;

	// Do we need to allocate a new source for this entity
	if( !sent->srcAllocated )
	{
		// Try to get a channel
		const float loopDistance = S_AL_HearingThroughEntity( entityNum ) ? 0.0f :
			Distance( origin ? origin : sent->origin, lastListenerOrigin );
		src = S_AL_SrcAlloc( priority, entityNum, -1, loopDistance );
		if( src == -1 )
		{
			Common::dPrintf( S_COLOR_YELLOW "WARNING: Failed to allocate source "
					"for loop sfx %d on entity %d\n", sfx, entityNum );
			voiceStats.loopsDenied++;
			return;
		}

		curSource = &srcList[src];

		sent->startLoopingSound = true;

		curSource->lastTimePos = -1.0;
		curSource->lastSampleTime = System::milliseconds();
	}
	else
	{
		src = sent->srcIndex;
		curSource = &srcList[src];
	}

	sent->srcAllocated = true;
	sent->srcIndex = src;

	sent->loopPriority = priority;
	sent->loopSfx = sfx;
	sent->loopPitch = pitch;
	sent->loopVolume = volume;

	// If this is not set then the looping sound is stopped.
	sent->loopAddedThisFrame = true;

	// UGH
	// These lines should be called via S_AL_SrcSetup, but we
	// can't call that yet as it buffers sfxes that may change
	// with subsequent calls to S_AL_SrcLoop
	curSource->entity = slot;
	curSource->isLooping = true;

	if( S_AL_HearingThroughEntity( entityNum ) )
	{
		curSource->local = true;

		VectorClear(sorigin);

		qalSourcefv(curSource->alSource, AL_POSITION, sorigin);
		qalSourcefv(curSource->alSource, AL_VELOCITY, vec3_origin);
	}
	else
	{
		curSource->local = false;

		if(origin)
			VectorCopy(origin, sorigin);
		else
			VectorCopy(sent->origin, sorigin);

		S_AL_SanitiseVector(sorigin);
		
		VectorCopy(sorigin, curSource->loopSpeakerPos);
		
		if(velocity)
		{
			VectorCopy(velocity, svelocity);
			S_AL_SanitiseVector(svelocity);
		}
		else
			VectorClear(svelocity);

		qalSourcefv(curSource->alSource, AL_POSITION, (ALfloat *) sorigin);
		qalSourcefv(curSource->alSource, AL_VELOCITY, (ALfloat *) svelocity);
	}
}

/*
=================
S_AL_AddLoopingSound
=================
*/
static void S_AL_AddLoopingSound(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx)
{
	S_AL_SrcLoop(SRCPRI_ENTITY, sfx, origin, velocity, entityNum);
}

static void S_AL_AddLoopLayer(int entityNum, int layer, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx, float pitch, float volume)
{
	S_AL_SrcLoop(SRCPRI_ENTITY, sfx, origin, velocity, entityNum, layer, pitch, volume);
}

/*
=================
S_AL_AddRealLoopingSound
=================
*/
static void S_AL_AddRealLoopingSound(int entityNum, const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx)
{
	S_AL_SrcLoop(SRCPRI_AMBIENT, sfx, origin, velocity, entityNum);
}

/*
=================
S_AL_StopLoopingSound
=================
*/
static void S_AL_StopLoopingSound(int entityNum )
{
	for(int slot = entityNum; slot < MAX_GENTITIES * SoundSystem::maxLoopLayers; slot += MAX_GENTITIES)
	{
		if(entityList[slot].srcAllocated)
			S_AL_SrcKill(entityList[slot].srcIndex);
	}
}

/*
=================
S_AL_SrcUpdate

Update state (move things around, manage sources, and so on)
=================
*/
static void S_AL_SrcUpdate( )
{
	int i;
	int entityNum;
	ALint state;
	src_t *curSource;
	static int lastUpdate = 0;
	const float frameTime = (cls.realtime - lastUpdate) * 0.001f;
	lastUpdate = cls.realtime;
	
	for(i = 0; i < srcCount; i++)
	{
		entityNum = srcList[i].entity;
		curSource = &srcList[i];

		if(curSource->isLocked)
			continue;

		if(!curSource->isActive)
			continue;

		// Update source parameters
		if((s_alGain->modified()) || (s_volume->modified()) || S_BusModified())
			curSource->curGain = s_alGain->asFloat() * s_volume->asFloat() * S_BusLevel( knownSfx[curSource->sfx].filename );
		if((s_alRolloff->modified()) && (!curSource->local) && (!curSource->distant))
			qalSourcef(curSource->alSource, AL_ROLLOFF_FACTOR, s_alRolloff->asFloat());
		if(s_alMinDistance->modified())
			qalSourcef(curSource->alSource, AL_REFERENCE_DISTANCE, s_alMinDistance->asFloat());

		if(curSource->isLooping)
		{
			sentity_t *sent = &entityList[ entityNum ];

			// If a looping effect hasn't been touched this frame, pause or kill it
			if(sent->loopAddedThisFrame)
			{
				alSfx_t *curSfx;
			
				// The sound has changed without an intervening removal
				if(curSource->isActive && !sent->startLoopingSound &&
						curSource->sfx != sent->loopSfx)
				{
					S_AL_NewLoopMaster(curSource, true);

					curSource->isPlaying = false;
					qalSourceStop(curSource->alSource);
					qalSourcei(curSource->alSource, AL_BUFFER, 0);
					sent->startLoopingSound = true;
				}

				// The sound hasn't been started yet
				if(sent->startLoopingSound)
				{
					S_AL_SrcSetup(i, sent->loopSfx, sent->loopPriority,
							entityNum, -1, curSource->local);
					curSource->isLooping = true;
					
					knownSfx[curSource->sfx].loopCnt++;
					sent->startLoopingSound = false;
				}
				
				curSfx = &knownSfx[curSource->sfx];

				curSource->curGain = s_alGain->asFloat() * s_volume->asFloat() * S_BusLevel( curSfx->filename ) * sent->loopVolume;
				// can be louder than the file
				qalSourcef(curSource->alSource, AL_MAX_GAIN, std::max(1.0f, sent->loopVolume));
				S_AL_UpdateLoopLevel(curSource, frameTime);
				if(!curSource->scaleGain)
				{
					if(curSource->isPlaying)
					{
						// Sound is mute, stop playback until we are in range again
						S_AL_NewLoopMaster(curSource, false);
						qalSourceStop(curSource->alSource);
						curSource->isPlaying = false;
					}
					else if(!curSfx->loopActiveCnt && curSfx->masterLoopSrc < 0)
						curSfx->masterLoopSrc = i;
					
					continue;
				}

				if(!curSource->isPlaying)
				{
					qalSourcei(curSource->alSource, AL_LOOPING, AL_TRUE);
					curSource->isPlaying = true;
					qalSourcePlay(curSource->alSource);

					if(curSource->priority == SRCPRI_AMBIENT)
					{
						// If there are other ambient looping sources with the same sound,
						// make sure the sound of these sources are in sync.

						if(curSfx->loopActiveCnt)
						{
							int offset, error;
						
							// we already have a master loop playing, get buffer position.
							S_AL_ClearError(false);
							qalGetSourcei(srcList[curSfx->masterLoopSrc].alSource, AL_SAMPLE_OFFSET, &offset);
							if((error = qalGetError()) != AL_NO_ERROR)
							{
								if(error != AL_INVALID_ENUM)
								{
									Common::printf(S_COLOR_YELLOW "WARNING: Cannot get sample offset from source %d: "
										   "%s\n", i, S_AL_ErrorMsg(error));
								}
							}
							else
								qalSourcei(curSource->alSource, AL_SAMPLE_OFFSET, offset);
						}
						else if(curSfx->loopCnt && curSfx->masterLoopSrc >= 0)
						{
							float secofs;
						
							src_t *master = &srcList[curSfx->masterLoopSrc];
							// This loop sound used to be played, but all sources are stopped. Use last sample position/time
							// to calculate offset so the player thinks the sources continued playing while they were inaudible.
						
							if(master->lastTimePos >= 0)
							{
								secofs = master->lastTimePos + (System::milliseconds() - master->lastSampleTime) / 1000.0f;
								secofs = fmodf(secofs, static_cast<float>(curSfx->info.samples) / curSfx->info.rate);
						
								qalSourcef(curSource->alSource, AL_SEC_OFFSET, secofs);
							}

							// I be the master now
							curSfx->masterLoopSrc = i;
						}
						else
							curSfx->masterLoopSrc = i;
					}
					else if(curSource->lastTimePos >= 0)
					{
						float secofs;
						
						// For unsynced loops (SRCPRI_ENTITY) just carry on playing as if the sound was never stopped
						
						secofs = curSource->lastTimePos + (System::milliseconds() - curSource->lastSampleTime) / 1000.0f;
						secofs = fmodf(secofs, static_cast<float>(curSfx->info.samples) / curSfx->info.rate);
						qalSourcef(curSource->alSource, AL_SEC_OFFSET, secofs);
					}
						
					curSfx->loopActiveCnt++;
				}

				// Update locality
				if(curSource->local)
				{
					qalSourcei(curSource->alSource, AL_SOURCE_RELATIVE, AL_TRUE);
					qalSourcef(curSource->alSource, AL_ROLLOFF_FACTOR, 0.0f);
				}
				else
				{
					qalSourcei(curSource->alSource, AL_SOURCE_RELATIVE, AL_FALSE);
					qalSourcef(curSource->alSource, AL_ROLLOFF_FACTOR, curSource->distant ? 0.0f : s_alRolloff->asFloat());
				}
				
			}
			else if(curSource->priority == SRCPRI_AMBIENT)
			{
				if(curSource->isPlaying)
				{
					S_AL_NewLoopMaster(curSource, false);
					qalSourceStop(curSource->alSource);
					curSource->isPlaying = false;
				}
			}
			else if(!S_AL_FadeOutLoop(curSource, frameTime))
				S_AL_SrcKill(i);

			continue;
		}

		if(!curSource->isStream)
		{
        		// Check if it's done, and flag it
	        	qalGetSourcei(curSource->alSource, AL_SOURCE_STATE, &state);
	        	if(state == AL_STOPPED)
        		{
	        		curSource->isPlaying = false;
		        	S_AL_SrcKill(i);
		        	continue;
        		}
                }

		if(curSource->distant)
		{
			const float *place = curSource->isTracking ? entityList[entityNum].origin : curSource->shotPos;
			S_AL_HearDistant(curSource, DistantSound::hear(curSource->sfx, place), place, 1.0f);
			continue;
		}

		// Query relativity of source, don't move if it's true
		qalGetSourcei(curSource->alSource, AL_SOURCE_RELATIVE, &state);

		// See if it needs to be moved
		if(curSource->isTracking && !state)
		{
			qalSourcefv(curSource->alSource, AL_POSITION, entityList[entityNum].origin);
 			S_AL_ScaleGain(curSource, entityList[entityNum].origin);
		}
	}
}

/*
=================
S_AL_SrcShutup
=================
*/
static void S_AL_SrcShutup( )
{
	int i;
	for(i = 0; i < srcCount; i++)
		S_AL_SrcKill(i);
}

/*
=================
S_AL_SrcGet
=================
*/
static ALuint S_AL_SrcGet(srcHandle_t src)
{
	return srcList[src].alSource;
}


//===========================================================================

// Q3A cinematics use up to 12 buffers at once
constexpr int MAX_STREAM_BUFFERS = 20;

static srcHandle_t streamSourceHandles[MAX_RAW_STREAMS];
static bool streamPlaying[MAX_RAW_STREAMS];
static ALuint streamSources[MAX_RAW_STREAMS];
static ALuint streamBuffers[MAX_RAW_STREAMS][MAX_STREAM_BUFFERS];
static int streamNumBuffers[MAX_RAW_STREAMS];
static int streamBufIndex[MAX_RAW_STREAMS];

/*
=================
S_AL_AllocateStreamChannel
=================
*/
static void S_AL_AllocateStreamChannel(int stream, int entityNum)
{
        srcHandle_t cursrc;
        ALuint alsrc;
        
	if ((stream < 0) || (stream >= MAX_RAW_STREAMS))
		return;

        if(entityNum >= 0)
        {
                // This is a stream that tracks an entity
        	// Allocate a streamSource at normal priority
        	cursrc = S_AL_SrcAlloc(SRCPRI_ENTITY, entityNum, 0);
        	if(cursrc < 0)
	        	return;

        	S_AL_SrcSetup(cursrc, -1, SRCPRI_ENTITY, entityNum, 0, false);
        	alsrc = S_AL_SrcGet(cursrc);
        	srcList[cursrc].isTracking = true;
        	srcList[cursrc].isStream = true;
        }
        else
        {
                // Unspatialized stream source

        	// Allocate a streamSource at high priority
        	cursrc = S_AL_SrcAlloc(SRCPRI_STREAM, -2, 0);
        	if(cursrc < 0)
	        	return;

        	alsrc = S_AL_SrcGet(cursrc);

        	// Lock the streamSource so nobody else can use it, and get the raw streamSource
        	S_AL_SrcLock(cursrc);
        
        	// make sure that after unmuting the S_AL_Gain in SoundSystem::update() does not turn
        	// volume up prematurely for this source
        	srcList[cursrc].scaleGain = 0.0f;

        	// Set some streamSource parameters
        	qalSourcei (alsrc, AL_BUFFER,          0            );
        	qalSourcei (alsrc, AL_LOOPING,         AL_FALSE     );
        	qalSource3f(alsrc, AL_POSITION,        0.0, 0.0, 0.0);
        	qalSource3f(alsrc, AL_VELOCITY,        0.0, 0.0, 0.0);
        	qalSource3f(alsrc, AL_DIRECTION,       0.0, 0.0, 0.0);
        	qalSourcef (alsrc, AL_ROLLOFF_FACTOR,  0.0          );
        	qalSourcei (alsrc, AL_SOURCE_RELATIVE, AL_TRUE      );
        }

        streamSourceHandles[stream] = cursrc;
       	streamSources[stream] = alsrc;

	streamNumBuffers[stream] = 0;
	streamBufIndex[stream] = 0;
}

/*
=================
S_AL_FreeStreamChannel
=================
*/
static void S_AL_FreeStreamChannel( int stream )
{
	if ((stream < 0) || (stream >= MAX_RAW_STREAMS))
		return;

	// Detach any buffers
	qalSourcei(streamSources[stream], AL_BUFFER, 0);

	// Delete the buffers
	if (streamNumBuffers[stream] > 0) {
		qalDeleteBuffers(streamNumBuffers[stream], streamBuffers[stream]);
		streamNumBuffers[stream] = 0;
	}

	// Release the output streamSource
	S_AL_SrcUnlock(streamSourceHandles[stream]);
	S_AL_SrcKill(streamSourceHandles[stream]);
	streamSources[stream] = 0;
	streamSourceHandles[stream] = -1;
}

/*
=================
S_AL_RawSamples
=================
*/
static void S_AL_RawSamples(int stream, int samples, int rate, int width, int channels, const byte *data, float volume, int entityNum)
{
	int numBuffers;
	ALuint buffer;
	ALuint format;

	if ((stream < 0) || (stream >= MAX_RAW_STREAMS))
		return;

	format = S_AL_Format( width, channels );

	// Create the streamSource if necessary
	if(streamSourceHandles[stream] == -1)
	{
		S_AL_AllocateStreamChannel(stream, entityNum);
	
		// Failed?
		if(streamSourceHandles[stream] == -1)
		{
			Common::printf( S_COLOR_RED "ERROR: Can't allocate streaming streamSource\n");
			return;
		}
	}

	qalGetSourcei(streamSources[stream], AL_BUFFERS_QUEUED, &numBuffers);

	if (numBuffers == MAX_STREAM_BUFFERS)
	{
		Common::dPrintf(S_COLOR_RED"WARNING: Steam dropping raw samples, reached MAX_STREAM_BUFFERS\n");
		return;
	}

	// Allocate a new AL buffer if needed
	if (numBuffers == streamNumBuffers[stream])
	{
		ALuint oldBuffers[MAX_STREAM_BUFFERS];
		int	i;

		if (!S_AL_GenBuffers(1, &buffer, "stream"))
			return;

		Com_Memcpy(oldBuffers, &streamBuffers[stream], sizeof (oldBuffers));

		// Reorder buffer array in order of oldest to newest
		for ( i = 0; i < streamNumBuffers[stream]; ++i )
			streamBuffers[stream][i] = oldBuffers[(streamBufIndex[stream] + i) % streamNumBuffers[stream]];

		// Add the new buffer to end
		streamBuffers[stream][streamNumBuffers[stream]] = buffer;
		streamBufIndex[stream] = streamNumBuffers[stream];
		streamNumBuffers[stream]++;
	}

	// Select next buffer in loop
	buffer = streamBuffers[stream][ streamBufIndex[stream] ];
	streamBufIndex[stream] = (streamBufIndex[stream] + 1) % streamNumBuffers[stream];

	// Fill buffer
	qalBufferData(buffer, format, const_cast<ALvoid *>(static_cast<const ALvoid *>(data)), (samples * width * channels), rate);

	// Shove the data onto the streamSource
	qalSourceQueueBuffers(streamSources[stream], 1, &buffer);

	if(entityNum < 0)
	{
        	// Volume
        	S_AL_Gain (streamSources[stream], volume * s_volume->asFloat() * s_alGain->asFloat());
        }

	// Start stream
	if(!streamPlaying[stream])
	{
		qalSourcePlay( streamSources[stream] );
		streamPlaying[stream] = true;
	}
}

/*
=================
S_AL_StreamUpdate
=================
*/
static void S_AL_StreamUpdate( int stream )
{
	int		numBuffers;
	ALint	state;

	if ((stream < 0) || (stream >= MAX_RAW_STREAMS))
		return;

	if(streamSourceHandles[stream] == -1)
		return;

	// Un-queue any buffers
	qalGetSourcei( streamSources[stream], AL_BUFFERS_PROCESSED, &numBuffers );
	while( numBuffers-- )
	{
		ALuint buffer;
		qalSourceUnqueueBuffers(streamSources[stream], 1, &buffer);
	}

	// Start the streamSource playing if necessary
	qalGetSourcei( streamSources[stream], AL_BUFFERS_QUEUED, &numBuffers );

	qalGetSourcei(streamSources[stream], AL_SOURCE_STATE, &state);
	if(state == AL_STOPPED)
	{
		streamPlaying[stream] = false;

		// If there are no buffers queued up, release the streamSource
		if( !numBuffers )
			S_AL_FreeStreamChannel( stream );
	}

	if( !streamPlaying[stream] && numBuffers )
	{
		qalSourcePlay( streamSources[stream] );
		streamPlaying[stream] = true;
	}
}

/*
=================
S_AL_StreamDie
=================
*/
static void S_AL_StreamDie( int stream )
{
	if ((stream < 0) || (stream >= MAX_RAW_STREAMS))
		return;

	if(streamSourceHandles[stream] == -1)
		return;

	streamPlaying[stream] = false;
	qalSourceStop(streamSources[stream]);

	S_AL_FreeStreamChannel(stream);
}


//===========================================================================


constexpr int NUM_MUSIC_BUFFERS = 4;
constexpr int MUSIC_BUFFER_SIZE = 4096;

static bool musicPlaying = false;
static srcHandle_t musicSourceHandle = -1;
static ALuint musicSource;
static ALuint musicBuffers[NUM_MUSIC_BUFFERS];

static SoundStream *mus_stream;
static SoundStream *intro_stream;
static char s_backgroundLoop[MAX_QPATH];

static byte decode_buffer[MUSIC_BUFFER_SIZE];

/*
=================
S_AL_MusicSourceGet
=================
*/
static void S_AL_MusicSourceGet( )
{
	// Allocate a musicSource at high priority
	musicSourceHandle = S_AL_SrcAlloc(SRCPRI_STREAM, -2, 0);
	if(musicSourceHandle == -1)
		return;

	// Lock the musicSource so nobody else can use it, and get the raw musicSource
	S_AL_SrcLock(musicSourceHandle);
	musicSource = S_AL_SrcGet(musicSourceHandle);

	// make sure that after unmuting the S_AL_Gain in SoundSystem::update() does not turn
	// volume up prematurely for this source
	srcList[musicSourceHandle].scaleGain = 0.0f;

	// Set some musicSource parameters
	qalSource3f(musicSource, AL_POSITION,        0.0, 0.0, 0.0);
	qalSource3f(musicSource, AL_VELOCITY,        0.0, 0.0, 0.0);
	qalSource3f(musicSource, AL_DIRECTION,       0.0, 0.0, 0.0);
	qalSourcef (musicSource, AL_ROLLOFF_FACTOR,  0.0          );
	qalSourcei (musicSource, AL_SOURCE_RELATIVE, AL_TRUE      );
}

/*
=================
S_AL_MusicSourceFree
=================
*/
static void S_AL_MusicSourceFree( )
{
	// Release the output musicSource
	S_AL_SrcUnlock(musicSourceHandle);
	S_AL_SrcKill(musicSourceHandle);
	musicSource = 0;
	musicSourceHandle = -1;
}

/*
=================
S_AL_CloseMusicFiles
=================
*/
static void S_AL_CloseMusicFiles()
{
	if(intro_stream)
	{
		intro_stream->closeStream();
		intro_stream = nullptr;
	}
	
	if(mus_stream)
	{
		mus_stream->closeStream();
		mus_stream = nullptr;
	}
}

/*
=================
S_AL_StopBackgroundTrack
=================
*/
static void S_AL_StopBackgroundTrack( )
{
	if(!musicPlaying)
		return;

	// Stop playing
	qalSourceStop(musicSource);

	// Detach any buffers
	qalSourcei(musicSource, AL_BUFFER, 0);

	// Delete the buffers
	qalDeleteBuffers(NUM_MUSIC_BUFFERS, musicBuffers);

	// Free the musicSource
	S_AL_MusicSourceFree();

	// Unload the stream
	S_AL_CloseMusicFiles();

	musicPlaying = false;
}

/*
=================
S_AL_MusicProcess
=================
*/
static void S_AL_MusicProcess(ALuint b)
{
	ALenum error;
	int l;
	ALuint format;
	SoundStream *curstream;

	S_AL_ClearError( false );

	if(intro_stream)
		curstream = intro_stream;
	else
		curstream = mus_stream;

	if(!curstream)
		return;

	l = curstream->readStream( MUSIC_BUFFER_SIZE, decode_buffer );

	// Run out data to read, start at the beginning again
	if(l == 0)
	{
		curstream->closeStream();

		// the intro stream just finished playing so we don't need to reopen
		// the music stream.
		if(intro_stream)
			intro_stream = nullptr;
		else
			mus_stream = S_CodecOpenStream(s_backgroundLoop);
		
		curstream = mus_stream;

		if(!curstream)
		{
			S_AL_StopBackgroundTrack();
			return;
		}

		l = curstream->readStream( MUSIC_BUFFER_SIZE, decode_buffer );
	}

	format = S_AL_Format(curstream->info.width, curstream->info.channels);

	if( l == 0 )
	{
		// We have no data to buffer, so buffer silence
		byte dummyData[ 2 ] = { 0 };

		qalBufferData( b, AL_FORMAT_MONO16, (void *)dummyData, 2, 22050 );
	}
	else
		qalBufferData(b, format, decode_buffer, l, curstream->info.rate);

	if( ( error = qalGetError( ) ) != AL_NO_ERROR )
	{
		S_AL_StopBackgroundTrack( );
		Common::printf( S_COLOR_RED "ERROR: while buffering data for music stream - %s\n",
				S_AL_ErrorMsg( error ) );
		return;
	}
}

/*
=================
S_AL_StartBackgroundTrack
=================
*/
static void S_AL_StartBackgroundTrack( const char *intro, const char *loop )
{
	int i;
	bool issame;

	// Stop any existing music that might be playing
	S_AL_StopBackgroundTrack();

	if((!intro || !*intro) && (!loop || !*loop))
		return;

	// Allocate a musicSource
	S_AL_MusicSourceGet();
	if(musicSourceHandle == -1)
		return;

	if (!loop || !*loop)
	{
		loop = intro;
		issame = true;
	}
	else if(intro && *intro && !strcmp(intro, loop))
		issame = true;
	else
		issame = false;

	// Copy the loop over
	Q_strncpyz( s_backgroundLoop, loop, sizeof( s_backgroundLoop ) );

	if(!issame)
	{
		// Open the intro and don't mind whether it succeeds.
		// The important part is the loop.
		intro_stream = S_CodecOpenStream(intro);
	}
	else
		intro_stream = nullptr;

	mus_stream = S_CodecOpenStream(s_backgroundLoop);
	if(!mus_stream)
	{
		S_AL_CloseMusicFiles();
		S_AL_MusicSourceFree();
		return;
	}

	// Generate the musicBuffers
	if (!S_AL_GenBuffers(NUM_MUSIC_BUFFERS, musicBuffers, "music"))
		return;
	
	// Queue the musicBuffers up
	for(i = 0; i < NUM_MUSIC_BUFFERS; i++)
	{
		S_AL_MusicProcess(musicBuffers[i]);
	}

	qalSourceQueueBuffers(musicSource, NUM_MUSIC_BUFFERS, musicBuffers);

	// Set the initial gain property
	S_AL_Gain(musicSource, s_alGain->asFloat() * s_musicVolume->asFloat());
	
	// Start playing
	qalSourcePlay(musicSource);

	musicPlaying = true;
}

/*
=================
S_AL_MusicUpdate
=================
*/
static void S_AL_MusicUpdate( )
{
	int		numBuffers;
	ALint	state;

	if(!musicPlaying)
		return;

	qalGetSourcei( musicSource, AL_BUFFERS_PROCESSED, &numBuffers );
	while( numBuffers-- )
	{
		ALuint b;
		qalSourceUnqueueBuffers(musicSource, 1, &b);
		S_AL_MusicProcess(b);
		qalSourceQueueBuffers(musicSource, 1, &b);
	}

	// Hitches can cause OpenAL to be starved of buffers when streaming.
	// If this happens, it will stop playback. This restarts the source if
	// it is no longer playing, and if there are buffers available
	qalGetSourcei( musicSource, AL_SOURCE_STATE, &state );
	qalGetSourcei( musicSource, AL_BUFFERS_QUEUED, &numBuffers );
	if( state == AL_STOPPED && numBuffers )
	{
		Common::dPrintf( S_COLOR_YELLOW "Restarted OpenAL music\n" );
		qalSourcePlay(musicSource);
	}

	// Set the gain property
	S_AL_Gain(musicSource, s_alGain->asFloat() * s_musicVolume->asFloat());
}


//===========================================================================


// Local state variables
static ALCdevice *alDevice;
static ALCcontext *alContext;

#ifdef USE_VOIP
static ALCdevice *alCaptureDevice;
static cvar_t *s_alCapture;
#endif

#if defined(_WIN64)
#define ALDRIVER_DEFAULT "OpenAL64.dll"
#elif defined(_WIN32)
#define ALDRIVER_DEFAULT "OpenAL32.dll"
#elif defined(__APPLE__)
// OpenAL Soft, which comes with the game next to its executable. Apple's own library is the fallback (it has 64
// sources and no 3D headphone or surround rendering)
#define ALDRIVER_DEFAULT "libopenal.1.dylib"
#define ALDRIVER_SYSTEM "/System/Library/Frameworks/OpenAL.framework/OpenAL"
#elif defined(__OpenBSD__)
#define ALDRIVER_DEFAULT "libopenal.so"
#else
#define ALDRIVER_DEFAULT "libopenal.so.1"
#endif

/*
=================
S_AL_StopAllSounds
=================
*/
static void S_AL_StopAllSounds( )
{
	int i;
	S_AL_SrcShutup();
	S_AL_StopBackgroundTrack();
	for (i = 0; i < MAX_RAW_STREAMS; i++)
		S_AL_StreamDie(i);
}

/*
=================
S_AL_Respatialize
=================
*/
static void S_AL_Respatialize( int entityNum, const vec3_t origin, vec3_t axis[3], int inwater )
{
	float		orientation[6];
	vec3_t	sorigin;

	VectorCopy( origin, sorigin );
	S_AL_SanitiseVector( sorigin );

	S_AL_SanitiseVector( axis[ 0 ] );
	S_AL_SanitiseVector( axis[ 1 ] );
	S_AL_SanitiseVector( axis[ 2 ] );

	orientation[0] = axis[0][0]; orientation[1] = axis[0][1]; orientation[2] = axis[0][2];
	orientation[3] = axis[2][0]; orientation[4] = axis[2][1]; orientation[5] = axis[2][2];

	lastListenerNumber = entityNum;
	VectorCopy( sorigin, lastListenerOrigin );

	// Set OpenAL listener paramaters
	qalListenerfv(AL_POSITION, (ALfloat *)sorigin);
	qalListenerfv(AL_VELOCITY, vec3_origin);
	qalListenerfv(AL_ORIENTATION, orientation);
}

/*
=================
S_AL_Update
=================
*/
static void S_AL_Update( )
{
	int i;

	if(s_alVoiceStats->asInt() && System::milliseconds() - voiceStats.lastReport >= 1000)
	{
		Common::printf( "AL voices: %d of %d sources in use, loops denied %d, audible loops stolen %d, shots denied %d, over their kind's share %d, replaced by nearer %d, own sounds denied %d\n",
			srcActiveCnt, srcCount, voiceStats.loopsDenied, voiceStats.loopsStolen, voiceStats.shotsDenied, voiceStats.shotsOverLimit, voiceStats.shotsReplaced, voiceStats.localDenied );
		// the loop of the entity the listener sits in: the sound a player notices missing first
		const src_t *own = nullptr;
		for(i = 0; i < srcCount; i++)
		{
			if(srcList[i].isActive && srcList[i].isLooping && srcList[i].entity == lastListenerNumber)
				own = &srcList[i];
		}
		if(own)
			Common::printf( "AL own loop: sfx %d playing %d gain %.2f at %.0f units\n", own->sfx, own->isPlaying, own->scaleGain,
				Distance( own->loopSpeakerPos, lastListenerOrigin ) );
		else
			Common::printf( "AL own loop: none\n" );
		voiceStats = {};
		voiceStats.lastReport = System::milliseconds();
	}

	if(s_muted->modified())
	{
		// muted state changed. Let S_AL_Gain turn up all sources again.
		for(i = 0; i < srcCount; i++)
		{
			if(srcList[i].isActive)
				S_AL_Gain(srcList[i].alSource, srcList[i].scaleGain);
		}
		
		s_muted->setModified( false );
	}

	// Update SFX channels
	S_AL_SrcUpdate();

	// Update streams
	for (i = 0; i < MAX_RAW_STREAMS; i++)
		S_AL_StreamUpdate(i);
	S_AL_MusicUpdate();

	// Doppler
	if(s_doppler->modified())
	{
		s_alDopplerFactor->setModified( true );
		s_doppler->setModified( false );
	}

	// Doppler parameters
	if(s_alDopplerFactor->modified())
	{
		if(s_doppler->asInt())
			qalDopplerFactor(s_alDopplerFactor->asFloat());
		else
			qalDopplerFactor(0.0f);
		s_alDopplerFactor->setModified( false );
	}
	if(s_alDopplerSpeed->modified())
	{
		qalSpeedOfSound(s_alDopplerSpeed->asFloat());
		s_alDopplerSpeed->setModified( false );
	}

	// Clear the modified flags on the other cvars
	s_alGain->setModified( false );
	s_volume->setModified( false );
	S_BusClearModified();
	s_musicVolume->setModified( false );
	s_alMinDistance->setModified( false );
	s_alRolloff->setModified( false );
}

/*
=================
S_AL_DisableSounds
=================
*/
static void S_AL_DisableSounds( )
{
	S_AL_StopAllSounds();
}

/*
=================
S_AL_BeginRegistration
=================
*/
static void S_AL_BeginRegistration( )
{
	if(!numSfx)
		S_AL_BufferInit();
}

/*
=================
S_AL_ClearSoundBuffer
=================
*/
static void S_AL_ClearSoundBuffer( )
{
}

/*
=================
S_AL_SoundList
=================
*/
static void S_AL_SoundList( )
{
	int		i;
	alSfx_t	*sfx;
	int		size, total;

	total = 0;
	for (sfx=knownSfx, i=0 ; i<numSfx ; i++, sfx++) {
		size = sfx->info.samples;
		total += size;
		Common::printf("%6i : %s[%s]\n", size,
				sfx->filename, sfx->inMemory ? "resident " : "paged out");
	}
	Common::printf ("Total resident: %i\n", total);
}

#ifdef USE_VOIP
// The microphone is opened when the game starts, so the system asks for permission then and not in the
// middle of a game. The system remembers the answer for a given build of the program.
static bool alCaptureDeferred = false;
static char alCaptureDeviceName[256] = "";

static void S_AL_OpenCapture( )
{
	alCaptureDeferred = false;
	const char *inputdevice = alCaptureDeviceName[0] ? alCaptureDeviceName : nullptr;
	alCaptureDevice = qalcCaptureOpenDevice(inputdevice, 48000, AL_FORMAT_MONO16, VOIP_MAX_PACKET_SAMPLES*4);
	if( !alCaptureDevice && inputdevice )
	{
		Common::printf( "Failed to open OpenAL Input device '%s', trying default.\n", inputdevice );
		alCaptureDevice = qalcCaptureOpenDevice(nullptr, 48000, AL_FORMAT_MONO16, VOIP_MAX_PACKET_SAMPLES*4);
	}
	Common::printf( "OpenAL capture device %s.\n",
		    (alCaptureDevice == nullptr) ? "failed to open" : "opened");
}

static void S_AL_StartCapture( )
{
	if (alCaptureDevice == nullptr && alCaptureDeferred)
		S_AL_OpenCapture();
	if (alCaptureDevice != nullptr)
		qalcCaptureStart(alCaptureDevice);
}

static int S_AL_AvailableCaptureSamples( )
{
	int retval = 0;
	if (alCaptureDevice != nullptr)
	{
		ALint samples = 0;
		qalcGetIntegerv(alCaptureDevice, ALC_CAPTURE_SAMPLES, sizeof (samples), &samples);
		retval = static_cast<int>(samples);
	}
	return retval;
}

static void S_AL_Capture( int samples, byte *data )
{
	if (alCaptureDevice != nullptr)
		qalcCaptureSamples(alCaptureDevice, data, samples);
}

static void S_AL_StopCapture( )
{
	if (alCaptureDevice != nullptr)
		qalcCaptureStop(alCaptureDevice);
}

static void S_AL_MasterGain( float gain )
{
	qalListenerf(AL_GAIN, gain);
}
#endif


/*
=================
S_AL_SoundInfo
=================
*/
static void S_AL_SoundInfo()
{
	Common::printf( "OpenAL info:\n" );
	Common::printf( "  Vendor:         %s\n", qalGetString( AL_VENDOR ) );
	Common::printf( "  Version:        %s\n", qalGetString( AL_VERSION ) );
	Common::printf( "  Renderer:       %s\n", qalGetString( AL_RENDERER ) );
	Common::printf( "  AL Extensions:  %s\n", qalGetString( AL_EXTENSIONS ) );
	Common::printf( "  ALC Extensions: %s\n", qalcGetString( alDevice, ALC_EXTENSIONS ) );

	if(enumeration_all_ext)
		Common::printf("  Device:         %s\n", qalcGetString(alDevice, ALC_ALL_DEVICES_SPECIFIER));
	else if(enumeration_ext)
		Common::printf("  Device:         %s\n", qalcGetString(alDevice, ALC_DEVICE_SPECIFIER));

	if(enumeration_all_ext || enumeration_ext)
		Common::printf("  Available Devices:\n%s", s_alAvailableDevices->asString());

#ifdef USE_VOIP
	if(capture_ext)
	{
		Common::printf("  Input Device:   %s\n", qalcGetString(alCaptureDevice, ALC_CAPTURE_DEVICE_SPECIFIER));
		Common::printf("  Available Input Devices:\n%s", s_alAvailableInputDevices->asString());
	}
#endif
}



/*
=================
S_AL_Shutdown
=================
*/
static void S_AL_Shutdown( )
{
	// Shut down everything
	int i;
	for (i = 0; i < MAX_RAW_STREAMS; i++)
		S_AL_StreamDie(i);
	S_AL_StopBackgroundTrack( );
	S_AL_SrcShutdown( );
	lowPass.shutdown( );
	S_AL_BufferShutdown( );

	qalcDestroyContext(alContext);
	qalcCloseDevice(alDevice);

#ifdef USE_VOIP
	if (alCaptureDevice != nullptr) {
		qalcCaptureStop(alCaptureDevice);
		qalcCaptureCloseDevice(alCaptureDevice);
		alCaptureDevice = nullptr;
		Common::printf( "OpenAL capture device closed.\n" );
	}
#endif

	for (i = 0; i < MAX_RAW_STREAMS; i++) {
		streamSourceHandles[i] = -1;
		streamPlaying[i] = false;
		streamSources[i] = 0;
	}

	QAL_Shutdown();
}

#endif

/*
=================
S_AL_Init
=================
*/
bool S_AL_Init( soundInterface_t *si )
{
#ifdef USE_OPENAL
	const char* device = nullptr;
	const char* inputdevice = nullptr;
	int i;

	if( !si ) {
		return false;
	}

	for (i = 0; i < MAX_RAW_STREAMS; i++) {
		streamSourceHandles[i] = -1;
		streamPlaying[i] = false;
		streamSources[i] = 0;
		streamNumBuffers[i] = 0;
		streamBufIndex[i] = 0;
	}

	// New console variables
	s_alPrecache = CvarSystem::get( "s_alPrecache", "1", CVAR_ARCHIVE );
	s_alGain = CvarSystem::get( "s_alGain", "1.0", CVAR_ARCHIVE );
	s_alSources = CvarSystem::get( "s_alSources", "256", CVAR_ARCHIVE );
	// replace the old default of 96 that older configs have saved
	if( s_alSources->asInt() == 96 )
		CvarSystem::forceReset( "s_alSources" );
	s_alVoiceStats = CvarSystem::get( "s_alVoiceStats", "0", 0 );
	s_alDopplerFactor = CvarSystem::get( "s_alDopplerFactor", "1.0", CVAR_ARCHIVE );
	s_alDopplerSpeed = CvarSystem::get( "s_alDopplerSpeed", "9000", CVAR_ARCHIVE );
	s_alMinDistance = CvarSystem::get( "s_alMinDistance", "120", CVAR_CHEAT );
	s_alMaxDistance = CvarSystem::get("s_alMaxDistance", "1024", CVAR_CHEAT);
	s_alRolloff = CvarSystem::get( "s_alRolloff", "2", CVAR_CHEAT);
	s_alGraceDistance = CvarSystem::get("s_alGraceDistance", "512", CVAR_CHEAT);

	s_alDriver = CvarSystem::get( "s_alDriver", ALDRIVER_DEFAULT, CVAR_ARCHIVE | CVAR_LATCH | CVAR_PROTECTED );

	s_alInputDevice = CvarSystem::get( "s_alInputDevice", "", CVAR_ARCHIVE | CVAR_LATCH );
	s_alOutput = CvarSystem::get( "s_alOutput", "auto", CVAR_ARCHIVE | CVAR_LATCH );
	s_alDevice = CvarSystem::get("s_alDevice", "", CVAR_ARCHIVE | CVAR_LATCH);

#ifdef ALDRIVER_SYSTEM
	// replace the old default, the system library, that older configs have saved
	if( !Q_stricmp( s_alDriver->asString(), ALDRIVER_SYSTEM ) )
		CvarSystem::forceReset( "s_alDriver" );
#endif

	// Load QAL
	if( !QAL_Init( s_alDriver->asString() ) )
	{
		Common::printf( "Failed to load library: \"%s\".\n", s_alDriver->asString() );
		bool loaded = Q_stricmp( s_alDriver->asString(), ALDRIVER_DEFAULT ) && QAL_Init( ALDRIVER_DEFAULT );
#ifdef ALDRIVER_SYSTEM
		if( !loaded )
			loaded = QAL_Init( ALDRIVER_SYSTEM );
#endif
		if( !loaded )
			return false;
	}

	device = s_alDevice->asString();
	if(device && !*device)
		device = nullptr;

	inputdevice = s_alInputDevice->asString();
	if(inputdevice && !*inputdevice)
		inputdevice = nullptr;


	// Device enumeration support
	enumeration_all_ext = qalcIsExtensionPresent(nullptr, "ALC_ENUMERATE_ALL_EXT");
	enumeration_ext = qalcIsExtensionPresent(nullptr, "ALC_ENUMERATION_EXT");

	if(enumeration_ext || enumeration_all_ext)
	{
		char devicenames[16384] = "";
		const char *devicelist;
#ifdef _WIN32
		const char *defaultdevice;
#endif
		int curlen;

		// get all available devices + the default device name.
		if(enumeration_all_ext)
		{
			devicelist = qalcGetString(nullptr, ALC_ALL_DEVICES_SPECIFIER);
#ifdef _WIN32
			defaultdevice = qalcGetString(NULL, ALC_DEFAULT_ALL_DEVICES_SPECIFIER);
#endif
		}
		else
		{
			// We don't have ALC_ENUMERATE_ALL_EXT but normal enumeration.
			devicelist = qalcGetString(nullptr, ALC_DEVICE_SPECIFIER);
#ifdef _WIN32
			defaultdevice = qalcGetString(NULL, ALC_DEFAULT_DEVICE_SPECIFIER);
#endif
			enumeration_ext = true;
		}

#ifdef _WIN32
		// check whether the default device is generic hardware. If it is, change to
		// Generic Software as that one works more reliably with various sound systems.
		// If it's not, use OpenAL's default selection as we don't want to ignore
		// native hardware acceleration.
		if(!device && defaultdevice && !strcmp(defaultdevice, "Generic Hardware"))
			device = "Generic Software";
#endif

		// dump a list of available devices to a cvar for the user to see.

		if(devicelist)
		{
			while((curlen = strlen(devicelist)))
			{
				Q_strcat(devicenames, sizeof(devicenames), devicelist);
				Q_strcat(devicenames, sizeof(devicenames), "\n");

				devicelist += curlen + 1;
			}
		}

		s_alAvailableDevices = CvarSystem::get("s_alAvailableDevices", devicenames, CVAR_ROM | CVAR_NORESTART);
	}

	alDevice = qalcOpenDevice(device);
	if( !alDevice && device )
	{
		Common::printf( "Failed to open OpenAL device '%s', trying default.\n", device );
		alDevice = qalcOpenDevice(nullptr);
	}

	if( !alDevice )
	{
		QAL_Shutdown( );
		Common::printf( "Failed to open OpenAL device.\n" );
		return false;
	}

	// Create OpenAL context
	// Speaker setup of the device, unless the player selects another one. Selecting needs the output mode extension
	// of OpenAL Soft. Other libraries ignore the setting
	{
		// values of the output mode extension, named here so that the build does not depend on which headers it found
		constexpr ALCint outputModeSoft = 0x19AC, stereoBasicSoft = 0x19AE, stereoHrtfSoft = 0x19B2, surround51Soft = 0x1504, surround71Soft = 0x1506;
		const char* wanted = s_alOutput->asString();
		ALCint mode = 0;
		if( !Q_stricmp( wanted, "stereo" ) ) mode = stereoBasicSoft;
		else if( !Q_stricmp( wanted, "headphones" ) ) mode = stereoHrtfSoft;
		else if( !Q_stricmp( wanted, "5.1" ) ) mode = surround51Soft;
		else if( !Q_stricmp( wanted, "7.1" ) ) mode = surround71Soft;
		const ALCint attributes[] = { outputModeSoft, mode, 0 };
		const bool canChoose = qalcIsExtensionPresent( alDevice, "ALC_SOFT_output_mode" );
		if( mode && !canChoose )
			Common::printf( "s_alOutput \"%s\" needs OpenAL Soft; playing as the device is set up\n", wanted );
		alContext = qalcCreateContext( alDevice, mode && canChoose ? attributes : nullptr );
		if( canChoose && alContext )
		{
			ALCint playing = 0;
			qalcGetIntegerv( alDevice, outputModeSoft, 1, &playing );
			Common::printf( "Sound output: %s\n", playing == stereoHrtfSoft ? "3D headphones" : playing == surround51Soft ? "5.1 surround" :
				playing == surround71Soft ? "7.1 surround" : playing == stereoBasicSoft ? "stereo" : "as the device is set up" );
		}
	}
	if( !alContext )
	{
		QAL_Shutdown( );
		qalcCloseDevice( alDevice );
		Common::printf( "Failed to create OpenAL context.\n" );
		return false;
	}
	qalcMakeContextCurrent( alContext );

	// Initialize sources, buffers, music
	S_AL_BufferInit( );
	S_AL_SrcInit( );
	lowPass.init( alDevice );

	// Set up OpenAL parameters (doppler, etc)
	qalDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
	qalDopplerFactor( s_alDopplerFactor->asFloat() );
	qalSpeedOfSound( s_alDopplerSpeed->asFloat() );

#ifdef USE_VOIP
	// !!! FIXME: some of these alcCaptureOpenDevice() values should be cvars.
	// !!! FIXME: add support for capture device enumeration.
	// !!! FIXME: add some better error reporting.
	s_alCapture = CvarSystem::get( "s_alCapture", "1", CVAR_ARCHIVE | CVAR_LATCH );
	if (!s_alCapture->asInt())
	{
		Common::printf("OpenAL capture support disabled by user ('+set s_alCapture 1' to enable)\n");
	}
#if USE_MUMBLE
	else if (cl_useMumble->asInt())
	{
		Common::printf("OpenAL capture support disabled for Mumble support\n");
	}
#endif
	else
	{
#ifdef __APPLE__
		// !!! FIXME: Apple has a 1.1-compliant OpenAL, which includes
		// !!! FIXME:  capture support, but they don't list it in the
		// !!! FIXME:  extension string. We need to check the version string,
		// !!! FIXME:  then the extension string, but that's too much trouble,
		// !!! FIXME:  so we'll just check the function pointer for now.
		if (qalcCaptureOpenDevice == nullptr)
#else
		if (!qalcIsExtensionPresent(NULL, "ALC_EXT_capture"))
#endif
		{
			Common::printf("No ALC_EXT_capture support, can't record audio.\n");
		}
		else
		{
			char inputdevicenames[16384] = "";
			const char *inputdevicelist;
			const char *defaultinputdevice;
			int curlen;

			capture_ext = true;

			// get all available input devices + the default input device name.
			inputdevicelist = qalcGetString(nullptr, ALC_CAPTURE_DEVICE_SPECIFIER);
			defaultinputdevice = qalcGetString(nullptr, ALC_CAPTURE_DEFAULT_DEVICE_SPECIFIER);

			// dump a list of available devices to a cvar for the user to see.
			if (inputdevicelist)
			{
				while((curlen = strlen(inputdevicelist)))
				{
					Q_strcat(inputdevicenames, sizeof(inputdevicenames), inputdevicelist);
					Q_strcat(inputdevicenames, sizeof(inputdevicenames), "\n");
					inputdevicelist += curlen + 1;
				}
			}

			s_alAvailableInputDevices = CvarSystem::get("s_alAvailableInputDevices", inputdevicenames, CVAR_ROM | CVAR_NORESTART);

			Common::printf("OpenAL default capture device is '%s'\n", defaultinputdevice ? defaultinputdevice : "none");
			Q_strncpyz( alCaptureDeviceName, inputdevice ? inputdevice : "", sizeof( alCaptureDeviceName ) );
			S_AL_OpenCapture();
		}
	}
#endif

	si->Shutdown = S_AL_Shutdown;
	si->StartSound = S_AL_StartSound;
	si->StartLocalSound = S_AL_StartLocalSound;
	si->StartBackgroundTrack = S_AL_StartBackgroundTrack;
	si->StopBackgroundTrack = S_AL_StopBackgroundTrack;
	si->RawSamples = S_AL_RawSamples;
	si->StopAllSounds = S_AL_StopAllSounds;
	si->ClearLoopingSounds = S_AL_ClearLoopingSounds;
	si->AddLoopingSound = S_AL_AddLoopingSound;
	si->AddLoopLayer = S_AL_AddLoopLayer;
	si->AddRealLoopingSound = S_AL_AddRealLoopingSound;
	si->StopLoopingSound = S_AL_StopLoopingSound;
	si->Respatialize = S_AL_Respatialize;
	si->UpdateEntityPosition = S_AL_UpdateEntityPosition;
	si->Update = S_AL_Update;
	si->DisableSounds = S_AL_DisableSounds;
	si->BeginRegistration = S_AL_BeginRegistration;
	si->RegisterSound = S_AL_RegisterSound;
	si->ClearSoundBuffer = S_AL_ClearSoundBuffer;
	si->SoundInfo = S_AL_SoundInfo;
	si->SoundList = S_AL_SoundList;

#ifdef USE_VOIP
	si->StartCapture = S_AL_StartCapture;
	si->AvailableCaptureSamples = S_AL_AvailableCaptureSamples;
	si->Capture = S_AL_Capture;
	si->StopCapture = S_AL_StopCapture;
	si->MasterGain = S_AL_MasterGain;
#endif

	return true;
#else
	return false;
#endif
}

