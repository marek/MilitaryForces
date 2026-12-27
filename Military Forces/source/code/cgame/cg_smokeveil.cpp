#include "cg_local.h"
#include "cg_smokeveil.h"
#include <algorithm>
#include <vector>

namespace
{
	constexpr float leastAlpha = 0.02f;		// clouds with less alpha are ignored
	constexpr float thinnest = 0.01f;		// fraction still visible, below this the place counts as hidden

	struct Cloud
	{
		Vec3	way;				// unit vector from the viewer to the centre of the cloud
		float	distance;
		float	radius;
		float	alpha;
	};
	std::vector<Cloud> clouds;
}

void SmokeVeil::clear()
{
	clouds.clear();
}

void SmokeVeil::add( const Vec3& at, float radius, float alpha )
{
	const Vec3 to = at - Vec3( cg.refdef.vieworg );
	const float distance = to.length();
	if( alpha < leastAlpha || radius <= 0.0f || distance <= 0.0f )
		return;
	clouds.push_back( { to * ( 1.0f / distance ), distance, radius, std::min( alpha, 1.0f ) } );
}

float SmokeVeil::letsThrough( const Vec3& place )
{
	const Vec3 to = place - Vec3( cg.refdef.vieworg );
	const float distance = to.length();
	if( distance <= 0.0f )
		return 1.0f;
	const Vec3 way = to * ( 1.0f / distance );
	float share = 1.0f;
	for( const Cloud& cloud : clouds )
	{
		const float into = distance - cloud.distance + cloud.radius;
		const float along = way.dot( cloud.way );
		if( into <= 0.0f || along <= 0.0f )
			continue;
		const float aside = std::max( 1.0f - along * along, 0.0f ) * cloud.distance * cloud.distance;
		const float reach = cloud.radius * cloud.radius;
		if( aside >= reach )
			continue;
		const float middle = 1.0f - aside / reach;
		const float depth = std::min( into / ( 2.0f * cloud.radius ), 1.0f );
		share *= 1.0f - cloud.alpha * middle * depth;
		if( share < thinnest )
			return 0.0f;
	}
	return share;
}
