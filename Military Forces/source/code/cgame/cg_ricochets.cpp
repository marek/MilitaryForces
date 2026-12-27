#include "cg_local.h"
#include "cg_ricochets.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	constexpr const char* shaderName = "effects/ricochet";
	constexpr int maxSkipping = 64;			// most ricochets at once, a new one replaces the one closest to its end
	constexpr float steepest = 0.34f;		// sine of the steepest impact angle that still bounces, about 20 degrees
	constexpr float chance = 0.65f;			// chance that a flat enough hit bounces, 0 to 1
	constexpr float keptAlong = 0.42f, keptOut = 0.55f;	// fraction of the speed kept along the surface / away from it
	constexpr float leastOut = 0.10f;		// least speed away from the surface, as a fraction of the kept speed, so it clears the ground
	constexpr float strayed = 0.10f;		// random sideways speed, as a fraction of the kept speed
	constexpr float lifeLeast = 0.55f, lifeMore = 0.65f;	// seconds: shortest life / random extra
	constexpr float drag = 1.1f;			// how quickly it slows down, per second
	constexpr float gravity = 90.0f;		// units per second squared
	constexpr float bright = 0.75f;			// brightness, 1 = as bright as a fresh tracer
	constexpr float streakTime = 0.035f;	// length of the streak, in seconds of flight
	constexpr float shortest = 5.0f;		// shortest streak, in units
	constexpr float width = 0.45f;			// half the width of the streak, in units
	constexpr float leastWidth = 0.0011f;	// least half width, as a fraction of the distance, about one pixel
	constexpr float farAway = 9000.0f;		// units, farther ricochets are not drawn
	constexpr float fullLight = 255.0f;
	const Vec3 fresh( 1.0f, 0.84f, 0.52f ), dying( 0.95f, 0.36f, 0.12f );

	struct Skipping
	{
		int		birth = 0, life = 0, moved = 0;		// msec
		Vec3	at, tail, velocity;
	};
	std::array<Skipping, maxSkipping> skipping;
	qhandle_t shader;

	void move( Skipping& one, float seconds )
	{
		one.velocity *= expf( -drag * seconds );
		one.velocity[2] -= gravity * seconds;
		const Vec3 to = one.at + one.velocity * seconds;
		trace_t hit;
		CGame::trace( &hit, one.at, nullptr, nullptr, to, -1, MASK_SOLID | MASK_WATER );
		if( hit.fraction < 1.0f )
			one.life = 0;
		one.at = Vec3( hit.endpos );
	}

	void draw( const Skipping& one )
	{
		const Vec3 eye( cg.refdef.vieworg );
		const float distance = ( one.at - eye ).length();
		if( distance > farAway )
			return;
		const float age = static_cast<float>( cg.time - one.birth ) / one.life;
		const float speed = one.velocity.length();
		const Vec3 way = one.velocity / std::max( speed, 1.0f );
		const float length = std::min( std::max( speed * streakTime, shortest ), ( one.at - one.tail ).length() );
		const Vec3 tail = one.at - way * length;
		const Vec3 side = way.cross( one.at - eye ).normalized() * std::max( width, distance * leastWidth );
		const float light = bright * ( 1.0f - age ) * ( 1.0f - age );
		const Vec3 colour = lerp( fresh, dying, age ) * light;
		const Vec3 corners[] = { tail - side, tail + side, one.at + side, one.at - side };
		constexpr float across[][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
		polyVert_t verts[4];
		for( int i = 0; i < 4; ++i )
		{
			corners[i].copyTo( verts[i].xyz );
			verts[i].st[0] = across[i][0];
			verts[i].st[1] = across[i][1];
			for( int k = 0; k < 3; ++k )
				verts[i].modulate[k] = static_cast<byte>( colour[k] * fullLight );
			verts[i].modulate[3] = static_cast<byte>( fullLight );
		}
		refExport.AddPolyToScene( shader, 4, verts, 1 );
	}
}

void Ricochets::registerMedia()
{
	shader = refExport.RegisterShader( shaderName );
}

void Ricochets::clear()
{
	skipping.fill( Skipping{} );
}

void Ricochets::skip( const Struck& on, const Vec3& velocity )
{
	const float speed = velocity.length();
	const float into = -velocity.dot( on.normal );
	if( !cg_ricochets.integer || !on.hard() || into <= 0.0f || into > steepest * speed || random() > chance )
		return;
	Skipping& one = *std::min_element( skipping.begin(), skipping.end(), []( const Skipping& a, const Skipping& b ) {
		return a.birth + a.life < b.birth + b.life; } );
	const Vec3 along = velocity + on.normal * into;
	const float kept = keptAlong * speed;
	const float out = std::max( into * keptOut, leastOut * kept ) * ( 1.0f + random() );
	const Vec3 aside = on.normal.cross( along ).normalized() * ( kept * strayed * crandom() );
	one.velocity = along * ( keptAlong * ( 0.8f + 0.4f * random() ) ) + on.normal * out + aside;
	one.at = one.tail = on.place + on.normal;
	one.birth = one.moved = cg.time;
	one.life = static_cast<int>( ( lifeLeast + lifeMore * random() ) * 1000.0f );
}

void Ricochets::addToScene()
{
	for( Skipping& one : skipping )
	{
		if( cg.time >= one.birth + one.life || cg.time < one.birth )
		{
			one.life = 0;
			continue;
		}
		if( cg.time > one.moved )
			move( one, ( cg.time - one.moved ) * 0.001f );
		one.moved = cg.time;
		if( one.life > 0 )
			draw( one );
	}
}
