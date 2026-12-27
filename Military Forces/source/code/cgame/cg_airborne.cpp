#include "cg_local.h"
#include "cg_airborne.h"

std::array<Airborne::Chance, Airborne::chances> Airborne::chance;

void Airborne::rollChances()
{
	for( int i = 0; i < chances; ++i )
	{
		const auto part = [i]( uint32_t which ) { return ( scramble( i * 4u + which + 1u ) & 0xffffff ) / static_cast<float>( 0x1000000 ); };
		chance[i] = { part( 0 ), part( 1 ), part( 2 ), part( 3 ) };
	}
}

Airborne::Corners Airborne::cornersOf( const Picture& picture, uint32_t pick, bool upright )
{
	const int cells = picture.column + static_cast<int>( pick % picture.variants ) * picture.width;
	const float s = ( cells % cellsAcross ) * cell, t = ( picture.row + cells / cellsAcross * picture.height ) * cell;
	Corners at = { s + cellRim, s + picture.width * cell - cellRim, t + cellRim, t + picture.height * cell - cellRim };
	if( pick & flipAlong )
		std::swap( at.s0, at.s1 );
	if( pick & flipAcross && !upright )
		std::swap( at.t0, at.t1 );
	return at;
}

void Airborne::Batch::begin( const Vec3& colour, float glint, float light, float howMuch )
{
	quads = corners = 0;
	shown = howMuch;
	for( int i = 0; i < 3; ++i )
		tint[i] = static_cast<byte>( std::clamp( ( colour[i] + ( 1.0f - colour[i] ) * glint ) * light, 0.0f, 1.0f ) * 255.0f );
}

void Airborne::Batch::addCorner( const Vec3& place, float s, float t, float alpha )
{
	polyVert_t& out = verts[quads * 4 + corners];
	place.copyTo( out.xyz );
	out.st[0] = s;
	out.st[1] = t;
	std::copy_n( tint, 3, out.modulate );
	out.modulate[3] = static_cast<byte>( std::clamp( alpha * shown, 0.0f, 1.0f ) * 255.0f );
	if( ++corners == 4 )
	{
		corners = 0;
		++quads;
	}
}

void Airborne::Batch::addQuad( const View& view, const Vec3& tail, const Vec3& head, const Vec3& side, const Picture& picture, uint32_t pick, float alpha, bool upright )
{
	if( full() )
		return;
	const Corners at = cornersOf( picture, pick, upright );
	const Vec3 a = view.eye + tail, b = view.eye + head;
	addCorner( a - side, at.s0, at.t1, alpha );
	addCorner( b - side, at.s1, at.t1, alpha );
	addCorner( b + side, at.s1, at.t0, alpha );
	addCorner( a + side, at.s0, at.t0, alpha );
}

void Airborne::Batch::addToScene( qhandle_t shader )
{
	if( quads > 0 )
		refExport.AddPolyToScene( shader, 4, verts.data(), quads );
}
