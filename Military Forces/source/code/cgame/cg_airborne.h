#ifndef CG_AIRBORNE_H
#define CG_AIRBORNE_H

#include "../game/q_shared.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace Airborne
{
	constexpr float unitsPerMetre = 8.0f;		// the HUD uses the same scale
	constexpr float mm = unitsPerMetre / 1000.0f;

	const Vec3 snowColour( 0.80f, 0.83f, 0.87f ), dustColour( 0.80f, 0.69f, 0.55f );
	constexpr float snowGlint = 0.75f;			// 0 to 1, how far falling snow is blended from its haze colour to white

	// the particle picture is a grid of 8 x 8 cells, cell sizes are in texture coordinates
	constexpr float cell = 0.125f, cellRim = 1.0f / 1024.0f;
	constexpr int cellsAcross = 8;
	struct Picture { int column, row, width, height, variants; };
	constexpr Picture clumpPicture = { 0, 0, 1, 1, 16 }, streakPicture = { 0, 2, 1, 1, 1 }, dotPicture = { 1, 2, 1, 1, 1 };
	constexpr Picture splashPicture = { 2, 2, 1, 1, 1 }, grainPicture = { 3, 2, 1, 1, 4 }, wispPicture = { 0, 4, 4, 2, 4 };
	constexpr uint32_t flipAlong = 16, flipAcross = 32;		// bits of the random pick that mirror the picture lengthwise / crosswise

	struct Corners { float s0, s1, t0, t1; };
	Corners cornersOf( const Picture& picture, uint32_t pick, bool upright );

	constexpr int chances = 16384;				// size of the random number table, must be a power of two
	struct Chance { float x, y, z, w; };
	extern std::array<Chance, chances> chance;
	void rollChances();

	inline uint32_t scramble( uint32_t n )
	{
		n = ( n ^ ( n >> 16 ) ) * 0x45d9f3bu;
		n = ( n ^ ( n >> 16 ) ) * 0x45d9f3bu;
		return n ^ ( n >> 16 );
	}

	inline float smooth( float from, float to, float at )
	{
		const float t = std::clamp( ( at - from ) / ( to - from ), 0.0f, 1.0f );
		return t * t * ( 3.0f - 2.0f * t );
	}

	// wraps at into the range -size/2 to size/2
	inline float wrapped( float at, float size )
	{
		const float times = at / size + 0.5f;
		const int whole = static_cast<int>( times );
		return at - size * ( whole - ( times < static_cast<float>( whole ) ) );
	}

	// follows a target value but limits how fast it changes, so jumps are smoothed out
	class Steady
	{
	public:
		float follow( float target, float seconds )
		{
			at = known ? std::clamp( target, at - seconds / fadeOutSeconds, at + seconds / fadeInSeconds ) : target;
			known = true;
			return at;
		}
		void forget() { known = false; }

	private:
		static constexpr float fadeInSeconds = 6.0f, fadeOutSeconds = 12.0f;	// seconds to go from 0 to 1 / from 1 to 0
		float at = 0.0f;
		bool known = false;
	};

	// gives each particle repeated lives. Strength is fixed at birth, changing it later makes particles pop
	class Lives
	{
	public:
		struct Life { uint32_t round; float phase, strength; bool fresh; };	// lives this slot has had / age 0 to 1 / strength at birth / true in its first frame

		// clock is in seconds and must run evenly, a jump restarts all lives
		explicit Lives( int count ) : born( count ) {}
		Life of( int which, double clock, float lasts, float offset, float strengthNow )
		{
			const double age = clock / lasts + offset;
			const uint32_t round = static_cast<uint32_t>( age );
			Born& b = born[which];
			const bool fresh = !b.known || b.round != round;
			if( fresh )
				b = { round, strengthNow, true };
			return { round, static_cast<float>( age - round ), b.strength, fresh };
		}
		void forget() { std::ranges::fill( born, Born{} ); }

	private:
		struct Born { uint32_t round = 0; float strength = 0.0f; bool known = false; };
		std::vector<Born> born;
	};

	struct View
	{
		Vec3 eye, forward, left, up;
		float tanHalfFovX, tanHalfFovY;	// tangent of half the horizontal / vertical field of view
		float pixelSize;				// units one screen pixel covers at a distance of 1 unit
		float edgeStretch;				// a sphere reaches this many radii sideways past the edge of the view, 1 / cosine of half its angle
		float nearLimit;				// units, nothing is drawn closer to the eye than this
		float light;

		bool sees( const Vec3& center, float radius ) const
		{
			const float depth = center.dot( forward );
			return depth > -radius && fabsf( center.dot( left ) ) < depth * tanHalfFovX + radius * edgeStretch && fabsf( center.dot( up ) ) < depth * tanHalfFovY + radius * edgeStretch;
		}
	};

	// collects quads and sends them to the renderer in one call
	class Batch
	{
	public:
		explicit Batch( int most ) : verts( most * 4 ), most( most ) {}

		void begin( const Vec3& colour, float glint, float light, float shown );
		bool full() const { return quads >= most; }
		void addQuad( const View& view, const Vec3& tail, const Vec3& head, const Vec3& side, const Picture& picture, uint32_t pick, float alpha, bool upright );
		void addCorner( const Vec3& place, float s, float t, float alpha );
		void addToScene( qhandle_t shader );

	private:
		std::vector<polyVert_t> verts;
		int most, quads = 0, corners = 0;
		byte tint[3] = {};
		float shown = 1.0f;
	};
}

#endif
