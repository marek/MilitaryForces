#include "cg_local.h"
#include "cg_impacts.h"
#include "cg_puffs.h"
#include "cg_ricochets.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace
{
	constexpr float unitsPerMetre = 4.35f;

	// what one kind of ground throws up when it is hit. Factors apply to the shell constants below
	struct Thrown
	{
		float	height;			// height of the jets, 1 = as on loose earth
		float	jets, jetAlpha;	// number of jets, as a factor of shellJets / their opacity
		float	jetShade;		// brightness of the jets, 1 = the dust colour
		float	clods, clodShade;	// number of clods, as a factor of shellClods / their brightness
		float	dust, dustAlpha, dustLife;	// dust puffs: number, as a factor of shellDust / opacity / life, as a factor of dustLife
		float	blades;			// amount of grass blades, as a factor of shellBlades
		float	sparks;			// chance of a spark from a bullet, 0 to 1. Shells spark only at 1
	};
	constexpr Thrown offHard = { 0.70f, 0.50f, 0.80f, 0.92f, 1.40f, 0.95f, 1.00f, 0.62f, 1.00f, 0.0f, 0.40f };
	constexpr Thrown thrown[] = {
		/* UNSAID   */ offHard,
		/* SAND     */ { 1.00f, 1.00f, 1.00f, 0.88f, 0.35f, 0.70f, 1.00f, 0.55f, 1.00f, 0.0f, 0.0f },
		/* EARTH    */ { 1.00f, 1.00f, 1.00f, 0.66f, 1.00f, 0.45f, 0.75f, 0.42f, 0.90f, 0.0f, 0.0f },
		/* SNOW     */ { 1.00f, 1.00f, 0.95f, 1.00f, 0.30f, 1.00f, 1.25f, 0.62f, 1.25f, 0.0f, 0.0f },
		/* GRASS    */ { 0.85f, 0.90f, 1.00f, 1.00f, 1.10f, 0.80f, 0.50f, 0.36f, 0.80f, 1.0f, 0.0f },
		/* CONCRETE */ offHard,
		/* ROCK     */ offHard,
		/* METAL    */ { 0.30f, 0.00f, 0.00f, 1.00f, 0.00f, 1.00f, 0.40f, 0.30f, 0.60f, 0.0f, 1.0f },
	};
	static_assert( std::size( thrown ) == static_cast<size_t>( GroundKind::COUNT ) );
	constexpr Thrown offWater = { 1.25f, 1.00f, 0.95f, 1.00f, 0.00f, 1.00f, 0.60f, 0.42f, 0.80f, 0.0f, 0.0f };
	constexpr Thrown offLQM = { 0.30f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.5f, 0.35f, 0.6f, 0.0f, 0.0f };

	const Vec3 underGrass( 0.40f, 0.32f, 0.22f );
	const Vec3 bladeColour( 0.62f, 0.66f, 0.34f );
	const Vec3 sparkColour( 1.0f, 0.86f, 0.52f );
	const Vec3 burntColour( 0.16f, 0.15f, 0.14f );

	// weapon sizes, given as the height of the burst in units
	constexpr float smallest = 3.0f, cannon = 9.0f;		// smallest burst of a bullet / a round from this size on throws up several jets
	constexpr float cloudSpin = 3.0f;		// degrees per second, faster looks fake
	constexpr float shellBurst = 55.0f;		// burst height for which the shell counts below are meant
	constexpr float fewest = 0.55f, most = 1.5f;		// smallest / largest factor on those counts, for weaker and stronger weapons

	constexpr int shellJets = 13, shellClods = 5, shellDust = 13, shellSmoke = 4, shellBlades = 5, shellSparks = 3;	// number of puffs of each kind in the burst of a shell
	constexpr int cannonJets = 3;	// number of jets from a cannon round

	// jets: sizes and distances are fractions of the burst height
	constexpr float jetCone = 0.62f;		// how far jets spread sideways, 1 = 45 degrees
	constexpr float bulletCone = 0.22f;		// sideways spread of a bullet's jet, 1 = 45 degrees
	constexpr float jetLow = 0.35f;			// height of the lowest jet, as a fraction of the highest
	constexpr float jetRadius = 0.10f, jetRadiusEnd = 0.24f;	// radius at the start / at the end
	constexpr float bulletRadius = 0.20f, bulletRadiusEnd = 0.42f;	// radius of a bullet's jet at the start / at the end
	constexpr float jetStretch = 1.55f;		// length of a jet against its width
	constexpr float jetReach = 0.72f;		// distance the middle of a jet travels, its tip gets half a jet length further
	constexpr float splashNarrow = 0.45f;	// sideways spread of water jets, as a fraction of the spread of earth jets
	constexpr float clodRadius = 0.16f, clodRadiusEnd = 0.46f, clodReach = 0.95f;	// radius of a clod at the start / at the end / distance it flies
	constexpr float fall = 30.0f;			// units per second squared, slower than a real fall because the air holds dust up
	constexpr float bulletFall = 44.0f;		// units per second squared, for bullet hits and clods
	constexpr float jetDrag = 3.0f, leastDrag = 1.8f, mostDrag = 7.0f;		// how fast a jet slows down, per second: for a shell / least / most. Small jets slow sooner
	constexpr float fallLonger = 1.25f;		// life of a jet, as a factor of the time it needs to fall back down
	constexpr float jetFade = 0.8f;			// fade exponent, higher = a jet turns thin earlier in its life
	constexpr float leaning = 0.35f;		// how much the burst leans towards where the round would bounce, 0 = not at all

	constexpr float dustRadius = 0.13f, dustRadiusEnd = 0.40f, dustOut = 0.62f, dustRise = 0.22f;	// fractions of the burst height
	constexpr float bulletDustRadius = 0.25f, bulletDustEnd = 0.75f;	// radius of a bullet's dust at the start / at the end
	constexpr float dustLife = 3.4f, bulletDustLife = 1.1f;	// seconds, for shells / for bullets
	constexpr float dustDrag = 1.6f;
	constexpr float smokeRadius = 0.16f, smokeRadiusEnd = 0.42f, smokeRise = 0.75f, smokeLife = 3.0f, smokeAlpha = 0.50f;	// sizes and rise are fractions of the burst height, life is in seconds
	constexpr float bladeRadius = 0.13f, bladeRadiusEnd = 0.34f, bladeLife = 1.4f, bladeSpin = 160.0f, bladeAlpha = 0.95f;	// sizes are fractions of the burst height, life is in seconds, spin in degrees per second
	constexpr float bulletBladeRadius = 0.35f;
	constexpr float sparkRadius = 0.55f, sparkReach = 0.35f, sparkLife = 0.20f;	// radius and distance are fractions of the burst height, life is in seconds
	constexpr float smallestSpark = 4.0f;	// units, smallest radius of a spark
	constexpr float ringStart = 0.10f, ringEnd = 0.85f, ringLife = 2.2f, ringAlpha = 0.75f, ringHeight = 0.6f;	// ring on water: radii are fractions of the burst height, life is in seconds, height in units
	constexpr float bulletRing = 1.4f;		// factor on the final ring radius for bullets
	constexpr int variants = 4, fleckVariants = 3, ringVariant = 3;
	constexpr float vary = 0.22f, shadeVary = 0.10f;	// random variation of sizes and times / of brightness, as a fraction
	constexpr float rollMost = 14.0f;		// degrees, largest starting angle of a puff

	// make far hits big enough to see
	constexpr float minBurstPerDistance = 0.0045f;	// smallest height of a bullet's burst, as a fraction of the distance to the view
	constexpr float largerMost = 2.2f;		// largest factor a distant hit is enlarged by
	constexpr float bulletSimple = 1800.0f;	// units from the view, farther bullet hits are a single puff
	constexpr float bulletGone = 9000.0f;	// units from the view, farther bullet hits are not drawn

	// Limits how many bullet hits get the full effect, the others are a single puff
	constexpr float bulletsPerSecond = 45.0f, bulletsAtOnce = 15.0f;	// full effects per second / most that can be saved up

	constexpr float reachBack = 3.0f, reachOn = 6.0f;	// units in front of / behind the hit point in which to look for the surface
	constexpr float airBurst = 0.45f;		// how close to the ground an explosion must be to stir it up, as a fraction of its burst height
	constexpr float leastBurst = 0.25f;		// size of the ground burst under a high explosion, as a fraction of a direct hit
	constexpr float floorDepth = 3.0f;		// how far below a hit on a wall to look for the floor, in burst heights
	constexpr float leastGroundNormalZ = 0.5f;			// z of the surface normal, less is a wall
	constexpr int longestPause = 250;		// msec a round can be out of sight, after a longer gap the entity counts as a new round
	constexpr float deepest = 600.0f;		// units to search upwards for the water surface, for a round that explodes under water
	constexpr float leastSlant = 0.1f;		// a round must fly down at least this steeply (z of its direction) to be traced back along its path

	struct Flight
	{
		int		seen = 0;			// cg.time when the round was last drawn
		int		fired = 0;			// time its trajectory began (pos.trTime)
		Vec3	place, velocity;
		bool	wet = false;		// has entered the water
	};
	Flight flights[MAX_GENTITIES];

	struct Shot { int time = 0, weapon = 0; Vec3 place; };
	constexpr int rememberedShots = 32;
	constexpr int shotForgotten = 200;		// msec, older shots are not matched to a hit
	constexpr int justFired = 300;			// msec after firing, a round first seen within this time is traced from the muzzle
	Shot shots[rememberedShots];
	int nextShot;
	float bulletsLeft;
	int bulletsTime;

	float varied() { return 1.0f + vary * static_cast<float>( crandom() ); }
	int times( float count ) { return static_cast<int>( count + random() ); }
	bool isBullet( int weapon ) { return availableWeapons[weapon].type == WT_MACHINEGUN; }

	bool inWater( const Vec3& point ) { return ( CGame::pointContents( point, -1 ) & MASK_WATER ) != 0; }

	Vec3 thrownWay( const Vec3& normal, const Vec3& flown )
	{
		const Vec3 bounce = flown - normal * ( 2.0f * flown.dot( normal ) );
		return ( normal + bounce.normalized() * leaning ).normalized();
	}

	struct Burst
	{
		const Struck& on;
		const Thrown& kind;
		float	height;			// height of the burst in units
		bool	bullet;
		Vec3	middle;			// direction the burst is thrown in
		Vec3	across, along;	// two directions along the surface, at right angles
		float	floor;			// height of the ground at the foot of a wall that was hit
		Vec3	light;
		Vec3	earth;			// colour of the jets and clods

		Burst( const Struck& struck, const Thrown& thrown, float size, bool small, const Vec3& flown )
			: on( struck ), kind( thrown ), height( size ), bullet( small )
		{
			middle = thrownWay( on.normal, flown );
			const Vec3 aside = fabsf( on.normal[2] ) > leastGroundNormalZ ? Vec3( 1, 0, 0 ) : Vec3( 0, 0, 1 );
			across = on.normal.cross( aside ).normalized();
			along = on.normal.cross( across );
			floor = on.place[2];
			if( on.normal[2] < leastGroundNormalZ )
			{
				trace_t hit;
				const Vec3 from = on.place + on.normal * reachBack;
				CGame::trace( &hit, from, nullptr, nullptr, from - Vec3( 0, 0, floorDepth * height ), -1, MASK_SOLID | MASK_WATER );
				floor = hit.endpos[2];
			}
			light = Puffs::lightAt( on.place + on.normal * height * 0.5f );
			earth = on.what == Struck::What::GROUND && on.ground == GroundKind::GRASS ? underGrass : on.dust;
		}

		Vec3 outward() const
		{
			const float angle = 2.0f * std::numbers::pi_v<float> * random();
			return across * cosf( angle ) + along * sinf( angle );
		}

		float groundAt( const Vec3& point ) const { return on.normal[2] < leastGroundNormalZ ? floor : on.heightAt( point ); }

		void add( Puff& p, const Vec3& colour, bool lit = true ) const
		{
			p.birth = cg.time;
			p.groundStart = groundAt( p.start );
			p.groundEnd = groundAt( p.start + p.travel );
			const float shade = 1.0f + shadeVary * crandom();
			for( int i = 0; i < 3; ++i )
				p.colour[i] = colour[i] * ( lit ? light[i] * shade : 1.0f );
			p.mirrored = rand() & 1;
			Puffs::add( p );
		}

		void jet( float share, PuffPicture picture ) const
		{
			const float up = height * kind.height * ( bullet ? varied() : jetLow + ( 1.0f - jetLow ) * share );
			const bool water = picture == PuffPicture::SPLASH;
			const float cone = bullet ? bulletCone : jetCone * ( 1.25f - share ) * ( water ? splashNarrow : 1.0f );
			const Vec3 way = ( middle + outward() * ( cone * sqrtf( random() ) ) ).normalized();
			const float size = varied() * ( water && !bullet ? 0.8f : 1.0f );
			Puff p;
			p.radius = ( bullet ? bulletRadius : jetRadius ) * height * size;
			p.radiusEnd = ( bullet ? bulletRadiusEnd : jetRadiusEnd ) * height * size;
			p.stretch = jetStretch * varied();
			p.drawnOut = way;
			p.start = on.place + way * p.radius;
			p.travel = way * ( up * jetReach );
			p.gravity = bullet ? bulletFall : fall;
			p.drag = std::clamp( jetDrag * sqrtf( shellBurst / height ), leastDrag, mostDrag );
			p.life = static_cast<int>( fallLonger * sqrtf( 2.0f * up / p.gravity ) * varied() * 1000.0f );
			p.alpha = kind.jetAlpha;
			p.fadeIn = 0.03f;
			p.fadePower = jetFade;
			p.roll = rollMost * 0.4f * crandom();
			p.picture = picture;
			p.variant = rand() % variants;
			add( p, earth * ( water ? 1.0f : kind.jetShade ) );
		}

		void clods() const
		{
			const float up = height * kind.height * clodReach * ( 0.6f + 0.5f * random() );
			const Vec3 way = ( middle + outward() * ( ( bullet ? bulletCone : jetCone ) * random() ) ).normalized();
			Puff p;
			p.radius = clodRadius * height * varied();
			p.radiusEnd = clodRadiusEnd * height * varied();
			p.start = on.place + way * p.radius;
			p.travel = way * up;
			p.gravity = bulletFall;
			p.drag = std::clamp( jetDrag * sqrtf( shellBurst / height ), leastDrag, mostDrag );
			p.life = static_cast<int>( fallLonger * sqrtf( 2.0f * up / p.gravity ) * varied() * 1000.0f );
			p.alpha = 1.0f;
			p.fadeIn = 0.04f;
			p.fadePower = 0.3f;
			p.roll = 180.0f * crandom();
			p.rollSpeed = 40.0f * crandom();
			p.picture = PuffPicture::CLODS;
			p.variant = rand() % variants;
			add( p, earth * kind.clodShade );
		}

		void dust( float share, PuffPicture picture ) const
		{
			const Vec3 out = outward();
			const float far = height * dustOut * ( bullet ? 0.25f : 0.35f + 0.65f * share );
			const float seconds = ( bullet ? bulletDustLife : dustLife ) * kind.dustLife * varied();
			Puff p;
			p.radius = ( bullet ? bulletDustRadius : dustRadius ) * height * varied();
			p.radiusEnd = ( bullet ? bulletDustEnd : dustRadiusEnd ) * height * varied();
			p.start = on.place + on.normal * ( p.radius * 0.7f ) + out * ( bullet ? 0.0f : p.radius );
			p.travel = out * far + on.normal * ( height * dustRise * ( 1.5f - share ) );
			p.travel += airDrift( on.place ) * seconds;
			p.drag = dustDrag;
			p.rise = bullet ? 0.0f : height * dustRise * 0.5f;
			p.life = static_cast<int>( seconds * 1000.0f );
			p.stretch = 1.0f + 0.5f * random();
			if( !bullet )
				p.drawnOut = out;
			p.roll = rollMost * crandom();
			p.rollSpeed = cloudSpin * crandom();
			p.alpha = kind.dustAlpha;
			p.fadeIn = 0.10f;
			p.fadePower = 1.3f;
			p.picture = picture;
			p.variant = rand() % variants;
			add( p, on.dust );
		}

		void smoke() const
		{
			Puff p;
			p.radius = smokeRadius * height * varied();
			p.radiusEnd = smokeRadiusEnd * height * varied();
			p.start = on.place + middle * ( p.radius * ( 1.0f + random() ) ) + outward() * ( p.radius * 0.5f );
			p.travel = middle * ( height * smokeRise * ( 0.4f + 0.6f * random() ) ) + airDrift( on.place ) * smokeLife;
			p.drag = dustDrag;
			p.rise = height * dustRise;
			p.life = static_cast<int>( smokeLife * varied() * 1000.0f );
			p.roll = rollMost * crandom();
			p.rollSpeed = cloudSpin * crandom();
			p.alpha = smokeAlpha;
			p.fadePower = 1.6f;
			p.picture = PuffPicture::SMOKE;
			p.variant = rand() % variants;
			add( p, burntColour );
		}

		void blades() const
		{
			const Vec3 way = ( on.normal + outward() * random() ).normalized();
			Puff p;
			p.radius = height * ( bullet ? bulletBladeRadius : bladeRadius );
			p.radiusEnd = height * ( bullet ? 2.0f * bulletBladeRadius : bladeRadiusEnd );
			p.start = on.place + way * p.radius;
			p.travel = way * ( height * ( 0.4f + 0.5f * random() ) );
			p.gravity = fall * 0.7f;
			p.drag = jetDrag;
			p.life = static_cast<int>( bladeLife * varied() * ( bullet ? 0.6f : 1.0f ) * 1000.0f );
			p.alpha = bladeAlpha;
			p.fadeIn = 0.05f;
			p.fadePower = 0.5f;
			p.roll = 180.0f * crandom();
			p.rollSpeed = bladeSpin * crandom();
			p.picture = PuffPicture::FLECKS;
			p.variant = rand() % fleckVariants;
			add( p, bladeColour );
		}

		void sparks() const
		{
			const Vec3 way = ( middle + outward() * ( jetCone * random() ) ).normalized();
			Puff p;
			p.radius = std::max( sparkRadius * height, smallestSpark ) * varied() * ( bullet ? 1.0f : 0.5f );
			p.radiusEnd = p.radius * 1.5f;
			p.stretch = 1.2f;
			p.drawnOut = way;
			p.start = on.place + way * p.radius;
			p.travel = way * ( height * sparkReach );
			p.drag = mostDrag;
			p.life = static_cast<int>( sparkLife * varied() * ( bullet ? 1.0f : 2.0f ) * 1000.0f );
			p.alpha = 1.0f;
			p.fadeIn = 0.01f;
			p.picture = PuffPicture::SPARKS;
			p.variant = rand() % variants;
			add( p, sparkColour, false );
		}

		void ring() const
		{
			Puff p;
			p.start = on.place + Vec3( 0, 0, ringHeight );
			p.radius = height * ringStart;
			p.radiusEnd = height * ringEnd * ( bullet ? bulletRing : 1.0f );
			p.life = static_cast<int>( ringLife * varied() * ( bullet ? 0.6f : 1.0f ) * 1000.0f );
			p.roll = 180.0f * crandom();
			p.alpha = ringAlpha;
			p.fadeIn = 0.05f;
			p.picture = PuffPicture::FLECKS;
			p.variant = ringVariant;
			p.lying = true;
			add( p, on.dust );
		}
	};

	const Thrown& thrownOff( const Struck& on )
	{
		switch( on.what )
		{
		case Struck::What::WATER:
			return offWater;
		case Struck::What::LQM:
			return offLQM;
		case Struck::What::VEHICLE:
			return thrown[static_cast<size_t>( GroundKind::METAL )];
		default:
			break;
		}
		const size_t known = static_cast<size_t>( on.ground );
		return known < std::size( thrown ) ? thrown[known] : offHard;
	}

	void bullet( const Struck& on, float height, const Vec3& flown )
	{
		const float distance = Puffs::distanceToView( on.place );
		if( distance > bulletGone )
			return;
		bulletsLeft = std::min( bulletsLeft + bulletsPerSecond * 0.001f * std::max( cg.time - bulletsTime, 0 ), bulletsAtOnce );
		bulletsTime = cg.time;
		const bool simple = distance > bulletSimple || bulletsLeft < 1.0f;
		if( !simple )
			bulletsLeft -= 1.0f;
		const float seen = std::clamp( distance * minBurstPerDistance, height, height * largerMost );
		const Thrown& kind = thrownOff( on );
		const Burst burst( on, kind, std::max( seen, smallest ), true, flown );
		const bool water = on.what == Struck::What::WATER;
		if( random() < kind.sparks )
			burst.sparks();
		if( simple )
		{
			if( kind.jets > 0.0f )
				burst.jet( 1.0f, water ? PuffPicture::SPLASH : PuffPicture::JET );
			else if( kind.sparks <= 0.0f )
				burst.dust( 0.0f, PuffPicture::DUST );
			return;
		}
		const int jets = kind.jets > 0.0f ? std::max( times( kind.jets * ( height >= cannon ? cannonJets : 1 ) ), 1 ) : 0;
		for( int i = 0; i < jets; ++i )
			burst.jet( 1.0f, water ? PuffPicture::SPLASH : PuffPicture::JET );
		if( water )
			burst.ring();
		else
			burst.dust( 0.0f, PuffPicture::DUST );
		if( random() < kind.clods )
			burst.clods();
		if( random() < kind.blades )
			burst.blades();
	}

	void blast( const Struck& on, float height, const Vec3& flown )
	{
		const Thrown& kind = thrownOff( on );
		const Burst burst( on, kind, height, false, flown );
		const float count = std::clamp( height / shellBurst, fewest, most );
		const bool water = on.what == Struck::What::WATER;
		if( !water )
			for( int i = times( shellSmoke * count ); i > 0; --i )
				burst.smoke();
		const int dust = times( shellDust * count * kind.dust );
		for( int i = 0; i < dust; ++i )
			burst.dust( ( i + 0.5f ) / dust, water ? PuffPicture::SPRAY : PuffPicture::DUST );
		const int jets = times( shellJets * count * kind.jets );
		for( int i = 0; i < jets; ++i )
			burst.jet( ( i + 0.5f ) / jets, water ? PuffPicture::SPLASH : PuffPicture::JET );
		for( int i = times( shellClods * count * kind.clods ); i > 0; --i )
			burst.clods();
		for( int i = times( shellBlades * count * kind.blades ); i > 0; --i )
			burst.blades();
		if( kind.sparks >= 1.0f )
			for( int i = 0; i < shellSparks; ++i )
				burst.sparks();
		if( water )
			burst.ring();
	}

	void burstOf( int weapon, const Struck& on, const Vec3& flown, float share )
	{
		const float height = availableWeapons[weapon].burst * unitsPerMetre * share;
		if( isBullet( weapon ) )
			bullet( on, height, flown );
		else
			blast( on, height, flown );
	}

	void enterWater( Flight& flight, int weapon, const Vec3& from, const Vec3& to )
	{
		const Struck on = Struck::between( from, to, -1 );
		flight.wet = true;
		if( on.what == Struck::What::WATER && cg_impacts.integer )
			burstOf( weapon, on, flight.velocity, 1.0f );
	}

	Vec3 unseenWay( int weapon, const Vec3& place, const Vec3& normal )
	{
		const Shot* from = nullptr;
		float nearest = 0.0f;
		for( const Shot& shot : shots )
		{
			const float away = ( place - shot.place ).length();
			const int since = cg.time - shot.time;
			if( shot.weapon != weapon || since < 0 || since > shotForgotten || ( place - shot.place ).dot( normal ) > 0.0f || ( from && away >= nearest ) )
				continue;
			from = &shot;
			nearest = away;
		}
		if( !from )
			return -normal;
		const completeWeaponData_t& data = availableWeapons[weapon];
		return ( place - from->place ).normalized() * ( data.motor.burn ? data.motor.topSpeed : static_cast<float>( data.muzzleVelocity ) );
	}

	bool strikes( const entityState_t& state )
	{
		return ( cg_impacts.integer || cg_ricochets.integer ) && state.number >= 0 && state.number < MAX_GENTITIES && state.weaponIndex > WI_NONE &&
			state.weaponIndex < bg_numberOfWeapons && availableWeapons[state.weaponIndex].burst > 0.0f;
	}
}

void Impacts::clear()
{
	std::fill( std::begin( flights ), std::end( flights ), Flight{} );
	std::fill( std::begin( shots ), std::end( shots ), Shot{} );
	bulletsLeft = bulletsAtOnce;
	bulletsTime = cg.time;
}

void Impacts::fired( int weapon, const Vec3& place )
{
	shots[nextShot] = { cg.time, weapon, place };
	nextShot = ( nextShot + 1 ) % rememberedShots;
}

void Impacts::follow( const entityState_t& flying, const Vec3& place )
{
	if( !strikes( flying ) )
		return;
	Flight& flight = flights[flying.number];
	const int since = cg.time - flight.seen;
	const bool guided = !isBullet( flying.weaponIndex );
	if( since < 0 || since > longestPause || ( flying.pos.trTime != flight.fired && !guided ) )
	{
		flight = Flight{};
		const int flownFor = cg.time - flying.pos.trTime;
		flight.place = flownFor >= 0 && flownFor <= justFired ? Vec3( flying.pos.trBase ) : place;
		flight.wet = inWater( flight.place );
	}
	GameShared::evaluateTrajectoryDelta( &flying.pos, cg.time, flight.velocity );
	flight.fired = flying.pos.trTime;
	flight.seen = cg.time;
	if( !flight.wet && inWater( place ) )
		enterWater( flight, flying.weaponIndex, flight.place, place );
	flight.place = place;
}

Struck Impacts::strike( const entityState_t& flown, const Vec3& place, const Vec3& normal, bool hitClient )
{
	if( !strikes( flown ) )
		return {};
	Flight& flight = flights[flown.number];
	const int since = cg.time - flight.seen;
	const bool known = since >= 0 && since <= longestPause;
	const Vec3 velocity = known ? flight.velocity : unseenWay( flown.weaponIndex, place, normal );
	flight.velocity = velocity;
	const float height = availableWeapons[flown.weaponIndex].burst * unitsPerMetre;
	const bool small = isBullet( flown.weaponIndex );

	const Vec3 above = place + normal * reachBack;
	if( inWater( above ) )
	{
		if( !known || !flight.wet )
		{
			const Vec3 way = velocity.normalized();
			const bool slanting = way[2] < -leastSlant;
			enterWater( flight, flown.weaponIndex, slanting ? place - way * ( deepest / -way[2] ) : place + Vec3( 0, 0, deepest ), place );
		}
		return cg_impacts.integer ? Struck::water( place ) : Struck{};
	}

	Struck on = Struck::between( above, place - normal * reachOn, flown.number );
	if( hitClient )
	{
		on.what = Struck::entity( flown.otherEntityNum );
		on.place = place;
		on.normal = normal;
	}
	on.thrown = thrownWay( on.normal, velocity );
	if( small && flown.generic1 % cg.tracernum == 0 )
		Ricochets::skip( on, velocity );
	if( !cg_impacts.integer )
		return {};
	if( on.what != Struck::What::NOTHING )
		burstOf( flown.weaponIndex, on, velocity, 1.0f );
	if( !small && ( on.what == Struck::What::NOTHING || on.what == Struck::What::VEHICLE ) )
	{
		const float reach = height * airBurst;
		const int skip = hitClient ? static_cast<int>( flown.otherEntityNum ) : -1;
		const Struck under = Struck::between( above, above - Vec3( 0, 0, reach ), skip );
		if( under.what == Struck::What::GROUND || under.what == Struck::What::WATER )
			burstOf( flown.weaponIndex, under, Vec3( 0, 0, -1 ), std::max( 1.0f - ( above[2] - under.place[2] ) / reach, leastBurst ) );
	}
	return on;
}
