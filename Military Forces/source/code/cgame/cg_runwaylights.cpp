#include "cg_local.h"
#include "cg_mapentities.h"
#include "cg_runwaylights.h"
#include "cg_smokeveil.h"
#include "../qcommon/collision_model.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace
{
	constexpr const char* shaderName = "effects/lamp_glow";
	constexpr const char* className = "misc_runwaylights";
	constexpr const char* rowKey = "row";				// row1, row2, ...
	constexpr const char* skyKey = "_skybrightness";	// 0 to 1, set by assets/tools/tag-sky.py
	constexpr float nightSky = 0.25f, daySky = 0.55f;	// sky brightness up to which lamps look as at night / from which they look as by day

	// radius in units, the lamp looks about half this big because its picture fades out
	constexpr float core = 1.5f;			// the bright lamp itself
	constexpr float halo = 6.5f;			// the glare around it
	// least size on screen in pixels, for a screen of plainHeight pixels
	constexpr float corePixels = 3.2f, haloPixels = 9.0f, plainHeight = 1080.0f;
	constexpr float farPower = 0.08f;		// how fast a lamp dims once it has its least size (higher is faster)
	constexpr float leastGapPixels = 5.5f, roomFull = 1.35f;	// lamps closer together on screen than this are skipped / multiple of it at which they are fully bright
	constexpr float farAway = 26000.0f, farFade = 0.5f;		// view distance limit in units / fraction of it at which lamps start to fade
	constexpr float nightHalo = 0.6f, dayHalo = 0.45f;		// brightness of the glare at night / by day
	constexpr float dayCore = 0.95f;		// brightness of the lamp by day, as a fraction of the night
	constexpr float white = 0.65f;			// radius of the white middle of a coloured lamp, as a fraction of core
	// A lamp shines along the runway in both directions and is dimmer from the side
	constexpr float fromTheSide = 0.75f, beamEdge = 0.55f, beamFull = 0.93f;	// brightness from the side / cosines of the angle where the beam ends / where it is at full brightness
	constexpr float fromAbove = 0.9f;		// brightness seen from straight above
	constexpr float poolLong = 11.0f, poolWide = 5.0f, poolStrength = 0.16f, poolFar = 1700.0f;	// light on the ground: half length and half width in units / brightness / view distance limit in units
	constexpr float aboveGround = 0.12f, abovePerUnit = 0.0004f;	// height of the lamp picture above the ground, in units / extra per unit of view distance
	constexpr float overPaving = 2.0f;		// units above the lamp at which its visibility cluster is looked up
	constexpr float sameLine = 3.0f, sameWay = 0.999f;	// rows count as one line up to this sideways offset in units / from this cosine between them
	// brightness left behind dense smoke: of the lamp / of the glare
	constexpr float throughSmoke = 0.3f, glareThroughSmoke = 0.45f;
	constexpr float leastAlpha = 1.0f / 255.0f;	// fainter pictures are not drawn

	struct Colour
	{
		const char*	name;
		Vec3		light, glare;		// colour of the lamp / of the glare around it
	};
	const Colour colours[] = {
		{ "white",	{ 1.0f, 0.88f, 0.62f },		{ 1.0f, 0.60f, 0.20f } },
		{ "red",	{ 1.0f, 0.10f, 0.05f },		{ 1.0f, 0.10f, 0.05f } },
		{ "green",	{ 0.10f, 1.0f, 0.42f },		{ 0.10f, 1.0f, 0.42f } },
		{ "yellow",	{ 1.0f, 0.66f, 0.12f },		{ 1.0f, 0.50f, 0.08f } },
		{ "blue",	{ 0.12f, 0.28f, 1.0f },		{ 0.12f, 0.28f, 1.0f } },
	};

	// a row of evenly spaced lamps
	struct Row
	{
		Vec3	first, step;
		int		count;
		Vec3	along, normal;		// direction of the runway at the row / up from its surface
		const Colour*	ahead;		// colour seen when looking along the runway direction
		const Colour*	back;		// colour seen when looking the other way
		Vec3	line;				// direction to the neighbouring lamps: along the row, or across the runway for a single lamp
		std::vector<int>	clusters;	// visibility cluster of each lamp
		std::vector<float>	room;	// distance from each lamp to the nearest one that stays when lamps are skipped, in units
	};

	std::vector<Row> rows;
	qhandle_t shader;
	float night;
	std::vector<polyVert_t> verts;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	const Colour* colourNamed( const char* name )
	{
		for( const Colour& c : colours )
			if( !Q_stricmp( c.name, name ) )
				return &c;
		return nullptr;
	}

	// format: "x y z  x y z  count  colour [colour from behind]", first and last lamp
	bool readRow( const char* text, Row& row )
	{
		Vec3 last;
		char ahead[16], back[16];
		const int found = sscanf( text, "%f %f %f %f %f %f %d %15s %15s", &row.first[0], &row.first[1], &row.first[2],
			&last[0], &last[1], &last[2], &row.count, ahead, back );
		if( found < 8 || row.count < 1 )
			return false;
		const Colour* a = colourNamed( ahead );
		const Colour* b = found > 8 ? colourNamed( back ) : a;
		if( !a || !b )
			return false;
		row.ahead = a;
		row.back = b;
		const Vec3 way = last - row.first;
		row.step = row.count > 1 ? way * ( 1.0f / ( row.count - 1 ) ) : Vec3();
		row.along = way.length() > 0.0f ? way * ( 1.0f / way.length() ) : Vec3( 1, 0, 0 );
		const Vec3 up = Vec3( 0, 0, 1 ) - row.along * row.along[2];
		row.normal = up * ( 1.0f / std::max( up.length(), 0.001f ) );
		row.line = row.count > 1 ? row.along : row.normal.cross( row.along );
		return true;
	}

	int clusterAt( const Vec3& place )
	{
		return CollisionModel::leafCluster( CollisionModel::pointLeafnum( place ) );
	}

	bool reaches( const byte* seen, int cluster )
	{
		return !seen || cluster < 0 || ( seen[cluster >> 3] & ( 1 << ( cluster & 7 ) ) );
	}

	// order in which lamps are skipped, so that the gaps stay even
	void spread( const std::vector<float>& at, std::vector<float>& room )
	{
		const auto [first, last] = std::minmax_element( at.begin(), at.end() );
		const float from = *first, to = *last;
		room.assign( at.size(), farAway );
		std::vector<float> nearest( at.size() );
		for( size_t i = 0; i < at.size(); ++i )
			nearest[i] = std::min( at[i] - from, to - at[i] );
		for( ;; )
		{
			const size_t next = std::max_element( nearest.begin(), nearest.end() ) - nearest.begin();
			if( nearest[next] <= 0.0f )
				break;
			room[next] = nearest[next];
			for( size_t i = 0; i < at.size(); ++i )
				nearest[i] = std::min( nearest[i], fabsf( at[i] - at[next] ) );
		}
	}

	void measureRoom()
	{
		std::vector<bool> done( rows.size(), false );
		for( size_t r = 0; r < rows.size(); ++r )
		{
			if( done[r] )
				continue;
			const Row& row = rows[r];
			std::vector<size_t> together;
			std::vector<float> at, room;
			for( size_t o = r; o < rows.size(); ++o )
			{
				const Row& other = rows[o];
				const Vec3 to = other.first - row.first;
				const float along = to.dot( row.line );
				if( done[o] || fabsf( other.line.dot( row.line ) ) < sameWay || ( to - row.line * along ).length() > sameLine )
					continue;
				done[o] = true;
				together.push_back( o );
				for( int i = 0; i < other.count; ++i )
					at.push_back( along + other.step.dot( row.line ) * i );
			}
			spread( at, room );
			auto next = room.begin();
			for( size_t o : together )
			{
				rows[o].room.assign( next, next + rows[o].count );
				next += rows[o].count;
			}
		}
	}

	void quad( const Vec3 (&at)[4], const float (&st)[4][2], const Vec3& colour, float bright )
	{
		for( int i = 0; i < 4; ++i )
		{
			polyVert_t& v = verts.emplace_back();
			at[i].copyTo( v.xyz );
			v.st[0] = st[i][0];
			v.st[1] = st[i][1];
			for( int k = 0; k < 3; ++k )
				v.modulate[k] = static_cast<byte>( std::clamp( colour[k] * bright, 0.0f, 1.0f ) * 255.0f );
			v.modulate[3] = 255;
		}
	}

	// the lower half is laid on the ground, or the ground would cut it off
	void glare( const Vec3& place, const Vec3& eye, const Vec3& normal, float lift, float radius, const Vec3& colour, float bright )
	{
		if( bright < leastAlpha )
			return;
		const Vec3 to = eye - place;
		Vec3 right = normal.cross( to );
		if( right.length() < 0.001f )
			right = Vec3( cg.refdef.viewaxis[1] );
		right = right * ( radius / right.length() );
		Vec3 up = to.cross( right );
		up = up * ( radius / up.length() );
		const Vec3 foot = place + normal * lift;
		const float under = up.dot( normal ), high = to.dot( normal );
		const float nearer = std::clamp( under / ( high + under ), 0.0f, 0.95f );
		const auto lying = [&]( const Vec3& corner ) { return corner + ( eye - corner ) * nearer; };
		quad( { foot - right, foot + right, foot + right + up, foot - right + up }, { { 0, 0.5f }, { 1, 0.5f }, { 1, 0 }, { 0, 0 } }, colour, bright );
		quad( { foot - right, foot + right, lying( foot + right - up ), lying( foot - right - up ) }, { { 0, 0.5f }, { 1, 0.5f }, { 1, 1 }, { 0, 1 } }, colour, bright );
	}

	void pool( const Vec3& place, const Row& row, float lift, const Vec3& colour, float bright )
	{
		if( bright < leastAlpha )
			return;
		const Vec3 foot = place + row.normal * lift, a = row.along * poolLong, b = row.normal.cross( row.along ) * poolWide;
		quad( { foot - a - b, foot + a - b, foot + a + b, foot - a + b }, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }, colour, bright );
	}

	void lamp( const Vec3& place, const Row& row, float room, const Vec3& eye, float pixelAt1 )
	{
		const Vec3 to = eye - place;
		const float distance = to.length();
		if( distance < 1.0f || distance > farAway || to.dot( row.normal ) <= 0.0f )
			return;
		if( to.dot( Vec3( cg.refdef.viewaxis[0] ) ) > halo )
			return;
		// skip lamps that are too close together on screen
		const float pixel = pixelAt1 * distance;
		const float share = to.dot( row.line ) / distance;
		const float apart = room * sqrtf( std::max( 1.0f - share * share, 0.0f ) ) / ( leastGapPixels * pixel );
		const float stays = room >= farAway ? 1.0f : smooth( ( apart - 1.0f ) / ( roomFull - 1.0f ) );
		if( stays <= 0.0f )
			return;
		const float lift = aboveGround + abovePerUnit * distance;
		const float along = to.dot( row.along ), high = to.dot( row.normal );
		const float flat = sqrtf( std::max( distance * distance - high * high, 0.0f ) );
		const float beam = fromTheSide + ( 1.0f - fromTheSide ) * smooth( ( fabsf( along ) / std::max( flat, 1.0f ) - beamEdge ) / ( beamFull - beamEdge ) );
		const float steep = high / distance;
		const float seen = stays * ( 1.0f - smooth( ( distance / farAway - farFade ) / ( 1.0f - farFade ) ) ) * ( beam + ( fromAbove - beam ) * steep * steep );
		const Colour& colour = along < 0.0f ? *row.ahead : *row.back;

		const float drawn = std::max( core, corePixels * pixel );
		const float clean = powf( core / drawn, farPower ) * seen * ( dayCore + ( 1.0f - dayCore ) * night );
		const float clear = SmokeVeil::letsThrough( place );
		const float bright = clean * ( throughSmoke + ( 1.0f - throughSmoke ) * clear );
		const float glow = clean * ( glareThroughSmoke + ( 1.0f - glareThroughSmoke ) * clear );
		glare( place, eye, row.normal, lift, std::max( halo, haloPixels * pixel ), colour.glare, ( dayHalo + ( nightHalo - dayHalo ) * night ) * glow );
		glare( place, eye, row.normal, lift, drawn, colour.light, bright );
		if( drawn == core )
			glare( place, eye, row.normal, lift, core * white, Vec3( 1, 1, 1 ), bright );
		pool( place, row, lift, colour.glare, poolStrength * night * clear * ( 1.0f - smooth( distance / poolFar ) ) );
	}
}

void RunwayLights::load()
{
	shader = refExport.RegisterShader( shaderName );
	rows.clear();
	float sky = 1.0f;
	int entityOfRows = -1;
	MapEntities::eachKey( [&]( int entity, std::string_view key, const char* value )
	{
		if( entity == 0 && key == skyKey )
			sky = static_cast<float>( atof( value ) );
		if( key == "classname" && !Q_stricmp( value, className ) )
			entityOfRows = entity;
		if( entity != entityOfRows || !key.starts_with( rowKey ) )
			return true;
		Row row;
		if( readRow( value, row ) )
		{
			for( int i = 0; i < row.count; ++i )
				row.clusters.push_back( clusterAt( row.first + row.step * static_cast<float>( i ) + row.normal * overPaving ) );
			rows.push_back( row );
		}
		else
			CGame::printf( "Runway lights: not a row: %s\n", value );
		return true;
	} );
	measureRoom();
	night = 1.0f - smooth( ( sky - nightSky ) / ( daySky - nightSky ) );
}

void RunwayLights::addToScene()
{
	if( !cg_runwayLights.integer || !shader || rows.empty() )
		return;
	const Vec3 eye( cg.refdef.vieworg );
	const float pixelAt1 = 2.0f * tanf( DEG2RAD( cg.refdef.fov_x ) * 0.5f ) / std::max( cg.refdef.width, 1 )
		* std::max( cg.refdef.height / plainHeight, 1.0f );
	const int cluster = clusterAt( eye );
	const byte* seen = cluster < 0 ? nullptr : CollisionModel::clusterPVS( cluster );
	verts.clear();
	for( const Row& row : rows )
		for( int i = 0; i < row.count; ++i )
			if( reaches( seen, row.clusters[i] ) )
				lamp( row.first + row.step * static_cast<float>( i ), row, row.room[i], eye, pixelAt1 );
	if( !verts.empty() )
		refExport.AddPolyToScene( shader, 4, verts.data(), static_cast<int>( verts.size() / 4 ) );
}
