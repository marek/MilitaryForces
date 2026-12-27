#include "cg_local.h"
#include "cg_burning.h"
#include "cg_heatshimmer.h"
#include "cg_vehiclefx.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	constexpr int maxWrecks = 16;				// a new wreck replaces the oldest
	constexpr int leastTime = 9000;				// least msec a wreck stays, must not be shorter than for its blown-off turret

	// fractions of the wreck's lifetime
	constexpr float burnsUntil = 0.55f, flamesUntil = 0.72f, smouldersUntil = 0.92f;	// full fire until / last flames / last smoke
	constexpr float flamesWithin = 0.8f;		// seconds until the flames are at full size
	constexpr float goneWithin = 4.0f;			// seconds the wreck takes to sink into the ground at the end

	// Smoke column. Lengths are for a tank and scale with the vehicle
	constexpr float columnPerSecond = 9.0f;		// puffs per second
	constexpr int columnReaches = 3;			// every third puff rises to the full height, the others only make the lower part dense
	constexpr float columnFoot = 0.24f;			// lifetime of those lower puffs, as a fraction of columnLife
	constexpr float columnLife = 20.0f;			// seconds
	constexpr float columnHeight = 1300.0f, smoulderHeight = 150.0f;		// height above a full fire / above a smouldering wreck, in units (4.35 units = 1 metre)
	constexpr float columnStart = 14.0f, columnEnd = 120.0f, smoulderStart = 3.0f, smoulderEnd = 20.0f;	// puff radius in units: at the start / at the end, for a full fire and for a smouldering wreck
	constexpr float columnAlpha = 0.97f, smoulderAlpha = 0.35f;											// opacity over a full fire / over a smouldering wreck
	constexpr float columnDrag = 0.045f;		// drag per second, smoke rises fast at first and slows as it cools
	constexpr float columnFade = 0.6f, columnFadeIn = 0.006f;	// how fast a puff fades out (higher is faster) / fraction of its life to fade in
	constexpr float columnStray = 0.06f;		// how far a puff drifts to the side, as a fraction of the column's height
	constexpr float columnUneven = 0.04f;		// random variation of the height, as a fraction (more looks bad at the top)
	constexpr float vary = 0.22f, shadeVary = 0.16f;	// random variation of size and lifetime / of brightness, as fractions
	constexpr float paler = 1.5f;				// how much brighter smoke gets by the end of its life, 1.5 = 150 percent
	constexpr float lowRoof = 0.85f;			// under a roof the smoke rises to this fraction of the free height
	const Vec3 soot( 0.16f, 0.152f, 0.145f ), ash( 0.42f, 0.41f, 0.40f );	// smoke colour of a full fire / of a smouldering wreck

	constexpr float flameHeight = 27.0f;		// in units, for a tank
	constexpr float hotAir = 11.0f;				// radius of the shimmering hot air over the fire, in units
	constexpr float fireball = 1.3f, fireballSeconds = 0.9f;	// extra flame height right after the explosion, 1.3 = 130 percent / seconds in which most of it is gone
	constexpr float burningLength = 0.34f, burningWidth = 0.35f, burningHeight = 0.55f;	// burning area as fractions of the hull's length / width / height
	constexpr float burningFuselage = 0.45f, burningTank = 0.24f;	// the same for aircraft: height / length (smaller, because wings and tail count in their size)

	// smoke cloud of the explosion
	constexpr int cloudPuffs = 14;
	constexpr float cloudStart = 9.0f, cloudEnd = 34.0f, cloudLife = 3.8f, cloudSpread = 24.0f, cloudRise = 70.0f, cloudDrag = 2.6f, cloudAlpha = 0.95f;	// radius at the start / at the end, seconds, spread and rise in units, drag per second, opacity

	// how a wreck falls and comes to rest
	constexpr float slowed = 0.6f;				// fraction of its speed a vehicle keeps when it explodes
	constexpr float loose = 10.0f;				// a wreck this many units above the ground falls down first
	constexpr float steep = 0.5f;				// ground with a normal z below this is too steep to lie on
	constexpr float sunk = 0.22f;				// how deep a crashed aircraft sits in the ground, as a fraction of its height
	constexpr float leansOver = 13.0f, noseDown = 7.0f;		// most degrees a crashed aircraft leans to the side / has its nose down
	constexpr float tumble = 130.0f;			// most spin while falling, in degrees per second
	constexpr float longestFall = 30.0f;		// seconds, a wreck that falls longer is removed
	constexpr float half = 0.5f;

	enum class State { FREE, FALLING, LYING, AFLOAT };

	struct Wreck
	{
		State		state = State::FREE;
		WreckLeft	left;
		int			began = 0;			// time it started to fall, in msec
		int			lay = 0;			// time it came to rest on the ground, in msec
		int			time = 0;			// msec it stays on the ground
		int			seed = 0;
		int			number = 0;			// unused entity number that holds the smoke trail of a falling wreck
		Vec3		origin, angles;
		Vec3		axis[3];
		Vec3		from, velocity;		// position and velocity at the start of the fall
		Vec3		light;				// light of the map at the wreck
		Burning::Ground	ground;
		float		room = 0;			// free height for the smoke above the wreck, in units
		float		belly = 0, height = 0;	// distance from the model's origin down to its lowest point / height of the hull, in units
	};
	std::array<Wreck, maxWrecks> wrecks;
	int counted;

	float smooth( float x )
	{
		x = std::clamp( x, 0.0f, 1.0f );
		return x * x * ( 3.0f - 2.0f * x );
	}

	float mix( float a, float b, float share ) { return a + ( b - a ) * share; }

	float burning( float share ) { return 1.0f - smooth( ( share - burnsUntil ) / ( flamesUntil - burnsUntil ) ); }
	float smoking( float share ) { return 1.0f - smooth( ( share - flamesUntil ) / ( smouldersUntil - flamesUntil ) ); }

	Burning::Ground groundAt( const Vec3& foot, const trace_t& hit )
	{
		return { foot[2], hit.startsolid ? Vec3( 0, 0, 0 ) : Puffs::slopeOf( hit ) };
	}

	void cloud( const Vec3& place, float size, const Burning::Ground& ground, int seed )
	{
		const Vec3 light = Puffs::lightAt( place );
		for( int i = 0; i < cloudPuffs; ++i )
		{
			Burning::Dice dice( seed, i );
			Puff p;
			Burning::dress( p, dice );
			p.birth = cg.time;
			p.life = static_cast<int>( cloudLife * ( 1.0f + vary * dice.either() ) * 1000.0f );
			p.start = place;
			p.travel = Vec3( dice.either(), dice.either(), dice.share() ) * ( cloudSpread * size );
			p.rise = cloudRise * size * dice.share();
			p.drag = cloudDrag;
			p.drift = Burning::driftAt( place, cg.time );
			p.radius = cloudStart * size;
			p.radiusEnd = cloudEnd * size * ( 1.0f + vary * dice.either() );
			p.alpha = cloudAlpha;
			Burning::standsOver( p, ground );
			for( int k = 0; k < 3; ++k )
				p.colour[k] = soot[k] * light[k] * ( 1.0f + shadeVary * dice.either() );
			Puffs::add( p );
		}
	}

	void turned( Wreck& wreck )
	{
		vec3_t axis[3];
		AnglesToAxis( wreck.angles, axis );
		for( int i = 0; i < 3; ++i )
			wreck.axis[i] = Vec3( axis[i] );
	}

	// false = the wreck sinks in water and is not drawn
	bool layDown( Wreck& wreck, const Vec3& foot, const trace_t& hit, bool onBelly )
	{
		const Vec3 normal = hit.startsolid ? Vec3( 0, 0, 1 ) : Vec3( hit.plane.normal );
		const completeVehicleData_t& veh = availableVehicles[wreck.left.vehicle];
		Burning::Dice dice( wreck.seed, 0 );
		if( onBelly )
		{
			const Vec3 heading( cosf( DEG2RAD( wreck.left.angles[YAW] ) ), sinf( DEG2RAD( wreck.left.angles[YAW] ) ), 0 );
			wreck.angles = Vec3( noseDown * dice.share(), 0, leansOver * dice.either() );
			vec3_t askew[3];
			AnglesToAxis( wreck.angles, askew );
			Vec3 flat[3];
			flat[2] = normal;
			flat[0] = ( heading - normal * heading.dot( normal ) ).normalized();
			flat[1] = flat[2].cross( flat[0] );
			for( int i = 0; i < 3; ++i )
				wreck.axis[i] = flat[0] * askew[i][0] + flat[1] * askew[i][1] + flat[2] * askew[i][2];
			wreck.origin = foot + normal * ( wreck.belly - sunk * wreck.height );
		}
		wreck.ground = groundAt( foot, hit );
		wreck.lay = cg.time;
		wreck.state = State::LYING;
		wreck.light = Puffs::lightAt( wreck.origin + Vec3( 0, 0, veh.maxs[2] ) );

		trace_t roof;
		const Vec3 up = wreck.origin + Vec3( 0, 0, columnHeight * Burning::sizeOf( wreck.left.vehicle ) );
		CGame::trace( &roof, wreck.origin + Vec3( 0, 0, veh.maxs[2] ), nullptr, nullptr, up, ENTITYNUM_NONE, CONTENTS_SOLID );
		wreck.room = roof.fraction < 1.0f && !roof.startsolid && !( roof.surfaceFlags & SURF_SKY ) ? ( roof.endpos[2] - wreck.origin[2] ) * lowRoof : Burning::veryFarDown;

		if( CGame::pointContents( wreck.origin + Vec3( 0, 0, veh.maxs[2] * half ), ENTITYNUM_NONE ) & MASK_WATER )
			return false;
		if( veh.cat & CAT_BOAT )
			wreck.state = State::AFLOAT;
		return true;
	}

	void drawHull( const Wreck& wreck, float sinking )
	{
		const completeVehicleData_t& veh = availableVehicles[wreck.left.vehicle];
		BasicDrawInfo_t basic{};
		basic.vehicleIndex = wreck.left.vehicle;
		basic.team = wreck.left.team;
		basic.entityNum = -1;
		basic.origin = wreck.origin - Vec3( 0, 0, sinking * ( veh.maxs[2] - veh.mins[2] ) );
		basic.angles = wreck.angles;
		basic.ONOFF = OO_LANDED;
		for( int i = 0; i < 3; ++i )
			wreck.axis[i].copyTo( basic.axis[i] );
		CGame::cg_drawBurntOut = true;
		if( veh.cat & CAT_PLANE )
		{
			DrawInfo_Plane_t info{};
			info.basicInfo = basic;
			CGame::drawPlane( &info );
		}
		else if( veh.cat & CAT_HELO )
		{
			DrawInfo_Helo_t info{};
			info.basicInfo = basic;
			CGame::drawHelo( &info );
		}
		else if( veh.cat & CAT_BOAT )
		{
			DrawInfo_Boat_t info{};
			info.basicInfo = basic;
			CGame::drawBoat( &info );
		}
		else
		{
			DrawInfo_GV_t info{};
			info.basicInfo = basic;
			info.turretAngle = wreck.left.turretAngle;
			info.gunAngle = wreck.left.gunAngle;
			info.turretGone = ( veh.flags & VF_COOKOFF ) != 0;
			CGame::drawGV( &info );
		}
		CGame::cg_drawBurntOut = false;
	}

	void explodes( const Vec3& place )
	{
		vec3_t at;
		place.copyTo( at );
		CGame::genericExplosion( at, EXPLODE_VEHICLE_DIE );
	}

	void fall( Wreck& wreck )
	{
		const float age = ( cg.time - wreck.began ) * 0.001f;
		if( age > longestFall )
		{
			wreck.state = State::FREE;
			return;
		}
		const Vec3 to = wreck.from + wreck.velocity * age - Vec3( 0, 0, half * DEFAULT_GRAVITY * age * age );
		trace_t hit;
		CGame::trace( &hit, wreck.origin, nullptr, nullptr, to, ENTITYNUM_NONE, MASK_SOLID | MASK_WATER );
		if( hit.fraction < 1.0f && !( hit.surfaceFlags & SURF_SKY ) )
		{
			const Vec3 normal( hit.plane.normal ), foot( hit.endpos );
			if( !hit.startsolid && normal[2] < steep )
			{
				const float gone = DEFAULT_GRAVITY * age;
				wreck.origin = wreck.from = foot + normal;
				wreck.velocity = Vec3( 0, 0, std::min( wreck.velocity[2] - gone, 0.0f ) );
				wreck.began = cg.time;
				return;
			}
			explodes( foot );
			cloud( foot, Burning::sizeOf( wreck.left.vehicle ), groundAt( foot, hit ), wreck.seed );
			if( ( hit.contents & MASK_WATER ) || !layDown( wreck, foot, hit, true ) )
				wreck.state = State::FREE;
			return;
		}
		wreck.origin = to;
		Burning::Dice dice( wreck.seed, 0 );
		wreck.angles = wreck.left.angles + Vec3( dice.share() * half, dice.either() * half, dice.either() ) * ( tumble * age );
		turned( wreck );

		VehicleMotion motion{};
		motion.entity = wreck.number;
		motion.vehicle = wreck.left.vehicle;
		motion.origin = wreck.origin;
		for( int i = 0; i < 3; ++i )
			motion.axis[i] = wreck.axis[i];
		motion.velocity = wreck.velocity - Vec3( 0, 0, DEFAULT_GRAVITY * age );
		motion.dead = true;
		DamageSmoke::follow( motion, DAMAGE_SHOWN_MOST );
		drawHull( wreck, 0.0f );
	}

	// puffs are worked out again each frame from the wreck's seed, none are stored
	void drawColumn( const Wreck& wreck, const Vec3& foot, float size )
	{
		const float now = ( cg.time - wreck.lay ) * 0.001f, whole = wreck.time * 0.001f;
		const int last = static_cast<int>( now * columnPerSecond );
		const int first = std::max( 0, static_cast<int>( ( now - columnLife * ( 1.0f + vary ) ) * columnPerSecond ) );
		for( int i = first; i <= last; ++i )
		{
			const float born = i / columnPerSecond;
			const float smoke = smoking( born / whole ), fire = burning( born / whole );
			if( smoke <= 0.0f )
				continue;
			Burning::Dice dice( wreck.seed, i );
			Puff p;
			p.birth = wreck.lay + static_cast<int>( born * 1000.0f );
			const float part = i % columnReaches ? columnFoot : 1.0f, life = columnLife * ( 1.0f + vary * dice.either() );
			p.life = static_cast<int>( life * part * 1000.0f );
			const float share = static_cast<float>( cg.time - p.birth ) / p.life;
			if( share < 0.0f || share >= 1.0f )
				continue;
			Burning::dress( p, dice );
			const float height = std::min( mix( smoulderHeight, columnHeight, fire ) * size, wreck.room );
			p.start = foot + ( wreck.axis[0] * dice.either() + wreck.axis[1] * dice.either() ) * ( mix( smoulderStart, columnStart, fire ) * size );
			p.travel = Vec3( dice.either() * columnStray, dice.either() * columnStray, 1.0f + columnUneven * dice.either() ) * ( height * ( 1.0f - expf( -life * part * columnDrag ) ) / ( 1.0f - expf( -columnLife * columnDrag ) ) );
			p.drag = columnDrag;
			p.drift = Burning::driftAt( foot + Vec3( 0, 0, height * half ), p.birth );	// wind when the puff was made, or the puff would jump when the wind turns
			p.radius = mix( smoulderStart, columnStart, fire ) * size * ( 1.0f + vary * dice.either() );
			p.radiusEnd = mix( p.radius, mix( smoulderEnd, columnEnd, fire ) * size * ( 1.0f + vary * dice.either() ), sqrtf( part ) );
			p.alpha = mix( smoulderAlpha, columnAlpha, fire ) * smoke;
			p.fadePower = columnFade;
			p.fadeIn = columnFadeIn;
			Burning::standsOver( p, wreck.ground );
			const float shade = ( 1.0f + shadeVary * dice.either() ) * ( 1.0f + paler * share * part );
			const Vec3 colour = lerp( ash, soot, fire );
			for( int k = 0; k < 3; ++k )
				p.colour[k] = colour[k] * wreck.light[k] * shade;
			Puffs::show( p );
		}
	}

	void lie( Wreck& wreck )
	{
		const int age = cg.time - wreck.lay;
		if( age < 0 || age >= wreck.time )
		{
			wreck.state = State::FREE;
			return;
		}
		const completeVehicleData_t& veh = availableVehicles[wreck.left.vehicle];
		const float seconds = age * 0.001f, share = static_cast<float>( age ) / wreck.time;
		const float size = Burning::sizeOf( wreck.left.vehicle );
		drawHull( wreck, smooth( 1.0f - ( wreck.time - age ) * 0.001f / goneWithin ) );

		const bool aircraft = ( veh.cat & ( CAT_PLANE | CAT_HELO ) ) != 0;
		const Vec3 foot = wreck.origin + wreck.axis[2] * ( ( aircraft ? burningFuselage : burningHeight ) * wreck.height - wreck.belly );
		drawColumn( wreck, foot, size );

		Burning::Fire fire;
		fire.centre = foot;
		const float length = veh.maxs[0] - veh.mins[0];
		fire.along = wreck.axis[0] * ( ( aircraft ? burningTank : burningLength ) * length );
		fire.across = wreck.axis[1] * ( burningWidth * std::min( veh.maxs[1], length * burningLength ) );
		fire.height = flameHeight * size * ( 1.0f + fireball * expf( -seconds / fireballSeconds ) );
		fire.strength = burning( share ) * smooth( seconds / flamesWithin + half );
		fire.ground = wreck.ground;
		fire.seed = wreck.seed;
		Burning::flames( fire );
		HeatShimmer::fire( foot, hotAir * size, fire.strength );
	}
}

void Wrecks::clear()
{
	wrecks.fill( Wreck{} );
}

void Wrecks::leave( const WreckLeft& left )
{
	if( left.vehicle < 0 )
		return;
	const completeVehicleData_t& veh = availableVehicles[left.vehicle];
	if( veh.cat & CAT_LQM )
		return;
	const float size = Burning::sizeOf( left.vehicle );

	trace_t hit;
	const Vec3 low = left.origin + Vec3( 0, 0, veh.mins[2] );
	CGame::trace( &hit, left.origin, nullptr, nullptr, left.origin - Vec3( 0, 0, Burning::veryFarDown ), ENTITYNUM_NONE, MASK_SOLID | MASK_WATER );
	const Vec3 foot = hit.startsolid ? low : Vec3( hit.endpos );
	cloud( left.origin, size, groundAt( foot, hit ), ++counted );
	if( !cg_wrecks.integer )
		return;

	Wreck* slot = &wrecks[0];
	for( Wreck& w : wrecks )
	{
		if( w.state == State::FREE )
		{
			slot = &w;
			break;
		}
		if( w.began < slot->began )
			slot = &w;
	}
	Wreck& wreck = *slot;
	wreck = Wreck{};
	wreck.left = left;
	wreck.seed = counted;
	wreck.number = MAX_GENTITIES - 1 - static_cast<int>( slot - wrecks.data() );
	wreck.began = cg.time;
	wreck.time = std::max( leastTime, cg_debrisTime.integer * 1000 );
	wreck.origin = wreck.from = left.origin;
	Vec3 hullMins, hullMaxs;
	refExport.ModelBounds( veh.handle[0], hullMins, hullMaxs );
	wreck.belly = -hullMins[2];
	wreck.height = hullMaxs[2] - hullMins[2];
	wreck.angles = left.angles;
	turned( wreck );
	if( low[2] - foot[2] > loose )
	{
		wreck.velocity = left.velocity * slowed;
		wreck.state = State::FALLING;
		return;
	}
	const bool wet = !hit.startsolid && ( hit.contents & MASK_WATER );
	if( ( wet && !( veh.cat & CAT_BOAT ) ) || !layDown( wreck, foot, hit, ( veh.cat & ( CAT_PLANE | CAT_HELO ) ) != 0 ) )
		wreck.state = State::FREE;
}

void Wrecks::addToScene()
{
	if( !cg_wrecks.integer )
		return;
	for( Wreck& wreck : wrecks )
	{
		if( wreck.state == State::FREE )
			continue;
		if( wreck.state == State::FALLING )
			fall( wreck );
		else
			lie( wreck );
	}
}
