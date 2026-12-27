#include "cg_local.h"
#include "cg_modelshape.h"
#include "../qcommon/qfiles.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace
{
	constexpr float tipShare = 0.985f;		// of the half span: what lies farther out belongs to the tip

	using Face = std::array<Vec3, 3>;

	std::vector<Face> facesOf( const char* model )
	{
		std::vector<Face> faces;
		const FileData file( model );
		if( !file || file.length() < static_cast<long>( sizeof(md3Header_t) ) )
			return faces;
		const byte* data = file.as<byte>();
		const md3Header_t* head = reinterpret_cast<const md3Header_t*>( data );
		const byte* at = data + head->ofsSurfaces;
		for( int s = 0; s < head->numSurfaces; ++s )
		{
			const md3Surface_t* surface = reinterpret_cast<const md3Surface_t*>( at );
			const md3XyzNormal_t* verts = reinterpret_cast<const md3XyzNormal_t*>( at + surface->ofsXyzNormals );
			const md3Triangle_t* triangles = reinterpret_cast<const md3Triangle_t*>( at + surface->ofsTriangles );
			at += surface->ofsEnd;
			for( int t = 0; t < surface->numTriangles; ++t )
			{
				Face& face = faces.emplace_back();
				for( int k = 0; k < 3; ++k )
				{
					const short* xyz = verts[triangles[t].indexes[k]].xyz;
					face[k] = Vec3( xyz[0], xyz[1], xyz[2] ) * MD3_XYZ_SCALE;
				}
			}
		}									// vertices farther out than this fraction of the half span belong to the wing tip
		return faces;
	}

	// 1 = left, -1 = right
	float reachOf( const std::vector<Face>& faces, float side )
	{
		float reach = 0.0f;
		for( const Face& face : faces )
			for( const Vec3& corner : face )
				reach = std::max( reach, corner[1] * side );
		return reach;
	}

	Vec3 tipOf( const std::vector<Face>& faces, float side, float reach )
	{
		Vec3 tip( 0, reach * side, 0 );
		bool found = false;
		for( const Face& face : faces )
			for( const Vec3& corner : face )
			{
				const float out = corner[1] * side;
				if( out < reach * tipShare || out > reach / tipShare || ( found && corner[0] >= tip[0] ) )
					continue;
				tip = corner;
				found = true;
			}
		return tip;
	}
}

std::optional<ModelShape::Waterline> ModelShape::waterline( const char* model, float height )
{	// side: 1 = left wing, -1 = right wing
	Waterline line;
	bool found = false;
	for( const Face& face : facesOf( model ) )
		for( int k = 0; k < 3; ++k )
		{
			const Vec3& a = face[k];
			const Vec3& b = face[( k + 1 ) % 3];
			if( ( a[2] < height ) == ( b[2] < height ) )
				continue;
			const Vec3 cut = a + ( b - a ) * ( ( height - a[2] ) / ( b[2] - a[2] ) );
			line.back = found ? std::min( line.back, cut[0] ) : cut[0];
			line.front = found ? std::max( line.front, cut[0] ) : cut[0];
			line.half = std::max( line.half, fabsf( cut[1] ) );
			found = true;
		}
	return found ? std::optional( line ) : std::nullopt;
}

std::optional<ModelShape::WingTips> ModelShape::wingTips( const char* leftModel, const char* rightModel )
{
	const std::vector<Face> left = facesOf( leftModel ), right = facesOf( rightModel );
	// a longer side is a bad vertex
	const float reach = std::min( reachOf( left, 1.0f ), reachOf( right, -1.0f ) );
	if( reach <= 0.0f )
		return std::nullopt;
	return WingTips{ tipOf( left, 1.0f, reach ), tipOf( right, -1.0f, reach ) };
}
