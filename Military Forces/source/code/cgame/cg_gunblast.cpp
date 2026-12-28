#include "cg_local.h"
#include "cg_gunblast.h"
#include "cg_puffs.h"
#include "cg_struck.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace
{
	constexpr float turn = 2.0f * std::numbers::pi_v<float>;
	constexpr float degrees = 180.0f / std::numbers::pi_v<float>;

	// the ring of dust under the muzzle, lengths in units (4.35 units = 1 metre)
	constexpr float highestMuzzle = 26.0f;	// a muzzle higher than this above the ground raises no dust
	constexpr int ringPuffs = 38;
	constexpr float ringStart = 5.0f;		// puffs start up to this far from the point below the muzzle
	constexpr float ringReach = 27.0f;
	constexpr float forwardShare = 0.75f, backShare = 0.45f;	// reach to the front / to the back, as a fraction of the reach to the sides
	constexpr float ringRadius = 2.6f, ringRadiusEnd = 8.0f;
	constexpr float ringRise = 3.5f;
	constexpr float ringDrag = 3.4f;
	constexpr float ringLife = 2.1f;		// seconds
	constexpr float ringStretch = 1.7f;
	constexpr float rippleRadius = 6.0f, rippleRadiusEnd = 24.0f, rippleAlpha = 0.6f, rippleHeight = 0.6f;
	constexpr float thinForGunner = 0.7f;
	constexpr int variants = 4, rippleVariant = 3;
	constexpr float vary = 0.25f, shadeVary = 0.08f, rollMost = 20.0f;
	constexpr float farAway = 9000.0f;	// units, no dust or smoke for guns farther from the view

	struct Loose { float puffs, alpha; };	// number of puffs as a fraction of ringPuffs / their opacity
	constexpr Loose offHard = { 0.60f, 0.36f };
	constexpr Loose loose[] = {
		/* UNSAID   */ offHard,
		/* SAND     */ { 1.00f, 0.85f },
		/* EARTH    */ { 0.90f, 0.68f },
		/* SNOW     */ { 1.00f, 0.88f },
		/* GRASS    */ { 0.70f, 0.42f },
		/* CONCRETE */ offHard,
		/* ROCK     */ offHard,
		/* METAL    */ { 0.25f, 0.12f },
	};
	static_assert( std::size( loose ) == static_cast<size_t>( GroundKind::COUNT ) );
	constexpr Loose offWater = { 1.00f, 0.40f };

	// smoke in front of the muzzle
	constexpr int muzzlePuffs = 7;
	constexpr float muzzleReach = 22.0f, muzzleRadius = 1.3f, muzzleRadiusEnd = 6.0f, muzzleLife = 1.5f, muzzleAlpha = 0.42f, muzzleSpread = 0.16f;
	const Vec3 muzzleSmoke( 0.74f, 0.71f, 0.66f );

	// shake of the view when a gun fires, strongest at the gun
	constexpr float shakeReach = 230.0f;	// units, no shake beyond this distance
	constexpr int shakeTime = 380;			// msec
	constexpr float shakePitch = 1.1f, shakeYaw = 0.45f, shakeRoll = 0.7f;		// degrees, for a view right at the gun
	constexpr float shakePerSecond = 13.0f;	// swings per second
	constexpr float shakeDrivingLess = 0.5f;	// fraction of the shake lost when the firing vehicle drives

	struct Shot
	{
		int		time = 0;
		bool	fired = false, blown = false;
	};
	Shot shots[MAX_GENTITIES];
	int shakeStart;
	float shakeStrength;
	bool shaking;

	bool counts( int entity ) { return entity >= 0 && entity < MAX_GENTITIES; }
	float varied() { return 1.0f + vary * static_cast<float>( crandom() ); }

	Vec3 barrelWay( const DrawInfo_GV_t& drawn )
	{
		const Vec3 forward( drawn.basicInfo.axis[0] ), left( drawn.basicInfo.axis[1] ), up( drawn.basicInfo.axis[2] );
		const float yaw = drawn.turretAngle / degrees, down = drawn.gunAngle / degrees;
		return ( forward * cosf( yaw ) + left * sinf( yaw ) ) * cosf( down ) - up * sinf( down );
	}

	Vec3 rotated( const Vec3& v, const Vec3& about, float angle )
	{
		return v * cosf( angle ) + about.cross( v ) * sinf( angle ) + about * ( about.dot( v ) * ( 1.0f - cosf( angle ) ) );
	}

	void colourIn( Puff& p, const Vec3& colour )
	{
		const Vec3 light = Puffs::lightAt( p.start + Vec3( 0, 0, p.radiusEnd ) );
		const float shade = 1.0f + shadeVary * crandom();
		for( int i = 0; i < 3; ++i )
			p.colour[i] = colour[i] * light[i] * shade;
	}

	void ringOfDust( const Vec3& muzzle, const Vec3& barrel, int entity, int client )
	{
		const Struck under = Struck::between( muzzle, muzzle - Vec3( 0, 0, highestMuzzle ), entity );
		const bool water = under.what == Struck::What::WATER;
		if( !water && under.what != Struck::What::GROUND )
			return;
		const size_t known = static_cast<size_t>( under.ground );
		const Loose& ground = water ? offWater : known < std::size( loose ) ? loose[known] : offHard;
		const float near = 1.0f - ( muzzle[2] - under.place[2] ) / highestMuzzle;
		const Vec3 ahead = Vec3( barrel[0], barrel[1], 0 ).normalized(), aside( -ahead[1], ahead[0], 0 );
		const int count = static_cast<int>( ringPuffs * ground.puffs );
		for( int i = 0; i < count; ++i )
		{
			const float angle = turn * ( i + random() ) / count;
			const float forward = cosf( angle ), side = sinf( angle );
			const Vec3 out = ahead * ( forward * ( forward > 0.0f ? forwardShare : backShare ) ) + aside * side;
			const Vec3 level = out.normalized();
			Puff p;
			p.birth = cg.time;
			p.life = static_cast<int>( ringLife * varied() * 1000.0f );
			p.radius = ringRadius * varied();
			p.radiusEnd = ringRadiusEnd * varied();
			p.start = under.place + level * ( ringStart * random() );
			p.travel = out * ( ringReach * sqrtf( near ) * ( 1.0f - 0.55f * random() * random() ) ) + airDrift( under.place ) * ringLife;
			p.groundStart = under.heightAt( p.start );
			p.groundEnd = under.heightAt( p.start + p.travel );
			p.start[2] = p.groundStart + p.radius * 0.6f;
			p.travel[2] = p.groundEnd - p.groundStart;
			p.drag = ringDrag;
			p.rise = ringRise * varied();
			p.drawnOut = Vec3( -level[1], level[0], 0 );
			p.stretch = ringStretch * varied();
			p.roll = rollMost * crandom();
			p.rollSpeed = rollMost * 0.5f * crandom();
			p.alpha = ground.alpha * sqrtf( near );
			p.fadeIn = 0.05f;
			p.fadePower = 1.3f;
			p.picture = water ? PuffPicture::SPRAY : PuffPicture::DUST;
			p.variant = rand() % variants;
			p.mirrored = rand() & 1;
			p.owner = client;
			p.thinForOwner = thinForGunner;
			colourIn( p, under.dust );
			Puffs::add( p );
		}
		if( water )
		{
			Puff p;
			p.birth = cg.time;
			p.life = static_cast<int>( ringLife * 1000.0f );
			p.start = under.place + Vec3( 0, 0, rippleHeight );
			p.radius = rippleRadius;
			p.radiusEnd = rippleRadiusEnd;
			p.alpha = rippleAlpha;
			p.picture = PuffPicture::FLECKS;
			p.variant = rippleVariant;
			p.lying = true;
			colourIn( p, under.dust );
			Puffs::add( p );
		}
	}

	void smokeOfMuzzle( const Vec3& muzzle, const Vec3& barrel, int client )
	{
		for( int i = 0; i < muzzlePuffs; ++i )
		{
			const float share = ( i + random() ) / muzzlePuffs;
			const Vec3 way = ( barrel + Vec3( crandom(), crandom(), crandom() ) * muzzleSpread ).normalized();
			Puff p;
			p.birth = cg.time;
			p.life = static_cast<int>( muzzleLife * varied() * 1000.0f );
			p.radius = muzzleRadius * varied();
			p.radiusEnd = muzzleRadiusEnd * varied() * ( 0.6f + 0.4f * share );
			p.start = muzzle + way * p.radius;
			p.travel = way * ( muzzleReach * share ) + airDrift( muzzle ) * muzzleLife;
			p.drag = ringDrag;
			p.rise = ringRise;
			p.drawnOut = way;
			p.stretch = ringStretch;
			p.groundStart = p.groundEnd = muzzle[2] - highestMuzzle;
			p.alpha = muzzleAlpha;
			p.fadeIn = 0.04f;
			p.fadePower = 1.6f;
			p.roll = rollMost * crandom();
			p.picture = PuffPicture::SMOKE;
			p.variant = rand() % variants;
			p.mirrored = rand() & 1;
			p.owner = client;
			p.thinForOwner = thinForGunner;
			colourIn( p, muzzleSmoke );
			Puffs::add( p );
		}
	}
}

GunBlast::Barrel GunBlast::barrelOf( const DrawInfo_GV_t& drawn )
{
	const completeVehicleData_t& veh = availableVehicles[drawn.basicInfo.vehicleIndex];
	const qhandle_t body = veh.handle[BP_GV_BODY], turret = veh.handle[BP_GV_TURRET], barrel = veh.handle[BP_GV_GUNBARREL];
	refEntity_t part[3] = {};
	VectorCopy( drawn.basicInfo.origin, part[0].origin );
	AxisCopy( drawn.basicInfo.axis, part[0].axis );
	AxisCopy( axisDefault, part[1].axis );
	RotateAroundYaw( part[1].axis, drawn.turretAngle );
	CGame::positionRotatedEntityOnTag( &part[1], &part[0], body, "tag_turret" );
	AxisCopy( axisDefault, part[2].axis );
	RotateAroundPitch( part[2].axis, drawn.gunAngle );
	CGame::positionRotatedEntityOnTag( &part[2], &part[1], turret, "tag_weap" );
	const Vec3 from( part[2].origin ), along( part[2].axis[0] );
	Vec3 mins, maxs;
	refExport.ModelBounds( barrel, mins, maxs );
	orientation_t end;
	if( refExport.LerpTag( &end, barrel, 0, 0, 1.0f, "tag_maingun" ) )
		maxs[0] = end.origin[0];
	return { from + along * mins[0], from + along * maxs[0] };
}

void GunBlast::clear()
{
	std::fill( std::begin( shots ), std::end( shots ), Shot{} );
	shaking = false;
}

void GunBlast::fired( int entity, const Vec3& place, float driving )
{
	if( counts( entity ) )
		shots[entity] = { cg.time, true, false };
	const float near = 1.0f - Puffs::distanceToView( place ) / shakeReach;
	if( !cg_gunShake.integer || near <= 0.0f )
		return;
	shaking = true;
	shakeStart = cg.time;
	shakeStrength = near * near * ( 1.0f - shakeDrivingLess * driving );
}

void GunBlast::blow( int entity, int client, const DrawInfo_GV_t& drawn )
{
	if( !counts( entity ) || !shots[entity].fired || shots[entity].blown )
		return;
	shots[entity].blown = true;
	const completeVehicleData_t& veh = availableVehicles[drawn.basicInfo.vehicleIndex];
	if( !cg_gunBlast.integer || !veh.handle[BP_GV_TURRET] || !veh.handle[BP_GV_GUNBARREL] || Puffs::distanceToView( drawn.basicInfo.origin ) > farAway )
		return;
	const Vec3 muzzle = barrelOf( drawn ).muzzle, barrel = barrelWay( drawn );
	ringOfDust( muzzle, barrel, entity, client );
	smokeOfMuzzle( muzzle, barrel, client );
}

void GunBlast::shake( refdef_t& view )
{
	const int since = cg.time - shakeStart;
	if( !shaking || !cg_gunShake.integer || since < 0 || since > shakeTime )
	{
		shaking = false;
		return;
	}
	const float left = 1.0f - static_cast<float>( since ) / shakeTime;
	const float strength = shakeStrength * left * left / degrees;
	const float phase = turn * shakePerSecond * since * 0.001f;
	const float pitch = shakePitch * strength * sinf( phase ), yaw = shakeYaw * strength * sinf( phase * 0.73f + 1.0f ), roll = shakeRoll * strength * sinf( phase * 0.87f + 2.0f );
	const Vec3 forward( view.viewaxis[0] ), aside( view.viewaxis[1] ), up( view.viewaxis[2] );
	for( vec3_t& axis : view.viewaxis )
		rotated( rotated( rotated( Vec3( axis ), aside, pitch ), up, yaw ), forward, roll ).copyTo( axis );
}
