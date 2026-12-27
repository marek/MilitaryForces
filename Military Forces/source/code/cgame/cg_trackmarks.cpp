#include "cg_local.h"
#include "cg_trackmarks.h"
#include "cg_groundcover.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace
{
	constexpr float UNITS_PER_METRE = 4.35f;

	// Storage: blocks shared by all vehicles. A block holds pieces of one strip with one picture. The oldest block
	// is reused first. Visibility and fading are checked per block first, not per piece
	constexpr int MAX_BLOCKS = 384;
	constexpr int BLOCK_PIECES = 16;
	constexpr int CORNERS = 4;
	constexpr int MAX_FOLLOWED = 64;		// max vehicles that can leave marks at once
	constexpr int MAX_KINDS = 256;			// max entries in the vehicle table
	constexpr int MAX_STRIPS = 6;			// per vehicle, one for each track or wheel

	constexpr int MARK_LIES = 90000;			// msec a mark stays at full strength
	constexpr int MARK_FADES = 20000;		// msec it then takes to fade out
	constexpr int UNSEEN_TIME = 300;		// msec, a vehicle that was out of sight for longer starts new marks

	// Making the marks. The ground is traced at every step, steps on one straight line are merged into one piece
	constexpr float STEP = 1.5f;	// in units
	constexpr float LONGEST_LEAP = 60.0f;	// in units, a longer move in one frame is a teleport
	constexpr int MAX_STEPS = 32;			// max steps per piece
	constexpr float STRAIGHT = 0.08f;		// max distance in units of a step from the line of its piece
	constexpr float EVEN = 0.04f;			// max difference in strength (0 to 1) between a step and its piece
	constexpr float LOOK_UP = 6.0f;			// in units, the ground is searched for this far above and below the tread
	constexpr float LOOK_DOWN = 6.0f;
	constexpr float TOUCHING = 2.5f;		// in units, a tread higher above the ground leaves no mark
	constexpr float STEEPEST = 0.8f;		// normal z of the ground, steeper ground gets no marks
	constexpr float TURNED_BACK = 0.3f;		// fraction of a move that must go along the hull to detect a change between forward and reverse

	constexpr float TURNED_AGAIN = 30.0f;	// in units, two changes of direction closer than this count as the same spot

	// Opacity of the marks, as a fraction of the picture's own opacity
	constexpr float SOFT_STRENGTH = 1.0f;
	constexpr float SNOW_STRENGTH = 0.55f;
	constexpr float FAINT_STRENGTH = 0.3f;
	constexpr float LEAST_STRENGTH = 0.02f;	// weaker marks are not made
	constexpr float TRACK_STRENGTH = 0.62f;
	constexpr float TIRE_STRENGTH = 0.17f;
	constexpr float SLIDING_STRENGTH = 0.35f;
	constexpr float SCRUB_STRENGTH = 0.5f;
	constexpr float GRASS_TRACK_STRENGTH = 0.8f;
	constexpr float GRASS_TIRE_STRENGTH = 0.4f;
	constexpr float GRASS_SLIDING_STRENGTH = 0.7f;
	constexpr float SLIDE_BEGINS = 0.12f;	// tyres slide when more than this fraction of their speed is sideways
	constexpr float SLIDE_FULL = 0.45f;	// from this fraction on they leave the full sliding mark

	// A tank that turns on the spot: each half of a track scrapes sideways, from the middle of the track to its end
	constexpr float PIVOT_STEP = DEG2RAD( 3.0f );
	constexpr float PIVOT_SHARE = 1.4f;		// it turns on the spot if it moves less than this times the distance its track ends move
	constexpr float PIVOT_ROUND = DEG2RAD( 90.0f );	// after this turn the marks of the four halves form a full circle, no more are made
	constexpr int MAX_HALVES = 4;

	constexpr float TRACK_SIGHT = 6000.0f;	// max drawing distance in units, at a field of view of 90 degrees
	constexpr float TIRE_SIGHT = 2000.0f;
	constexpr float SIGHT_FADE = 0.6f;		// fraction of that distance at which marks start to fade
	constexpr float NORMAL_FOV = 90.0f;

	// Distant marks are merged into longer pieces. Keep the tolerances small, or marks sink into the ground
	constexpr float JOINED_SIGHT = 1000.0f;	// in units, marks closer than this are not merged
	constexpr float JOINED_STRAIGHT = 0.35f;
	constexpr float JOINED_EVEN = 0.08f;
	constexpr float LONGEST_JOINED = 100.0f;
	constexpr int JOINED_AFTER = 500;		// msec, a block that got a new piece more recently is not merged
	constexpr float FULL_ALPHA = 255.0f;

	constexpr float LINKS_ON_PICTURE = 3.0f;
	constexpr float TIRE_PICTURE_LENGTH = 0.36f * UNITS_PER_METRE;
	constexpr float GRASS_PICTURE_LENGTH = 3.0f;	// as a multiple of the width of the track or tyre
	constexpr float SCRUB_PICTURE_LENGTH = 8.0f;
	constexpr float DEFAULT_LINK = 0.15f;	// metres per track link, for vehicles without a trackLink value

	enum class Picture : byte { Track, Tire, Grass, Scrub, Count };

	struct Strip
	{
		float	left = 0, right = 0;		// distance from the middle of the hull, left is positive
		float	front = 0, back = 0;		// ends of the ground contact. A mark starts at back when driving forwards, at front in reverse
		float	bottom = 0;
	};

	struct Treads
	{
		int		strips = 0;
		bool	tracked = false;
		float	pictureLength = 1;
		float	grassLength = 1;			// pictureLength of the grass picture
		std::array<Strip, MAX_STRIPS> strip;
	};

	struct Pieces
	{
		int			count = 0;
		bool		full = false;				// true = the corners have their full strength, without fading
		std::array<polyVert_t, BLOCK_PIECES * CORNERS> verts;
		float		strength[BLOCK_PIECES][2];	// strength at the start and at the end of each piece
		int			time[BLOCK_PIECES];			// cg.time when each piece was made, ascending
	};

	// Summary of a block. Kept small and apart from the pieces, because all of them are read every frame
	struct Extent
	{
		int			pieces = 0;
		int			from = 0, to = 0;			// cg.time of the oldest and of the newest piece
		unsigned	serial = 0;
		bool		tracked = false;
		Picture		picture = Picture::Track;
		Vec3		mins, maxs;
	};

	// the block that a strip currently fills with one picture
	struct Place
	{
		int			block = -1;
		unsigned	serial = 0;
	};

	struct Step
	{
		Vec3	left, right;
		float	strength = 0;
		float	along = 0;					// distance driven up to here in units, reversing subtracts
	};

	// strength of a mark on bare ground and on grass
	struct Pressure
	{
		float	bare = 0, grass = 0;
	};

	struct Laying
	{
		bool	started = false;			// left and right are valid
		bool	down = false;				// the last step left a mark
		bool	forwards = true;
		Vec3	left, right;				// last position of the tread itself, not of the ground below it
		float	along = 0;
		bool	turned = false;				// it has changed between forward and reverse, at turnedAt
		Vec3	turnedAt;
		Picture	picture = Picture::Track;
		std::array<Place, static_cast<int>( Picture::Count )> place;
		bool	laid = false;				// true = the newest piece in the block can still get longer
		int		steps = 0;
		std::array<Step, MAX_STEPS> step;	// steps of the current piece
	};

	struct Followed
	{
		int		vehicle = -1;
		int		teleport = 0;
		Vec3	origin;
		std::array<Laying, MAX_STRIPS> laying;

		bool	pivoting = false;
		Vec3	pivotAhead, pivotFrom;		// heading and position at the last check
		Vec3	pivotSpot;
		float	pivoted = 0;				// radians turned at pivotSpot
		std::array<Laying, MAX_HALVES> scrub;
	};

	// The entity in each slot of followed[]. Kept apart, so that searching for an entity reads little memory
	struct Sighting
	{
		int		entity = -1;
		int		time = 0;
	};

	struct Standing
	{
		clipHandle_t	model = 0;
		Vec3	origin, angles;
		Vec3	mins, maxs;					// in world coordinates
	};

	std::vector<Standing> standing;
	int			standingAt = -1;			// serverTime of the snapshot that standing was built from
	// per block, in two arrays because a frame reads only one of them
	Pieces		laidIn[MAX_BLOCKS];
	Pieces		joinedIn[MAX_BLOCKS];		// the same marks merged into fewer pieces, empty until needed
	Extent		extents[MAX_BLOCKS];
	unsigned	lastSerial;
	Sighting	sightings[MAX_FOLLOWED];
	Followed	followed[MAX_FOLLOWED];
	Treads		treadsOf[MAX_KINDS];
	bool		treadsKnown[MAX_KINDS];
	qhandle_t	shaderOf[static_cast<int>( Picture::Count )];

	float strengthOf( GroundKind ground, const Pressure& pressure )
	{
		switch( ground )
		{
		case GroundKind::GRASS:	return pressure.grass;
		case GroundKind::SNOW:	return pressure.bare * SNOW_STRENGTH;
		case GroundKind::SAND:
		case GroundKind::EARTH:	return pressure.bare * SOFT_STRENGTH;
		case GroundKind::ROCK:
		case GroundKind::METAL:	return 0.0f;
		default:				return pressure.bare * FAINT_STRENGTH;
		}
	}

	float strengthOn( const GroundMix& ground, const Pressure& pressure )
	{
		return std::lerp( strengthOf( ground.under, pressure ), strengthOf( ground.over, pressure ), ground.share );
	}

	Strip stripFrom( const GroundContact::Side& side, const GroundContact& contact )
	{
		Strip strip;
		strip.left = side.to;
		strip.right = side.from;
		strip.front = contact.front;
		strip.back = contact.back;
		strip.bottom = contact.lowest;
		return strip;
	}

	void readTreads( int vehicle, Treads& treads )
	{
		const completeVehicleData_t& veh = availableVehicles[vehicle];
		treads = {};
		char model[MAX_QPATH];
		Com_sprintf( model, sizeof(model), "models/vehicles/ground/%s/%s", veh.modelName, veh.modelName );
		treads.tracked = !( veh.caps & HC_WHEELS );
		if( treads.tracked )
		{
			const auto contact = VehicleData::getGroundContact( va( "%s.md3", model ) );
			if( !contact || !contact->left.found() || !contact->right.found() )
				return;
			treads.strip[0] = stripFrom( contact->left, *contact );
			treads.strip[1] = stripFrom( contact->right, *contact );
			treads.strips = 2;
			treads.pictureLength = LINKS_ON_PICTURE * UNITS_PER_METRE * ( veh.trackLink > 0 ? veh.trackLink : DEFAULT_LINK );
			treads.grassLength = GRASS_PICTURE_LENGTH * ( treads.strip[0].left - treads.strip[0].right );
			return;
		}
		if( veh.wheelRadius <= 0 )
			return;
		treads.pictureLength = TIRE_PICTURE_LENGTH;
		for( int w = 0; w < veh.wheels && w < MAX_STRIPS; w++ )
		{
			const auto contact = VehicleData::getGroundContact( va( "%s_w%d.md3", model, w + 1 ) );
			if( !contact )
				continue;
			Strip& strip = treads.strip[treads.strips++];
			// the origin of a wheel model is its centre
			strip.left = veh.wheelPos[w][1] + std::max( contact->left.to, contact->right.to );
			strip.right = veh.wheelPos[w][1] + std::min( contact->left.from, contact->right.from );
			strip.front = strip.back = veh.wheelPos[w][0];
			strip.bottom = veh.wheelPos[w][2] - veh.wheelRadius;
			treads.grassLength = GRASS_PICTURE_LENGTH * ( strip.left - strip.right );
		}
	}

	int followedAs( int entity )
	{
		int oldest = 0;
		for( int i = 0; i < MAX_FOLLOWED; i++ )
		{
			if( sightings[i].entity == entity )
				return i;
			if( sightings[i].time < sightings[oldest].time )
				oldest = i;
		}
		followed[oldest] = {};
		sightings[oldest] = { entity, 0 };
		return oldest;
	}

	void findStanding()
	{
		if( standingAt == cg.snap->serverTime )
			return;
		standingAt = cg.snap->serverTime;
		standing.clear();
		for( int i = 0; i < cg.snap->numEntities; i++ )
		{
			const entityState_t& ent = cg.snap->entities[i];
			if( ent.solid != SOLID_BMODEL || ent.pos.trType != TR_STATIONARY || ent.apos.trType != TR_STATIONARY )
				continue;
			Standing model;
			model.model = CollisionModel::inlineModel( ent.modelindex );
			VectorCopy( ent.pos.trBase, model.origin );
			VectorCopy( ent.apos.trBase, model.angles );
			CollisionModel::modelBounds( model.model, model.mins, model.maxs );
			const float radius = RadiusFromBounds( model.mins, model.maxs );
			const bool turned = VectorLength( model.angles ) != 0;
			for( int k = 0; k < 3; k++ )
			{
				model.mins[k] = model.origin[k] + ( turned ? -radius : model.mins[k] );
				model.maxs[k] = model.origin[k] + ( turned ? radius : model.maxs[k] );
			}
			standing.push_back( model );
		}
	}

	trace_t groundBelow( const Vec3& above, const Vec3& below )
	{
		constexpr int mask = MASK_SOLID | MASK_WATER;
		trace_t ground;
		CollisionModel::boxTrace( &ground, above, below, nullptr, nullptr, 0, mask, false );
		for( const Standing& on : standing )
		{
			if( above[0] < on.mins[0] || above[0] > on.maxs[0] || above[1] < on.mins[1] || above[1] > on.maxs[1] ||
				above[2] < on.mins[2] || below[2] > on.maxs[2] )
				continue;
			trace_t tr;
			CollisionModel::transformedBoxTrace( &tr, above, below, nullptr, nullptr, on.model, mask, on.origin, on.angles, false );
			const bool inside = ground.startsolid || tr.startsolid;
			if( tr.fraction < ground.fraction )
				ground = tr;
			ground.startsolid = inside;
		}
		return ground;
	}

	std::optional<GroundMix> pressed( const Vec3& tread, Vec3& ground )
	{
		const Vec3 above( tread[0], tread[1], tread[2] + LOOK_UP ), below( tread[0], tread[1], tread[2] - LOOK_DOWN );
		const trace_t tr = groundBelow( above, below );
		if( tr.startsolid || tr.fraction >= 1.0f || tread[2] - tr.endpos[2] > TOUCHING )
			return std::nullopt;
		VectorCopy( tr.endpos, ground );
		if( tr.plane.normal[2] < STEEPEST || ( tr.surfaceFlags & ( SURF_SLICK | SURF_SKY ) ) || ( tr.contents & MASK_WATER ) )
			return std::nullopt;
		return GroundCoverMap::mixAt( ground, tr.surfaceFlags );
	}

	bool onLine( const Step& from, const Step& to, const Step& between, float straight = STRAIGHT, float even = EVEN )
	{
		const float length = to.along - from.along;
		const float share = length != 0 ? ( between.along - from.along ) / length : 0;
		const Vec3 left = from.left + ( to.left - from.left ) * share, right = from.right + ( to.right - from.right ) * share;
		return Distance( left, between.left ) < straight && Distance( right, between.right ) < straight &&
			fabs( from.strength + ( to.strength - from.strength ) * share - between.strength ) < even;
	}

	void setCorner( polyVert_t& vert, const Vec3& place, float across, float along )
	{
		VectorCopy( place, vert.xyz );
		vert.st[0] = across;
		vert.st[1] = along;
		vert.modulate[0] = vert.modulate[1] = vert.modulate[2] = vert.modulate[3] = 255;
	}

	int oldestBlock()
	{
		int oldest = 0;
		for( int i = 1; i < MAX_BLOCKS; i++ )
		{
			if( extents[i].to < extents[oldest].to )
				oldest = i;
		}
		return oldest;
	}

	int blockFor( Place& place, const Step& from, Picture picture, bool tracked )
	{
		if( place.block >= 0 && extents[place.block].serial == place.serial && extents[place.block].pieces < BLOCK_PIECES )
		{
			const vec3_t& last = laidIn[place.block].verts[extents[place.block].pieces * CORNERS - 1].xyz;
			if( Distance( last, from.left ) < LONGEST_LEAP )
				return place.block;
		}
		place.block = oldestBlock();
		Extent& extent = extents[place.block];
		extent = {};
		extent.serial = place.serial = ++lastSerial;
		extent.tracked = tracked;
		extent.picture = picture;
		extent.from = cg.time;
		ClearBounds( extent.mins, extent.maxs );
		laidIn[place.block].full = true;
		return place.block;
	}

	void setStrength( Pieces& pieces, int piece, float seen )
	{
		polyVert_t* corner = &pieces.verts[piece * CORNERS];
		corner[0].modulate[3] = corner[1].modulate[3] = static_cast<byte>( pieces.strength[piece][0] * seen );
		corner[2].modulate[3] = corner[3].modulate[3] = static_cast<byte>( pieces.strength[piece][1] * seen );
	}

	void setPiece( Pieces& pieces, int piece, const Step& from, const Step& to, float begin, float end, int time )
	{
		polyVert_t* corner = &pieces.verts[piece * CORNERS];
		setCorner( corner[0], from.left, 0, begin );
		setCorner( corner[1], from.right, 1, begin );
		setCorner( corner[2], to.right, 1, end );
		setCorner( corner[3], to.left, 0, end );
		pieces.strength[piece][0] = from.strength;
		pieces.strength[piece][1] = to.strength;
		pieces.time[piece] = time;
		setStrength( pieces, piece, FULL_ALPHA );
	}

	void drawPiece( int into, const Step& from, const Step& to, float pictureLength )
	{
		Extent& extent = extents[into];
		const float start = from.along / pictureLength, begin = start - floorf( start );
		const float end = begin + ( to.along - from.along ) / pictureLength;
		setPiece( laidIn[into], extent.pieces - 1, from, to, begin, end, cg.time );
		for( const Vec3* at : { &from.left, &from.right, &to.left, &to.right } )
			AddPointToBounds( *at, extent.mins, extent.maxs );
		laidIn[into].count = extent.pieces;
		joinedIn[into].count = 0;
		extent.to = cg.time;
	}

	void joinPieces( const Pieces& laid, Pieces& joined )
	{
		const auto cornerOf = [&]( int piece, int corner ) -> const polyVert_t& { return laid.verts[piece * CORNERS + corner]; };
		const auto endOf = [&]( int piece, float along ) {
			along += cornerOf( piece, 3 ).st[1] - cornerOf( piece, 0 ).st[1];
			return Step{ Vec3( cornerOf( piece, 3 ).xyz ), Vec3( cornerOf( piece, 2 ).xyz ), laid.strength[piece][1], along };
		};
		const auto goesOn = [&]( int piece ) {
			return VectorCompare( cornerOf( piece, 0 ).xyz, cornerOf( piece - 1, 3 ).xyz ) &&
				VectorCompare( cornerOf( piece, 1 ).xyz, cornerOf( piece - 1, 2 ).xyz );
		};
		joined.count = 0;
		joined.full = true;
		for( int next = 0; next < laid.count; )
		{
			const float begin = cornerOf( next, 0 ).st[1];
			const Step from{ Vec3( cornerOf( next, 0 ).xyz ), Vec3( cornerOf( next, 1 ).xyz ), laid.strength[next][0], begin };
			std::array<Step, BLOCK_PIECES> passed;
			int steps = 0;
			passed[steps++] = endOf( next++, begin );
			for( ; next < laid.count && goesOn( next ); next++ )
			{
				const Step to = endOf( next, passed[steps - 1].along );
				bool longer = Distance( from.left, to.left ) < LONGEST_JOINED;
				for( int i = 0; i < steps && longer; i++ )
					longer = onLine( from, to, passed[i], JOINED_STRAIGHT, JOINED_EVEN );
				if( !longer )
					break;
				passed[steps++] = to;
			}
			const Step& to = passed[steps - 1];
			setPiece( joined, joined.count++, from, to, begin, to.along, laid.time[next - 1] );
		}
	}

	void addStep( Laying& laying, const Step& step, Picture picture, float pictureLength, bool tracked )
	{
		if( !laying.down )
		{
			laying.down = true;
			laying.laid = false;
			laying.step[0] = step;
			laying.step[0].strength = 0;	// fade in, so that the mark has no hard edge at its start
			laying.steps = 1;
			laying.picture = picture;
			return;
		}
		Place& place = laying.place[static_cast<int>( picture )];
		bool longer = laying.laid && laying.picture == picture && extents[place.block].serial == place.serial && laying.steps < MAX_STEPS;
		for( int i = 1; i < laying.steps && longer; i++ )
			longer = onLine( laying.step[0], step, laying.step[i] );
		if( !longer )
		{
			laying.step[0] = laying.step[laying.steps - 1];
			laying.steps = 1;
			extents[blockFor( place, laying.step[0], picture, tracked )].pieces++;
			laying.laid = true;
			laying.picture = picture;
		}
		laying.step[laying.steps++] = step;
		drawPiece( place.block, laying.step[0], step, pictureLength );
	}

	Vec3 placeOf( float ahead, float left, float bottom, const vec3_t origin, const vec3_t axis[3] )
	{
		Vec3 at;
		for( int i = 0; i < 3; i++ )
			at[i] = origin[i] + axis[0][i] * ahead + axis[1][i] * left + axis[2][i] * bottom;
		return at;
	}

	void layTo( Laying& laying, const Vec3& left, const Vec3& right, float ahead, const Treads& treads, const Pressure& pressure )
	{
		const float distance = VectorLength( ( left + right - laying.left - laying.right ) * 0.5f );
		const int steps = std::max( 1, static_cast<int>( distance / STEP ) );
		const Vec3 fromLeft = laying.left, fromRight = laying.right;
		for( int i = 1; i <= steps; i++ )
		{
			const float share = static_cast<float>( i ) / steps;
			laying.left = fromLeft + ( left - fromLeft ) * share;
			laying.right = fromRight + ( right - fromRight ) * share;
			laying.along += ahead / steps;
			Step step;
			const auto onLeft = pressed( laying.left, step.left ), onRight = pressed( laying.right, step.right );
			step.strength = onLeft && onRight ? ( strengthOn( *onLeft, pressure ) + strengthOn( *onRight, pressure ) ) * 0.5f : 0.0f;
			if( step.strength < LEAST_STRENGTH )
			{
				laying.down = false;
				continue;
			}
			step.along = laying.along;
			if( onLeft->mostly() == GroundKind::GRASS )
				addStep( laying, step, Picture::Grass, treads.grassLength, treads.tracked );
			else
				addStep( laying, step, treads.tracked ? Picture::Track : Picture::Tire, treads.pictureLength, treads.tracked );
		}
	}

	void layStrip( Laying& laying, const Strip& strip, const Treads& treads, const vec3_t origin, const vec3_t axis[3], const Pressure& pressure )
	{
		const auto place = [&]( float ahead, float left ) { return placeOf( ahead, left, strip.bottom, origin, axis ); };
		const auto end = [&]( ) { return laying.forwards ? strip.back : strip.front; };
		Vec3 left = place( end(), strip.left ), right = place( end(), strip.right );
		const auto begin = [&]( ) {
			laying.started = true;
			laying.down = false;
			laying.left = left;
			laying.right = right;
		};
		if( !laying.started )
		{
			begin();
			return;
		}
		Vec3 moved = ( left + right - laying.left - laying.right ) * 0.5f;
		float distance = VectorLength( moved );
		if( distance < STEP )
			return;
		float ahead = DotProduct( moved, axis[0] );
		if( distance > LONGEST_LEAP )
		{
			begin();
			return;
		}
		if( ( ahead > 0 ) != laying.forwards && fabs( ahead ) > distance * TURNED_BACK )
		{
			// a vehicle that moves back and forth must not mark the same spot again and again
			laying.forwards = !laying.forwards;
			left = place( end(), strip.left );
			right = place( end(), strip.right );
			const bool again = laying.turned && Distance( laying.turnedAt, left ) < TURNED_AGAIN;
			laying.turned = true;
			laying.turnedAt = left;
			if( again )
			{
				begin();
				return;
			}
			moved = ( left + right - laying.left - laying.right ) * 0.5f;
			distance = VectorLength( moved );
			ahead = DotProduct( moved, axis[0] );
		}
		layTo( laying, left, right, ahead, treads, pressure );
	}

	Pressure tirePressure( const Vec3& moved, const vec3_t axis[3] )
	{
		const float distance = VectorLength( moved );
		const float aside = distance > 0 ? fabs( DotProduct( moved, axis[1] ) ) / distance : 0;
		const float sliding = std::clamp( ( aside - SLIDE_BEGINS ) / ( SLIDE_FULL - SLIDE_BEGINS ), 0.0f, 1.0f );
		return { std::lerp( TIRE_STRENGTH, SLIDING_STRENGTH, sliding ), std::lerp( GRASS_TIRE_STRENGTH, GRASS_SLIDING_STRENGTH, sliding ) };
	}

	void layPivot( Followed& f, const Treads& treads, const vec3_t origin, const vec3_t axis[3], const Pressure& pressure )
	{
		const float turned = acosf( std::clamp( static_cast<float>( DotProduct( axis[0], f.pivotAhead ) ), -1.0f, 1.0f ) );
		const float moved = Distance( origin, f.pivotFrom );
		if( turned < PIVOT_STEP && moved < STEP )
			return;
		const float half = ( treads.strip[0].front - treads.strip[0].back ) * 0.5f;
		const bool drove = !f.pivoting;
		f.pivoting = turned * half * PIVOT_SHARE > moved;
		VectorCopy( axis[0], f.pivotAhead );
		VectorCopy( origin, f.pivotFrom );
		if( Distance( origin, f.pivotSpot ) > TURNED_AGAIN )
		{
			f.pivoted = 0;
			VectorCopy( origin, f.pivotSpot );
		}
		if( f.pivoting )
		{
			for( int i = 0; i < treads.strips && drove && f.pivoted == 0; i++ )
			{
				Laying& laying = f.laying[i];
				const Strip& strip = treads.strip[i];
				const float other = laying.forwards ? strip.front : strip.back;
				if( laying.started )
					layTo( laying, placeOf( other, strip.left, strip.bottom, origin, axis ), placeOf( other, strip.right, strip.bottom, origin, axis ),
						laying.forwards ? half * 2 : -half * 2, treads, pressure );
			}
			f.pivoted += turned;
		}
		if( !f.pivoting || f.pivoted > PIVOT_ROUND )
		{
			for( Laying& laying : f.scrub )
				laying.down = false;
			return;
		}
		for( int i = 0; i < MAX_HALVES; i++ )
		{
			const Strip& strip = treads.strip[i / 2];
			const bool leftTrack = strip.left > 0;
			const float inner = leftTrack ? strip.right : strip.left, outer = leftTrack ? strip.left : strip.right;
			const float middle = ( strip.front + strip.back ) * 0.5f, end = i % 2 ? strip.front : strip.back;
			const Vec3 from = placeOf( middle, inner, strip.bottom, origin, axis ), to = placeOf( end, outer, strip.bottom, origin, axis );
			Laying& laying = f.scrub[i];
			laying.along += turned * half;
			Step step;
			const auto onFrom = pressed( from, step.left ), onTo = pressed( to, step.right );
			constexpr Pressure scrubbing{ SCRUB_STRENGTH, SCRUB_STRENGTH };
			step.strength = onFrom && onTo ? ( strengthOn( *onFrom, scrubbing ) + strengthOn( *onTo, scrubbing ) ) * 0.5f : 0.0f;
			if( step.strength < LEAST_STRENGTH )
			{
				laying.down = false;
				continue;
			}
			step.along = laying.along;
			addStep( laying, step, Picture::Scrub, SCRUB_PICTURE_LENGTH, true );
		}
	}

	float leftOf( int age )
	{
		return std::clamp( 1.0f - static_cast<float>( age - MARK_LIES ) / MARK_FADES, 0.0f, 1.0f );
	}

	float seenFrom( float distance )
	{
		return std::clamp( ( 1.0f - distance ) / ( 1.0f - SIGHT_FADE ), 0.0f, 1.0f );
	}

	struct View
	{
		static constexpr int SIDES = 4;
		Vec3	eye;
		Vec3	inwards[SIDES];		// normals of the four sides of the view, pointing inwards
		float	nearer;

		View() : eye( cg.refdef.vieworg ), nearer( cg.refdef.fov_x > 0 ? cg.refdef.fov_x / NORMAL_FOV : 1.0f )
		{
			const Vec3 ahead( cg.refdef.viewaxis[0] );
			const auto side = [&]( const vec3_t axis, float fov, Vec3& one, Vec3& other )
			{
				const float half = DEG2RAD( fov * 0.5f );
				one = ahead * sinf( half ) + Vec3( axis ) * cosf( half );
				other = ahead * sinf( half ) - Vec3( axis ) * cosf( half );
			};
			side( cg.refdef.viewaxis[1], cg.refdef.fov_x, inwards[0], inwards[1] );
			side( cg.refdef.viewaxis[2], cg.refdef.fov_y, inwards[2], inwards[3] );
		}

		bool outside( const Vec3& mins, const Vec3& maxs ) const
		{
			for( const Vec3& in : inwards )
			{
				float most = 0;
				for( int k = 0; k < 3; k++ )
					most += in[k] * ( ( in[k] > 0 ? maxs[k] : mins[k] ) - eye[k] );
				if( most < 0 )
					return true;
			}
			return false;
		}

		std::pair<float, float> distances( const Vec3& mins, const Vec3& maxs ) const
		{
			float nearest = 0, farthest = 0;
			for( int k = 0; k < 3; k++ )
			{
				const float below = mins[k] - eye[k], above = eye[k] - maxs[k];
				const float off = std::max( { below, above, 0.0f } ), most = std::max( fabsf( below ), fabsf( above ) );
				nearest += off * off;
				farthest += most * most;
			}
			return { sqrtf( nearest ), sqrtf( farthest ) };
		}
	};
}

void TrackMarks::registerMedia()
{
	static constexpr const char* NAMES[] = { "gfx/marks/track", "gfx/marks/tire", "gfx/marks/grass", "gfx/marks/scrub" };
	static_assert( std::size( NAMES ) == std::size( shaderOf ) );
	for( size_t i = 0; i < std::size( NAMES ); i++ )
		shaderOf[i] = refExport.RegisterShader( NAMES[i] );
	clear();
}

void TrackMarks::clear()
{
	for( Extent& extent : extents )
		extent = {};
	standingAt = -1;
	for( Sighting& sighting : sightings )
		sighting = {};
	for( Followed& f : followed )
		f = {};
}

void TrackMarks::follow( const entityState_t& ent, int vehicle, const vec3_t origin, const vec3_t axis[3] )
{
	if( !cg_trackMarks.integer || std::ranges::contains( shaderOf, 0 ) || ent.number < 0 || ( ent.eFlags & EF_DEAD ) || vehicle < 0 || vehicle >= MAX_KINDS )
		return;
	Treads& treads = treadsOf[vehicle];
	if( !treadsKnown[vehicle] )
	{
		readTreads( vehicle, treads );
		treadsKnown[vehicle] = true;
	}

	const int number = followedAs( ent.number );
	Followed& f = followed[number];
	int& seen = sightings[number].time;
	const int teleport = ent.eFlags & EF_TELEPORT_BIT;
	if( f.vehicle != vehicle || f.teleport != teleport || cg.time - seen > UNSEEN_TIME || cg.time < seen )
	{
		for( Laying& laying : f.laying )
			laying.started = false;
		for( Laying& laying : f.scrub )
			laying.down = false;
		VectorCopy( origin, f.origin );
		VectorCopy( origin, f.pivotFrom );
		VectorCopy( axis[0], f.pivotAhead );
		f.pivoting = false;
	}
	f.vehicle = vehicle;
	f.teleport = teleport;
	seen = cg.time;

	findStanding();
	Vec3 moved;
	VectorSubtract( origin, f.origin, moved );
	const Pressure pressure = treads.tracked ? Pressure{ TRACK_STRENGTH, GRASS_TRACK_STRENGTH } : tirePressure( moved, axis );
	VectorCopy( origin, f.origin );
	if( treads.tracked && treads.strips == 2 )
		layPivot( f, treads, origin, axis, pressure );
	for( int i = 0; i < treads.strips; i++ )
	{
		if( f.pivoting )
			f.laying[i].started = false;
		else
			layStrip( f.laying[i], treads.strip[i], treads, origin, axis, pressure );
	}
}

void TrackMarks::addToScene()
{
	if( !cg_trackMarks.integer )
		return;
	const View view;
	for( int i = 0; i < MAX_BLOCKS; i++ )
	{
		Extent& extent = extents[i];
		if( !extent.pieces || cg.time - extent.to > MARK_LIES + MARK_FADES || view.outside( extent.mins, extent.maxs ) )
			continue;
		const float sight = ( extent.tracked ? TRACK_SIGHT : TIRE_SIGHT ) / view.nearer;
		const auto [nearest, farthest] = view.distances( extent.mins, extent.maxs );
		if( nearest >= sight )
			continue;
		const bool join = nearest > JOINED_SIGHT / view.nearer && cg.time - extent.to > JOINED_AFTER;
		if( join && !joinedIn[i].count )
			joinPieces( laidIn[i], joinedIn[i] );
		Pieces& pieces = join ? joinedIn[i] : laidIn[i];
		const bool full = cg.time - extent.from <= MARK_LIES && farthest <= sight * SIGHT_FADE;
		if( !full || !pieces.full )
		{
			for( int piece = 0; piece < pieces.count; piece++ )
				setStrength( pieces, piece, full ? FULL_ALPHA : FULL_ALPHA * leftOf( cg.time - pieces.time[piece] ) *
					seenFrom( Distance( pieces.verts[piece * CORNERS].xyz, cg.refdef.vieworg ) / sight ) );
			pieces.full = full;
		}
		refExport.AddPolyToScene( shaderOf[static_cast<int>( extent.picture )], CORNERS, pieces.verts.data(), pieces.count );
	}
}
