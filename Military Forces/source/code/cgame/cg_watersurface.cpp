#include "cg_local.h"
#include "cg_watersurface.h"

namespace
{
	constexpr float shoreDepth = 0.6f;		// in units, water shallower than this counts as land
}

std::optional<float> WaterSurface::below( const Vec3& from, float depth, int skip )
{
	trace_t hit;
	const Vec3 end = from - Vec3( 0, 0, depth );
	CGame::trace( &hit, from, nullptr, nullptr, end, skip, MASK_SOLID | MASK_WATER );
	if( hit.startsolid || hit.fraction >= 1.0f || !( hit.contents & MASK_WATER ) )
		return std::nullopt;
	return hit.endpos[2];
}

std::optional<float> WaterSurface::around( const Vec3& point, float above, float under )
{
	trace_t hit;
	const Vec3 from = point + Vec3( 0, 0, above ), end = point - Vec3( 0, 0, under );
	CollisionModel::boxTrace( &hit, from, end, nullptr, nullptr, 0, MASK_WATER, false );
	if( hit.startsolid || hit.fraction >= 1.0f )
		return std::nullopt;
	return hit.endpos[2];
}

bool WaterSurface::wet( const Vec3& point )
{
	return ( CollisionModel::pointContents( point, 0 ) & MASK_WATER ) != 0;
}

float WaterSurface::openFrom( const Vec3& surface, const Vec3& way, float length )
{
	trace_t hit;
	const Vec3 from = surface - Vec3( 0, 0, shoreDepth ), end = from + way * length;
	CGame::trace( &hit, from, nullptr, nullptr, end, ENTITYNUM_NONE, CONTENTS_SOLID );
	return hit.startsolid ? 0.0f : hit.fraction * length;
}
