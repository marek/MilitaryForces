#include "cg_local.h"
#include "cg_pickups.h"

#include <string>

namespace {

// units below a falling pick-up to search for the ground
constexpr float GROUND_REACH = 2048.0f;
// units above the ground at which a falling pick-up starts to tilt to the slope and to cast a shadow
constexpr float NEAR_GROUND = 24.0f;
// units, a resting pick-up this close to the ground counts as lying on it, its box can rest on an edge
constexpr float RIM = 2.0f * ITEM_RADIUS;
// units of gap to ignore, the server can leave a resting pick-up 1 unit above the ground
constexpr float REST_GAP = 2.0f;
// degrees a pick-up is turned away from facing the viewer
constexpr float ASIDE = -25.0f;
// pick-ups side by side face slightly different ways: number of angles, degrees between two angles
constexpr int	TURNS = 5;
constexpr float TURN_APART = 7.0f;
// z of the ground's normal, less is a wall
constexpr float STEEPEST = 0.5f;
// units above the ground where the light is sampled, inside the ground it is black
constexpr float LIT_FROM = 5.0f;

struct Stand {
	Vec3	foot;
	Vec3	up;
	float	over;		// units between the foot and the ground
};

float restingHeight( const Vec3& normal ) {
	return ITEM_RADIUS * ( 1.0f + ( fabs( normal[0] ) + fabs( normal[1] ) ) / normal[2] );
}

Stand standOn( const entityState_t& item, const Vec3& origin ) {
	Stand stand = { origin, Vec3( 0, 0, 1 ), GROUND_REACH };
	stand.foot[2] -= ITEM_RADIUS;

	trace_t ground;
	const Vec3 below = origin - Vec3( 0, 0, GROUND_REACH );
	CGame::trace( &ground, origin, vec3_origin, vec3_origin, below, item.number, MASK_PLAYERSOLID & ~CONTENTS_BODY );
	if ( ground.startsolid || ground.fraction >= 1.0f || ground.plane.normal[2] < STEEPEST )
		return stand;

	const Vec3 normal( ground.plane.normal );
	float over = std::max( 0.0f, origin[2] - ground.endpos[2] - restingHeight( normal ) - REST_GAP );
	if ( item.pos.trType == trType_t::TR_STATIONARY && over < RIM )
		over = 0;

	const float lean = std::max( 0.0f, 1.0f - over / NEAR_GROUND );
	stand.up = lerp( Vec3( 0, 0, 1 ), normal, lean ).normalized();
	stand.foot[2] = ground.endpos[2] + over;
	stand.over = over;
	return stand;
}

void standUpright( const Vec3& up, float yaw, vec3_t axis[3] ) {
	const Vec3 ahead( cos( DEG2RAD( yaw ) ), sin( DEG2RAD( yaw ) ), 0 );
	const Vec3 left = up.cross( ahead ).normalized();
	left.cross( up ).copyTo( axis[0] );
	left.copyTo( axis[1] );
	up.copyTo( axis[2] );
}

}

qhandle_t Pickups::registerShade( const char* model ) {
	std::string name( model );
	name.insert( name.rfind( '.' ), "_shade" );
	return refExport.RegisterModel( name.c_str() );
}

float Pickups::yawTowards( const entityState_t& item, const Vec3& viewer ) {
	const Vec3 to = viewer - Vec3( item.pos.trBase );
	return RAD2DEG( atan2( to[1], to[0] ) ) + ASIDE + ( item.number % TURNS - TURNS / 2 ) * TURN_APART;
}

void Pickups::addToScene( const entityState_t& item, const Vec3& origin, float yaw, int sinceSpawned ) {
	const itemInfo_t& info = cg_items[item.modelindex];
	const Stand stand = standOn( item, origin );

	refEntity_t ent = {};
	ent.hModel = info.model;
	standUpright( stand.up, yaw, ent.axis );
	VectorCopy( stand.foot, ent.origin );
	VectorCopy( stand.foot, ent.oldorigin );
	( stand.foot + stand.up * LIT_FROM ).copyTo( ent.lightingOrigin );
	ent.renderfx = RF_LIGHTING_ORIGIN;
	ent.shaderRGBA[0] = ent.shaderRGBA[1] = ent.shaderRGBA[2] = ent.shaderRGBA[3] = 255;

	if ( sinceSpawned >= 0 && sinceSpawned < ITEM_SCALEUP_TIME ) {
		const float grown = static_cast<float>( sinceSpawned ) / ITEM_SCALEUP_TIME;
		for ( vec3_t& axis : ent.axis )
			VectorScale( axis, grown, axis );
		ent.nonNormalizedAxes = true;
	}
	refExport.AddRefEntityToScene( &ent );

	if ( stand.over < NEAR_GROUND ) {
		refEntity_t shade = ent;
		shade.hModel = info.shade;
		shade.renderfx |= RF_NOSHADOW;
		VectorCopy( stand.foot, shade.origin );
		shade.origin[2] -= stand.over;
		VectorCopy( shade.origin, shade.oldorigin );
		shade.shaderRGBA[3] = static_cast<byte>( 255 * ( 1.0f - stand.over / NEAR_GROUND ) );
		refExport.AddRefEntityToScene( &shade );
	}
}
