#include "cg_local.h"
#include "cg_groundcover.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
	constexpr float cellSize = 256.0f;
	constexpr float sameHeight = 6.0f;		// units, a drawn triangle this far above or below the traced ground still counts as that ground
	constexpr float leastUp = 0.4f;			// z of the surface normal, steeper triangles are ignored
	constexpr int minGridSide = 1, maxGridSide = 1024;
	constexpr float colourRange = 255.0f;
	constexpr int alphaChannel = 3;

	struct Triangle
	{
		Vec3 corner[3];
		float alpha[3];
		GroundKind under, over;
		int shader;
	};

	std::vector<Triangle> triangles;
	std::vector<std::string> shaderNames;
	std::vector<int> cellStart, cellTriangles;	// the triangles of cell c are cellTriangles[cellStart[c]] up to cellStart[c + 1]
	float gridMins[2], gridSize[2];
	int gridSide[2];

	void addTriangle( const drawVert_t& a, const drawVert_t& b, const drawVert_t& c, int surfaceFlags, int shader )
	{
		const Vec3 pa( a.xyz ), pb( b.xyz ), pc( c.xyz );
		const Vec3 normal = ( pb - pa ).cross( pc - pa ).normalized();
		if( fabsf( normal.z() ) < leastUp )
			return;
		const auto alpha = []( const drawVert_t& v ) { return v.color[alphaChannel] / colourRange; };
		triangles.push_back( { { pa, pb, pc }, { alpha( a ), alpha( b ), alpha( c ) },
			groundOf( surfaceFlags ), overgroundOf( surfaceFlags ), shader } );
	}

	void readTriangles( const byte* bsp, long length )
	{
		const dheader_t* header = reinterpret_cast<const dheader_t*>( bsp );
		if( length < static_cast<long>( sizeof( *header ) ) )
			return;
		const auto lump = [&]<typename T>( int which, const T*& data, int& count )
		{
			data = reinterpret_cast<const T*>( bsp + header->lumps[which].fileofs );
			count = header->lumps[which].filelen / sizeof( T );
		};
		const dshader_t* shaders; const drawVert_t* verts; const int* indexes; const dsurface_t* drawn;
		int numShaders, numVerts, numIndexes, numDrawn;
		lump( LUMP_SHADERS, shaders, numShaders );
		lump( LUMP_DRAWVERTS, verts, numVerts );
		lump( LUMP_DRAWINDEXES, indexes, numIndexes );
		lump( LUMP_SURFACES, drawn, numDrawn );

		shaderNames.resize( numShaders );
		for( int i = 0; i < numShaders; ++i )
			if( groundOf( shaders[i].surfaceFlags ) != GroundKind::UNSAID )
				shaderNames[i] = shaders[i].shader;

		for( int i = 0; i < numDrawn; ++i )
		{
			const dsurface_t& s = drawn[i];
			const int flags = s.shaderNum >= 0 && s.shaderNum < numShaders ? shaders[s.shaderNum].surfaceFlags : 0;
			if( groundOf( flags ) == GroundKind::UNSAID )
				continue;
			const drawVert_t* v = verts + s.firstVert;
			if( s.surfaceType == MST_PATCH )
			{
				for( int y = 0; y + 1 < s.patchHeight; ++y )
				{
					for( int x = 0; x + 1 < s.patchWidth; ++x )
					{
						const drawVert_t* corner = v + y * s.patchWidth + x;
						addTriangle( corner[0], corner[1], corner[s.patchWidth], flags, s.shaderNum );
						addTriangle( corner[1], corner[s.patchWidth + 1], corner[s.patchWidth], flags, s.shaderNum );
					}
				}
			}
			else if( s.surfaceType == MST_PLANAR || s.surfaceType == MST_TRIANGLE_SOUP )
			{
				for( int k = 0; k + 2 < s.numIndexes; k += 3 )
				{
					const int* corner = indexes + s.firstIndex + k;
					addTriangle( v[corner[0]], v[corner[1]], v[corner[2]], flags, s.shaderNum );
				}
			}
		}
	}

	int cellOf( float at, int axis )
	{
		return std::clamp( static_cast<int>( ( at - gridMins[axis] ) / gridSize[axis] ), 0, gridSide[axis] - 1 );
	}

	template<typename Visit> void eachCell( const Triangle& t, Visit visit )
	{
		int from[2], to[2];
		for( int axis = 0; axis < 2; ++axis )
		{
			from[axis] = cellOf( std::min( { t.corner[0][axis], t.corner[1][axis], t.corner[2][axis] } ), axis );
			to[axis] = cellOf( std::max( { t.corner[0][axis], t.corner[1][axis], t.corner[2][axis] } ), axis );
		}
		for( int y = from[1]; y <= to[1]; ++y )
			for( int x = from[0]; x <= to[0]; ++x )
				visit( y * gridSide[0] + x );
	}

	void buildGrid()
	{
		for( int axis = 0; axis < 2; ++axis )
		{
			float low = triangles[0].corner[0][axis], high = low;
			for( const Triangle& t : triangles )
			{
				for( const Vec3& corner : t.corner )
				{
					low = std::min( low, corner[axis] );
					high = std::max( high, corner[axis] );
				}
			}
			gridMins[axis] = low;
			gridSide[axis] = std::clamp( static_cast<int>( ( high - low ) / cellSize ) + 1, minGridSide, maxGridSide );
			gridSize[axis] = std::max( cellSize, ( high - low ) / gridSide[axis] );
		}
		cellStart.assign( gridSide[0] * gridSide[1] + 1, 0 );
		for( const Triangle& t : triangles )
			eachCell( t, [&]( int cell ) { ++cellStart[cell + 1]; } );
		for( size_t i = 1; i < cellStart.size(); ++i )
			cellStart[i] += cellStart[i - 1];
		cellTriangles.resize( cellStart.back() );
		std::vector<int> next( cellStart.begin(), cellStart.end() - 1 );
		for( size_t i = 0; i < triangles.size(); ++i )
			eachCell( triangles[i], [&]( int cell ) { cellTriangles[next[cell]++] = i; } );
	}

	bool sharesAt( const Triangle& t, const Vec3& p, float share[3] )
	{
		const Vec3 &a = t.corner[0], &b = t.corner[1], &c = t.corner[2];
		const float whole = ( b[1] - c[1] ) * ( a[0] - c[0] ) + ( c[0] - b[0] ) * ( a[1] - c[1] );
		if( whole == 0.0f )
			return false;
		share[0] = ( ( b[1] - c[1] ) * ( p[0] - c[0] ) + ( c[0] - b[0] ) * ( p[1] - c[1] ) ) / whole;
		share[1] = ( ( c[1] - a[1] ) * ( p[0] - c[0] ) + ( a[0] - c[0] ) * ( p[1] - c[1] ) ) / whole;
		share[2] = 1.0f - share[0] - share[1];
		return share[0] >= 0.0f && share[1] >= 0.0f && share[2] >= 0.0f;
	}
}

void GroundCoverMap::load( const char* bspName )
{
	triangles.clear();
	shaderNames.clear();
	cellStart.clear();
	cellTriangles.clear();
	if( const FileData bsp( bspName ); bsp )
		readTriangles( bsp.as<byte>(), bsp.length() );
	if( !triangles.empty() )
		buildGrid();
	Common::printf( "%d drawn triangles that name their ground\n", static_cast<int>( triangles.size() ) );
}

const std::vector<std::string>& GroundCoverMap::shaders()
{
	return shaderNames;
}

GroundMix GroundCoverMap::mixAt( const Vec3& point, int surfaceFlags )
{
	GroundMix mix;
	mix.under = mix.over = groundOf( surfaceFlags );
	if( cellStart.empty() )
		return mix;
	const int cell = cellOf( point[1], 1 ) * gridSide[0] + cellOf( point[0], 0 );
	float nearest = sameHeight;
	for( int i = cellStart[cell]; i < cellStart[cell + 1]; ++i )
	{
		const Triangle& t = triangles[cellTriangles[i]];
		float share[3];
		if( !sharesAt( t, point, share ) )
			continue;
		const float off = fabsf( share[0] * t.corner[0][2] + share[1] * t.corner[1][2] + share[2] * t.corner[2][2] - point[2] );
		if( off >= nearest )
			continue;
		nearest = off;
		mix.under = t.under;
		mix.over = t.over;
		mix.shader = t.shader;
		mix.share = t.over != GroundKind::UNSAID ? share[0] * t.alpha[0] + share[1] * t.alpha[1] + share[2] * t.alpha[2] : 0.0f;
	}
	return mix;
}
