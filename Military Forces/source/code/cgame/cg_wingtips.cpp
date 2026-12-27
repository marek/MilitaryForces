#include "cg_local.h"
#include "cg_modelshape.h"
#include "cg_puffs.h"
#include "cg_vehiclefx.h"
#include "cg_wind.h"
#include "cg_wingtips.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace
{
	constexpr const char* shaderName = "effects/wing_vapour";
	constexpr float gravity = 42.7f;		// units per second squared (9.81 m, 4.35 units = 1 metre)

	// when all slots are used, a new plane gets the slot of the plane that was unseen the longest
	constexpr int maxPlanes = 32;
	constexpr int maxNodes = 192;	// per plane
	constexpr int maxKinds = 256;			// max entries in the vehicle table
	constexpr int tips = 2;

	// load on the wings in g
	constexpr float loadBegins = 3.5f, loadFull = 9.5f;	// vapour starts / is at full strength
	constexpr float loadSettles = 0.16f;	// time constant in seconds, so that vapour starts and stops gradually
	constexpr float propellerShare = 0.50f;	// vapour strength of propeller planes, as a fraction of a jet's
	constexpr float leastLoad = 0.01f;

	constexpr int longestPause = 300;		// msec, the lines of a plane that was out of sight for longer end
	constexpr float longestLeap = 400.0f;	// in units, a longer move in one frame is a teleport
	constexpr float spacing = 7.0f;		// units between nodes
	constexpr int freshNode = 50;			// msec, a slow plane gets a new node after this time even if it moved less than spacing

	constexpr float lineLife = 1.9f;		// seconds a line stays visible
	constexpr float fadePower = 1.35f;
	constexpr float lineAlpha = 0.72f;
	constexpr float width = 0.9f, widens = 1.7f;	// width at the wingtip in units / growth in units per second
	constexpr float leastPixels = 2.4f;		// in pixels, thinner lines are drawn this wide but fainter
	constexpr float farPower = 0.75f;
	constexpr float piecePixels = 14.0f;	// in pixels, shorter pieces are joined with the next one
	constexpr float pictureLength = 90.0f;	// units along the line per repeat of the picture
	constexpr float farAway = 9000.0f, farFade = 0.6f;	// max distance in units / fraction of it where the lines start to fade
	constexpr float nearFade = 12.0f;		// in units, lines closer to the view than this fade out
	constexpr float edgeOn = 0.02f;			// a line seen from its end has no usable sideways direction, keep the last one
	constexpr float fullLight = 255.0f;
	constexpr float leastAlpha = 1.0f / fullLight;

	const Vec3 vapourColour( 0.96f, 0.98f, 1.0f );

	struct Node
	{
		Vec3	at[tips];
		Vec3	drift;						// wind at this place, in units per second
		Vec3	light;
		float	load = 0;
		float	along = 0;
		int		birth = 0;
	};

	struct Plane
	{
		int		entity = -1;
		int		seen = 0;
		Vec3	course;
		float	load = 0;					// 0 to 1, smoothed over time
		bool	drawing = false;			// the lines are still attached to the wings
		int		first = 0, count = 0;
		Node	head;
		std::array<Node, maxNodes> nodes;

		const Node& node( int i ) const { return nodes[( first + i ) % maxNodes]; }
		void dropOldest() { first = ( first + 1 ) % maxNodes; --count; }
		void add( const Node& n )
		{
			if( count == maxNodes )
				dropOldest();
			nodes[( first + count++ ) % maxNodes] = n;
		}
	};

	struct Wing
	{
		bool	measured = false;
		std::optional<ModelShape::WingTips> tips;
	};

	std::array<Plane, maxPlanes> planes;
	std::array<Wing, maxKinds> wings;
	std::vector<polyVert_t> corners;
	qhandle_t shader;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	// aircraft wakes are ignored here, because these lines are always inside one
	Vec3 carried( const Node& n, int tip, float age )
	{
		return n.at[tip] + n.drift * age;
	}

	const Wing& wingOf( int vehicle )
	{
		Wing& wing = wings[vehicle];
		if( !wing.measured )
		{
			const completeVehicleData_t& veh = availableVehicles[vehicle];
			char left[MAX_QPATH], right[MAX_QPATH];
			const bool turns = ( veh.caps & HC_SWINGWING ) != 0;
			Com_sprintf( left, sizeof(left), "models/vehicles/planes/%s/%s%s.md3", veh.modelName, veh.modelName, turns ? "_wingL" : "" );
			Com_sprintf( right, sizeof(right), "models/vehicles/planes/%s/%s%s.md3", veh.modelName, veh.modelName, turns ? "_wingR" : "" );
			wing.tips = ModelShape::wingTips( left, right );
			wing.measured = true;
		}
		return wing;
	}

	Vec3 onHull( const Vec3& place, const VehicleMotion& motion )
	{
		return motion.origin + motion.axis[0] * place[0] + motion.axis[1] * place[1] + motion.axis[2] * place[2];
	}

	Vec3 swung( Vec3 place, int vehicle, const char* tagName, float angle )
	{
		orientation_t tag;
		char name[MAX_QPATH];
		Q_strncpyz( name, tagName, sizeof(name) );
		refExport.LerpTag( &tag, availableVehicles[vehicle].handle[BP_PLANE_BODY], 0, 0, 1.0f, name );
		vec3_t turned[3];
		AxisCopy( axisDefault, turned );
		RotateAroundYaw( turned, angle );
		const Vec3 aside = Vec3( turned[0] ) * place[0] + Vec3( turned[1] ) * place[1] + Vec3( turned[2] ) * place[2];
		return Vec3( tag.origin ) + Vec3( tag.axis[0] ) * aside[0] + Vec3( tag.axis[1] ) * aside[1] + Vec3( tag.axis[2] ) * aside[2];
	}

	Plane& planeOf( int entity )
	{
		Plane* oldest = &planes[0];
		for( Plane& p : planes )
		{
			if( p.entity == entity )
				return p;
			if( p.seen < oldest->seen )
				oldest = &p;
		}
		*oldest = {};
		oldest->entity = entity;
		return *oldest;
	}

	struct Drawer
	{
		Vec3	eye{ cg.refdef.vieworg }, forward{ cg.refdef.viewaxis[0] };
		float	pixel = 2.0f * tanf( DEG2RAD( cg.refdef.fov_x ) * 0.5f ) / std::max( cg.refdef.width, 1 );	// width of one screen pixel in units, at a distance of 1 unit

		struct Edge
		{
			Vec3	at, side;
			float	half = 0, alpha = 0;
		};

		Edge edgeAt( const Node& n, int tip, const Vec3& way, const Vec3& before ) const
		{
			const float age = ( cg.time - n.birth ) * 0.001f;
			Edge edge;
			edge.at = carried( n, tip, age );
			const Vec3 to = eye - edge.at;
			const float distance = to.length(), wide = width + widens * age, drawn = std::max( wide, leastPixels * pixel * distance );
			const Vec3 across = way.cross( to * ( 1.0f / std::max( distance, 1.0f ) ) );
			edge.side = across.length() > edgeOn ? across.normalized() : before;
			edge.half = drawn * 0.5f;
			edge.alpha = lineAlpha * n.load * powf( std::max( 0.0f, 1.0f - age / lineLife ), fadePower ) * powf( wide / drawn, farPower );
			edge.alpha *= smooth( distance / nearFade ) * ( 1.0f - smooth( ( distance / farAway - farFade ) / ( 1.0f - farFade ) ) );
			return edge;
		}

		static void setCorner( polyVert_t& vert, const Vec3& at, float along, float across, const Vec3& light, float alpha )
		{
			at.copyTo( vert.xyz );
			vert.st[0] = along;
			vert.st[1] = across;
			for( int k = 0; k < 3; ++k )
				vert.modulate[k] = static_cast<byte>( std::clamp( vapourColour[k] * light[k], 0.0f, 1.0f ) * fullLight );
			vert.modulate[3] = static_cast<byte>( std::clamp( alpha, 0.0f, 1.0f ) * fullLight );
		}

		void draw( const Plane& plane, int tip ) const
		{
			const int count = plane.count + ( plane.drawing ? 1 : 0 );
			const auto node = [&]( int i ) -> const Node& { return i < plane.count ? plane.node( i ) : plane.head; };
			Edge from;
			int last = 0;
			for( int i = 0; i < count; ++i )
			{
				const Node& n = node( i );
				if( i && i < count - 1 && ( n.at[tip] - node( last ).at[tip] ).length() < piecePixels * pixel * ( n.at[tip] - eye ).length() )
					continue;
				const Vec3 way = ( node( std::min( i + 1, count - 1 ) ).at[tip] - node( std::max( i - 1, 0 ) ).at[tip] ).normalized();
				Edge to = edgeAt( n, tip, way, from.side );
				if( to.side.dot( from.side ) < 0.0f )
					to.side = -to.side;
				if( i && std::max( from.alpha, to.alpha ) >= leastAlpha && ( ( to.at - eye ).dot( forward ) > 0.0f || ( from.at - eye ).dot( forward ) > 0.0f ) )
				{
					const Node& before = node( last );
					const float start = floorf( before.along / pictureLength ), a = before.along / pictureLength - start, b = n.along / pictureLength - start;
					const size_t at = corners.size();
					corners.resize( at + 4 );
					setCorner( corners[at], from.at + from.side * from.half, a, 0.0f, before.light, from.alpha );
					setCorner( corners[at + 1], from.at - from.side * from.half, a, 1.0f, before.light, from.alpha );
					setCorner( corners[at + 2], to.at - to.side * to.half, b, 1.0f, n.light, to.alpha );
					setCorner( corners[at + 3], to.at + to.side * to.half, b, 0.0f, n.light, to.alpha );
				}
				from = to;
				last = i;
			}
		}
	};
}

void WingtipLines::registerMedia()
{
	shader = refExport.RegisterShader( shaderName );
	clear();
}

void WingtipLines::clear()
{
	planes.fill( Plane{} );
}

void WingtipLines::follow( const VehicleMotion& motion, float swing )
{
	if( !cg_wingtipLines.integer || motion.entity < 0 || motion.vehicle < 0 || motion.vehicle >= maxKinds )
		return;
	const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
	Plane& plane = planeOf( motion.entity );
	const float seconds = ( cg.time - plane.seen ) * 0.001f;
	if( seconds == 0.0f )
		return;
	const bool known = plane.seen && seconds > 0.0f && cg.time - plane.seen <= longestPause;
	const Vec3 before = plane.course;
	plane.course = motion.axis[0];
	plane.seen = cg.time;
	if( !known )
	{
		plane.drawing = false;
		plane.load = 0.0f;
		return;
	}

	// load in g = speed * turn rate / gravity
	const float turned = acosf( std::clamp( before.dot( plane.course ), -1.0f, 1.0f ) ) / seconds;
	float load = motion.landed ? 0.0f : smooth( ( motion.velocity.length() * turned / gravity - loadBegins ) / ( loadFull - loadBegins ) );
	if( veh.caps & HC_PROP )
		load *= propellerShare;
	plane.load += ( load - plane.load ) * ( 1.0f - expf( -seconds / loadSettles ) );
	const bool laying = plane.load >= leastLoad;
	if( !laying && !plane.drawing )
		return;
	const Wing& wing = wingOf( motion.vehicle );
	if( !wing.tips )
		return;

	const bool turns = ( veh.caps & HC_SWINGWING ) != 0;
	Node now;
	now.at[0] = onHull( turns ? swung( wing.tips->left, motion.vehicle, "tag_wingL", swing ) : wing.tips->left, motion );
	now.at[1] = onHull( turns ? swung( wing.tips->right, motion.vehicle, "tag_wingR", -swing ) : wing.tips->right, motion );
	now.load = laying ? plane.load : 0.0f;
	now.birth = cg.time;
	now.drift = Wind::windAt( motion.origin, cg.time );
	if( plane.drawing && ( now.at[0] - plane.head.at[0] ).length() > longestLeap )
		plane.drawing = false;
	if( !plane.drawing )
	{
		now.light = Puffs::lightAt( motion.origin );
		now.load = 0.0f;
		now.along = 0.0f;
		plane.head = now;
		plane.add( now );
		plane.drawing = laying;
		return;
	}
	const Node& last = plane.node( plane.count - 1 );
	const float gone = ( now.at[0] - last.at[0] ).length();
	now.along = last.along + gone;
	now.light = last.light;
	if( gone >= spacing || now.birth - last.birth >= freshNode || !laying )
	{
		now.light = Puffs::lightAt( motion.origin );
		plane.add( now );
	}
	plane.head = now;
	plane.drawing = laying;
}

float WingtipLines::loadOf( int entity )
{
	const auto plane = std::find_if( planes.begin(), planes.end(), [&]( const Plane& p ) { return p.entity == entity; } );
	return entity < 0 || plane == planes.end() || cg.time - plane->seen > longestPause ? 0.0f : plane->load;
}

void WingtipLines::addToScene()
{
	if( !cg_wingtipLines.integer )
	{
		clear();
		return;
	}
	corners.clear();
	const Drawer drawer;
	for( Plane& plane : planes )
	{
		// demo went back in time
		if( plane.count && cg.time < plane.node( plane.count - 1 ).birth )
			plane.count = 0;
		while( plane.count && cg.time - plane.node( 0 ).birth >= lineLife * 1000.0f )
			plane.dropOldest();
		if( cg.time - plane.seen > longestPause )
			plane.drawing = false;
		if( !plane.count )
		{
			plane.drawing = false;
			continue;
		}
		for( int tip = 0; tip < tips; ++tip )
			drawer.draw( plane, tip );
	}
	if( !corners.empty() )
		refExport.AddPolyToScene( shader, 4, corners.data(), static_cast<int>( corners.size() / 4 ) );
}
