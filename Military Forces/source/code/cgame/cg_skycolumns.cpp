#include "cg_local.h"
#include "cg_skycolumns.h"
#include "cg_airborne.h"
#include "cg_groundcover.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace
{
	constexpr int perFrame = 16;			// most columns to measure per frame
	constexpr int lookedAt = 512;			// most columns to check per frame while looking for unmeasured ones
	constexpr float fadeTime = 900.0f;			// msec a new column takes to fade in
	constexpr float softness = 12.0f;		// units above the ground over which atmospherics fade out
	constexpr int mostSkies = 4;			// most sky surfaces to pass through when tracing down from the top of the map
	constexpr float nothing = -1.0e6f;		// height that marks a column with no ground

	struct Column
	{
		int		x, y;
		float	height;
		int		since;	// cg.time when it was measured
		bool	known = false;
		SkyColumns::Loose loose = {};
	};
	std::array<Column, SkyColumns::columns * SkyColumns::columns> grid;

	// coarse grid of columns over the whole map
	constexpr float farSize = 128.0f;		// units per cell, more on maps that would need over farMost cells
	constexpr int farMost = 256;			// most cells along one side
	std::vector<Column> farGrid;
	float farCell, farWest, farSouth;
	int farAcross, farAlong;

	struct Offset { int x, y; };
	std::vector<Offset> nearestFirst;
	size_t cursor;
	Offset middle;
	float top, bottom;

	// same result as floorf but faster
	int wholeBelow( float at )
	{
		const int whole = static_cast<int>( at );
		return whole - ( at < static_cast<float>( whole ) );
	}

	int columnOf( float at ) { return wholeBelow( at * ( 1.0f / SkyColumns::columnSize ) ); }

	Column& slot( int x, int y )
	{
		constexpr int mask = SkyColumns::columns - 1;
		return grid[( y & mask ) * SkyColumns::columns + ( x & mask )];
	}

	const Column *known( int x, int y )
	{
		const Column& column = slot( x, y );
		return column.known && column.x == x && column.y == y ? &column : nullptr;
	}

	constexpr float wall = 1.15f * SkyColumns::columnSize;	// units, a larger height difference between neighbouring columns is a wall
	constexpr float looseEarth = 0.7f;		// amount of loose dust on earth, sand = 1

	SkyColumns::Loose looseOn( const trace_t& hit )
	{
		if( hit.contents & MASK_WATER )
			return {};
		const GroundMix mix = GroundCoverMap::mixAt( Vec3( hit.endpos ), hit.surfaceFlags );
		SkyColumns::Loose all = {};
		const auto add = [&all]( GroundKind kind, float share ) {
			all.snow += kind == GroundKind::SNOW ? share : 0.0f;
			all.dust += kind == GroundKind::SAND ? share : kind == GroundKind::EARTH ? looseEarth * share : 0.0f;
			all.crossed += kind != GroundKind::UNSAID && kind != GroundKind::METAL ? share : 0.0f;
		};
		add( mix.under, 1.0f - mix.share );
		add( mix.over, mix.share );
		return all;
	}

	float measure( float x, float y, SkyColumns::Loose& loose )
	{
		Vec3 from( x, y, top ), to = from;
		to[2] = bottom;
		for( int i = 0; i < mostSkies; ++i )
		{
			trace_t hit;
			CollisionModel::boxTrace( &hit, from, to, nullptr, nullptr, 0, MASK_SOLID | MASK_WATER, false );
			if( hit.fraction >= 1.0f || hit.allsolid )
				return nothing;
			if( !( hit.surfaceFlags & SURF_SKY ) )
			{
				loose = looseOn( hit );
				return hit.endpos[2];
			}
			from[2] = hit.endpos[2] - 1.0f;
		}
		return nothing;
	}
}

void SkyColumns::clear()
{
	for( Column& column : grid )
		column.known = false;
	Vec3 mins, maxs;
	CollisionModel::modelBounds( 0, mins, maxs );
	bottom = mins[2] - 1.0f;
	top = maxs[2] + 1.0f;
	cursor = 0;
	farGrid.clear();

	if( !nearestFirst.empty() )
		return;
	constexpr int half = columns / 2;
	for( int y = -half; y < half; ++y )
		for( int x = -half; x < half; ++x )
			nearestFirst.push_back( { x, y } );
	std::ranges::sort( nearestFirst, {}, []( const Offset& o ) { return o.x * o.x + o.y * o.y; } );
}

void SkyColumns::survey()
{
	if( !farGrid.empty() )
		return;
	Vec3 mins, maxs;
	CollisionModel::modelBounds( 0, mins, maxs );
	farWest = mins[0];
	farSouth = mins[1];
	farCell = std::max( farSize, std::max( maxs[0] - mins[0], maxs[1] - mins[1] ) / farMost );
	farAcross = static_cast<int>( ceilf( ( maxs[0] - mins[0] ) / farCell ) );
	farAlong = static_cast<int>( ceilf( ( maxs[1] - mins[1] ) / farCell ) );
	farGrid.resize( farAcross * farAlong );
	for( int y = 0; y < farAlong; ++y )
		for( int x = 0; x < farAcross; ++x )
		{
			Column& column = farGrid[y * farAcross + x];
			column.height = measure( farWest + ( x + 0.5f ) * farCell, farSouth + ( y + 0.5f ) * farCell, column.loose );
		}
}

void SkyColumns::update( const Vec3& eye )
{
	const Offset now{ columnOf( eye[0] ), columnOf( eye[1] ) };
	if( now.x != middle.x || now.y != middle.y )
	{
		middle = now;
		cursor = 0;
	}
	int measured = 0;
	for( int i = 0; i < lookedAt && measured < perFrame && cursor < nearestFirst.size(); ++i, ++cursor )
	{
		const int x = middle.x + nearestFirst[cursor].x, y = middle.y + nearestFirst[cursor].y;
		if( known( x, y ) )
			continue;
		Column column{ x, y, 0.0f, cg.time, true };
		column.height = measure( ( x + 0.5f ) * columnSize, ( y + 0.5f ) * columnSize, column.loose );
		for( const Offset& next : { Offset{ x - 1, y }, Offset{ x + 1, y }, Offset{ x, y - 1 }, Offset{ x, y + 1 } } )
		{
			Column& beside = slot( next.x, next.y );
			if( known( next.x, next.y ) && fabsf( beside.height - column.height ) > wall )
				column.loose = beside.loose = { .wall = 1.0f };
		}
		slot( x, y ) = column;
		++measured;
	}
}

template<typename Visit> static void around( float x, float y, Visit visit )
{
	const float across = x * ( 1.0f / SkyColumns::columnSize ) - 0.5f, along = y * ( 1.0f / SkyColumns::columnSize ) - 0.5f;
	const int left = wholeBelow( across ), near = wholeBelow( along );
	const float u = across - left, v = along - near;
	const float weights[4] = { ( 1.0f - u ) * ( 1.0f - v ), u * ( 1.0f - v ), ( 1.0f - u ) * v, u * v };
	float missing = 1.0f;
	for( int i = 0; i < 4; ++i )
		if( const Column *column = known( left + ( i & 1 ), near + ( i >> 1 ) ) )
		{
			const float share = weights[i] * std::clamp( ( cg.time - column->since ) * ( 1.0f / fadeTime ), 0.0f, 1.0f );
			missing -= share;
			if( column->height != nothing )
				visit( *column, share );
		}
	constexpr float little = 0.001f;
	if( missing <= little || farGrid.empty() )
		return;
	const float farX = ( x - farWest ) / farCell - 0.5f, farY = ( y - farSouth ) / farCell - 0.5f;
	const int farLeft = wholeBelow( farX ), farNear = wholeBelow( farY );
	const float farU = farX - farLeft, farV = farY - farNear;
	const float farWeights[4] = { ( 1.0f - farU ) * ( 1.0f - farV ), farU * ( 1.0f - farV ), ( 1.0f - farU ) * farV, farU * farV };
	for( int i = 0; i < 4; ++i )
	{
		const int column = farLeft + ( i & 1 ), row = farNear + ( i >> 1 );
		if( column >= 0 && column < farAcross && row >= 0 && row < farAlong && farGrid[row * farAcross + column].height != nothing )
			visit( farGrid[row * farAcross + column], missing * farWeights[i] );
	}
}

SkyColumns::Ground SkyColumns::ground( float x, float y )
{
	float height = 0.0f, sure = 0.0f;
	around( x, y, [&]( const Column& column, float share ) {
		height += share * column.height;
		sure += share;
	} );
	return sure > 0.0f ? Ground{ height / sure, sure } : Ground{ 0.0f, 0.0f };
}

SkyColumns::Ground SkyColumns::ground( float x, float y, Loose& loose )
{
	float height = 0.0f, sure = 0.0f;
	loose = {};
	around( x, y, [&]( const Column& column, float share ) {
		height += share * column.height;
		sure += share;
		loose.snow += share * column.loose.snow;
		loose.dust += share * column.loose.dust;
		loose.crossed += share * column.loose.crossed;
		loose.wall += share * column.loose.wall;
	} );
	return sure > 0.0f ? Ground{ height / sure, sure } : Ground{ 0.0f, 0.0f };
}

float SkyColumns::openness( float x, float y, float z )
{
	const Ground below = ground( x, y );
	return below.sure * std::clamp( ( z - below.height ) * ( 1.0f / softness ), 0.0f, 1.0f );
}

float SkyColumns::evenness( float from, float middle, float to )
{
	return 1.0f - Airborne::smooth( 0.5f * wallHeight, wallHeight, fabsf( middle - 0.5f * ( from + to ) ) );
}
