#include "cg_burner.h"
#include "cg_winglights.h"
#include <cmath>

namespace
{
	constexpr float smallEngine = 0.43f;			// flame size of a small engine, as a fraction of a large one
	constexpr int spots = 18;						// glow spots per flame, close enough together to look like one glow
	constexpr float reach = 34.0f;					// length of the glow behind the nozzle, in units
	constexpr float wide = 3.6f, narrow = 1.9f;		// radius of the glow at the nozzle / at its far end, in units
	constexpr float bright = 0.34f;					// brightness of one spot, low because several spots overlap
	constexpr float fromBehind = 0.35f;				// brightness factor when looking straight along the flame, where all spots overlap
	const Vec3 hot( 1.0f, 0.30f, 0.12f ), cool( 0.85f, 0.05f, 0.02f );

	void glow( const Vec3& nozzle, const Vec3& back, float size )
	{
		const Vec3 look = ( nozzle - Vec3( cg.refdef.vieworg ) ).normalized();
		const float along = fabsf( look.dot( back ) );
		const float strength = bright * ( 1.0f + ( fromBehind - 1.0f ) * along * along );
		for( int i = 0; i < spots; ++i )
		{
			const float share = ( i + 0.5f ) / spots, left = 1.0f - share;
			WingLights::spot( nozzle + back * ( reach * size * share ), size * ( narrow + ( wide - narrow ) * left ), cool + ( hot - cool ) * left, strength * left );
		}
	}
}

void Burner::show( refEntity_t& flame, unsigned int kind, int vehicleEntity )
{
	const Vec3 nozzle( flame.origin ), back = Vec3( flame.axis[0] ) * -1.0f;
	const float size = kind == AB_RED_SMALL ? smallEngine : 1.0f;
	if( size != 1.0f )
	{
		for( vec3_t& side : flame.axis )
			VectorScale( side, size, side );
		flame.nonNormalizedAxes = true;
	}
	flame.hModel = cgs.media.afterburner[kind];
	CGame::addVehiclePart( &flame );

	const bool ownCockpit = vehicleEntity == cg.snap->ps.clientNum && !cg.renderingThirdPerson;
	if( ( kind == AB_RED || kind == AB_RED_SMALL ) && !ownCockpit )
		glow( nozzle, back, size );
}
