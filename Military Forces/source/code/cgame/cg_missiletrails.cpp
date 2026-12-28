#include "cg_local.h"
#include "cg_missiletrails.h"
#include "cg_smokeveil.h"
#include "cg_wind.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
	constexpr const char* SHADER = "effects/missile_smoke";

	// when all trails are in use, a new one replaces the one not seen for the longest time
	constexpr int MAX_TRAILS = 128;
	constexpr int MAX_NODES = 256;			// per trail, the oldest node is dropped first
	constexpr int MAX_SAMPLES = 1024;		// points drawn per trail
	constexpr int MAX_QUADS = 5000;			// per frame, above this all trails are drawn in longer pieces

	// following the missile
	constexpr float NODE_SPACING = 200.0f;	// units between two nodes on a straight course
	constexpr float LEAST_SPACING = 4.0f;	// a turn adds no node closer than this to the last one, in units
	constexpr float STRAIGHT = 0.9998f;		// cosine of the turn angle, smaller turns add no node
	constexpr int LONGEST_PAUSE = 1000;		// msec a missile can be out of sight and still continue its trail
	constexpr int FRESH_COURSE = 250;		// msec after a course change in which its start point is still used as a node
	constexpr float STRAY = 100.0f;			// units a missile can be off the expected place and still count as the same missile
	constexpr float STRAY_SHARE = 1.5f;		// extra tolerance on top of STRAY, as a multiple of the distance it can have flown

	// How the smoke ages. Ages are fractions of its lifetime
	constexpr float SPREAD_POWER = 0.42f;	// below 1 the smoke spreads fast at first, then slower
	constexpr float OLD_DENSITY = 0.7f;		// density of fully spread smoke, as a fraction of fresh smoke
	constexpr float MIDDLE_FADES = 0.5f;	// age at which the middle starts to fade, the edges fade from the start
	constexpr float EDGES_GONE = 0.95f;		// age at which the edges are gone
	constexpr float PATCHES = 0.45f;		// how much thinner old smoke gets in its thin patches, as a fraction
	constexpr float PATCH_LENGTH = 7.0f;	// size of the thin patches, in final smoke widths
	constexpr float START_LENGTH = 2.5f;	// smoke widths over which the start of a trail fades in
	constexpr float WAVER = 0.45f;			// how far old smoke sways to the side, in final smoke widths
	constexpr float WAVER_SPEED = 0.055f;	// how fast the sway changes, in cycles per second
	constexpr float SEED_TURN = 0.159f;		// offset of the sway between two missiles in cycles, so that they do not look alike
	constexpr std::array<float, 2> WAVE_LENGTHS{ 11.0f, 4.3f };	// lengths of the two sway waves, in final smoke widths
	constexpr std::array<float, 2> WAVE_SHARES{ 1.0f, 0.35f };	// strength of each wave

	// how the wind moves the smoke
	constexpr float LONGEST_STEP = 0.025f;	// longest time step for moving the smoke, in seconds
	constexpr int MOST_STEPS_OF_AIR = 20;	// per frame, after a longer pause the missing movement is skipped
	constexpr float WAKE_SPACING = 8.0f;	// units between nodes where the wake of an aircraft stirs the smoke
	constexpr float DRIFT_SMOOTHING = 80.0f;			// how fast neighbouring nodes even out their movement, in square units per second
	constexpr float MOST_MIXED = 0.5f;		// most a node moves towards its neighbours in one frame, as a fraction
	constexpr float STRETCH_THINNING = 0.8f;			// how much smoke thins when the wind stretches it (0 = not at all)
	constexpr float WIDENS = 0.35f;			// how much smoke widens when the wind stretches it (0 = not at all)
	constexpr float MOST_DRAWN_OUT = 12.0f;	// most stretching that counts, as a multiple of the original length

	// right behind the motor
	constexpr float HOT_TIME = 40.0f;		// msec for which new smoke glows
	constexpr float NOZZLE_WIDTH = 0.35f;	// smoke width at the nozzle, as a fraction of the fresh smoke width
	constexpr float NOZZLE_WIDTHS = 10.0f;	// fresh smoke widths behind the nozzle at which the smoke has its full width
	const Vec3 HOT_MIDDLE( 1.0f, 0.95f, 0.82f );
	const Vec3 HOT_EDGE( 1.0f, 0.78f, 0.5f );

	// light
	constexpr float IN_SHADE = 0.5f;		// brightness of smoke where the map has no light
	constexpr float SUN_THROUGH = 0.45f;	// fraction of the direct light that reaches the side facing away from the sun
	constexpr int LIGHT_PLACES = 8;			// the brightest light of the map is searched on a grid with this many points per side
	constexpr float FULL_LIGHT = 255.0f;

	// drawing
	constexpr float PICTURE_LENGTH = 4.0f;	// the picture is 4 times as long as it is wide
	constexpr float PICTURE_WIDTH = 0.9f;	// width used to set the picture's length, as a fraction of the final smoke width
	constexpr float LEAST_PIXELS = 3.0f;	// least width on screen including the soft edges, about half of it is visible
	constexpr float FAR_POWER = 0.6f;		// how fast distant smoke fades once it has its least width (below 1, because fresh smoke is dense)
	constexpr float STEP_WIDTHS = 1.2f;		// distance between two drawn points, in final smoke widths
	constexpr float STEP_PIXELS = 9.0f;		// least distance between two drawn points, in pixels
	constexpr int MOST_STEPS = 64;			// between two nodes
	constexpr float PIECE_PIXELS = 2.0f;	// shorter pieces are joined with the next one, because thin pieces show as bright lines
	constexpr float NEAR_FADE = 2.0f;		// smoke fades out when the viewer is closer than this, in smoke widths
	constexpr float LEAST_ALPHA = 0.5f / FULL_LIGHT;	// fainter smoke is not drawn
	constexpr float EDGE_ON = 0.02f;		// sine of the viewing angle, below this the side direction of the point before is used
	constexpr float SEEN_ALONG = 0.22f;		// sine of the viewing angle, below this round cross-sections are drawn as well
	constexpr float ROUND_ALPHA = 0.35f;	// opacity of one cross-section
	constexpr float ROUND_PIXELS = 4.0f;	// cross-sections with a smaller radius are not drawn
	constexpr int ROUND_CORNERS = 9;		// the last corner is the same point as the first
	constexpr int CORNERS = 6;

	struct Node
	{
		Vec3	at, course;
		Vec3	drift;						// how far the wind has moved the smoke of this node
		float	along = 0;					// distance flown up to this node, in units
		int		birth = 0;
		float	burning = 1;				// motor strength at this node, 0 to 1
		Vec3	ambient, directed, sun;		// light of the map at this node
	};

	struct Trail
	{
		int		entity = -1;
		int		weapon = 0;
		int		seen = 0;
		int		courseTime = 0;				// start time of the missile's current course, in msec
		bool	flying = false;
		bool	over = false;				// the missile has exploded or its motor is burnt out
		int		first = 0, count = 0;
		Node	head;						// the missile's current position
		std::array<Node, MAX_NODES> nodes;

		Node& node( int i ) { return nodes[( first + i ) % MAX_NODES]; }
		Node& last() { return node( count - 1 ); }
		const Node& last() const { return nodes[( first + count - 1 ) % MAX_NODES]; }
		void dropOldest() { first = ( first + 1 ) % MAX_NODES; --count; }
		bool insertAfter( int i, const Node& n )
		{
			if( count == MAX_NODES )
				return false;
			++count;
			for( int k = count - 1; k > i + 1; --k )
				node( k ) = node( k - 1 );
			node( i + 1 ) = n;
			return true;
		}
		void add( const Node& n )
		{
			if( count == MAX_NODES )
				dropOldest();
			++count;
			last() = n;
		}
	};

	struct Sample
	{
		Vec3	place;						// centre of the smoke without the sway
		Vec3	at, side;
		float	along = 0, half = 0, distance = 0, ahead = 0;
		float	alpha[2]{};					// in the middle / at the edges
		float	crossed = 1;				// sine of the angle between the trail and the view direction
		byte	colour[3][3]{};				// at the left edge, the middle and the right edge
	};

	std::array<Trail, MAX_TRAILS> trails;
	std::array<Sample, MAX_SAMPLES> samples;
	qhandle_t shader;
	float brightest;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	// fast approximation of a sine, turns = angle in full turns
	float wave( float turns )
	{
		const float x = turns - floorf( turns );
		return x < 0.5f ? 16.0f * x * ( 0.5f - x ) : 16.0f * ( x - 0.5f ) * ( x - 1.0f );
	}

	float brightnessOf( const Vec3& light ) { return std::max( { light[0], light[1], light[2] } ); }

	// maps use different light scales, so smoke is lit relative to the brightest light of the map
	float brightestOfMap()
	{
		Vec3 mins, maxs;
		CollisionModel::modelBounds( CollisionModel::inlineModel( 0 ), mins, maxs );
		float most = 1.0f;
		for( int i = 0; i < LIGHT_PLACES * LIGHT_PLACES * LIGHT_PLACES; ++i )
		{
			Vec3 at, ambient, directed, sun;
			for( int axis = 0, n = i; axis < 3; ++axis, n /= LIGHT_PLACES )
				at[axis] = mins[axis] + ( maxs[axis] - mins[axis] ) * ( n % LIGHT_PLACES + 0.5f ) / LIGHT_PLACES;
			if( refExport.LightForPoint( at, ambient, directed, sun ) )
				most = std::max( most, brightnessOf( ambient + directed ) );
		}
		return most;
	}

	void light( Node& node )
	{
		Vec3 at = node.at;
		if( !refExport.LightForPoint( at, node.ambient, node.directed, node.sun ) )
		{
			node.ambient = Vec3( brightest, brightest, brightest );
			node.directed = node.sun = Vec3();
		}
	}

	bool sameMissile( const Trail& trail, const ClientEntity& missile, float speed )
	{
		if( trail.over || trail.entity != missile.currentState.number || trail.weapon != missile.currentState.weaponIndex )
			return false;
		const int pause = cg.time - trail.seen;
		return pause >= 0 && pause <= LONGEST_PAUSE &&
			( missile.lerpOrigin - trail.head.at ).length() <= STRAY + STRAY_SHARE * speed * pause * 0.001f;
	}

	Node nodeAt( const Trail& trail, const Vec3& at, const Vec3& course, int birth, float burning )
	{
		Node node;
		node.burning = burning;
		node.at = at;
		node.course = course;
		node.birth = birth;
		if( trail.count )
			node.along = trail.last().along + ( at - trail.last().at ).length();
		light( node );
		return node;
	}
	// adds the end of the trail where the motor went out between two frames
	void burnOut( const ClientEntity& missile )
	{
		const entityState_t& state = missile.currentState;
		const auto known = std::find_if( trails.begin(), trails.end(), [&]( const Trail& t ) {
			return t.count && !t.over && t.entity == state.number && t.weapon == state.weaponIndex; } );
		if( known == trails.end() )
			return;
		Trail& trail = *known;
		trail.over = true;
		const int end = MissileFlight::burnEnd( state.pos );
		if( ( state.pos.trType != TR_ACCEL && state.pos.trType != TR_LOB ) || end < state.pos.trTime || end < trail.head.birth || end - trail.head.birth > LONGEST_PAUSE )
			return;
		Vec3 place;
		GameShared::evaluateTrajectory( &state.pos, end, place );
		if( ( place - trail.last().at ).dot( trail.head.course ) > 0.0f )
			trail.head = nodeAt( trail, place, trail.head.course, end, 0.0f );
	}

	Trail& roomForTrail()
	{
		return *std::min_element( trails.begin(), trails.end(), []( const Trail& a, const Trail& b ) {
			return ( a.count ? a.seen : 0 ) < ( b.count ? b.seen : 0 ); } );
	}


	Vec3 swayOf( const Vec3& at, float age, float share, float width, int seed )
	{
		Vec3 sway;
		const float turning = seed * SEED_TURN + age * WAVER_SPEED;
		for( size_t i = 0; i < WAVE_LENGTHS.size(); ++i )
		{
			const float repeats = 1.0f / ( WAVE_LENGTHS[i] * width );
			const float x = at[0] * repeats, y = at[1] * repeats, z = at[2] * repeats;
			sway += Vec3( wave( 0.9f * y + 0.5f * z + 0.4f * x + turning ), wave( 0.9f * x - 0.4f * z + 0.5f * y + 1.7f * turning ),
				wave( 0.8f * x + 0.7f * y + 0.3f * z + 2.3f * turning ) ) * WAVE_SHARES[i];
		}
		return sway * ( WAVER * width * share );
	}

	float patchAt( const Vec3& at, float width, int seed )
	{
		const float repeats = 1.0f / ( PATCH_LENGTH * width ), turning = seed * SEED_TURN;
		return 0.5f + 0.5f * wave( ( at[0] + 0.6f * at[2] ) * repeats + turning ) * wave( ( at[1] - 0.6f * at[2] ) * repeats + 2.0f * turning );
	}

	Vec3 pointBetween( const Node& a, const Node& b, float share )
	{
		const float s2 = share * share, s3 = s2 * share, length = b.along - a.along;
		return a.at * ( 2 * s3 - 3 * s2 + 1 ) + b.at * ( 3 * s2 - 2 * s3 ) + a.course * ( ( s3 - 2 * s2 + share ) * length ) + b.course * ( ( s3 - s2 ) * length );
	}

	const Node& nodeOf( Trail& trail, int i ) { return i < trail.count ? trail.node( i ) : trail.head; }

	Vec3 driftBetween( Trail& trail, int i, float share )
	{
		const Node& a = nodeOf( trail, i );
		const Node& b = nodeOf( trail, i + 1 );
		const Node& before = nodeOf( trail, std::max( i - 1, 0 ) );
		const Node& after = nodeOf( trail, std::min( i + 2, trail.count ) );
		const float length = b.along - a.along, s2 = share * share, s3 = s2 * share;
		const Vec3 slopeA = ( b.drift - before.drift ) * ( length / std::max( b.along - before.along, 1.0f ) );
		const Vec3 slopeB = ( after.drift - a.drift ) * ( length / std::max( after.along - a.along, 1.0f ) );
		return a.drift * ( 2 * s3 - 3 * s2 + 1 ) + b.drift * ( 3 * s2 - 2 * s3 ) + slopeA * ( s3 - 2 * s2 + share ) + slopeB * ( s3 - s2 );
	}

	void refineNearWakes( Trail& trail )
	{
		for( int i = 0; i < trail.count; ++i )
		{
			const Node a = trail.node( i ), b = nodeOf( trail, i + 1 );
			const float length = b.along - a.along;
			if( length < 2.0f * WAKE_SPACING || !Wind::wakeNear( ( a.at + a.drift + b.at + b.drift ) * 0.5f, length * 0.5f, cg.time ) )
				continue;
			Node middle;
			middle.at = pointBetween( a, b, 0.5f );
			middle.course = ( ( b.at - a.at ) * ( 1.5f / length ) - ( a.course + b.course ) * 0.25f ).normalized();
			middle.drift = driftBetween( trail, i, 0.5f );
			middle.along = a.along + length * 0.5f;
			middle.birth = a.birth + ( b.birth - a.birth ) / 2;
			middle.burning = ( a.burning + b.burning ) * 0.5f;
			middle.ambient = lerp( a.ambient, b.ambient, 0.5f );
			middle.directed = lerp( a.directed, b.directed, 0.5f );
			middle.sun = lerp( a.sun, b.sun, 0.5f );
			if( !trail.insertAfter( i, middle ) )
				return;
			--i;
		}
	}

	void carry( Node& node, int from, int until )
	{
		from = std::max( from, node.birth );
		if( until <= from )
			return;
		const float seconds = ( until - from ) * 0.001f;
		const int steps = std::clamp( static_cast<int>( ceilf( seconds / LONGEST_STEP ) ), 1, MOST_STEPS_OF_AIR );
		const float step = std::min( seconds / steps, LONGEST_STEP );
		for( int i = 0; i < steps; ++i )
			node.drift += Wind::airAt( node.at + node.drift, from + static_cast<int>( ( i + 0.5f ) * step * 1000.0f ) ) * step;
	}

	void mix( Trail& trail, float seconds )
	{
		for( int i = 1; i < trail.count; ++i )
		{
			const Node& before = trail.node( i - 1 );
			const Node& after = nodeOf( trail, i + 1 );
			Node& node = trail.node( i );
			const float back = node.along - before.along, on = after.along - node.along;
			if( back <= 0.0f || on <= 0.0f )
				continue;
			const Vec3 even = lerp( before.drift, after.drift, back / ( back + on ) );
			node.drift = lerp( node.drift, even, std::min( 2.0f * DRIFT_SMOOTHING * seconds / ( back * on ), MOST_MIXED ) );
		}
	}

	void carry( Trail& trail, int from, int until )
	{
		refineNearWakes( trail );
		for( int i = 0; i < trail.count; ++i )
			carry( trail.node( i ), from, until );
		if( !trail.flying )
			carry( trail.head, from, until );
		mix( trail, ( until - from ) * 0.001f );
	}

	struct Drawer
	{
		Vec3	eye{ cg.refdef.vieworg }, forward{ cg.refdef.viewaxis[0] };
		float	pixel = 2.0f * tanf( DEG2RAD( cg.refdef.fov_x ) * 0.5f ) / std::max( cg.refdef.width, 1 );	// world size of one pixel at distance 1, in units
		float	coarser = 1.0f;

		int stepsBetween( const Node& a, const Node& b, const SmokeTrail& smoke ) const
		{
			const float away = std::min( ( a.at - eye ).length(), ( b.at - eye ).length() );
			const float step = std::max( STEP_WIDTHS * smoke.endWidth, STEP_PIXELS * pixel * away ) * coarser;
			int steps = 1;
			while( steps < MOST_STEPS && ( b.along - a.along ) > step * steps )
				steps *= 2;
			return steps;
		}

		int quadsOf( Trail& trail, const SmokeTrail& smoke ) const
		{
			int quads = 0;
			for( int i = 0; i < trail.count; ++i )
				quads += stepsBetween( trail.node( i ), i + 1 < trail.count ? trail.node( i + 1 ) : trail.head, smoke );
			return quads;
		}

		void look( Sample& sample, Trail& trail, int segment, float share, const SmokeTrail& smoke ) const
		{
			const Node& a = nodeOf( trail, segment );
			const Node& b = nodeOf( trail, segment + 1 );
			const int seed = trail.entity;
			const Vec3 at = pointBetween( a, b, share );
			const float msec = std::max( 0.0f, cg.time - ( a.birth + ( b.birth - a.birth ) * share ) );
			const float aged = std::min( msec / smoke.lifetime, 1.0f );
			const float spread = powf( aged, SPREAD_POWER ), hot = smooth( 1.0f - msec / HOT_TIME );
			const float width = smoke.width + ( smoke.endWidth - smoke.width ) * spread;
			sample.place = at + driftBetween( trail, segment, share );
			sample.at = sample.place + swayOf( at, msec * 0.001f, aged, smoke.endWidth, seed );
			sample.along = a.along + ( b.along - a.along ) * share;
			sample.distance = ( sample.at - eye ).length();
			sample.ahead = ( sample.at - eye ).dot( forward );
			const float drawn = std::max( width, LEAST_PIXELS * pixel * sample.distance );
			sample.half = drawn * 0.5f;
			const float shown = drawn > width ? powf( width / drawn, FAR_POWER ) : 1.0f;
			float alpha = smoke.density * ( 1.0f + ( OLD_DENSITY - 1.0f ) * spread ) * shown;
			alpha *= 1.0f - PATCHES * aged * patchAt( at, smoke.endWidth, seed );
			alpha += ( shown - alpha ) * hot;
			alpha *= smooth( sample.distance / ( NEAR_FADE * width ) );
			alpha *= smooth( sample.along / ( START_LENGTH * width ) );
			alpha *= std::lerp( a.burning, b.burning, share );
			sample.alpha[0] = alpha * ( 1.0f - smooth( ( aged - MIDDLE_FADES ) / ( 1.0f - MIDDLE_FADES ) ) );
			sample.alpha[1] = alpha * ( 1.0f - smooth( aged / EDGES_GONE ) );
		}

		static void drawOut( Sample& s, const Sample& before, const Sample& after )
		{
			const float length = after.along - before.along, now = ( after.place - before.place ).length();
			const float drawn = length > 0.0f ? std::clamp( now / length, 1.0f, MOST_DRAWN_OUT ) : 1.0f;
			const float thinner = powf( drawn, -STRETCH_THINNING );
			s.half *= powf( drawn, WIDENS );
			s.alpha[0] *= thinner;
			s.alpha[1] *= thinner;
		}

		void lit( Sample& sample, const Node& a, const Node& b, float share, float msec ) const
		{
			const Vec3 ambient = lerp( a.ambient, b.ambient, share ), directed = lerp( a.directed, b.directed, share ), sun = lerp( a.sun, b.sun, share );
			const Vec3 toEye = ( eye - sample.at ).normalized();
			const float hot = smooth( 1.0f - msec / HOT_TIME );
			const std::array<Vec3, 3> faces{ sample.side, toEye, -sample.side };
			for( int row = 0; row < 3; ++row )
			{
				const float facing = SUN_THROUGH + ( 1.0f - SUN_THROUGH ) * ( 0.5f + 0.5f * faces[row].dot( sun ) );
				const Vec3 shone = ( ambient + directed * facing ) * ( ( 1.0f - IN_SHADE ) / brightest ) + Vec3( IN_SHADE, IN_SHADE, IN_SHADE );
				const Vec3 colour = lerp( shone, row == 1 ? HOT_MIDDLE : HOT_EDGE, hot );
				for( int k = 0; k < 3; ++k )
					sample.colour[row][k] = static_cast<byte>( std::clamp( colour[k], 0.0f, 1.0f ) * FULL_LIGHT );
			}
		}

		float pixelsBetween( const Sample& a, const Sample& b ) const
		{
			return ( ( a.at - eye ) / std::max( a.distance, 1.0f ) - ( b.at - eye ) / std::max( b.distance, 1.0f ) ).length() / pixel;
		}

		static void setCorner( polyVert_t& vert, const Vec3& at, float along, float across, const byte colour[3], float alpha )
		{
			at.copyTo( vert.xyz );
			vert.st[0] = along;
			vert.st[1] = across;
			std::copy_n( colour, 3, vert.modulate );
			vert.modulate[3] = static_cast<byte>( std::clamp( alpha, 0.0f, 1.0f ) * FULL_LIGHT + 0.5f );
		}

		void drawPiece( const Sample& a, const Sample& b, float pictureLength, float pictureStart ) const
		{
			if( ( a.ahead < -a.half && b.ahead < -b.half ) || std::max( a.alpha[0], b.alpha[0] ) < LEAST_ALPHA )
				return;
			polyVert_t corner[CORNERS];
			const float from = a.along / pictureLength - pictureStart, to = b.along / pictureLength - pictureStart;
			setCorner( corner[0], a.at, from, 0.5f, a.colour[1], a.alpha[0] );
			setCorner( corner[1], a.at - a.side * a.half, from, 1.0f, a.colour[2], a.alpha[1] );
			setCorner( corner[2], b.at - b.side * b.half, to, 1.0f, b.colour[2], b.alpha[1] );
			setCorner( corner[3], b.at, to, 0.5f, b.colour[1], b.alpha[0] );
			setCorner( corner[4], b.at + b.side * b.half, to, 0.0f, b.colour[0], b.alpha[1] );
			setCorner( corner[5], a.at + a.side * a.half, from, 0.0f, a.colour[0], a.alpha[1] );
			refExport.AddPolyToScene( shader, CORNERS, corner, 1 );
		}

		// round cross-sections, because a flat strip looks wrong when seen along its length
		void drawRound( const Sample& s, float pictureLength, float pictureStart ) const
		{
			const float seenAlong = smooth( ( SEEN_ALONG - s.crossed ) / SEEN_ALONG ), alpha = s.alpha[0] * seenAlong * ROUND_ALPHA;
			if( alpha < LEAST_ALPHA || s.ahead < s.half || s.half < ROUND_PIXELS * pixel * s.distance )
				return;
			const Vec3 left( cg.refdef.viewaxis[1] ), up( cg.refdef.viewaxis[2] );
			std::array<polyVert_t, ROUND_CORNERS> rim;
			polyVert_t middle;
			const float along = s.along / pictureLength - pictureStart, reach = 0.5f * s.half / pictureLength;
			setCorner( middle, s.at, along, 0.5f, s.colour[1], alpha );
			for( int i = 0; i < ROUND_CORNERS; ++i )
			{
				const float angle = 2.0f * std::numbers::pi_v<float> * i / ( ROUND_CORNERS - 1 ), x = cosf( angle ), y = sinf( angle );
				setCorner( rim[i], s.at + ( left * x + up * y ) * s.half, along + reach * x, 0.5f + 0.25f * y, s.colour[1], 0.0f );
			}
			for( int i = 0; i + 2 < ROUND_CORNERS; i += 2 )
			{
				const polyVert_t quad[4] = { middle, rim[i], rim[i + 1], rim[i + 2] };
				refExport.AddPolyToScene( shader, 4, quad, 1 );
			}
		}

		float alongTrail( int i, int count ) const
		{
			const Sample& a = samples[std::max( i - 1, 0 )];
			const Sample& b = samples[std::min( i + 1, count - 1 )];
			return std::min( ( b.at - a.at ).length() / ( 2.0f * std::max( samples[i].half, 0.001f ) ), 1.0f );
		}

		void draw( Trail& trail, const SmokeTrail& smoke, float nozzle ) const
		{
			const float end = trail.head.along - ( trail.flying ? nozzle : 0.0f );
			int count = 0;
			static std::array<float, MAX_SAMPLES> shares;
			static std::array<int, MAX_SAMPLES> segments;
			for( int i = 0; i < trail.count && count < MAX_SAMPLES; ++i )
			{
				const Node& a = nodeOf( trail, i );
				const Node& b = nodeOf( trail, i + 1 );
				const float length = b.along - a.along;
				if( length <= 0.0f || a.along >= end )
					continue;
				const float until = std::min( 1.0f, ( end - a.along ) / length );
				const int steps = stepsBetween( a, b, smoke );
				for( int k = count ? 1 : 0; k <= steps && count < MAX_SAMPLES; ++k )
				{
					const float share = std::min( static_cast<float>( k ) / steps, until );
					look( samples[count], trail, i, share, smoke );
					if( trail.flying )
						samples[count].half *= std::lerp( NOZZLE_WIDTH, 1.0f, smooth( ( end - samples[count].along ) / ( NOZZLE_WIDTHS * smoke.width ) ) );
					shares[count] = share;
					segments[count++] = i;
					if( share >= until && until < 1.0f )
						break;
				}
			}
			if( count < 2 )
				return;
			Vec3 before;
			for( int i = 0; i < count; ++i )
			{
				Sample& s = samples[i];
				const Vec3 course = ( samples[std::min( i + 1, count - 1 )].place - samples[std::max( i - 1, 0 )].place ).normalized();
				const Vec3 across = course.cross( ( eye - s.at ).normalized() );
				s.crossed = across.length();
				s.side = s.crossed > EDGE_ON || i == 0 ? across.normalized() : before;
				if( s.side.dot( before ) < 0.0f )
					s.side = -s.side;
				before = s.side;
				const Node& a = nodeOf( trail, segments[i] );
				const Node& b = nodeOf( trail, segments[i] + 1 );
				drawOut( s, samples[std::max( i - 1, 0 )], samples[std::min( i + 1, count - 1 )] );
				SmokeVeil::add( s.at, s.half, s.alpha[0] * alongTrail( i, count ) );
				lit( s, a, b, shares[i], std::max( 0.0f, cg.time - ( a.birth + ( b.birth - a.birth ) * shares[i] ) ) );
			}
			const float pictureLength = PICTURE_LENGTH * PICTURE_WIDTH * smoke.endWidth;
			const float pictureStart = floorf( samples[0].along / pictureLength );
			const bool oldestFirst = samples[0].distance > samples[count - 1].distance;
			const int onwards = oldestFirst ? 1 : -1;
			int from = oldestFirst ? 0 : count - 1;
			for( int i = 0; i + 1 < count; ++i )
			{
				const int to = ( oldestFirst ? 0 : count - 1 ) + onwards * ( i + 1 );
				if( pixelsBetween( samples[from], samples[to] ) >= PIECE_PIXELS )
				{
					drawPiece( samples[std::min( from, to )], samples[std::max( from, to )], pictureLength, pictureStart );
					from = to;
				}
				drawRound( samples[oldestFirst ? i : count - 2 - i], pictureLength, pictureStart );
			}
		}
	};
}

void MissileTrails::registerMedia()
{
	shader = refExport.RegisterShader( SHADER );
	brightest = brightestOfMap();
}

void MissileTrails::clear()
{
	for( Trail& trail : trails )
	{
		trail.entity = -1;
		trail.count = 0;
	}
}

void MissileTrails::follow( ClientEntity* missile, const weaponInfo_t* )
{
	const entityState_t& state = missile->currentState;
	if( availableWeapons[state.weaponIndex].smoke.lifetime <= 0 )
		return;
	const float burning = MissileFlight::burning( state.pos, cg.time );
	if( burning <= 0.0f )
	{
		burnOut( *missile );
		return;
	}
	Vec3 velocity;
	GameShared::evaluateTrajectoryDelta( &state.pos, cg.time, velocity );
	const float speed = velocity.length();
	if( speed <= 0.0f )
		return;
	const Vec3 course = velocity.normalized(), place = missile->lerpOrigin, turned( state.pos.trBase );
	const bool freshCourse = cg.time >= state.pos.trTime && cg.time - state.pos.trTime <= FRESH_COURSE;

	auto known = std::find_if( trails.begin(), trails.end(), [&]( const Trail& t ) { return t.count && sameMissile( t, *missile, speed ); } );
	Trail& trail = known != trails.end() ? *known : roomForTrail();
	if( known == trails.end() )
	{
		trail.entity = state.number;
		trail.weapon = state.weaponIndex;
		trail.over = false;
		trail.first = trail.count = 0;
		trail.add( freshCourse ? nodeAt( trail, turned, course, state.pos.trTime, burning ) : nodeAt( trail, place, course, cg.time, burning ) );
		trail.head = trail.last();
	}
	else if( state.pos.trTime != trail.courseTime && freshCourse && state.pos.trTime >= trail.last().birth )
	{
		const Vec3 way = turned - trail.last().at;
		const Vec3 bend = ( trail.head.course + course ).normalized();
		if( trail.head.course.dot( course ) < STRAIGHT && way.length() > LEAST_SPACING && way.dot( trail.head.course ) > 0.0f )
			trail.add( nodeAt( trail, turned, bend, state.pos.trTime, burning ) );
	}
	trail.courseTime = state.pos.trTime;
	trail.seen = cg.time;
	trail.flying = true;
	const Vec3 flown = place - trail.last().at;
	if( flown.dot( course ) <= 0.0f )
		return;
	trail.head = nodeAt( trail, place, course, cg.time, burning );
	if( flown.length() >= NODE_SPACING )
		trail.add( trail.head );
}

void MissileTrails::finish( int entity, const Vec3& place )
{
	for( Trail& trail : trails )
	{
		if( !trail.count || trail.over || trail.entity != entity || cg.time - trail.seen > LONGEST_PAUSE )
			continue;
		const Vec3 left = place - trail.last().at;
		if( left.dot( trail.head.course ) > 0.0f && ( place - trail.head.at ).length() < NODE_SPACING * STRAY_SHARE )
			trail.head = nodeAt( trail, place, trail.head.course, cg.time, trail.head.burning );
		trail.over = true;
	}
}

void MissileTrails::addToScene()
{
	static std::array<Trail*, MAX_TRAILS> shown;
	static int carriedUntil;
	const int from = std::min( carriedUntil, cg.time );
	carriedUntil = cg.time;
	Drawer drawer;
	int count = 0, quads = 0;
	for( Trail& trail : trails )
	{
		if( !trail.count )
			continue;
		const SmokeTrail& smoke = availableWeapons[trail.weapon].smoke;
		trail.flying = trail.seen == cg.time && !trail.over;
		// a demo was rewound
		if( trail.head.birth > cg.time || cg.time - trail.head.birth >= smoke.lifetime )
		{
			trail.count = 0;
			continue;
		}
		while( trail.count > 1 && cg.time - trail.node( 1 ).birth >= smoke.lifetime )
			trail.dropOldest();
		carry( trail, from, cg.time );
		shown[count++] = &trail;
		quads += drawer.quadsOf( trail, smoke );
	}
	drawer.coarser = std::max( 1.0f, static_cast<float>( quads ) / MAX_QUADS );
	// sort far to near, the renderer keeps the draw order only within one shader
	std::sort( shown.begin(), shown.begin() + count, [&]( Trail* a, Trail* b ) {
		return ( a->node( a->count / 2 ).at - drawer.eye ).length() > ( b->node( b->count / 2 ).at - drawer.eye ).length(); } );
	for( int i = 0; i < count; ++i )
	{
		Vec3 mins, maxs;
		refExport.ModelBounds( cg_weapons[shown[i]->weapon].missileModel, mins, maxs );
		drawer.draw( *shown[i], availableWeapons[shown[i]->weapon].smoke, -mins[0] );
	}
}
