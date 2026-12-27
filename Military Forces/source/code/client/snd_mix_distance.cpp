#include "client.h"
#include "snd_local.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
	constexpr float glideTime = 0.05f;			// seconds a volume or filter change takes
	constexpr float leastVolume = 0.05f;				// a loop with less volume than this is dropped, full volume is 127
	constexpr int	maxDistantLoops = 96;
	constexpr int	toneBlock = 32;				// samples mixed with one filter setting
	constexpr float filterMemory = 10.0f;		// how long the filter runs before the first sample, in time constants, so its start value has no effect
	constexpr int	entityOffset = 7919;		// samples between the loops of two entities, otherwise equal engines sound like one

	struct DistantLoop
	{
		int					entityNum;
		const SoundEffect*	sfx;
		HeardVoice			voice;
		bool				used;
		bool				heardThisFrame;
	};
	std::array<DistantLoop, maxDistantLoops> distantLoops;

	int glideSamples()
	{
		return std::max( 1, static_cast<int>( dma.speed * glideTime ) );
	}

	// reads a sound at any speed, interpolates between its samples
	class SampleReader
	{
	public:
		SampleReader( const SoundEffect* sfx, bool loops ) : sfx_( sfx ), chunk_( sfx->soundData ), loops_( loops ) {}

		void read( double position, float& left, float& right )
		{
			const double whole = std::floor( position );
			const float part = static_cast<float>( position - whole );
			float nextLeft, nextRight;
			sample( static_cast<int64_t>( whole ), left, right );
			sample( static_cast<int64_t>( whole ) + 1, nextLeft, nextRight );
			left += ( nextLeft - left ) * part;
			right += ( nextRight - right ) * part;
		}

	private:
		void sample( int64_t frame, float& left, float& right )
		{
			const int length = sfx_->soundLength;
			if( loops_ )
			{
				frame %= length;
				if( frame < 0 )
					frame += length;
			}
			left = right = 0.0f;
			if( frame < 0 || frame >= length )
				return;
			const int channels = sfx_->soundChannels;
			const int index = static_cast<int>( frame ) * channels;
			if( index < chunkStart_ )
			{
				chunk_ = sfx_->soundData;
				chunkStart_ = 0;
			}
			while( chunk_ && index >= chunkStart_ + SND_CHUNK_SIZE )
			{
				chunk_ = chunk_->next;
				chunkStart_ += SND_CHUNK_SIZE;
			}
			if( !chunk_ )
			{
				chunk_ = sfx_->soundData;
				chunkStart_ = 0;
				return;
			}
			left = chunk_->sndChunk[index - chunkStart_];
			right = channels == 2 ? chunk_->sndChunk[index - chunkStart_ + 1] : left;
		}

		const SoundEffect*	sfx_;
		const sndBuffer*	chunk_;
		int					chunkStart_ = 0;
		bool				loops_;
	};

	// two-pole low-pass filter, from far away only the deep part of an explosion is left
	struct LowPass
	{
		float first = 0.0f, second = 0.0f;

		float next( float in, float share )
		{
			first += ( in - first ) * share;
			second += ( first - second ) * share;
			return second;
		}
	};

	float filterShare( float cutoff )
	{
		return 1.0f - std::exp( -2.0f * std::numbers::pi_v<float> * cutoff / dma.speed );
	}
}

float SoundGlide::at( int time ) const
{
	const float share = std::clamp( static_cast<float>( time - start ) / glideSamples(), 0.0f, 1.0f );
	return from + ( to - from ) * share;
}

void SoundGlide::set( float value, int time )
{
	from = to = value;
	start = time;
}

void SoundGlide::aim( float value, int time )
{
	from = at( time );
	to = value;
	start = time;
}

void HeardVoice::aim( float leftLevel, float rightLevel, const HeardSound& heard )
{
	nextLeft = leftLevel;
	nextRight = rightLevel;
	nextCutoff = heard.cutoff;
	nextPitch = heard.pitch;
	aimed = true;
}

void HeardVoice::paint( const SoundEffect* sfx, bool loops, portable_samplepair_t* out, int startTime, int count, int volume )
{
	if( !sfx->soundData || !sfx->soundLength || sfx->soundCompressionMethod )
		return;

	if( !playing )
	{
		// loops fade in, single shots start at full volume
		left.set( loops ? 0.0f : nextLeft, time );
		right.set( loops ? 0.0f : nextRight, time );
		cutoff.set( nextCutoff, time );
		pitch = nextPitch;
		playing = true;
	}
	position += static_cast<double>( startTime - time ) * pitch;
	time = startTime;
	if( aimed )
	{
		left.aim( nextLeft, startTime );
		right.aim( nextRight, startTime );
		cutoff.aim( nextCutoff, startTime );
		pitch = nextPitch;
		aimed = false;
	}

	// run the filter over the samples before the start first, otherwise it clicks
	float share = filterShare( cutoff.at( startTime ) );
	const int before = static_cast<int>( filterMemory / share ) + 1;
	SampleReader reader( sfx, loops );
	LowPass lowLeft, lowRight;
	float l, r;
	for( int i = -before; i < 0; i++ )
	{
		reader.read( position + i * static_cast<double>( pitch ), l, r );
		lowLeft.next( l, share );
		lowRight.next( r, share );
	}

	const float scale = volume / 256.0f;
	for( int i = 0; i < count; i++ )
	{
		if( i % toneBlock == 0 )
			share = filterShare( cutoff.at( startTime + i ) );
		reader.read( position + i * static_cast<double>( pitch ), l, r );
		out[i].left += static_cast<int>( lowLeft.next( l, share ) * left.at( startTime + i ) * scale );
		out[i].right += static_cast<int>( lowRight.next( r, share ) * right.at( startTime + i ) * scale );
	}
}

void S_HearDistantLoop( int entityNum, const SoundEffect* sfx, float left, float right, const HeardSound& heard )
{
	DistantLoop* loop = nullptr;
	DistantLoop* quietest = nullptr;
	const auto level = []( const DistantLoop& other ) { return other.used ? other.voice.nextLeft + other.voice.nextRight : -1.0f; };
	for( DistantLoop& other : distantLoops )
	{
		if( other.used && other.entityNum == entityNum && other.sfx == sfx )
		{
			loop = &other;
			break;
		}
		if( !quietest || level( other ) < level( *quietest ) )
			quietest = &other;
	}
	if( !loop )
	{
		if( left + right < leastVolume || level( *quietest ) >= left + right )
			return;
		loop = quietest;
		*loop = {};
		loop->used = true;
		loop->entityNum = entityNum;
		loop->sfx = sfx;
		loop->voice.time = s_paintedtime;
		// the clock gives the position, so all engine sounds of a vehicle stay in step and do not jump
		loop->voice.position = s_paintedtime + static_cast<double>( entityNum ) * entityOffset;
	}
	loop->voice.aim( left, right, heard );
	loop->heardThisFrame = true;
}

void S_EndDistantLoops()
{
	for( DistantLoop& loop : distantLoops )
	{
		if( !loop.used )
			continue;
		if( !loop.heardThisFrame )
		{
			loop.voice.nextLeft = loop.voice.nextRight = 0.0f;
			loop.voice.aimed = true;
			if( loop.voice.left.at( s_paintedtime ) + loop.voice.right.at( s_paintedtime ) < leastVolume )
				loop.used = false;
		}
		loop.heardThisFrame = false;
	}
}

void S_ClearDistantLoops()
{
	distantLoops.fill( {} );
}

void S_PaintDistantLoops( portable_samplepair_t* out, int startTime, int count, int volume )
{
	for( DistantLoop& loop : distantLoops )
	{
		if( loop.used )
			loop.voice.paint( loop.sfx, true, out, startTime, count, volume );
	}
}
