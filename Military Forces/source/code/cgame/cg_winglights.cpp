#include "cg_local.h"
#include "cg_mapentities.h"
#include "cg_puffs.h"
#include "cg_winglights.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace
{
	constexpr const char* shaderName = "effects/lamp_glow";
	// sky brightness of the map, 0 to 1, set by assets/tools/tag-sky.py
	constexpr const char* skyKey = "_skybrightness";
	constexpr float darkSky = 0.35f;		// maps with a darker sky show the lights (Groundwar at dusk has 0.21)
	constexpr int everywhere = 2;			// value of cg_wingLights that shows the lights on bright maps too

	constexpr float glow = 1.5f;			// radius of the light around a wing or tail lamp, in units
	constexpr float core = 0.45f;			// radius of the nearly white middle, as a fraction of the light's radius
	constexpr float beaconGlow = 1.9f;		// radius of the light around a beacon, in units
	constexpr float towardsView = 0.9f;		// lights are drawn this many units towards the viewer, or the hull cuts into them
	constexpr float leastPixels = 2.2f;		// least radius on screen, in pixels
	constexpr float farPower = 0.22f;		// how fast a light dims once it has its least radius (higher is faster)
	constexpr float farAway = 14000.0f, farFade = 0.6f;	// view distance limit in units / fraction of it at which lights start to fade
	constexpr float strength = 0.9f, coreStrength = 0.8f;	// brightness of the coloured light / of its white middle
	constexpr int beaconPeriod = 1300;		// msec from one flash to the next
	constexpr float flashLength = 0.13f;	// time a flash takes to rise and again to fade, as a fraction of beaconPeriod
	constexpr int apart = 397;				// msec between the flashes of two aircraft
	constexpr float leastAlpha = 1.0f / 255.0f;	// fainter lights are not drawn

	const Vec3 red( 1.0f, 0.10f, 0.06f ), green( 0.08f, 1.0f, 0.30f ), white( 1.0f, 0.95f, 0.84f );

	// Lamp positions in model units: forward, left, up. The right wing mirrors the left
	struct Lamps
	{
		const char*	model;
		Vec3		wing, tail;
		int			beacons;
		Vec3		beacon[2];
	};
	const Lamps lamps[] = {
		{ "a10",			{ -3.0f, 37.9f, 0.3f },		{ -36.4f, 0, 0 },		2, { { -5, 0, 3.5f }, { -5, 0, -2.6f } } },
		{ "b-2",			{ -38.4f, 113.3f, 1.2f },	{ -46.9f, 0, -1.2f },	2, { { -5, 0, 9.9f }, { -5, 0, -5.5f } } },
		{ "f-14",			{ -4.5f, 39.4f, 1.7f },		{ -32.7f, 0, 0.5f },	2, { { -5, 0, 3.9f }, { -5, 0, -1.1f } } },	// wing lamps are painted on the texture
		{ "f-15",			{ -9.4f, 28.9f, 0.1f },		{ -28.8f, 7.6f, 13.5f }, 2, { { -5, 0, 1.2f }, { 0, 0, -4.6f } } },
		{ "f-16",			{ -2.4f, 20.9f, -0.4f },	{ -23.7f, 0, 5.0f },	2, { { -26.0f, 0, 14.9f }, { -5, 0, -4.2f } } },
		{ "f-18",			{ -2.8f, 27.1f, -0.1f },	{ -20.7f, -8.6f, 10.3f }, 2, { { -5, 0, 2.6f }, { -5, 0, -3.8f } } },
		{ "f-5",			{ -1.5f, 16.4f, -0.6f },	{ -19.6f, 0, 10.8f },	2, { { -5, 0, 3.8f }, { -5, 0, -1.6f } } },	// wing lamps are painted on the texture
		{ "f-22",			{ -7.2f, 27.0f, -0.3f },	{ -12.4f, 12.4f, 12.6f }, 2, { { -5, 0, 1.2f }, { -5, 0, -3.8f } } },
		{ "gr7",			{ -7.7f, 20.0f, -0.1f },	{ -30.4f, 0, 3.3f },	2, { { -5, 0, 4.7f }, { -5, 0, -2.4f } } },
		{ "jas-39",			{ -9.0f, 19.1f, 0 },		{ -21.3f, 0, 12.3f },	2, { { 0, 0, 3.6f }, { 0, 0, -4.5f } } },
		{ "su-27",			{ -5.2f, 29.5f, -1.0f },	{ -38.8f, 0, -0.4f },	2, { { -5, 0, 1.4f }, { -5, 0, -2.2f } } },
		{ "yf-23",			{ 0, 27.5f, 0 },			{ -37.2f, 0, -0.3f },	2, { { -5, 0, 1.2f }, { -5, 0, -2.1f } } },
		// WW2 aircraft have no beacons
		{ "b17g",			{ -0.7f, 67.7f, 2.8f },		{ -62.5f, 0, 3.7f },	0, {} },
		{ "bf-109g",		{ -0.6f, 22.1f, 0.9f },		{ -27.5f, 0, 2.9f },	0, {} },
		{ "fw190a8",		{ -0.8f, 23.8f, 0.6f },		{ -28.7f, 0, 1.1f },	0, {} },
		{ "p-51d",			{ 0, 26.1f, 1.5f },			{ -29.2f, 0, 3.8f },	0, {} },
		{ "spitfire_mk5b",	{ -0.3f, 26.1f, 0.7f },		{ -29.8f, 0, 3.9f },	0, {} },
		{ "comanche",		{ -37.0f, 6.6f, 7.3f },		{ -39.3f, 0.3f, -0.9f },	2, { { -8, 0, 4.6f }, { -5, 0, -4.9f } } },
		{ "mi-24",			{ -4.7f, 14.9f, -3.6f },	{ -47.6f, 0, 9.6f },	2, { { -20, 0, 3.7f }, { -5, 0, -6.9f } } },
		{ "mi-35",			{ -4.7f, 14.9f, -3.6f },	{ -47.6f, 0, 9.6f },	2, { { -20, 0, 3.7f }, { -5, 0, -6.9f } } },
		{ "uh-1",			{ -3.0f, 5.2f, 0 },			{ -38.6f, 0, 5.9f },	2, { { -10, 0, 5.2f }, { 4, 0, -3.6f } } },	// wing lamps are on the sides of the cabin
	};

	qhandle_t shader;
	bool dark;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	bool skyIsDark()
	{
		bool found = false;
		MapEntities::eachKey( [&found]( int entity, std::string_view key, const char* value )
		{
			if( entity == 0 && key == skyKey )
				found = atof( value ) < darkSky;
			return entity == 0;
		} );
		return found;
	}

	const Lamps* lampsOf( const char* model )
	{
		const Lamps* found = std::find_if( std::begin( lamps ), std::end( lamps ), [model]( const Lamps& l ) { return !Q_stricmp( l.model, model ); } );
		return found == std::end( lamps ) ? nullptr : found;
	}

	void lamp( const Vec3& place, const Vec3& colour, float radius, float bright )
	{
		const Vec3 to = Vec3( cg.refdef.vieworg ) - place;
		const float distance = std::max( to.length(), 1.0f );
		const float pixel = 2.0f * tanf( DEG2RAD( cg.refdef.fov_x ) * 0.5f ) / std::max( cg.refdef.width, 1 ) * distance;
		const float drawn = std::max( radius, leastPixels * pixel );
		bright *= powf( radius / drawn, farPower ) * ( 1.0f - smooth( ( distance / farAway - farFade ) / ( 1.0f - farFade ) ) );
		if( bright < leastAlpha )
			return;
		const Vec3 at = place + to * ( std::min( towardsView, distance * 0.5f ) / distance );
		WingLights::spot( at, drawn, colour, bright * strength );
		WingLights::spot( at, drawn * core, white, bright * coreStrength );
	}

	Vec3 onHull( const VehicleMotion& motion, const Vec3& v )
	{
		return motion.origin + motion.axis[0] * v[0] + motion.axis[1] * v[1] + motion.axis[2] * v[2];
	}

	Vec3 swung( const Vec3& place, const completeVehicleData_t& veh, const char* wing, float angle )
	{
		orientation_t tag;
		char name[MAX_QPATH];
		Q_strncpyz( name, wing, sizeof(name) );
		if( !refExport.LerpTag( &tag, veh.handle[BP_PLANE_BODY], 0, 0, 1.0f, name ) )
			return place;
		const Vec3 pivot( tag.origin ), arm = place - pivot;
		const float c = cosf( DEG2RAD( angle ) ), s = sinf( DEG2RAD( angle ) );
		return pivot + Vec3( arm[0] * c - arm[1] * s, arm[0] * s + arm[1] * c, arm[2] );
	}
}

void WingLights::registerMedia()
{
	shader = refExport.RegisterShader( shaderName );
	dark = skyIsDark();
}

void WingLights::spot( const Vec3& at, float radius, const Vec3& colour, float bright )
{
	const Vec3 left = Vec3( cg.refdef.viewaxis[1] ) * radius, up = Vec3( cg.refdef.viewaxis[2] ) * radius;
	polyVert_t verts[4];
	for( int i = 0; i < 4; ++i )
	{
		const bool right = i == 1 || i == 2, top = i >= 2;
		const Vec3 corner = at + left * ( right ? -1.0f : 1.0f ) + up * ( top ? 1.0f : -1.0f );
		corner.copyTo( verts[i].xyz );
		verts[i].st[0] = right;
		verts[i].st[1] = top;
		for( int k = 0; k < 3; ++k )
			verts[i].modulate[k] = static_cast<byte>( std::clamp( colour[k] * bright, 0.0f, 1.0f ) * 255.0f );
		verts[i].modulate[3] = 255;
	}
	refExport.AddPolyToScene( shader, 4, verts, 1 );
}

// only for the own vehicle and teammates, because lights would give a player away to the enemy
static bool ownOrTeammate( int entity )
{
	const playerState_t& player = cg.snap->ps;
	if( entity == player.clientNum )
		return true;
	return cgs.gametype >= GT_TEAM && entity >= 0 && entity < MAX_CLIENTS && CGame::apparentTeam( entity, player.persistant[PERS_TEAM] ) == player.persistant[PERS_TEAM];
}

void WingLights::show( const VehicleMotion& motion, float swing )
{
	if( !cg_wingLights.integer || !( dark || cg_wingLights.integer == everywhere ) || !shader || Puffs::distanceToView( motion.origin ) > farAway )
		return;
	if( motion.entity == cg.snap->ps.clientNum && !cg.renderingThirdPerson )
		return;
	if( !ownOrTeammate( motion.entity ) )
		return;
	const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
	const Lamps* has = lampsOf( veh.modelName );
	if( !has )
		return;
	Vec3 left = has->wing, right( has->wing[0], -has->wing[1], has->wing[2] );
	if( veh.caps & HC_SWINGWING )
	{
		left = swung( left, veh, "tag_wingL", swing );
		right = swung( right, veh, "tag_wingR", -swing );
	}
	lamp( onHull( motion, left ), red, glow, 1.0f );
	lamp( onHull( motion, right ), green, glow, 1.0f );
	lamp( onHull( motion, has->tail ), white, glow, 1.0f );
	const float phase = static_cast<float>( ( cg.time + motion.entity * apart ) % beaconPeriod ) / beaconPeriod;
	const float flash = 1.0f - smooth( fabsf( phase / flashLength - 1.0f ) );
	if( flash > 0.0f )
		for( int i = 0; i < has->beacons; ++i )
			lamp( onHull( motion, has->beacon[i] ), red, beaconGlow, flash );
}
