#include "cg_local.h"
#include "cg_dustcolour.h"
#include "cg_groundcover.h"
#include "cg_struck.h"
#include "cg_wind.h"
#include <algorithm>

namespace
{
	constexpr float leastUp = 0.4f;			// less is a wall
	const Vec3 sprayColour( 0.90f, 0.93f, 0.95f );
	const Vec3 underGrass( 0.52f, 0.43f, 0.31f );
	constexpr float earthInGrass = 0.75f;
	constexpr float driftHeight = 12.0f;	// no wind at the ground
}

Vec3 airDrift( const Vec3& point )
{
	return Wind::airAt( point + Vec3( 0.0f, 0.0f, driftHeight ), cg.time );
}

Struck::What Struck::entity( int number )
{
	if( number < 0 || number >= ENTITYNUM_MAX_NORMAL )
		return What::GROUND;
	const entityState_t& state = cg_entities[number].currentState;
	int vehicle = -1;
	if( state.eType == ET_VEHICLE && state.clientNum >= 0 && state.clientNum < MAX_CLIENTS )
		vehicle = cgs.clientinfo[state.clientNum].vehicle;
	else if( state.eType == ET_MISC_VEHICLE )
		return What::VEHICLE;
	if( vehicle < 0 || vehicle >= bg_numberOfVehicles )
		return What::GROUND;
	return availableVehicles[vehicle].cat & CAT_LQM ? What::LQM : What::VEHICLE;
}

Struck Struck::water( const Vec3& surface )
{
	Struck struck;
	struck.what = What::WATER;
	struck.place = surface;
	struck.dust = sprayColour;
	return struck;
}

Struck Struck::between( const Vec3& from, const Vec3& to, int skip )
{
	trace_t hit;
	CGame::trace( &hit, from, nullptr, nullptr, to, skip, MASK_SHOT | MASK_WATER );
	if( hit.startsolid || hit.fraction >= 1.0f || ( hit.surfaceFlags & SURF_SKY ) )
		return {};
	if( hit.contents & MASK_WATER )
		return water( Vec3( hit.endpos ) );
	Struck struck;
	struck.what = entity( hit.entityNum );
	struck.place = Vec3( hit.endpos );
	struck.normal = Vec3( hit.plane.normal );
	const GroundMix mix = GroundCoverMap::mixAt( struck.place, hit.surfaceFlags );
	const int layer = random() < mix.share ? 1 : 0;
	struck.ground = layer ? mix.over : mix.under;
	if( hit.surfaceFlags & SURF_METALSTEPS )
		struck.ground = GroundKind::METAL;
	struck.dust = DustColours::of( struck.ground, mix.shader, layer );
	if( struck.ground == GroundKind::GRASS )
		struck.dust = lerp( struck.dust, underGrass, earthInGrass );
	return struck;
}

bool Struck::hard() const
{
	switch( ground )
	{
	case GroundKind::SAND:
	case GroundKind::EARTH:
	case GroundKind::SNOW:
	case GroundKind::GRASS:
		return what == What::VEHICLE;
	default:
		return what == What::GROUND || what == What::VEHICLE;
	}
}

float Struck::heightAt( const Vec3& point ) const
{
	if( normal[2] < leastUp )
		return place[2];
	return place[2] - ( normal[0] * ( point[0] - place[0] ) + normal[1] * ( point[1] - place[1] ) ) / normal[2];
}
