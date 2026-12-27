// The mixer can paint the same stretch of time twice, so use only its paint time here, never the clock

#include "snd_local.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	struct LayerVoice
	{
		SoundEffect	*sfx = nullptr;			// nullptr = free slot
		int			entity = 0, layer = 0;
		vec3_t		origin = {};
		bool		asked = false;			// wanted in this frame
		float		wantPitch = 1, wantLeft = 0, wantRight = 0, wantVolume = 0;
		// state at the time "since", from there pitch and volume slide to the "to" values
		int			since = 0;				// in samples, on the mixer's clock
		double		place = 0;				// position in the sound, in samples
		float		pitch = 1, left = 0, right = 0;
		float		toPitch = 1, toLeft = 0, toRight = 0;
	};
	std::array<LayerVoice, 192> voices;

	constexpr float slopeTime = 0.03f;		// seconds a change of pitch or volume takes
	constexpr float inaudible = 0.01f;		// left plus right volume below which a voice is freed, 127 = full volume of one side
	constexpr int lettingGo = -1;			// layer number of a voice that is fading out

	int slopeSamples()
	{
		return std::max( 1, static_cast<int>( dma.speed * slopeTime ) );
	}

	struct Moment { double place; float pitch, left, right; };

	Moment momentOf( const LayerVoice& voice, int time )
	{
		const int slope = slopeSamples();
		const float passed = static_cast<float>( time - voice.since ), sloping = std::min( passed, static_cast<float>( slope ) );
		const float along = sloping / slope;
		Moment now;
		now.pitch = voice.pitch + ( voice.toPitch - voice.pitch ) * along;
		now.left = voice.left + ( voice.toLeft - voice.left ) * along;
		now.right = voice.right + ( voice.toRight - voice.right ) * along;
		now.place = voice.place + sloping * 0.5 * ( voice.pitch + now.pitch ) + ( passed - sloping ) * static_cast<double>( voice.toPitch );
		return now;
	}
}

void S_LayersClear()
{
	voices.fill( {} );
}

void S_LayersNewFrame()
{
	for( LayerVoice& voice : voices )
		voice.asked = false;
}

void S_LayersStop( int entity )
{
	for( LayerVoice& voice : voices )
		if( voice.entity == entity )
			voice.asked = false;
}

void S_LayersAdd( int entity, int layer, const vec3_t origin, SoundEffect* sfx, float pitch, float volume )
{
	LayerVoice *into = nullptr, *quietest = nullptr;
	for( LayerVoice& voice : voices )
	{
		if( voice.sfx && voice.entity == entity && voice.layer == layer )
		{
			if( voice.sfx == sfx )
			{
				into = &voice;
				break;
			}
			voice.layer = lettingGo;
			voice.asked = false;
		}
		if( !quietest || ( quietest->sfx && ( !voice.sfx || voice.left + voice.right < quietest->left + quietest->right ) ) )
			quietest = &voice;
	}
	if( !into )
	{
		if( quietest->asked )
			return;
		into = quietest;
		*into = {};
		into->since = s_paintedtime;
		into->pitch = into->toPitch = pitch;
	}
	into->sfx = sfx;
	into->entity = entity;
	into->layer = layer;
	into->asked = true;
	into->wantPitch = pitch;
	into->wantVolume = volume;
	VectorCopy( origin, into->origin );
}

void S_LayersSpatialize( void (*spatialize)( vec3_t origin, int volume, int* left, int* right ), bool (*handOn)( const EngineLayer& layer ) )
{
	constexpr int fullVolume = 127;			// same as a normal looping sound
	for( LayerVoice& voice : voices )
	{
		if( !voice.sfx )
			continue;
		int left, right;
		spatialize( voice.origin, fullVolume, &left, &right );
		const bool here = voice.asked && !handOn( { voice.entity, voice.sfx, voice.wantPitch, voice.wantVolume } );
		const float level = here ? voice.wantVolume * S_BusLevel( voice.sfx->soundName ) : 0.0f;
		voice.wantLeft = left * level;
		voice.wantRight = right * level;
		voice.sfx->lastTimeUsed = Common::milliseconds();
	}
}

void S_LayersBegin( int time )
{
	for( LayerVoice& voice : voices )
	{
		if( !voice.sfx )
			continue;
		const Moment now = time >= voice.since ? momentOf( voice, time ) : Moment{ voice.place, voice.pitch, voice.left, voice.right };
		if( !voice.asked && now.left + now.right < inaudible )
		{
			voice = {};
			continue;
		}
		voice.since = time;
		voice.place = voice.sfx->soundLength > 0 ? fmod( now.place, voice.sfx->soundLength ) : 0;
		voice.pitch = now.pitch;
		voice.left = now.left;
		voice.right = now.right;
		voice.toPitch = voice.wantPitch;
		voice.toLeft = voice.wantLeft;
		voice.toRight = voice.wantRight;
	}
}

void S_LayersPaint( portable_samplepair_t* into, int start, int count, int masterVolume )
{
	const int slope = slopeSamples();
	for( LayerVoice& voice : voices )
	{
		SoundEffect* sfx = voice.sfx;
		if( !sfx || voice.left + voice.right + voice.toLeft + voice.toRight <= 0 )
			continue;
		// the sound may have been unloaded, load it again
		if( !sfx->inMemory )
			sfx->memoryLoad();
		if( !sfx->soundData || sfx->soundLength <= 0 || sfx->soundChannels != 1 || sfx->soundCompressionMethod != 0 )
			continue;
		const sndBuffer* chunk = sfx->soundData;
		int chunkStart = 0;
		const auto sample = [&]( int at )
		{
			if( at < chunkStart )
			{
				chunk = sfx->soundData;
				chunkStart = 0;
			}
			while( at >= chunkStart + SND_CHUNK_SIZE && chunk->next )
			{
				chunk = chunk->next;
				chunkStart += SND_CHUNK_SIZE;
			}
			return static_cast<float>( chunk->sndChunk[at - chunkStart] );
		};
		Moment now = momentOf( voice, start );
		now.place = fmod( now.place, sfx->soundLength );
		const float pitchStep = ( voice.toPitch - voice.pitch ) / slope;
		const float leftStep = ( voice.toLeft - voice.left ) / slope, rightStep = ( voice.toRight - voice.right ) / slope;
		const int sloping = std::clamp( slope - ( start - voice.since ), 0, count );
		int at = static_cast<int>( now.place );
		float here = sample( at ), next = sample( at + 1 < sfx->soundLength ? at + 1 : 0 );
		for( int i = 0; i < count; i++ )
		{
			const float value = here + ( next - here ) * static_cast<float>( now.place - at );
			into[i].left += static_cast<int>( value * now.left * masterVolume ) >> 8;
			into[i].right += static_cast<int>( value * now.right * masterVolume ) >> 8;
			if( i < sloping )
			{
				now.left += leftStep;
				now.right += rightStep;
				now.pitch += pitchStep;
			}
			now.place += now.pitch;
			while( now.place >= sfx->soundLength )
				now.place -= sfx->soundLength;
			if( const int newAt = static_cast<int>( now.place ); newAt != at )
			{
				at = newAt;
				here = sample( at );
				next = sample( at + 1 < sfx->soundLength ? at + 1 : 0 );
			}
		}
	}
}
