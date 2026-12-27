#include "cg_local.h"
#include "cg_bombfire.h"
#include "cg_puffs.h"
#include "cg_smokeveil.h"
#include "cg_wind.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace
{
	constexpr int maxPuffs = 1024;
	constexpr int maxLeaving = 256;			// extra slots in each pool for puffs that make room for new ones and are fading out
	constexpr int leavingTime = 400;		// msec for that fade-out
	constexpr int maxShown = 1792 + BombFire::mostPuffs;	// max puffs that are rebuilt every frame: vehicles and wrecks + bombs

	// each texture holds 4 x 4 pictures, the last two have colour multiplied by alpha
	enum Sheet : int { PLAIN, IMPACT, BURNING, FUEL, SHEETS };
	constexpr const char* shaderNames[SHEETS] = { "effects/vehicle_puffs", "effects/impact_puffs", "effects/fire_and_smoke", "effects/burning_fuel" };
	// same picture, drawn before the vehicle fires
	constexpr const char* fuelBehindName = "effects/burning_fuel_behind";
	struct Rows
	{
		Sheet	sheet;
		int		first;
	};
	constexpr Rows rowsOf[] = {
		/* DUST        */ { PLAIN, 0 },
		/* SMOKE       */ { PLAIN, 1 },
		/* SPRAY       */ { PLAIN, 2 },
		/* FLECKS      */ { PLAIN, 3 },
		/* JET         */ { IMPACT, 0 },
		/* CLODS       */ { IMPACT, 1 },
		/* SPLASH      */ { IMPACT, 2 },
		/* SPARKS      */ { IMPACT, 3 },
		/* THICK_SMOKE */ { BURNING, 0 },
		/* FIREBALL    */ { BURNING, 0 },
		/* FLAME       */ { BURNING, 0 },
		/* VEHICLE_FLAME */ { BURNING, 2 },
		/* FUEL_SMOKE  */ { FUEL, 0 },
		/* FUEL_BALL   */ { FUEL, 0 },
		/* FUEL_FLAMES */ { FUEL, 0 },
	};
	constexpr bool hides( PuffPicture picture )
	{
		switch( picture )
		{
		case PuffPicture::DUST:
		case PuffPicture::SMOKE:
		case PuffPicture::SPRAY:
		case PuffPicture::JET:
		case PuffPicture::SPLASH:
		case PuffPicture::THICK_SMOKE:
		case PuffPicture::FIREBALL:
		case PuffPicture::FUEL_SMOKE:
		case PuffPicture::FUEL_BALL:
			return true;
		default:
			return false;
		}
	}
	constexpr float veilRadius = 0.85f;		// as a fraction of the puff's radius, because its picture is transparent at the edge
	constexpr int picturesAcross = 4;
	constexpr float pictureSize = 1.0f / picturesAcross;
	constexpr float pictureMargin = pictureSize / 256.0f;	// texture margin, so that the neighbouring picture does not show at the edge
	// must match glsl/fire_fp.glsl and glsl/fuel_fp.glsl
	constexpr float packed = 2.0f, packedKind = 4.0f;
	constexpr int lightSteps = 15;
	constexpr float packedFrom = 0.5f;		// texture offset for burning fuel, so that a corner slightly outside still decodes correctly
	constexpr float softGround = 0.4f;		// a puff fades out towards the ground over this fraction of its radius
	constexpr float steepest = 1.0f;		// max ground slope (rise / distance) used when a puff is cut at the ground
	constexpr float softView = 2.0f;		// a puff fades when the viewer is closer to its edge than this many radii
	constexpr float thickView = 40.0f;		// in units, limit of that distance for fire and thick smoke, more makes them look thin
	constexpr float softSide = 0.6f;		// a puff fades over this many radii before the near clipping plane cuts it
	constexpr float softEnd = 0.35f;		// fraction of its life in which a puff fades out at the end
	constexpr float chaseView = 120.0f, awayView = 170.0f;	// units from the player's vehicle to the view, limits for ownerAway 0 / 1
	constexpr float sameDistance = 1.0f;	// in units, puffs whose distances differ by less count as equally far
	constexpr float litFromSide = 0.6f;		// fraction of the direct light that is added to the ambient light
	constexpr float fullLight = 255.0f, rounding = 0.5f;
	constexpr float inShade = 0.4f;			// brightness of a puff in complete darkness, 0 to 1
	// smoke that is pushed away by the wake of aircraft
	constexpr int maxStirred = 2048;		// max puffs moved by wakes at once
	constexpr int stirredTries = 8;
	constexpr int stirredKept = 500;		// msec, the slot of a puff not updated for longer is free again
	constexpr float wakeSpeedScale = 2.5f;		// multiplies the wake's speed, so that the effect is visible in thick smoke
	constexpr float leastStir = 1.0f;		// units per second, slower wakes are ignored
	constexpr float longestFrame = 0.1f;	// seconds, longer frames count as this long
	constexpr float torn = 0.2f;			// how much a puff thins out for each radius it is moved
	constexpr float staysOver = 0.3f;		// in radii, a wake does not push a puff closer to the ground than this
	constexpr float leastAlpha = 1.0f / 255.0f;
	constexpr float nearestDrawn = 4.0f;	// same as r_znear
	constexpr float shortestSoftSide = 8.0f;	// in units, min fade distance for softSide, more makes engine exhaust look thin
	constexpr float viewCheckRadii = 2.0f;		// size of a puff in radii for the view check, its corners are 1.41 away plus some margin
	constexpr int cornersOfQuad = 4;
	constexpr int maxCorners = cornersOfQuad + 2;	// a puff is cut twice at most, each cut adds up to one corner

	struct Corner
	{
		Vec3 at;
		float s = 0, t = 0;
		float height = 0;		// above the ground, in units
	};

	struct Outline
	{
		std::array<Corner, maxCorners> corner;
		int count = 0;
		void add( const Corner& c ) { if( count < maxCorners ) corner[count++] = c; }
	};

	std::array<std::array<Puff, maxPuffs + maxLeaving>, SHEETS> pools;
	std::array<int, SHEETS> usedSlots;	// per pool: no puff is in use from this index on
	std::array<Puff, maxShown> shown;
	int shownCount;
	qhandle_t puffShaders[SHEETS], fuelBehind;
	float brightest;	// brightest light found so far on this map, because each map has its own light scale
	float ownerAway;	// 0 = view inside or close behind the player's vehicle, 1 = well away from it

	// How far wakes have moved a puff. Rebuilt puffs are recognised by their birth time and start position
	struct Stirred
	{
		uint64_t	key = 0;
		int			seen = 0;
		Vec3		way;
	};
	std::array<Stirred, maxStirred> stirred;
	int stirredTime;
	bool wakesAbout;

	uint64_t keyOf( const Puff& p )
	{
		constexpr uint64_t prime = 0x100000001B3u;
		uint64_t key = 0xCBF29CE484222325u;
		for( const int part : { p.birth, p.life, static_cast<int>( p.start[0] * 16.0f ), static_cast<int>( p.start[1] * 16.0f ), static_cast<int>( p.start[2] * 16.0f ) } )
			key = ( key ^ static_cast<uint32_t>( part ) ) * prime;
		return key | 1;
	}

	Corner between( const Corner& a, const Corner& b, float height )
	{
		const float share = ( height - a.height ) / ( b.height - a.height );
		return { a.at + ( b.at - a.at ) * share, a.s + ( b.s - a.s ) * share, a.t + ( b.t - a.t ) * share, height };
	}

	Outline cut( const Outline& whole, float height, bool over )
	{
		Outline part;
		for( int i = 0; i < whole.count; ++i )
		{
			const Corner& a = whole.corner[i];
			const Corner& b = whole.corner[( i + 1 ) % whole.count];
			const bool aIn = over ? a.height >= height : a.height <= height;
			const bool bIn = over ? b.height >= height : b.height <= height;
			if( aIn )
				part.add( a );
			if( aIn != bIn && a.height != b.height )
				part.add( between( a, b, height ) );
		}
		return part;
	}

	void draw( const Outline& outline, qhandle_t shader, const Vec3& colour, float alpha, float soft, bool multiplied )
	{
		if( outline.count < 3 )
			return;
		polyVert_t verts[maxCorners];
		for( int i = 0; i < outline.count; ++i )
		{
			const Corner& c = outline.corner[i];
			c.at.copyTo( verts[i].xyz );
			verts[i].st[0] = c.s;
			verts[i].st[1] = c.t;
			const float thickness = alpha * ( soft > 0.0f ? std::clamp( c.height / soft, 0.0f, 1.0f ) : 1.0f );
			const float strength = multiplied ? thickness : 1.0f;
			for( int k = 0; k < 3; ++k )
				verts[i].modulate[k] = static_cast<byte>( std::clamp( colour[k], 0.0f, 1.0f ) * strength * fullLight + rounding );
			verts[i].modulate[3] = static_cast<byte>( thickness * fullLight + rounding );
		}
		refExport.AddPolyToScene( shader, outline.count, verts, 1 );
	}

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	struct Seen
	{
		const Puff* puff;
		Vec3 at;
		float radius, ground, alpha, distance;
		Vec3 slope;
		bool behind = false;	// farther away than the vehicle fires, so it is drawn before them
	};

	Seen seenNow( const Puff& p )
	{
		const float age = ( cg.time - p.birth ) * 0.001f, life = p.life * 0.001f, share = age / life;
		const float way = ( 1.0f - expf( -age * p.drag ) ) / ( 1.0f - expf( -life * p.drag ) );
		Seen seen{ &p };
		seen.at = p.start + p.travel * way + p.drift * age;
		seen.at[2] -= 0.5f * p.gravity * age * age;
		seen.at[2] += p.rise * smooth( ( share - p.riseFrom ) / ( 1.0f - p.riseFrom ) );
		const float bulge = p.groundBulge * 4.0f * way * ( 1.0f - way );
		seen.at[2] += bulge;
		seen.ground = p.groundStart + ( p.groundEnd - p.groundStart ) * way + bulge;
		seen.slope = p.slopeStart + ( p.slopeEnd - p.slopeStart ) * way;
		seen.radius = p.radius + ( p.radiusEnd - p.radius ) * sqrtf( share );
		seen.distance = Puffs::distanceToView( seen.at );
		seen.alpha = p.alpha * smooth( share / p.fadeIn ) * powf( 1.0f - share, p.fadePower ) * smooth( ( 1.0f - share ) / softEnd );
		const float nearView = softView * seen.radius;
		const bool thick = rowsOf[static_cast<int>( p.picture )].sheet >= BURNING;
		seen.alpha *= smooth( ( seen.distance - seen.radius ) / ( thick ? std::min( nearView, thickView ) : nearView ) );
		const float ahead = ( seen.at - Vec3( cg.refdef.vieworg ) ).dot( Vec3( cg.refdef.viewaxis[0] ) );
		seen.alpha *= smooth( ( ahead - nearestDrawn ) / std::max( softSide * seen.radius, shortestSoftSide ) );
		if( p.fadeStart )
			seen.alpha *= smooth( 1.0f - static_cast<float>( cg.time - p.fadeStart ) / leavingTime );
		if( p.owner == cg.snap->ps.clientNum )
			seen.alpha *= p.thinForOwner + ( 1.0f - p.thinForOwner ) * ownerAway;
		return seen;
	}

	void stir( Seen& now, float seconds )
	{
		const Puff& p = *now.puff;
		if( rowsOf[static_cast<int>( p.picture )].sheet < BURNING || p.picture == PuffPicture::FLAME || p.picture == PuffPicture::VEHICLE_FLAME || p.picture == PuffPicture::FUEL_FLAMES )
			return;
		const uint64_t key = keyOf( p );
		Stirred *found = nullptr, *room = nullptr;
		for( int i = 0; i < stirredTries && !found; ++i )
		{
			Stirred& s = stirred[( ( key >> 20 ) + i ) % maxStirred];
			if( s.key == key )
				found = &s;
			else if( !room && ( !s.key || cg.time - s.seen > stirredKept ) )
				room = &s;
		}
		if( wakesAbout )
		{
			// the wake of the vehicle that made the puff does not move it
			const int own = p.thinForOwner < 1.0f ? p.owner : -1;
			const Vec3 air = Wind::stirredAt( found ? now.at + found->way : now.at, now.radius, own, cg.time );
			if( !found && room && air.length() > leastStir )
			{
				*room = Stirred{ key };
				found = room;
			}
			if( found )
				found->way += air * ( wakeSpeedScale * seconds );
		}
		if( !found )
			return;
		found->seen = cg.time;
		const float lowest = std::min( now.at[2], now.ground + staysOver * now.radius );
		now.at += found->way;
		now.at[2] = std::max( now.at[2], lowest );
		now.distance = Puffs::distanceToView( now.at );
		now.alpha /= 1.0f + torn * found->way.length() / now.radius;
	}

	void addQuad( const Seen& seen )
	{
		const Puff& p = *seen.puff;
		float angle = ( p.roll + p.rollSpeed * ( cg.time - p.birth ) * 0.001f ) * std::numbers::pi_v<float> / 180.0f;
		const Vec3 left = p.lying ? Vec3( 0, 1, seen.slope[1] ) : Vec3( cg.refdef.viewaxis[1] ), up = p.lying ? Vec3( 1, 0, seen.slope[0] ) : Vec3( cg.refdef.viewaxis[2] );
		const bool flame = p.picture == PuffPicture::FLAME || p.picture == PuffPicture::VEHICLE_FLAME || p.picture == PuffPicture::FUEL_FLAMES;
		float stretch = p.stretch;
		const float leftward = p.drawnOut.dot( left ), upward = p.drawnOut.dot( up );
		const float shown = sqrtf( leftward * leftward + upward * upward );
		if( shown > 0.0f )
		{
			angle += flame ? atan2f( leftward, upward ) : atan2f( -upward, leftward );
			stretch = 1.0f + ( stretch - 1.0f ) * shown;
		}
		const float nearer = seen.distance > 0.0f ? std::min( p.towardsViewer * seen.radius / seen.distance, 0.5f ) : 0.0f;
		const Vec3 eye( cg.refdef.vieworg );
		const Vec3 at = seen.at + ( eye - seen.at ) * nearer;
		const float size = seen.radius * ( 1.0f - nearer ), high = flame ? size * stretch : size, wide = flame ? size : size * stretch;
		const Vec3 across = ( left * cosf( angle ) - up * sinf( angle ) ) * wide;
		const Vec3 along = ( up * cosf( angle ) + left * sinf( angle ) ) * high;

		const bool fuel = p.picture == PuffPicture::FUEL_BALL || p.picture == PuffPicture::FUEL_FLAMES;
		const bool moving = fuel || p.picture == PuffPicture::FIREBALL || p.picture == PuffPicture::FLAME;
		float s0 = ( p.variant % picturesAcross ) * pictureSize + pictureMargin, s1 = s0 + pictureSize - 2.0f * pictureMargin;
		const Rows& rows = rowsOf[static_cast<int>( p.picture )];
		float t0 = ( rows.first + p.variant / picturesAcross ) * pictureSize + pictureMargin, t1 = t0 + pictureSize - 2.0f * pictureMargin;
		Vec3 colour = p.colour;
		if( moving )
		{
			const float whole = floorf( p.moment ), moments = static_cast<float>( fuel ? fuelMoments : fireMoments );
			const float from = fuel ? packedFrom : 0.0f;
			s0 = from + packed * ( 1.0f + whole - moments * floorf( whole / moments ) );
			s1 = s0 + 1.0f;
			t0 = from + ( flame ? packed : 0.0f );
			if( fuel )
				t0 += packedKind * ( flame ? p.variant : roundf( std::clamp( std::max( { colour[0], colour[1], colour[2] } ), 0.0f, 1.0f ) * lightSteps ) );
			t1 = t0 + 1.0f;
			colour = Vec3( p.moment - whole, p.burnt, 1.0f );
		}
		const qhandle_t shader = rows.sheet == FUEL && seen.behind ? fuelBehind : puffShaders[rows.sheet];
		const bool multiplied = rows.sheet >= BURNING && !moving;
		const bool hasFoot = p.picture == PuffPicture::JET || p.picture == PuffPicture::SPLASH || p.picture == PuffPicture::SPARKS;
		if( hasFoot && p.mirrored )
			std::swap( t0, t1 );
		const bool turned = p.mirrored && !hasFoot;
		const float sLeft = turned ? s1 : s0, sRight = turned ? s0 : s1;
		Outline quad;
		quad.add( { at + across + along, sLeft, t0 } );
		quad.add( { at - across + along, sRight, t0 } );
		quad.add( { at - across - along, sRight, t1 } );
		quad.add( { at + across - along, sLeft, t1 } );
		if( p.lying )
		{
			draw( quad, shader, colour, seen.alpha, 0.0f, multiplied );
			return;
		}
		const auto over = [&]( const Vec3& at ) { return at[2] - seen.ground - seen.slope.dot( at - seen.at ); };
		float lowest = over( quad.corner[0].at );
		for( int i = 0; i < quad.count; ++i )
		{
			quad.corner[i].height = over( quad.corner[i].at );
			lowest = std::min( lowest, quad.corner[i].height );
		}
		const float soft = softGround * seen.radius;
		if( lowest >= soft )
		{
			draw( quad, shader, colour, seen.alpha, soft, multiplied );
			return;
		}
		// cut at the ground, or a hard line shows where the puff goes into it
		draw( cut( quad, soft, true ), shader, colour, seen.alpha, soft, multiplied );
		draw( cut( cut( quad, soft, false ), 0.0f, true ), shader, colour, seen.alpha, soft, multiplied );
	}
}

void Puffs::registerMedia()
{
	for( int i = 0; i < SHEETS; ++i )
		puffShaders[i] = refExport.RegisterShader( shaderNames[i] );
	fuelBehind = refExport.RegisterShader( fuelBehindName );
}

void Puffs::clear()
{
	for( auto& pool : pools )
		pool.fill( Puff{} );
	usedSlots.fill( 0 );
	shownCount = 0;
	stirred.fill( Stirred{} );
	stirredTime = 0;
	brightest = 0.0f;
}

Vec3 Puffs::slopeOf( const trace_t& ground )
{
	const Vec3 normal( ground.plane.normal );
	if( normal[2] <= 0.0f )
		return Vec3( 0, 0, 0 );
	return Vec3( std::clamp( -normal[0] / normal[2], -steepest, steepest ), std::clamp( -normal[1] / normal[2], -steepest, steepest ), 0 );
}

float Puffs::distanceToView( const Vec3& point )
{
	return ( point - Vec3( cg.refdef.vieworg ) ).length();
}

Vec3 Puffs::lightAt( const Vec3& point )
{
	Vec3 at = point, ambient, directed, from;
	if( !refExport.LightForPoint( at, ambient, directed, from ) )
		return Vec3( 1, 1, 1 );
	float brightness = 0.0f;
	for( int i = 0; i < 3; ++i )
		brightness = std::max( brightness, ambient[i] + litFromSide * directed[i] );
	brightest = std::max( brightest, brightness );
	Vec3 light( 1, 1, 1 );
	if( brightest > 0.0f )
		for( int i = 0; i < 3; ++i )
			light[i] = inShade + ( 1.0f - inShade ) * ( ambient[i] + litFromSide * directed[i] ) / brightest;
	return light;
}

void Puffs::add( const Puff& puff )
{
	Puff *slot = nullptr, *given = nullptr;
	int staying = 0;
	float farthest = distanceToView( puff.start );
	int oldest = puff.birth;
	const Sheet sheet = rowsOf[static_cast<int>( puff.picture )].sheet;
	auto& pool = pools[sheet];
	for( int i = 0; i < usedSlots[sheet]; ++i )
	{
		Puff& p = pool[i];
		if( !p.used || cg.time >= p.birth + p.life )
		{
			if( !slot )
				slot = &p;
			continue;
		}
		if( p.fadeStart )
			continue;
		++staying;
		const float distance = distanceToView( p.start );
		if( distance > farthest + sameDistance || ( distance > farthest - sameDistance && p.birth < oldest ) )
		{
			given = &p;
			farthest = distance;
			oldest = p.birth;
		}
	}
	if( !slot && usedSlots[sheet] < static_cast<int>( pool.size() ) )
		slot = &pool[usedSlots[sheet]++];
	if( !slot || ( staying >= maxPuffs && !given ) )
		return;
	if( staying >= maxPuffs )
		given->fadeStart = cg.time;
	*slot = puff;
	slot->used = true;
}

void Puffs::show( const Puff& puff )
{
	if( shownCount < maxShown )
		shown[shownCount++] = puff;
}

void Puffs::addToScene()
{
	static std::array<Seen, SHEETS * ( maxPuffs + maxLeaving ) + maxShown> seen;
	ownerAway = smooth( ( distanceToView( Vec3( cg.predictedPlayerEntity.lerpOrigin ) ) - chaseView ) / ( awayView - chaseView ) );
	const float stirredFor = std::clamp( ( cg.time - stirredTime ) * 0.001f, 0.0f, longestFrame );
	stirredTime = cg.time;
	wakesAbout = Wind::anyWakes();
	int count = 0;
	const Vec3 eye( cg.refdef.vieworg ), ahead( cg.refdef.viewaxis[0] ), left( cg.refdef.viewaxis[1] ), up( cg.refdef.viewaxis[2] );
	const float sideways = tanf( DEG2RAD( cg.refdef.fov_x * 0.5f ) ), upwards = tanf( DEG2RAD( cg.refdef.fov_y * 0.5f ) );
	const auto inView = [&]( const Seen& now )
	{
		const Vec3 to = now.at - eye;
		const float depth = std::max( to.dot( ahead ), 0.0f ), size = now.radius * std::max( now.puff->stretch, 1.0f ) * viewCheckRadii;
		return fabsf( to.dot( left ) ) < depth * sideways + size && fabsf( to.dot( up ) ) < depth * upwards + size;
	};
	const auto look = [&]( const Puff& p )
	{
		Seen now = seenNow( p );
		stir( now, stirredFor );
		if( now.alpha >= leastAlpha && inView( now ) )
			seen[count++] = now;
	};
	for( int sheet = 0; sheet < SHEETS; ++sheet )
	{
		int inUse = 0;
		for( int i = 0; i < usedSlots[sheet]; ++i )
		{
			Puff& p = pools[sheet][i];
			if( !p.used )
				continue;
			// new map, or demo went back in time
			if( cg.time >= p.birth + p.life || cg.time < p.birth - p.life || ( p.fadeStart && cg.time >= p.fadeStart + leavingTime ) )
			{
				p.used = false;
				continue;
			}
			inUse = i + 1;
			if( cg.time >= p.birth )
				look( p );
		}
		usedSlots[sheet] = inUse;
	}
	for( int i = 0; i < shownCount; ++i )
		look( shown[i] );
	shownCount = 0;
	// draw order is kept only within one shader
	std::sort( seen.begin(), seen.begin() + count, []( const Seen& a, const Seen& b ) { return a.distance > b.distance; } );
	const auto sheetOf = []( const Seen& now ) { return rowsOf[static_cast<int>( now.puff->picture )].sheet; };
	float toFires = 0.0f;
	int fires = 0;
	for( int i = 0; i < count; ++i )
	{
		if( sheetOf( seen[i] ) != BURNING )
			continue;
		toFires += seen[i].distance;
		++fires;
	}
	for( int i = 0; i < count; ++i )
	{
		seen[i].behind = fires && seen[i].distance * fires > toFires;
		addQuad( seen[i] );
		if( hides( seen[i].puff->picture ) && !seen[i].puff->lying )
			SmokeVeil::add( seen[i].at, seen[i].radius * veilRadius, seen[i].alpha );
	}
}
