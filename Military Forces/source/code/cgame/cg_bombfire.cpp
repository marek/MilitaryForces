#include "cg_local.h"
#include "cg_bombfire.h"
#include "cg_burning.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
	constexpr float unitsPerMetre = 4.35f;
	constexpr float turnAround = 2.0f * std::numbers::pi_v<float>;

	// times are for the largest bomb, smaller bombs burn faster
	constexpr float largestBurst = 48.0f;			// metres, burst height of the largest bomb (2,000 lb)
	constexpr float fewest = 0.8f;					// least fraction of the puffs that a small bomb gets
	constexpr float mostHeightToIgnite = 0.45f;				// a hit vehicle sets the ground on fire if it is not higher than this, in burst heights
	constexpr float offSurface = 3.0f;				// units, traces start this far away from the surface
	constexpr float leastGroundNormalZ = 0.5f;					// z of the surface normal, less counts as a wall

	// the smoke column climbs fast at first, then slower and slower
	constexpr float columnHeight = 4.4f, columnDrag = 0.09f;	// height in burst heights / how quickly the climb slows, per second
	constexpr float footHeight = 0.10f;				// height of the fireball's centre at the start, in burst heights
	constexpr float lowRoof = 0.85f;				// under a roof the smoke climbs to this fraction of the free height

	// the fireball is a ring of puffs that rolls: up in the middle, down on the outside
	constexpr int ballPuffs = 20;
	constexpr float ringFirst = 0.24f, ringFirstRate = 4.5f, ringLater = 0.3f, ringLaterRate = 0.12f;	// the radius grows in two parts, each with a size in burst heights and a rate per second
	constexpr float ringThick = 0.55f;				// thickness of the ring, as a fraction of its radius
	constexpr float ringInner = 0.30f;				// distance of the innermost puff from the centre, as a fraction of the ring's radius
	constexpr float turning = 3.2f, turningEnds = 3.0f;	// how fast the ring rolls at the start, in radians per second / seconds until it slows down
	constexpr float ballStart = 0.12f, ballEnd = 0.62f;	// radius of a puff at the start / end, in burst heights
	constexpr float ballLife = 36.0f;				// seconds a puff of the fireball lasts
	constexpr float shortestBurn = 4.2f, longestBurn = 9.0f;	// seconds until a puff stops glowing: shortest / longest

	// animated fire pictures drawn on a burning puff, they burn away until only smoke is left
	constexpr float boils = 9.0f, boilsVary = 0.3f;	// animation frames per second / random variation
	constexpr float fireSize = 1.05f, fireAlpha = 0.98f, fireAside = 0.6f;	// size in puff radii / fraction of the puff's alpha / random offset in puff radii
	constexpr int firesOnPuff = 4;					// fire pictures on each puff, fewer when many bombs burn already
	constexpr float leastFire = 0.5f;				// size of the smallest fire picture, as a fraction of the largest
	constexpr float fireInFront = 0.9f;				// puff radii a fire picture is drawn in front of its puff
	constexpr float firstDark = 0.10f, burnsLate = 1.1f;	// fraction that is soot at the start / exponent, higher = turns to soot later
	constexpr float darkOnTop = 0.22f, darkVary = 0.12f;	// extra soot at the top of the fireball, less at the bottom / random variation
	constexpr float sinksFrom = 0.50f, sinksTo = 0.88f;	// burnt fraction at which the fire starts / finishes sinking into its smoke
	constexpr float sunkSize = 0.45f, sunkBehind = 0.3f;	// size after sinking, as a fraction / puff radii it is drawn behind its puff then
	constexpr float underFire = 0.45f;				// glow of the smoke seen between the flames, 0 to 1
	constexpr float mostTurn = 3.0f;				// fastest rotation of a fire picture, in degrees per second

	constexpr int columnPuffs = 44;
	constexpr float fedFor = 28.0f, fedEarly = 1.0f;	// seconds the ground keeps making smoke / exponent, higher = more of it early
	constexpr float columnLife = 37.0f;				// seconds a puff of the column lasts
	constexpr float columnStart = 0.22f, columnEnd = 0.72f;	// radius of a puff at the start / end, in burst heights
	constexpr float columnStray = 0.25f;			// random sideways movement of a puff, in burst heights
	constexpr float narrows = 0.35f;				// how far a puff moves towards the middle while climbing, as a fraction of its distance
	constexpr float overFlames = 0.12f;				// height above the ground where the smoke starts, in burst heights
	constexpr float columnBurns = 3.4f;				// seconds the first puffs of the column glow

	constexpr float smokeAlpha = 0.97f, smokeFade = 0.65f, smokeFadeIn = 0.004f, fireFadeIn = 0.003f;
	constexpr float vary = 0.18f, shadeVary = 0.18f;
	constexpr int smokePictures = 8;
	constexpr float smokeSpin = 3.0f;				// degrees per second, faster looks wrong
	constexpr float smokeRoll = 40.0f;				// degrees a puff may be tilted, not more because its picture is lit from above
	constexpr float paler = 1.4f;					// brightness added by the end of a puff's life, 1.4 = 2.4 times as bright
	constexpr float almostNoDrag = 0.01f;					// drag for puffs that should not slow down
	const Vec3 soot( 0.15f, 0.142f, 0.135f );

	// smoke that rises from the burning ground into the column, it keeps the bottom of the column thick
	constexpr int footPuffs = 11;
	constexpr float footLife = 4.6f, footRise = 1.0f, footStart = 0.28f, footEnd = 0.5f, footAlpha = 0.92f, footFadeIn = 0.14f, footFade = 0.5f;
	constexpr float footGlow = 0.1f, footGlowFor = 1.3f;	// glow from the flames below, 0 to 1 / seconds until it is gone

	// burning ground: spots close together in an uneven patch, with splashes around it
	constexpr int patchSpots = 52, splashes = 6, linkSpots = 9;		// linkSpots lie between this patch and the one next to it
	constexpr float patchRadius = 0.33f;			// in burst heights
	constexpr float uneven = 0.20f, unevenFine = 0.13f;		// how uneven the edge of the patch is, coarse / fine, as fractions of the patch radius
	constexpr float splashNear = 1.12f, splashFar = 1.75f;	// distance of the nearest / farthest splash from the middle, in patch radii
	constexpr float linkReach = 2.6f, linkWide = 0.75f;		// patches join within this distance, in sums of both radii / half width of the join in patch radii
	constexpr float linkMiddle = 0.7f;				// how strongly the ground between two patches burns, 1 = like the middle of a patch
	constexpr float bump = 0.13f;					// how far the ground may rise or fall within a patch, in burst heights
	constexpr float patchBurns = 36.0f, edgeBurns = 0.55f, burnsVary = 0.18f;	// seconds the middle burns / the edge, as a fraction of that / random variation
	constexpr float goesOut = 5.0f;					// seconds a spot takes to go out
	constexpr float catches = 0.5f, spreads = 1.3f;	// seconds until the middle / the edge burns fully
	constexpr float flameHigh = 0.32f, edgeFlame = 0.6f, splashFlame = 0.4f, leastFlame = 0.45f;	// highest flame in burst heights / fractions of that: at the edge, in a splash, lowest flame
	constexpr float flameWeak = 0.35f;				// height of the flames on a spot that is almost out, as a fraction
	constexpr float flare = 1.4f;					// extra flame height at the start, 1.4 = 2.4 times as high
	constexpr float flameLife = 1.8f, flameLifeVary = 1.0f;	// seconds a flame lasts / random extra
	constexpr float flameWide = 2.8f;				// width of a strip of flames divided by its height, wide so that the strips overlap
	constexpr float streaks = 0.09f;				// fraction of the flames that are single, narrow and tall
	constexpr float streakHigh = 2.6f, streakTall = 3.2f;	// how much higher those are than the others / their height divided by their width
	constexpr float flameGrows = 0.65f;				// size of a new flame, as a fraction of its full size
	constexpr float flameStands = 0.93f;			// distance from the middle of the picture to the flame's foot, as a fraction of half the height
	constexpr float flameAlpha = 0.97f;
	constexpr float flicker = 28.0f, flickerVary = 0.2f;	// animation frames per second / random variation
	constexpr float flameComes = 0.12f, flameGoes = 0.30f;	// fraction of its life a flame takes to appear / to disappear
	constexpr float flameStrays = 0.16f;			// random distance of a flame from its spot, in patch radii

	// the light of the flames on the ground
	constexpr float lightRadius = 2.6f, lightAlpha = 0.3f, lightHeight = 1.0f;	// in patch radii / 0 to 1 / units above the ground
	constexpr float lightLeast = 0.6f;				// radius when the fire is almost out, as a fraction
	constexpr float lightFlicker = 0.12f, flickerSlow = 11.0f, flickerFast = 17.3f;	// strength of the flicker, as a fraction / its two speeds in radians per second
	constexpr int lightAge = 500;					// msec, age the light puff is drawn at, half of its life
	const Vec3 lightColour( 1.0f, 0.42f, 0.10f );

	constexpr int maxPuffs = ballPuffs + columnPuffs;
	constexpr int maxFires = 48, maxLiving = 40;	// most fires at once / most of them that are not fading out
	constexpr int livePuffs = 1400;					// with more puffs than this the oldest fire starts to fade out
	constexpr float crowded = 0.9f;					// fraction of its puffs a new fire loses when livePuffs is reached
	constexpr int leavingTime = 2500;				// msec a fire takes to fade out

	constexpr float byQuality[] = { 0.0f, 0.5f, 1.0f };	// fraction of the puffs for each quality_t
	static_assert( std::size( byQuality ) == HIGH_QUALITY + 1 );

	struct Piece
	{
		Puff	puff;
		float	burns = 0;			// seconds it glows
		bool	inBall = false;
		float	round = 0, over = 0, out = 0;	// place in the ring: angle around it / angle of the roll in radians / distance from the centre 0 to 1
	};

	struct Spot
	{
		Vec3	place;
		Burning::Ground	ground;
		float	middle = 0;			// 1 = middle of the patch, 0 = its edge, -1 = a splash
	};
	constexpr int maxSpots = patchSpots + splashes + linkSpots;

	struct Fire
	{
		int		began = 0, ends = 0;	// msec, both equal = the slot is free
		int		fadeStart = 0;			// msec, when it started to fade out, 0 = not fading
		int		seed = 0;
		int		pieces = 0, balls = 0;	// all puffs of fireball and column / those in the fireball
		float	height = 0;			// burst height of the bomb, in units
		float	column = 0;			// units the smoke climbs
		float	timeScale = 1;			// time factor, 1 = largest bomb, less = everything runs faster
		float	share = 1;			// fraction of the puffs, from the quality setting
		Vec3	foot, light, drift;
		Burning::Ground	ground;
		std::array<Piece, maxPuffs> piece;
		float	patch = 0;			// radius of the burning ground, in units
		int		spots = 0, feet = 0;	// burning spots / puffs of smoke rising from them
		int		onPuff = 1;			// fire pictures on each burning puff
		bool	level = true;		// false if part of the patch has no level ground under it
		std::array<Spot, maxSpots> spot;
		Vec3	link;				// vector from foot to the foot of the patch it joins, 0 = none

		Vec3	middleOf( const Vec3& place ) const
		{
			const float length = link.lengthSquared();
			return length > 0.0f ? foot + link * std::clamp( ( place - foot ).dot( link ) / length, 0.0f, 1.0f ) : foot;
		}

		bool	used() const { return ends > began && cg.time >= began && cg.time < ends && !( fadeStart && cg.time >= fadeStart + leavingTime ); }
		int		puffs() const { return pieces + balls * onPuff + spots + feet; }
	};
	std::array<Fire, maxFires> fires;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	float mix( float a, float b, float share ) { return a + ( b - a ) * share; }

	Vec3 glow( float heat, const Vec3& dark )
	{
		struct Step { float heat; Vec3 colour; };
		static const Step steps[] = { { 1.0f, Vec3( 1.0f, 0.80f, 0.42f ) }, { 0.80f, Vec3( 1.0f, 0.50f, 0.12f ) }, { 0.52f, Vec3( 0.80f, 0.26f, 0.04f ) }, { 0.26f, Vec3( 0.36f, 0.09f, 0.02f ) } };
		const Step* above = &steps[0];
		if( heat >= above->heat )
			return above->colour;
		for( const Step& step : steps )
		{
			if( heat >= step.heat )
				return lerp( step.colour, above->colour, ( heat - step.heat ) / ( above->heat - step.heat ) );
			above = &step;
		}
		return lerp( dark, above->colour, heat / above->heat );
	}

	int seedOf( const Vec3& place )
	{
		constexpr uint32_t alongX = 73856093u, alongY = 19349663u, alongZ = 83492791u;
		const auto whole = []( float x ) { return static_cast<uint32_t>( static_cast<int>( floorf( x ) ) ); };
		return static_cast<int>( ( whole( place[0] ) * alongX ) ^ ( whole( place[1] ) * alongY ) ^ ( whole( place[2] ) * alongZ ) );
	}

	float risen( const Fire& fire, float seconds ) { return fire.column * ( 1.0f - expf( -columnDrag * seconds / fire.timeScale ) ); }

	float ringRadius( const Fire& fire, float seconds )
	{
		const float age = seconds / fire.timeScale;
		return fire.height * ( ringFirst * ( 1.0f - expf( -ringFirstRate * age ) ) + ringLater * ( 1.0f - expf( -ringLaterRate * age ) ) );
	}

	Vec3 inBall( const Fire& fire, const Piece& piece, float seconds )
	{
		const float ring = ringRadius( fire, seconds );
		const float over = piece.over - turning * turningEnds * ( 1.0f - expf( -seconds / ( turningEnds * fire.timeScale ) ) );
		const float out = ring * ( piece.out + ringThick * cosf( over ) );
		return fire.foot + Vec3( cosf( piece.round ) * out, sinf( piece.round ) * out, fire.height * footHeight + risen( fire, seconds ) + ring * ringThick * sinf( over ) );
	}

	void dress( Puff& puff, Burning::Dice& dice )
	{
		puff.picture = PuffPicture::FUEL_SMOKE;
		puff.variant = dice.below( smokePictures );
		puff.mirrored = dice.share() < 0.5f;
		puff.roll = smokeRoll * dice.either();
		puff.rollSpeed = smokeSpin * dice.either();
	}

	void kindle( Puff& puff, Burning::Dice& dice, float share )
	{
		puff.picture = PuffPicture::FUEL_FLAMES;
		puff.variant = 1 + dice.below( flameParts );
		puff.mirrored = dice.share() < 0.5f;
		puff.moment = fuelMoments * dice.share() + ( cg.time - puff.birth ) * 0.001f * flicker * ( 1.0f + flickerVary * dice.either() );
		puff.burnt = std::max( { 1.0f - share / flameComes, ( share - 1.0f ) / flameGoes + 1.0f, 0.0f } );
		puff.fadeIn = almostNoDrag;
	}

	void darken( Puff& puff, const Fire& fire, Burning::Dice& dice )
	{
		const float shade = 1.0f + shadeVary * dice.either();
		for( int k = 0; k < 3; ++k )
			puff.colour[k] = soot[k] * fire.light[k] * shade;
	}

	void addBall( Fire& fire, int count )
	{
		constexpr float golden = 0.381966f;			// golden angle as a fraction of a turn, spreads any number of puffs evenly around the ring
		for( int i = 0; i < count; ++i )
		{
			Burning::Dice dice( fire.seed, fire.pieces );
			Piece& piece = fire.piece[fire.pieces++] = Piece{};
			piece.inBall = true;
			piece.round = turnAround * ( golden * i + 0.1f * dice.either() );
			piece.over = turnAround * dice.share();
			piece.out = mix( ringInner, 1.0f, sqrtf( dice.share() ) );
			piece.burns = mix( shortestBurn, longestBurn, dice.share() ) * fire.timeScale;
			Puff& p = piece.puff;
			dress( p, dice );
			p.birth = fire.began;
			p.life = static_cast<int>( ballLife * fire.timeScale * ( 1.0f + vary * dice.either() ) * 1000.0f );
			p.radius = ballStart * fire.height * ( 1.0f + vary * dice.either() );
			p.radiusEnd = ballEnd * fire.height * ( 1.0f + vary * dice.either() );
			p.alpha = smokeAlpha;
			p.fadeIn = fireFadeIn;
			p.fadePower = smokeFade;
			p.drag = almostNoDrag;
			p.drift = fire.drift;
			darken( p, fire, dice );
			Burning::standsOver( p, fire.ground );
		}
	}

	void addColumn( Fire& fire, int count )
	{
		for( int i = 0; i < count; ++i )
		{
			Burning::Dice dice( fire.seed, fire.pieces );
			Piece& piece = fire.piece[fire.pieces++] = Piece{};
			const float late = static_cast<float>( i ) / count;
			const float born = fedFor * fire.timeScale * powf( late, fedEarly );
			// all puffs slow down at the same rate, otherwise gaps show in the column
			const float life = columnLife * fire.timeScale * ( 1.0f + vary * dice.either() );
			const float drag = columnDrag / fire.timeScale;
			Puff& p = piece.puff;
			dress( p, dice );
			p.birth = fire.began + static_cast<int>( born * 1000.0f );
			p.life = static_cast<int>( life * 1000.0f );
			p.radius = columnStart * fire.height * ( 1.0f + vary * dice.either() );
			p.radiusEnd = columnEnd * fire.height * ( 1.0f + vary * dice.either() );
			const Vec3 from = fire.spots ? fire.spot[dice.below( fire.spots )].place : fire.foot;
			const Vec3 inward = fire.middleOf( from ) - from;
			p.start = from + Vec3( 0, 0, fire.height * overFlames );
			p.travel = ( Vec3( dice.either() * columnStray * fire.height, dice.either() * columnStray * fire.height, fire.column ) + Vec3( inward[0], inward[1], 0 ) * narrows ) * ( 1.0f - expf( -life * drag ) );
			p.drag = drag;
			// the wind at birth, with the current wind the whole column would swing
			p.drift = Burning::driftAt( fire.foot + Vec3( 0, 0, fire.column * 0.5f ), p.birth );
			p.alpha = smokeAlpha;
			p.fadeIn = smokeFadeIn;
			p.fadePower = smokeFade;
			piece.burns = std::max( columnBurns * fire.timeScale - born, 0.0f );
			darken( p, fire, dice );
			Burning::standsOver( p, fire.ground );
		}
	}

	Fire& roomFor( int puffs )
	{
		for( ;; )
		{
			int living = 0, drawn = puffs;
			Fire *oldest = nullptr, *free = nullptr, *first = &fires[0];
			for( Fire& fire : fires )
			{
				if( !fire.used() )
				{
					free = &fire;
					continue;
				}
				if( fire.began < first->began )
					first = &fire;
				if( fire.fadeStart )
					continue;
				++living;
				drawn += fire.puffs();
				if( !oldest || fire.began < oldest->began )
					oldest = &fire;
			}
			if( !oldest || ( living < maxLiving && drawn <= livePuffs ) )
				return free ? *free : *first;
			oldest->fadeStart = cg.time;
		}
	}

	bool findGround( const Struck& struck, float height, Burning::Ground& ground )
	{
		const bool wall = struck.normal[2] < leastGroundNormalZ;
		if( struck.what == Struck::What::GROUND && !wall )
		{
			trace_t flat{};
			struck.normal.copyTo( flat.plane.normal );
			ground = { struck.place[2], Puffs::slopeOf( flat ) };
			return true;
		}
		const Vec3 from = struck.place + struck.normal * offSurface;
		const float reach = height * ( struck.what == Struck::What::VEHICLE ? mostHeightToIgnite : columnHeight );
		trace_t hit;
		CGame::trace( &hit, from, nullptr, nullptr, from - Vec3( 0, 0, reach ), ENTITYNUM_NONE, MASK_SOLID | MASK_WATER );
		if( struck.what == Struck::What::VEHICLE && ( hit.fraction >= 1.0f || ( hit.contents & MASK_WATER ) ) )
			return false;
		ground = { hit.endpos[2], hit.fraction < 1.0f && !hit.startsolid ? Puffs::slopeOf( hit ) : Vec3( 0, 0, 0 ) };
		return true;
	}

	float roomOver( const Vec3& place, float height )
	{
		trace_t roof;
		CGame::trace( &roof, place, nullptr, nullptr, place + Vec3( 0, 0, height ), ENTITYNUM_NONE, CONTENTS_SOLID );
		return roof.fraction < 1.0f && !roof.startsolid && !( roof.surfaceFlags & SURF_SKY ) ? ( roof.endpos[2] - place[2] ) * lowRoof : height;
	}

	void addSpot( Fire& fire, const Vec3& aside, float middle )
	{
		const Vec3 lift( 0, 0, fire.height * bump );
		const Vec3 over = fire.foot + lift, there = over + aside + Vec3( 0, 0, fire.ground.slope.dot( aside ) );
		trace_t way, down;
		CGame::trace( &way, over, nullptr, nullptr, there, ENTITYNUM_NONE, CONTENTS_SOLID );
		CGame::trace( &down, there, nullptr, nullptr, there - lift * 2.0f, ENTITYNUM_NONE, MASK_SOLID | MASK_WATER );
		if( way.fraction < 1.0f || way.startsolid || down.fraction >= 1.0f || down.startsolid || ( down.contents & MASK_WATER ) || down.plane.normal[2] < leastGroundNormalZ )
		{
			fire.level = false;
			return;
		}
		Spot& spot = fire.spot[fire.spots++];
		spot.place = Vec3( down.endpos );
		spot.ground = { down.endpos[2], Puffs::slopeOf( down ) };
		spot.middle = middle;
	}

	const Fire* patchBeside( const Fire& fire )
	{
		const Fire* nearest = nullptr;
		float least = 0.0f;
		for( const Fire& other : fires )
		{
			const Vec3 to = other.foot - fire.foot;
			const float away = to.length(), reach = linkReach * ( fire.patch + other.patch );
			if( &other == &fire || !other.used() || other.fadeStart || !other.spots || away > reach || fabsf( to[2] ) > fire.height * bump || ( nearest && away >= least ) )
				continue;
			nearest = &other;
			least = away;
		}
		return nearest;
	}

	void layPatch( Fire& fire, float many )
	{
		constexpr float golden = 0.381966f;			// golden angle as a fraction of a turn, spreads any number of spots evenly over a disc
		const auto times = [many]( int count ) { return static_cast<int>( ceilf( count * many ) ); };
		Burning::Dice dice( fire.seed, maxPuffs );
		const float turn = turnAround * dice.share(), turnFine = turnAround * dice.share();
		const int inside = times( patchSpots ), outside = times( splashes );
		for( int i = 0; i < inside; ++i )
		{
			const float angle = turnAround * golden * i, share = sqrtf( ( i + 0.5f ) / inside );
			const float edge = 1.0f + uneven * sinf( 2.0f * angle + turn ) + unevenFine * sinf( 5.0f * angle + turnFine );
			addSpot( fire, Vec3( cosf( angle ), sinf( angle ), 0 ) * ( fire.patch * share * edge ), 1.0f - share );
		}
		for( int i = 0; i < outside; ++i )
		{
			const float angle = turnAround * dice.share();
			addSpot( fire, Vec3( cosf( angle ), sinf( angle ), 0 ) * ( fire.patch * mix( splashNear, splashFar, dice.share() ) ), -1.0f );
		}
		if( const Fire* beside = patchBeside( fire ) )
		{
			fire.link = Vec3( beside->foot[0] - fire.foot[0], beside->foot[1] - fire.foot[1], 0 );
			const Vec3 across = Vec3( -fire.link[1], fire.link[0], 0 ).normalized() * ( fire.patch * linkWide );
			const int between = times( linkSpots );
			for( int i = 0; i < between; ++i )
			{
				const float aside = dice.either();
				addSpot( fire, fire.link * ( ( i + dice.share() ) / between ) + across * aside, linkMiddle * ( 1.0f - fabsf( aside ) ) );
			}
		}
	}

	float fullness()
	{
		int living = 0;
		for( const Fire& fire : fires )
			if( fire.used() && !fire.fadeStart )
				living += fire.puffs();
		return std::min( static_cast<float>( living ) / livePuffs, 1.0f );
	}

	void showFire( const Fire& fire, int which, const Puff& on, const Vec3& place, float age, float heat )
	{
		const Vec3 nearer = ( Vec3( cg.refdef.vieworg ) - place ).normalized();
		const float radius = on.radius + ( on.radiusEnd - on.radius ) * sqrtf( age * 1000.0f / on.life );
		Burning::Dice dice( fire.seed + 1, which );
		float size = radius * fireSize * mix( leastFire, 1.0f, dice.share() );
		Puff p;
		p.picture = PuffPicture::FUEL_BALL;
		p.mirrored = dice.share() < 0.5f;
		p.moment = fuelMoments * dice.share() + age * boils * ( 1.0f + boilsVary * dice.either() ) / fire.timeScale;
		const float seconds = ( cg.time - fire.began ) * 0.001f, ring = ringRadius( fire, seconds ), middle = fire.foot[2] + fire.height * footHeight + risen( fire, seconds );
		const float over = std::clamp( ( place[2] - middle ) / std::max( ring * ringThick, 1.0f ), -1.0f, 1.0f );
		p.burnt = std::clamp( mix( firstDark, 1.0f, powf( 1.0f - heat, burnsLate ) ) + ( darkOnTop * over + darkVary * dice.either() ) * heat, 0.0f, 1.0f );
		// burnt out fire sinks into its smoke, dark fire pictures look bad against the sky
		const float sunk = smooth( ( p.burnt - sinksFrom ) / ( sinksTo - sinksFrom ) );
		size *= mix( 1.0f, sunkSize, sunk );
		p.birth = on.birth;
		p.life = on.life;
		p.radius = p.radiusEnd = size;
		p.start = place + nearer * ( radius * mix( fireInFront, -sunkBehind, sunk ) ) + Vec3( dice.either(), dice.either(), dice.either() ) * ( radius * fireAside * ( 1.0f - sunk ) );
		p.drag = almostNoDrag;
		p.roll = 180.0f * dice.either();
		p.rollSpeed = mostTurn * dice.either();
		p.colour = fire.light;
		p.alpha = on.alpha * fireAlpha;
		p.fadeIn = fireFadeIn;
		Burning::standsOver( p, fire.ground );
		Puffs::show( p );
	}

	float burning( const Fire& fire, int which, float seconds )
	{
		const Spot& spot = fire.spot[which];
		const float middle = std::max( spot.middle, 0.0f );
		Burning::Dice dice( fire.seed, maxPuffs + 1 + which );
		const float until = patchBurns * mix( edgeBurns, 1.0f, middle ) * ( 1.0f + burnsVary * dice.either() );
		return smooth( seconds / ( fire.timeScale * mix( spreads, catches, middle ) ) ) * std::clamp( ( until - seconds / fire.timeScale ) / goesOut, 0.0f, 1.0f );
	}

	int showPatch( const Fire& fire, float seconds, float left, int room )
	{
		int drawn = 0;
		float all = 0.0f;
		for( int i = 0; i < fire.spots && drawn < room; ++i )
		{
			const Spot& spot = fire.spot[i];
			const float strength = burning( fire, i, seconds );
			all += strength;
			if( strength <= 0.0f )
				continue;
			Burning::Dice kind( fire.seed + i, maxPuffs );
			const int life = static_cast<int>( ( flameLife + flameLifeVary * kind.share() ) * 1000.0f );
			const int time = cg.time - fire.began + static_cast<int>( life * kind.share() );
			Burning::Dice dice( fire.seed + i, maxPuffs + 1 + time / life );
			if( dice.share() > strength )
				continue;
			const float share = static_cast<float>( time % life ) / life, middle = std::max( spot.middle, 0.0f );
			const bool streak = spot.middle > 0.0f && dice.share() < streaks;
			const float high = flameHigh * fire.height * ( spot.middle < 0.0f ? splashFlame : mix( edgeFlame, 1.0f, middle ) ) * mix( leastFlame, 1.0f, dice.share() ) * ( streak ? streakHigh : 1.0f ) *
				mix( flameWeak, 1.0f, strength ) * ( 1.0f + flare * expf( -seconds / fire.timeScale ) ) * mix( flameGrows, 1.0f, sqrtf( share ) );
			Puff p;
			p.drawnOut = Vec3( 0, 0, 1 );
			p.birth = cg.time - time % life;
			p.life = life;
			kindle( p, dice, share );
			if( !streak )
				p.variant = 0;
			p.stretch = streak ? streakTall : 1.0f / flameWide;
			p.radius = p.radiusEnd = high * 0.5f / p.stretch;
			const Vec3 aside = Vec3( dice.either(), dice.either(), 0 ) * ( fire.patch * flameStrays );
			p.start = spot.place + aside + Vec3( 0, 0, spot.ground.slope.dot( aside ) + high * 0.5f * flameStands );
			p.drag = almostNoDrag;
			p.colour = Vec3( 1, 1, 1 );
			p.alpha = flameAlpha * left;
			p.fadePower = 0.0f;
			Burning::standsOver( p, spot.ground );
			p.groundStart = p.groundEnd = spot.ground.height + spot.ground.slope.dot( aside );
			Puffs::show( p );
			++drawn;
		}
		// no light if part of the patch is over a ledge, it would hang in the air
		if( all > 0.0f && fire.level && drawn < room )
		{
			const float strength = all / fire.spots;
			Burning::Dice dice( fire.seed, maxPuffs );
			Puff p;
			p.picture = PuffPicture::SMOKE;
			p.lying = true;
			p.birth = cg.time - lightAge;
			p.life = 2 * lightAge;
			p.fadePower = 0.0f;
			p.radius = p.radiusEnd = fire.patch * lightRadius * mix( lightLeast, 1.0f, strength );
			p.start = fire.foot + Vec3( 0, 0, lightHeight );
			p.roll = 180.0f * dice.either();
			p.colour = lightColour;
			p.alpha = lightAlpha * strength * left * ( 1.0f + lightFlicker * ( sinf( seconds * flickerSlow ) + sinf( seconds * flickerFast ) ) );
			Burning::standsOver( p, fire.ground );
			Puffs::show( p );
			++drawn;
		}
		return drawn;
	}

	int showFoot( const Fire& fire, float seconds, float left, int room )
	{
		int drawn = 0;
		const int life = static_cast<int>( footLife * fire.timeScale * 1000.0f );
		for( int i = 0; i < fire.feet && fire.spots && drawn < room; ++i )
		{
			const int time = cg.time - fire.began - life * i / fire.feet;
			if( time < 0 )
				continue;
			Burning::Dice dice( fire.seed - 1 - i, time / life );
			const float age = ( time % life ) * 0.001f;
			const Spot& spot = fire.spot[dice.below( fire.spots )];
			if( burning( fire, static_cast<int>( &spot - fire.spot.data() ), seconds - age ) <= 0.0f || seconds - age > fedFor * fire.timeScale )
				continue;
			const Vec3 inward = ( fire.middleOf( spot.place ) - spot.place ) * narrows;
			Puff p;
			dress( p, dice );
			p.birth = cg.time - time % life;
			p.life = life;
			p.radius = footStart * fire.height * ( 1.0f + vary * dice.either() );
			p.radiusEnd = footEnd * fire.height * ( 1.0f + vary * dice.either() );
			p.start = spot.place + Vec3( 0, 0, fire.height * overFlames );
			p.travel = Vec3( inward[0], inward[1], std::min( footRise * fire.height, fire.column ) );
			p.drag = columnDrag / fire.timeScale;
			p.drift = fire.drift;
			p.alpha = footAlpha * left;
			p.fadeIn = footFadeIn;
			p.fadePower = footFade;
			darken( p, fire, dice );
			if( age < footGlowFor )
				p.colour = glow( footGlow * ( 1.0f - age / footGlowFor ), p.colour );
			Burning::standsOver( p, spot.ground );
			Puffs::show( p );
			++drawn;
		}
		return drawn;
	}

	int show( const Fire& fire, int room )
	{
		const float seconds = ( cg.time - fire.began ) * 0.001f;
		const float left = fire.fadeStart ? smooth( 1.0f - static_cast<float>( cg.time - fire.fadeStart ) / leavingTime ) : 1.0f;
		int drawn = 0;
		for( int i = 0; i < fire.pieces && drawn < room; ++i )
		{
			const Piece& piece = fire.piece[i];
			if( cg.time < piece.puff.birth || cg.time >= piece.puff.birth + piece.puff.life )
				continue;
			Puff p = piece.puff;
			p.alpha *= left;
			if( piece.inBall )
				p.start = inBall( fire, piece, seconds );
			const float age = ( cg.time - p.birth ) * 0.001f;
			p.colour *= 1.0f + paler * age * 1000.0f / p.life;
			if( age < piece.burns )
			{
				const float heat = 1.0f - age / piece.burns, way = ( 1.0f - expf( -age * p.drag ) ) / ( 1.0f - expf( -p.life * 0.001f * p.drag ) );
				p.colour = glow( heat * underFire, p.colour );
				for( int k = 0; k < fire.onPuff && drawn < room - 1; ++k, ++drawn )
					showFire( fire, i * firesOnPuff + k, p, p.start + p.travel * way + p.drift * age, age, heat );
			}
			Puffs::show( p );
			++drawn;
		}
		drawn += showFoot( fire, seconds, left, room - drawn );
		drawn += showPatch( fire, seconds, left, room - drawn );
		return drawn;
	}
}

void BombFire::clear()
{
	fires.fill( Fire{} );
}

bool BombFire::light( int weapon, const Struck& struck )
{
	const completeWeaponData_t& data = availableWeapons[weapon];
	const float share = byQuality[std::clamp( cg_fxQuality.integer, 0, static_cast<int>( HIGH_QUALITY ) )];
	const bool burns = data.type == WT_IRONBOMB || data.type == WT_GUIDEDBOMB || ( data.flags & WF_AIMED_AT_GROUND );
	if( !burns || data.burst <= 0.0f || share <= 0.0f )
		return false;
	if( struck.what != Struck::What::GROUND && struck.what != Struck::What::VEHICLE )
		return false;
	const float height = data.burst * unitsPerMetre;
	Burning::Ground ground;
	if( !findGround( struck, height, ground ) )
		return false;

	const float size = data.burst / largestBurst, many = share * std::clamp( size, fewest, 1.0f ) * ( 1.0f - crowded * fullness() );
	const auto times = [many]( int count ) { return static_cast<int>( ceilf( count * many ) ); };
	const int ball = times( ballPuffs ), column = times( columnPuffs ), feet = times( footPuffs );
	const int onPuff = std::max( static_cast<int>( roundf( firesOnPuff * share * ( 1.0f - crowded * fullness() ) ) ), 1 );
	Fire& fire = roomFor( ball * ( 1 + onPuff ) + column + times( patchSpots ) + times( splashes ) + times( linkSpots ) + feet );
	fire = Fire{};
	fire.began = cg.time;
	fire.seed = seedOf( struck.place );
	fire.height = height;
	fire.timeScale = sqrtf( size );
	fire.share = share;
	fire.ground = ground;
	const bool wall = struck.normal[2] < leastGroundNormalZ;
	fire.foot = struck.what == Struck::What::VEHICLE ? Vec3( struck.place[0], struck.place[1], ground.height ) :
		struck.place + struck.normal * ( wall ? height * ringFirst : 0.0f );
	const Vec3 over = fire.foot + Vec3( 0, 0, offSurface );
	fire.column = roomOver( over, height * columnHeight );
	fire.light = Puffs::lightAt( over + Vec3( 0, 0, std::min( height, fire.column ) * 0.5f ) );
	fire.drift = Burning::driftAt( fire.foot + Vec3( 0, 0, fire.column * 0.5f ), cg.time );
	fire.balls = ball;
	fire.onPuff = onPuff;
	fire.patch = height * patchRadius;
	fire.feet = feet;
	if( fire.foot[2] - ground.height <= height * mostHeightToIgnite )
	{
		fire.foot[2] = ground.height;
		layPatch( fire, many );
	}
	addBall( fire, ball );
	addColumn( fire, column );
	for( int i = 0; i < fire.pieces; ++i )
		fire.ends = std::max( fire.ends, fire.piece[i].puff.birth + fire.piece[i].puff.life );
	return true;
}

// fading fires are drawn last, so they lose puffs first when the limit is reached
void BombFire::addToScene()
{
	int room = mostPuffs;
	for( const bool leaving : { false, true } )
		for( const Fire& fire : fires )
			if( fire.used() && ( fire.fadeStart != 0 ) == leaving )
				room -= show( fire, room );
}
