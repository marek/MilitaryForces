#include "cg_gibs.h"
#include "cg_puffs.h"
#include "cg_struck.h"
#include "cg_waterspray.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
	constexpr float unitsPerMetre = 4.35f;

	enum class Kind : int { GEAR, HEAD_GEAR, FLESH };		// only one HEAD_GEAR piece is thrown per kill
	struct Piece
	{
		const char*	name;
		Kind		kind;
		int			count;
	};
	constexpr Piece pieces[] = {
		{ "skull",		Kind::HEAD_GEAR, 1 },		// file names do not match the models: skull is the helmet, brain the goggles
		{ "brain",		Kind::HEAD_GEAR, 1 },
		{ "abdomen",	Kind::GEAR, 1 },
		{ "arm",		Kind::GEAR, 1 },
		{ "chest",		Kind::GEAR, 1 },
		{ "fist",		Kind::GEAR, 1 },
		{ "foot",		Kind::GEAR, 1 },
		{ "forearm",	Kind::GEAR, 1 },
		{ "intestine",	Kind::GEAR, 1 },
		{ "leg",		Kind::GEAR, 2 },
		{ "gib_gut",	Kind::FLESH, 1 },
		{ "gib_ribs",	Kind::FLESH, 1 },
		{ "gib_trunk",	Kind::FLESH, 1 },
		{ "gib_thigh",	Kind::FLESH, 1 },
		{ "gib_hand",	Kind::FLESH, 1 },
		{ "gib_skull",	Kind::FLESH, 1 },
		{ "gib_heart",	Kind::FLESH, 1 },
		{ "gib_lump_a",	Kind::FLESH, 2 },
		{ "gib_lump_b",	Kind::FLESH, 2 },
		{ "gib_lump_c",	Kind::FLESH, 3 },
	};
	struct Model
	{
		qhandle_t	handle = 0;
		float		halfHeight = 0.0f, radius = 0.0f;	// in units, after scaling with LQM_SCALE
	};
	std::array<Model, std::size( pieces )> models;

	// gear
	constexpr float gearSpeed = 250.0f * LQM_SCALE;			// units per second, largest random speed along each axis
	constexpr float gearJump = 250.0f;	// units per second, added upwards
	constexpr int gearStays = 5000, gearStaysMore = 3000;	// msec a piece stays: base / random extra

	// flesh
	constexpr float fleshSpeed = 34.0f;
	constexpr float fleshJump = 70.0f, fleshJumpMore = 95.0f;	// units per second upwards: base / random extra
	constexpr int fleshStays = 14000, fleshStaysMore = 5000;	// msec, the same for flesh
	constexpr float tumble = 420.0f;						// degrees per second
	constexpr float keptUp = 0.22f, keptAlong = 0.38f;		// fraction of the speed kept after a bounce: away from the surface / along it
	constexpr float leastHop = 26.0f;						// units per second, a piece that would bounce up slower than this stops
	constexpr float flattest = 0.5f;						// normal z, pieces do not come to rest on steeper ground
	constexpr float topple = 0.06f;							// time constant in seconds for a stopped piece to tip over until it lies flat
	constexpr float shortOf = 0.125f;						// units, a trace stops this far before the surface it hits

	const Vec3 bloodColour( 0.36f, 0.022f, 0.016f );
	const Vec3 mistColour( 0.32f, 0.022f, 0.018f );
	constexpr float trailEvery = 0.025f;						// average seconds between two drops behind a flying piece
	constexpr float mistEvery = 0.045f;						// average seconds between two clouds of mist behind a flying piece
	constexpr float mistFrom = 0.09f * unitsPerMetre;		// in units, only pieces with a larger radius leave mist
	constexpr int mostInAir = 140;							// max clouds and drops in the air at once, from all kills together
	constexpr float trailSlowest = 30.0f;					// units per second, a slower piece leaves no drops or mist
	constexpr float trailFarthest = 700.0f;					// units, pieces farther from the view leave no drops or mist
	constexpr float dropsFall = 105.0f;						// gravity on the drops in units per second squared
	constexpr float mistThick = 0.42f;
	constexpr int burstJets = 4, burstDrops = 4, burstMist = 14;		// puffs per kill, few enough to see through
	constexpr int pictureVariants = 4;

	// blood on the ground
	constexpr int maxStains = 160;
	constexpr int stainQuads = 4;							// a stain is a grid of 4 x 4 quads, so that it follows the ground
	constexpr int stainPoints = stainQuads + 1;
	constexpr int stainCorners = stainQuads * stainQuads * 4;
	constexpr int stainLies = 50000, stainFades = 10000, stainSpreads = 350;	// msec: until it starts to fade / to fade out / to appear
	constexpr float stainReach = 1.6f;						// units above and below the stain in which the ground is searched for, at least
	constexpr float stainBend = 1.0f;						// the same as a fraction of the stain's size, for uneven ground
	constexpr float stainFarthest = 900.0f;	// units from the view, not drawn beyond
	constexpr float stainOver = 0.03f;						// units above the ground (the shader adds its own polygon offset)
	constexpr float poolRadius = 1.5f * unitsPerMetre;		// in units, the pool under the LQM
	constexpr float largestStain = 0.80f * unitsPerMetre, smallestStain = 0.28f * unitsPerMetre;
	constexpr float fullLight = 128.0f;						// light grid value that gives full brightness, about open ground in the sun
	constexpr float darkest = 0.30f;
	struct Stain
	{
		int			time = 0;
		int			corners = 0;
		Vec3		place;
		std::array<polyVert_t, stainCorners> verts;
	};
	std::array<Stain, maxStains> stains;
	int nextStain = 0;
	qhandle_t bloodShader = 0;

	std::array<int, mostInAir> inAir{};						// cg.time at which each cloud or drop ends

	Vec3 outward()
	{
		const float angle = 2.0f * std::numbers::pi_v<float> * random();
		return Vec3( cosf( angle ), sinf( angle ), 0.0f );
	}

	LocalEntity& thrown( const Model& model, const Vec3& from, const Vec3& velocity, int stays )
	{
		LocalEntity& one = *CGame::allocLocalEntity();
		one.startTime = cg.time;
		one.endTime = cg.time + stays;
		one.pos.trType = TR_GRAVITY;
		one.pos.trTime = cg.time;
		VectorCopy( from, one.pos.trBase );
		VectorCopy( velocity, one.pos.trDelta );
		one.scale = LQM_SCALE;
		one.radius = model.radius;
		one.halfLength = model.halfHeight;
		one.leMarkType = LEMT_BLOOD;
		one.leBounceSoundType = LEBS_BLOOD;
		one.refEntity.hModel = model.handle;
		VectorCopy( from, one.refEntity.origin );
		AxisCopy( axisDefault, one.refEntity.axis );
		for( vec3_t& axis : one.refEntity.axis )
			VectorScale( axis, one.scale, axis );
		return one;
	}

	void throwGear( const Model& model, const Vec3& from )
	{
		LocalEntity& one = thrown( model, from, Vec3( crandom() * gearSpeed, crandom() * gearSpeed, gearJump + crandom() * gearSpeed ),
			gearStays + static_cast<int>( random() * gearStaysMore ) );
		one.leType = LE_FRAGMENT;
		one.bounceFactor = 0.6f;
	}

	void throwFlesh( const Model& model, const Vec3& from )
	{
		const Vec3 out = outward();
		LocalEntity& one = thrown( model, from + out * random() + Vec3( 0, 0, crandom() * 2.0f ),
			out * ( fleshSpeed * ( 0.25f + 0.75f * random() ) ) + Vec3( 0, 0, fleshJump + random() * fleshJumpMore ),
			fleshStays + static_cast<int>( random() * fleshStaysMore ) );
		one.leType = LE_GIB;
		one.leFlags = LEF_TUMBLE;
		one.refEntity.nonNormalizedAxes = true;
		one.angles.trType = TR_LINEAR;
		one.angles.trTime = cg.time;
		VectorSet( one.angles.trBase, crandom() * 180.0f, random() * 360.0f, crandom() * 180.0f );
		VectorSet( one.angles.trDelta, crandom() * tumble, crandom() * tumble * 0.5f, crandom() * tumble );
	}

	void spill( Puff& p, const Vec3& colour, const Vec3& light, float ground )
	{
		// cg.time restarts with the map, so an end time far in the future is an old one
		const auto room = std::find_if( inAir.begin(), inAir.end(), []( int gone ) { return gone <= cg.time || gone > cg.time + 10000; } );
		if( room == inAir.end() )
			return;
		*room = cg.time + p.life;
		p.birth = cg.time;
		p.groundStart = p.groundEnd = ground;
		const float shade = 1.0f + 0.2f * crandom();
		for( int i = 0; i < 3; ++i )
			p.colour[i] = colour[i] * light[i] * shade;
		p.variant = rand() % pictureVariants;
		p.mirrored = rand() & 1;
		Puffs::add( p );
	}

	Vec3 lightOn( const Vec3& place )
	{
		Vec3 at = place, ambient, directed, from;
		if( !refExport.LightForPoint( at, ambient, directed, from ) )
			return Vec3( 1, 1, 1 );
		Vec3 light;
		for( int i = 0; i < 3; ++i )
			light[i] = std::clamp( ( ambient[i] + directed[i] ) / fullLight, darkest, 1.0f );
		return light;
	}

	float groundUnder( const Vec3& place )
	{
		trace_t hit;
		CGame::trace( &hit, place, nullptr, nullptr, place - Vec3( 0, 0, 60.0f ), -1, CONTENTS_SOLID );
		return hit.endpos[2];
	}

	Puff mist( const Vec3& start, const Vec3& travel, float radius, float seconds )
	{
		Puff p;
		p.radius = radius;
		p.radiusEnd = radius * 2.3f;
		p.start = start;
		p.travel = travel + airDrift( start ) * seconds;
		p.drag = 2.5f;
		p.gravity = 6.0f;
		p.life = static_cast<int>( seconds * ( 0.8f + 0.4f * random() ) * 1000.0f );
		p.alpha = mistThick;
		p.fadeIn = 0.06f;
		p.fadePower = 1.3f;
		p.roll = 180.0f * crandom();
		p.rollSpeed = 25.0f * crandom();
		p.picture = rand() % 3 ? PuffPicture::SMOKE : PuffPicture::SPRAY;
		return p;
	}

	void sprayOut( const Vec3& place )
	{
		const Vec3 light = lightOn( place );
		const float ground = groundUnder( place );
		for( int i = 0; i < burstJets; ++i )
		{
			const Vec3 way = ( outward() * ( 0.4f + random() ) + Vec3( 0, 0, 0.3f + random() * 1.2f ) ).normalized();
			Puff p;
			p.radius = ( 0.12f + 0.12f * random() ) * unitsPerMetre;
			p.radiusEnd = p.radius * 2.6f;
			p.stretch = 1.8f;
			p.drawnOut = way;
			p.start = place + way * p.radius;
			p.travel = way * ( ( 0.9f + 1.5f * random() ) * unitsPerMetre );
			p.drag = 3.0f;
			p.gravity = 42.0f;
			p.life = 420 + rand() % 320;
			p.alpha = 0.75f;
			p.fadeIn = 0.03f;
			p.fadePower = 0.8f;
			p.picture = PuffPicture::SPLASH;
			spill( p, bloodColour, light, ground );
		}
		for( int i = 0; i < burstDrops; ++i )
		{
			const Vec3 way = ( outward() + Vec3( 0, 0, 0.6f + random() ) ).normalized();
			Puff p;
			p.radius = ( 0.25f + 0.2f * random() ) * unitsPerMetre;
			p.radiusEnd = p.radius * 2.4f;
			p.start = place + way * p.radius;
			p.travel = way * ( ( 1.2f + 1.8f * random() ) * unitsPerMetre );
			p.drag = 2.4f;
			p.gravity = 46.0f;
			p.life = 600 + rand() % 350;
			p.alpha = 1.0f;
			p.fadeIn = 0.04f;
			p.fadePower = 0.4f;
			p.roll = 180.0f * crandom();
			p.picture = PuffPicture::CLODS;
			spill( p, bloodColour, light, ground );
		}
		for( int i = 0; i < burstMist; ++i )
		{
			const Vec3 out = outward();
			Puff p = mist( place + out * ( 0.35f * random() * unitsPerMetre ) + Vec3( 0, 0, crandom() * 0.6f * unitsPerMetre ),
				( out * ( 0.4f + 0.8f * random() ) + Vec3( 0, 0, 0.3f + 1.1f * random() ) ) * unitsPerMetre, ( 0.24f + 0.16f * random() ) * unitsPerMetre, 0.9f );
			spill( p, mistColour, light, ground );
		}
	}

	bool due( float every )
	{
		return random() * every * 1000.0f <= cg.frametime;
	}

	void trail( const LocalEntity& one, const Vec3& velocity )
	{
		const Vec3 place( one.refEntity.origin );
		if( !cg_blood.integer || cg.frametime <= 0 || velocity.length() < trailSlowest || Puffs::distanceToView( place ) > trailFarthest )
			return;
		const Vec3 way = velocity.normalized();
		const float under = place[2] - 200.0f;
		if( one.radius > mistFrom && due( mistEvery ) )
		{
			Puff p = mist( place - way * one.radius, velocity * 0.10f, std::max( one.radius * 0.8f, 0.15f * unitsPerMetre ), 0.75f );
			spill( p, mistColour, lightOn( place ), under );
		}
		if( due( trailEvery ) )
		{
			Puff p;
			p.radius = std::max( one.radius * 0.40f, 0.075f * unitsPerMetre ) * ( 0.7f + 0.6f * random() );
			p.radiusEnd = p.radius * 1.5f;
			p.stretch = 1.9f;
			p.drawnOut = way;
			p.start = place - way * ( one.radius * 0.6f );
			p.travel = velocity * 0.16f;
			p.drag = 2.0f;
			p.gravity = dropsFall;
			p.life = 450 + rand() % 300;
			p.alpha = 0.9f;
			p.fadeIn = 0.03f;
			p.fadePower = 0.7f;
			p.picture = rand() % 3 ? PuffPicture::SPLASH : PuffPicture::CLODS;
			spill( p, bloodColour, lightOn( place ), under );
		}
	}

	void draw( LocalEntity& one, const Vec3& middle )
	{
		refEntity_t& re = one.refEntity;
		VectorMA( middle, -one.halfLength / one.scale, re.axis[2], re.origin );
		refExport.AddRefEntityToScene( &re );
		VectorCopy( middle, re.origin );
	}

	void lie( LocalEntity& one )
	{
		refEntity_t& re = one.refEntity;
		if( any( one.leFlags & LEF_TUMBLE ) )
		{
			Vec3 up = Vec3( re.axis[2] ).normalized();
			const float share = 1.0f - expf( -cg.frametime * 0.001f / topple );
			const Vec3 aim = up.dot( one.ground ) < -0.9f ? Vec3( re.axis[1] ).normalized() : one.ground;
			up = ( up + ( aim - up ) * share ).normalized();
			if( up.dot( one.ground ) > 0.9995f )
			{
				up = one.ground;
				one.leFlags = leFlag_t{};
			}
			Vec3 along = Vec3( re.axis[0] );
			along = ( along - up * along.dot( up ) ).normalized();
			const Vec3 left = up.cross( along );
			VectorScale( along, one.scale, re.axis[0] );
			VectorScale( left, one.scale, re.axis[1] );
			VectorScale( up, one.scale, re.axis[2] );
		}
		Vec3 middle = Vec3( one.pos.trBase ) + one.ground * one.halfLength;
		const int left = one.endTime - cg.time;
		if( left < SINK_TIME )
		{
			// it sinks into the ground here, so take the light from above it
			VectorCopy( middle, re.lightingOrigin );
			re.renderfx |= RF_LIGHTING_ORIGIN;
			middle -= one.ground * ( 2.2f * one.halfLength * ( 1.0f - static_cast<float>( left ) / SINK_TIME ) );
		}
		draw( one, middle );
	}

	void land( LocalEntity& one, const trace_t& hit, const Vec3& velocity )
	{
		const Vec3 normal( hit.plane.normal );
		const Vec3 on = Vec3( hit.endpos ) - normal * shortOf;
		if( one.leMarkType == LEMT_BLOOD || velocity.dot( normal ) < -trailSlowest * 2.0f )
			Gibs::stain( on, normal, one.radius );
		one.leMarkType = LEMT_NONE;
		const float into = velocity.dot( normal );
		const float up = -into * keptUp;
		one.pos.trTime = cg.time;
		if( normal[2] > flattest && up < leastHop )
		{
			one.pos.trType = TR_STATIONARY;
			one.ground = normal;
			VectorCopy( on, one.pos.trBase );
			return;
		}
		const Vec3 from = on + normal * ( one.halfLength + shortOf );
		VectorCopy( from, one.pos.trBase );
		VectorCopy( from, one.refEntity.origin );
		const Vec3 next = ( velocity - normal * into ) * keptAlong + normal * up;
		VectorCopy( next, one.pos.trDelta );
		GameShared::evaluateTrajectory( &one.angles, cg.time, one.angles.trBase );
		one.angles.trTime = cg.time;
		VectorScale( one.angles.trDelta, 0.45f, one.angles.trDelta );
	}
}

void Gibs::registerMedia()
{
	for( size_t i = 0; i < std::size( pieces ); ++i )
	{
		models[i].handle = refExport.RegisterModel( va( "models/gibs/%s.md3", pieces[i].name ) );
		Vec3 mins, maxs;
		refExport.ModelBounds( models[i].handle, mins, maxs );
		models[i].halfHeight = maxs[2] * 0.5f * LQM_SCALE;
		models[i].radius = std::max( maxs[0] - mins[0], maxs[1] - mins[1] ) * 0.5f * LQM_SCALE;
	}
	bloodShader = refExport.RegisterShader( "gfx/marks/blood" );
}

void Gibs::clear()
{
	stains = {};
	inAir = {};
	nextStain = 0;
}

void Gibs::burst( const Vec3& place )
{
	const bool helmet = rand() & 1;
	bool headThrown = false;
	for( size_t i = 0; i < std::size( pieces ); ++i )
	{
		const Piece& piece = pieces[i];
		if( !models[i].handle || ( piece.kind == Kind::FLESH ? !cg_blood.integer || !cg_gibs.integer : !cg_gibs.integer && piece.kind != Kind::HEAD_GEAR ) )
			continue;
		if( piece.kind == Kind::HEAD_GEAR )
		{
			if( headThrown || ( !helmet && i == 0 ) )
				continue;
			headThrown = true;
		}
		for( int k = 0; k < piece.count; ++k )
			if( piece.kind == Kind::FLESH )
				throwFlesh( models[i], place );
			else
				throwGear( models[i], place );
	}
	if( !cg_blood.integer )
		return;
	sprayOut( place );
	trace_t hit;
	CGame::trace( &hit, place, nullptr, nullptr, place - Vec3( 0, 0, 3.0f * unitsPerMetre ), -1, CONTENTS_SOLID );
	if( hit.fraction < 1.0f && !hit.startsolid )
		stain( Vec3( hit.endpos ), Vec3( hit.plane.normal ), poolRadius );
}

void Gibs::move( LocalEntity& one )
{
	if( cg.drawingMFD )
		return;
	if( one.pos.trType == TR_STATIONARY )
	{
		lie( one );
		return;
	}
	Vec3 to, velocity;
	GameShared::evaluateTrajectory( &one.pos, cg.time, to );
	GameShared::evaluateTrajectoryDelta( &one.pos, cg.time, velocity );
	const Vec3 from( one.refEntity.origin );
	Vec3 end = to;
	if( velocity[2] < 0.0f )
		end[2] -= one.halfLength;
	trace_t hit;
	CGame::trace( &hit, from, nullptr, nullptr, end, -1, CONTENTS_SOLID );
	if( hit.startsolid || ( hit.fraction < 1.0f && ( CollisionModel::pointContents( hit.endpos, 0 ) & CONTENTS_NODROP ) ) )
	{
		one.freeLocalEntity();
		return;
	}
	Vec3 angles;
	GameShared::evaluateTrajectory( &one.angles, cg.time, angles );
	AnglesToAxis( angles, one.refEntity.axis );
	for( vec3_t& axis : one.refEntity.axis )
		VectorScale( axis, one.scale, axis );
	if( hit.fraction < 1.0f )
		land( one, hit, velocity );
	else
	{
		WaterSpray::fragment( one.refEntity.hModel, from, to, velocity );
		VectorCopy( to, one.refEntity.origin );
		trail( one, velocity );
	}
	if( one.pos.trType == TR_STATIONARY )
		lie( one );
	else
		draw( one, Vec3( one.refEntity.origin ) );
}

void Gibs::stain( const Vec3& place, const Vec3& normal, float radius )
{
	if( !cg_blood.integer )
		return;
	const float size = radius >= poolRadius ? radius : std::clamp( radius * ( 0.9f + 0.7f * random() ), smallestStain, largestStain );
	Vec3 across = normal.cross( fabsf( normal[2] ) > 0.7f ? Vec3( 1, 0, 0 ) : Vec3( 0, 0, 1 ) ).normalized();
	Vec3 along = normal.cross( across );
	const float turned = 2.0f * std::numbers::pi_v<float> * random();
	const Vec3 u = across * cosf( turned ) + along * sinf( turned ), v = along * cosf( turned ) - across * sinf( turned );

	struct Point { Vec3 at; bool there; } points[stainPoints][stainPoints];
	for( int i = 0; i < stainPoints; ++i )
		for( int k = 0; k < stainPoints; ++k )
		{
			const Vec3 at = place + u * ( size * ( 2.0f * i / stainQuads - 1.0f ) ) + v * ( size * ( 2.0f * k / stainQuads - 1.0f ) );
			const float reach = std::max( stainReach, size * stainBend );
			trace_t hit;
			CGame::trace( &hit, at + normal * reach, nullptr, nullptr, at - normal * reach, -1, CONTENTS_SOLID );
			points[i][k] = { Vec3( hit.endpos ) + normal * ( stainOver - shortOf ), !hit.startsolid && hit.fraction < 1.0f && hit.entityNum == ENTITYNUM_WORLD };
		}

	Stain& s = stains[nextStain];
	nextStain = ( nextStain + 1 ) % maxStains;
	s.time = cg.time;
	s.place = place;
	s.corners = 0;
	const int variant = rand() % pictureVariants;
	const Vec3 light = lightOn( place + normal );
	for( int i = 0; i < stainQuads; ++i )
		for( int k = 0; k < stainQuads; ++k )
		{
			constexpr int round[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
			if( std::any_of( std::begin( round ), std::end( round ), [&]( const int* c ) { return !points[i + c[0]][k + c[1]].there; } ) )
				continue;
			for( const auto& c : round )
			{
				polyVert_t& vert = s.verts[s.corners++];
				VectorCopy( points[i + c[0]][k + c[1]].at, vert.xyz );
				vert.st[0] = ( ( variant & 1 ) + static_cast<float>( i + c[0] ) / stainQuads ) * 0.5f;
				vert.st[1] = ( ( variant >> 1 ) + static_cast<float>( k + c[1] ) / stainQuads ) * 0.5f;
				for( int channel = 0; channel < 3; ++channel )
					vert.modulate[channel] = static_cast<byte>( 255.0f * std::min( light[channel], 1.0f ) );
				vert.modulate[3] = 0;
			}
		}
}

void Gibs::addToScene()
{
	for( Stain& s : stains )
	{
		const int age = cg.time - s.time;
		if( !s.corners || age < 0 || age > stainLies + stainFades || Puffs::distanceToView( s.place ) > stainFarthest )
			continue;
		const float strength = std::min( { 1.0f, static_cast<float>( age ) / stainSpreads, static_cast<float>( stainLies + stainFades - age ) / stainFades } );
		for( int i = 0; i < s.corners; ++i )
			s.verts[i].modulate[3] = static_cast<byte>( 255.0f * strength );
		refExport.AddPolyToScene( bloodShader, 4, s.verts.data(), s.corners / 4 );
	}
}
