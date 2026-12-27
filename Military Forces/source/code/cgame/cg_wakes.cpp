#include "cg_local.h"
#include "cg_modelshape.h"
#include "cg_puffs.h"
#include "cg_vehiclefx.h"
#include "cg_wakes.h"
#include "cg_watersurface.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>
#include <vector>

namespace
{
	// when all trails are in use, a new one replaces the one not seen for the longest time
	constexpr int maxTrails = 48;
	constexpr int maxNodes = 128;			// per trail, the oldest node is dropped first
	constexpr int maxPatches = 48;			// round foam patches of splashes
	constexpr int maxKinds = 256;			// most vehicle types

	// when a trail gets a new node
	constexpr float leastSpacing = 4.0f;	// least units between two nodes
	constexpr float mostSpacing = 45.0f;	// most units between two nodes
	constexpr float straight = 0.9962f;		// cosine of 5 degrees, smaller turns add no node
	constexpr float sameStrength = 0.12f;	// smaller changes of strength add no node
	constexpr float longestLeap = 120.0f;	// a boat that moves farther in one frame, in units, has teleported
	constexpr int longestPause = 400;		// msec a vehicle can be out of sight before its trail ends
	constexpr float leastStrength = 0.02f;	// weaker trails are not drawn, 0 to 1
	constexpr float startLength = 1.5f;		// half hull widths over which the start of a trail fades in
	constexpr float lookAbove = 25.0f, lookUnder = 25.0f;	// water is searched this far above / below the vehicle's origin, in units

	// boat speed in units per second
	constexpr float speedBegins = 6.0f;		// wake starts (5 km/h)
	constexpr float speedFull = 80.0f;		// wake is at full strength (66 km/h)
	constexpr float speedPower = 0.75f;		// below 1 a slow boat already leaves a clear wake

	// The V-shaped bow waves. They move out from the bow fast at first, then slower
	constexpr float spreadShare = 0.21f;	// speed at which they move out at first, as a fraction of the boat's speed
	constexpr float spreadSlowdownSeconds = 6.0f;		// seconds after which they move out much slower
	constexpr float crestFrom = 0.45f;		// distance from the centre line at the bow, in half hull widths
	constexpr float crestWide = 0.35f, crestWidens = 0.42f;	// width at the bow / growth per second, in half hull widths
	constexpr float crestLife = 9.0f;		// seconds
	constexpr float crestAlpha = 0.85f;		// opacity, 0 to 1
	constexpr float crestComes = 0.12f;		// seconds to fade in behind the bow
	constexpr float crestSqueezed = 0.25f, crestFree = 0.8f;	// bow waves on the inside of a turn: gone / fully visible at this length relative to the boat's path
	constexpr float crestHeld = 0.3f;		// boat strength below which the waves at the bow fade, 0 to 1

	// Churned water behind the propellers: thick foam (churn) that breaks up into a net of foam (lace)
	constexpr float churnWide = 0.80f, churnWidens = 0.16f;	// half width at the stern / growth per second, in half hull widths
	constexpr float churnLife = 4.5f;		// seconds
	constexpr float churnAlpha = 0.95f;		// opacity, 0 to 1
	constexpr float laceWide = 0.85f, laceWidens = 0.13f;	// half width at the stern / growth per second, in half hull widths
	constexpr float laceLife = 15.0f;		// seconds
	constexpr float laceAlpha = 0.80f;		// opacity, 0 to 1
	constexpr float laceComes = 2.0f;		// seconds to fade in

	// streak of foam under a low aircraft
	constexpr float streakLife = 4.0f;		// seconds
	constexpr float streakAlpha = 0.75f;	// opacity, 0 to 1
	constexpr float streakWidens = 0.35f;	// growth of its width per second, as a fraction
	constexpr float streakComes = 0.10f;	// seconds to fade in

	constexpr float patchLife = 8.0f;		// seconds
	constexpr float patchGrows = 0.7f;		// growth during its life, as a fraction of its radius
	constexpr float patchAlpha = 0.8f;		// opacity, 0 to 1
	constexpr int patchWays = 8;			// number of directions in which the shore is searched

	// drawing on the water
	constexpr float lift = 1.2f;			// units above the water, because some maps have waves
	constexpr float liftByDistance = 0.0006f;	// extra height per unit of view distance, stops flicker far away
	constexpr float shoreFade = 1.6f;		// half hull widths before the shore over which foam fades out
	constexpr float farAway = 14000.0f;		// view distance limit, in units
	constexpr float farFade = 0.7f;			// fraction of farAway at which foam starts to fade
	constexpr float piecePixels = 10.0f;		// pieces shorter than this on screen are joined with the next one
	constexpr float leastAlpha = 1.0f / 255.0f;	// fainter foam is not drawn
	constexpr float fullLight = 255.0f;

	const Vec3 foamColour( 0.94f, 0.97f, 0.98f );

	enum class Foam { Churn, Lace, Crest, Patch, Count };
	constexpr int foams = static_cast<int>( Foam::Count );
	constexpr const char* foamShader[foams] = { "effects/water_churn", "effects/water_lace", "effects/water_crest", "effects/water_patch" };
	constexpr float pictureLength[foams] = { 4.0f, 4.0f, 28.0f, 0.0f };	// length of each foam picture in half hull widths, patches are not repeated
	constexpr float crestShift = 0.41f;		// offset between the two bow waves, as a fraction of the picture, so that they do not mirror each other

	enum class Kind { Swimming, Flying };

	// position of the vehicle at one moment
	struct Node
	{
		Vec3	bow, stern, left;			// on the water surface, level
		Vec3	light;
		float	along = 0;					// distance travelled up to this node, in units
		float	speed = 0, strength = 0;
		float	open[2]{};					// distance to the shore on the left / right, in units
		int		birth = 0;
	};

	struct Trail
	{
		int		entity = -1;
		Kind	kind = Kind::Swimming;
		int		seen = 0;
		bool	over = false;				// the vehicle has left this trail, it only fades
		bool	backwards = false;
		float	half = 0;					// half hull width, in units
		int		first = 0, count = 0;
		Node	head;						// the vehicle's current position
		std::array<Node, maxNodes> nodes;

		const Node& node( int i ) const { return i < count ? nodes[( first + i ) % maxNodes] : head; }
		void dropOldest() { first = ( first + 1 ) % maxNodes; --count; }
		void add( const Node& n )
		{
			if( count == maxNodes )
				dropOldest();
			nodes[( first + count++ ) % maxNodes] = n;
		}
	};

	struct Patch
	{
		Vec3	at, light;
		float	radius = 0, alpha = 0, turn = 0;
		int		birth = 0;
	};

	std::array<Trail, maxTrails> trails;
	std::array<Patch, maxPatches> patches;
	int nextPatch;
	qhandle_t shaders[foams];
	std::array<std::vector<polyVert_t>, foams> corners;
	std::array<std::optional<ModelShape::Waterline>, maxKinds> hulls;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	float lifeOf( const Trail& trail ) { return trail.kind == Kind::Swimming ? laceLife : streakLife; }

	Trail& trailOf( int entity, Kind kind )
	{
		Trail* oldest = &trails[0];
		for( Trail& t : trails )
		{
			if( t.count && !t.over && t.entity == entity && t.kind == kind )
				return t;
			if( ( t.count ? t.seen : 0 ) < ( oldest->count ? oldest->seen : 0 ) )
				oldest = &t;
		}
		oldest->entity = entity;
		oldest->kind = kind;
		oldest->over = false;
		oldest->first = oldest->count = 0;
		return *oldest;
	}

	void leaveTrail( int entity, Kind kind )
	{
		for( Trail& t : trails )
			if( t.entity == entity && t.kind == kind )
				t.over = true;
	}

	void advance( Trail& trail, Node now )
	{
		const bool fresh = trail.count == 0;
		if( fresh )
		{
			now.light = Puffs::lightAt( now.stern );
			trail.add( now );
		}
		const Node last = trail.node( trail.count - 1 );
		const float gone = ( now.stern - last.stern ).length();
		now.along = last.along + gone;
		now.light = last.light;
		now.open[0] = last.open[0];
		now.open[1] = last.open[1];
		const bool due = gone >= mostSpacing || now.left.dot( last.left ) < straight || fabsf( now.strength - last.strength ) > sameStrength;
		if( fresh || ( due && gone >= leastSpacing ) )
		{
			const float reach = trail.half * ( crestFrom + crestWide + crestWidens * crestLife + shoreFade ) + now.speed * spreadShare * spreadSlowdownSeconds;
			now.open[0] = WaterSurface::openFrom( now.bow, now.left, reach );
			now.open[1] = WaterSurface::openFrom( now.bow, -now.left, reach );
			now.light = Puffs::lightAt( now.stern );
			if( fresh )
				trail.dropOldest();
			trail.add( now );
		}
		trail.head = now;
		trail.seen = cg.time;
	}

	struct Drawer
	{
		Vec3	eye{ cg.refdef.vieworg }, forward{ cg.refdef.viewaxis[0] };
		float	pixel = 2.0f * tanf( DEG2RAD( cg.refdef.fov_x ) * 0.5f ) / std::max( cg.refdef.width, 1 );	// world size of one pixel at distance 1, in units

		// a foam strip at one node: its two sides, their opacity, and the position along the picture
		struct Edge
		{
			Vec3	at[2];
			float	alpha[2]{};
			float	along = 0;
			polyVert_t corner[2];			// corners for the renderer, filled in when first needed
			bool	made = false;
		};

		float seenFrom( const Vec3& at ) const
		{
			return 1.0f - smooth( ( ( at - eye ).length() / farAway - farFade ) / ( 1.0f - farFade ) );
		}

		// colour of lit foam at a place and its height above the water, shared by all strips there
		struct Lit
		{
			byte	colour[3];
			float	lift;

			Lit( const Vec3& light, float distance ) : lift( ::lift + liftByDistance * distance )
			{
				for( int k = 0; k < 3; ++k )
					colour[k] = static_cast<byte>( std::clamp( foamColour[k] * light[k], 0.0f, 1.0f ) * fullLight );
			}
		};

		static void setCorner( polyVert_t& vert, const Vec3& at, float across, float along, const Lit& lit, float alpha )
		{
			at.copyTo( vert.xyz );
			vert.xyz[2] += lit.lift;
			vert.st[0] = across;
			vert.st[1] = along;
			std::copy( std::begin( lit.colour ), std::end( lit.colour ), vert.modulate );
			vert.modulate[3] = static_cast<byte>( std::clamp( alpha, 0.0f, 1.0f ) * fullLight );
		}

		Edge across( const Vec3& middle, const Node& n, float from, float to, float alpha, float half, float along ) const
		{
			Edge edge;
			const float place[2] = { from, to };
			for( int k = 0; k < 2; ++k )
			{
				const float open = place[k] >= 0.0f ? n.open[0] : n.open[1];
				const float out = std::min( fabsf( place[k] ), open );
				edge.at[k] = middle + n.left * ( place[k] >= 0.0f ? out : -out );
				edge.alpha[k] = alpha * smooth( ( open - out ) / ( shoreFade * half ) );
			}
			edge.along = along;
			return edge;
		}

		static void piece( Foam foam, Edge& a, Edge& b, const Lit& litA, const Lit& litB )
		{
			if( std::max( { a.alpha[0], a.alpha[1], b.alpha[0], b.alpha[1] } ) < leastAlpha )
				return;
			const auto make = []( Edge& edge, const Lit& lit )
			{
				for( int k = 0; k < 2 && !edge.made; ++k )
					setCorner( edge.corner[k], edge.at[k], static_cast<float>( k ), edge.along, lit, edge.alpha[k] );
				edge.made = true;
			};
			make( a, litA );
			make( b, litB );
			auto& into = corners[static_cast<int>( foam )];
			const size_t first = into.size();
			into.insert( into.end(), { a.corner[0], a.corner[1], b.corner[1], b.corner[0] } );
			// large texture coordinates lose precision on the GPU
			const float start = floorf( std::min( a.along, b.along ) );
			for( size_t i = first; i < into.size(); ++i )
				into[i].st[1] -= start;
		}

		using Edges = std::array<Edge, 4>;		// churn, lace, left bow wave, right bow wave
		static constexpr size_t crests = 2;		// index of the first bow wave

		Edges edgesAt( const Trail& trail, const Node& n ) const
		{
			const float age = ( cg.time - n.birth ) * 0.001f, half = trail.half;
			const auto along = [&]( Foam foam ) { return n.along / ( pictureLength[static_cast<int>( foam )] * half ); };
			const float begun = smooth( ( n.along - trail.node( 0 ).along ) / ( startLength * half ) );
			const float shown = n.strength * begun * seenFrom( n.stern );
			Edges edges;
			if( trail.kind == Kind::Flying )
			{
				const float wide = half * ( 1.0f + streakWidens * age );
				edges[1] = across( n.stern, n, wide, -wide, shown * streakAlpha * smooth( age / streakComes ) * ( 1.0f - smooth( age / streakLife ) ), half, along( Foam::Lace ) );
				return edges;
			}
			const float churn = half * ( churnWide + churnWidens * age ), lace = half * ( laceWide + laceWidens * age );
			edges[0] = across( n.stern, n, churn, -churn, shown * churnAlpha * ( 1.0f - smooth( age / churnLife ) ), half, along( Foam::Churn ) );
			edges[1] = across( n.stern, n, lace, -lace, shown * laceAlpha * smooth( age / laceComes ) * ( 1.0f - age / laceLife ), half, along( Foam::Lace ) );
			const float out = half * crestFrom + n.speed * spreadShare * spreadSlowdownSeconds * ( 1.0f - expf( -age / spreadSlowdownSeconds ) );
			const float wide = half * ( crestWide + crestWidens * age );
			const float held = std::min( 1.0f, trail.head.strength / crestHeld );
			const float ended = smooth( ( trail.head.along - n.along ) / ( startLength * half ) );
			const float crest = shown * ( held + ( 1.0f - held ) * ended ) * crestAlpha * smooth( age / crestComes ) * std::max( 0.0f, 1.0f - age / crestLife );
			edges[2] = across( n.bow, n, out + wide * 0.5f, std::max( 0.0f, out - wide * 0.5f ), crest, half, along( Foam::Crest ) );
			edges[3] = across( n.bow, n, -out - wide * 0.5f, std::min( -0.001f, wide * 0.5f - out ), crest, half, along( Foam::Crest ) + crestShift );
			return edges;
		}

		void draw( const Trail& trail ) const
		{
			constexpr Foam foamOf[] = { Foam::Churn, Foam::Lace, Foam::Crest, Foam::Crest };
			const Node* a = nullptr;
			Edges from;
			Lit litFrom( Vec3( 0, 0, 0 ), 0.0f );
			for( int i = 0; i <= trail.count; ++i )
			{
				const Node& b = trail.node( i );
				if( a && i < trail.count && ( b.stern - a->stern ).length() < piecePixels * pixel * ( b.stern - eye ).length() )
					continue;
				Edges to = edgesAt( trail, b );
				const Lit litTo( b.light, ( b.stern - eye ).length() );
				if( a )
				{
					const Vec3 way = b.bow - a->bow;
					for( size_t k = crests; k < to.size(); ++k )
					{
						const Vec3 gone = ( to[k].at[0] + to[k].at[1] - from[k].at[0] - from[k].at[1] ) * 0.5f;
						const float free = smooth( ( gone.dot( way ) / std::max( way.dot( way ), 1.0f ) - crestSqueezed ) / ( crestFree - crestSqueezed ) );
						to[k].alpha[0] *= free;
						to[k].alpha[1] *= free;
					}
					const float wide = b.speed * spreadShare * spreadSlowdownSeconds + mostSpacing;
					const bool behind = ( a->stern - eye ).dot( forward ) < -wide && ( b.stern - eye ).dot( forward ) < -wide;
					const size_t strips = b.strength < leastStrength ? crests : to.size();
					for( size_t k = 0; k < strips && !behind; ++k )
						piece( foamOf[k], from[k], to[k], litFrom, litTo );
				}
				a = &b;
				from = to;
				litFrom = litTo;
			}
		}

		void draw( const Patch& patch ) const
		{
			const float age = ( cg.time - patch.birth ) * 0.001f / patchLife;
			const float alpha = patch.alpha * patchAlpha * ( 1.0f - age ) * smooth( age / 0.03f ) * seenFrom( patch.at );
			if( alpha < leastAlpha )
				return;
			const float size = patch.radius * ( 1.0f + patchGrows * sqrtf( age ) ) / ( 1.0f + patchGrows );
			const Vec3 up( cosf( patch.turn ) * size, sinf( patch.turn ) * size, 0 ), side( -up[1], up[0], 0 );
			const Lit lit( patch.light, ( patch.at - eye ).length() );
			auto& into = corners[static_cast<int>( Foam::Patch )];
			const size_t at = into.size();
			into.resize( at + 4 );
			setCorner( into[at], patch.at + up + side, 0, 0, lit, alpha );
			setCorner( into[at + 1], patch.at + up - side, 1, 0, lit, alpha );
			setCorner( into[at + 2], patch.at - up - side, 1, 1, lit, alpha );
			setCorner( into[at + 3], patch.at - up + side, 0, 1, lit, alpha );
		}
	};
}

void Wakes::registerMedia()
{
	for( int i = 0; i < foams; ++i )
		shaders[i] = refExport.RegisterShader( foamShader[i] );
	clear();
}

void Wakes::clear()
{
	for( Trail& trail : trails )
	{
		trail.entity = -1;
		trail.count = 0;
	}
	patches.fill( Patch{} );
	nextPatch = 0;
}

const ModelShape::Waterline& Wakes::hullOf( int vehicle )
{
	std::optional<ModelShape::Waterline>& hull = hulls[vehicle];
	if( !hull )
	{
		const completeVehicleData_t& veh = availableVehicles[vehicle];
		if( veh.cat & CAT_BOAT )
			hull = ModelShape::waterline( va( "models/vehicles/sea/%s/%s.md3", veh.modelName, veh.modelName ), 0.0f );
		if( !hull )
			hull = ModelShape::Waterline{ veh.mins[0], veh.maxs[0], veh.maxs[1] };
	}
	return *hull;
}

std::optional<float> Wakes::waterAt( const VehicleMotion& motion )
{
	return WaterSurface::around( motion.origin, lookAbove, lookUnder );
}

void Wakes::follow( const VehicleMotion& motion )
{
	if( !cg_boatWake.integer || motion.entity < 0 || motion.vehicle < 0 || motion.vehicle >= maxKinds )
		return;
	const ModelShape::Waterline& hull = hullOf( motion.vehicle );
	const Vec3 level( motion.velocity[0], motion.velocity[1], 0 );
	Vec3 course( motion.axis[0][0], motion.axis[0][1], 0 );
	course = course.normalized();
	// in reverse the stern leads
	const bool backwards = level.dot( course ) < 0.0f;
	const auto water = waterAt( motion );
	const Vec3 middle( motion.origin[0], motion.origin[1], water.value_or( 0.0f ) );
	Node now;
	now.bow = middle + course * ( backwards ? hull.back : hull.front );
	now.stern = middle + course * ( backwards ? hull.front : hull.back );
	const Vec3 under( 0, 0, 1 );
	if( !water || !WaterSurface::wet( now.bow - under ) || !WaterSurface::wet( now.stern - under ) )
	{
		leaveTrail( motion.entity, Kind::Swimming );
		return;
	}
	const Vec3 ahead = backwards ? -course : course;
	now.left = Vec3( -ahead[1], ahead[0], 0 );
	now.speed = level.length();
	now.strength = powf( std::clamp( ( now.speed - speedBegins ) / ( speedFull - speedBegins ), 0.0f, 1.0f ), speedPower );
	now.birth = cg.time;

	Trail* trail = &trailOf( motion.entity, Kind::Swimming );
	const bool moving = now.strength >= leastStrength;
	if( trail->count && ( cg.time - trail->seen > longestPause || cg.time < trail->seen || ( now.stern - trail->head.stern ).length() > longestLeap ||
		( trail->backwards != backwards && moving ) ) )
	{
		trail->over = true;
		trail = &trailOf( motion.entity, Kind::Swimming );
	}
	if( !trail->count )
	{
		if( !moving )
			return;
		trail->backwards = backwards;
	}
	trail->half = hull.half;
	advance( *trail, now );
}

void Wakes::streak( int entity, const Vec3& foot, const Vec3& course, float half, float strength )
{
	Trail* trail = &trailOf( entity, Kind::Flying );
	if( trail->count && ( cg.time - trail->seen > longestPause || cg.time < trail->seen ) )
	{
		trail->over = true;
		trail = &trailOf( entity, Kind::Flying );
	}
	if( strength < leastStrength && !trail->count )
		return;
	trail->half = half;
	Node now;
	now.bow = now.stern = foot;
	now.left = Vec3( -course[1], course[0], 0 );
	now.strength = strength;
	now.birth = cg.time;
	advance( *trail, now );
}

void Wakes::patch( const Vec3& surface, float radius, float strength )
{
	const float whole = radius * ( 1.0f + patchGrows );
	float open = whole;
	for( int i = 0; i < patchWays; ++i )
	{
		const float angle = 2.0f * std::numbers::pi_v<float> * i / patchWays;
		open = std::min( open, WaterSurface::openFrom( surface, Vec3( cosf( angle ), sinf( angle ), 0 ), whole ) );
	}
	Patch& patch = patches[nextPatch];
	nextPatch = ( nextPatch + 1 ) % maxPatches;
	patch.at = surface;
	patch.light = Puffs::lightAt( surface );
	patch.radius = open;
	patch.alpha = strength;
	patch.turn = random() * 2.0f * std::numbers::pi_v<float>;
	patch.birth = cg.time;
}

void Wakes::addToScene()
{
	for( auto& into : corners )
		into.clear();
	const Drawer drawer;
	for( Trail& trail : trails )
	{
		if( !trail.count )
			continue;
		const int life = static_cast<int>( lifeOf( trail ) * 1000.0f );
		// a demo can be rewound
		const bool wanted = trail.kind == Kind::Swimming ? cg_boatWake.integer : cg_skimSpray.integer;
		if( !wanted || cg.time - trail.seen >= life || cg.time < trail.seen )
		{
			trail.count = 0;
			continue;
		}
		while( trail.count > 1 && cg.time - trail.node( 1 ).birth >= life )
			trail.dropOldest();
		drawer.draw( trail );
	}
	for( Patch& patch : patches )
	{
		const int age = cg.time - patch.birth;
		if( cg_waterSplash.integer && patch.birth && age >= 0 && age < patchLife * 1000.0f )
			drawer.draw( patch );
	}
	for( int i = 0; i < foams; ++i )
		if( !corners[i].empty() )
			refExport.AddPolyToScene( shaders[i], 4, corners[i].data(), static_cast<int>( corners[i].size() / 4 ) );
}
