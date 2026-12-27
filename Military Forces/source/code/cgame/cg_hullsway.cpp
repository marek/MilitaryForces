#include "cg_local.h"
#include "cg_hullsway.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace
{
	constexpr float degrees = 180.0f / std::numbers::pi_v<float>;
	constexpr float turn = 2.0f * std::numbers::pi_v<float>;

	// tilt of the hull in degrees when the vehicle accelerates, brakes and turns
	constexpr float pitchPerSpeed = 0.12f, rollPerTurn = 0.00132f, most = 3.0f;
	constexpr float stiffer = 0.2f;			// per tonne of weight, heavier vehicles tilt less
	constexpr float unknownWeight = 20.0f;	// tonnes, for vehicles without a mass in the vehicle table
	constexpr float shortStep = 0.001f, longStep = 0.25f;	// seconds: shorter frames are skipped / longer ones reset the sway

	// the spring that lets the hull swing back
	constexpr float swingsPerSecond = 1.05f;
	constexpr float dampedStanding = 0.40f, dampedDriving = 0.72f;	// damping when standing / when driving, 1 = no bounce
	constexpr float spring = turn * swingsPerSecond;

	// the kick of the main gun
	constexpr float rocks = 1.25f;			// degrees of the first swing, for a standing vehicle that weighs rocksWeight
	constexpr float rocksWeight = 60.0f;	// tonnes
	constexpr float lighterMore = 0.6f;		// exponent, higher makes light vehicles rock more
	constexpr float rocksMost = 2.3f;	// degrees, limit of the first swing
	constexpr float drivingLess = 0.5f;		// fraction of the kick lost at goodSpeed or faster
	constexpr float pushDownPerDegree = 1.1f;			// units the hull is pushed down per degree of rocking, for a gun pointing straight up
	constexpr float goodSpeed = 0.35f;		// as a fraction of the top speed
	float firstSwing( float damping ) { return expf( -damping / sqrtf( 1.0f - damping * damping ) * acosf( damping ) ); }

	float dampingAt( float driving ) { return dampedStanding + ( dampedDriving - dampedStanding ) * driving; }

	// recoil of the gun barrel
	constexpr float slides = 1.3f;			// units the barrel slides back (30 cm)
	constexpr float slidesPerLength = 0.07f;	// limit for short barrels, as a fraction of the barrel length
	constexpr float slideBack = 0.045f, slideForward = 0.5f;	// seconds to slide back / to return

	struct Swinging
	{
		float	at = 0, speed = 0;

		// exact solution of the damped spring, stable at any frame rate
		void step( float rest, float damping, float seconds )
		{
			const float swing = spring * sqrtf( 1.0f - damping * damping ), dies = damping * spring;
			const float off = at - rest, across = ( speed + dies * off ) / swing;
			const float c = cosf( swing * seconds ), s = sinf( swing * seconds ), left = expf( -dies * seconds );
			at = rest + left * ( off * c + across * s );
			speed = left * ( ( across * swing - dies * off ) * c - ( off * swing + dies * across ) * s );
		}
	};

	struct Body
	{
		int			time = 0;
		float		speed = 0, yaw = 0;
		Swinging	pitch, roll, sunk;
		int			shot = 0;			// cg.time of the last shot
		bool		sliding = false;
	};
	Body bodies[MAX_GENTITIES];

	bool counts( int entity ) { return entity >= 0 && entity < MAX_GENTITIES; }
	float weightOf( int vehicle ) { return availableVehicles[vehicle].mass > 0.0f ? availableVehicles[vehicle].mass : unknownWeight; }
	bool onGround( const entityState_t& state, int vehicle ) { return !( availableVehicles[vehicle].cat & CAT_GROUND ) || ( state.ONOFF & OO_LANDED ); }
}

void HullSway::clear()
{
	std::fill( std::begin( bodies ), std::end( bodies ), Body{} );
}

float HullSway::driving( const entityState_t& state, int vehicle )
{
	const float good = std::max( availableVehicles[vehicle].maxspeed * GROUND_SPEED_SCALE * goodSpeed, 1.0f );
	return std::min( Vec3( state.pos.trDelta ).length() / good, 1.0f );
}

void HullSway::follow( const entityState_t& state, int vehicle, Vec3& angles )
{
	if( !counts( state.number ) )
		return;
	Body& body = bodies[state.number];
	const float seconds = ( cg.time - body.time ) * 0.001f;
	Vec3 ahead;
	AngleVectors( angles, ahead, nullptr, nullptr );
	const float along = Vec3( state.pos.trDelta ).dot( ahead );
	if( seconds < 0.0f || seconds >= longStep || !onGround( state, vehicle ) )
		body.pitch = body.roll = body.sunk = Swinging{};	// no sway in the air
	else if( seconds > shortStep )
	{
		const float light = 1.0f / ( 1.0f + weightOf( vehicle ) * stiffer );
		const float gaining = ( along - body.speed ) / seconds;
		const float turning = AngleSubtract( angles[YAW], body.yaw ) / seconds;
		const float damping = dampingAt( driving( state, vehicle ) );
		// nose up is negative
		body.pitch.step( std::clamp( -gaining * pitchPerSpeed * light, -most, most ), damping, seconds );
		body.roll.step( std::clamp( turning * along * rollPerTurn * light, -most, most ), damping, seconds );
		body.sunk.step( 0.0f, damping, seconds );
	}
	if( seconds > shortStep || seconds < 0.0f )
	{
		body.speed = along;
		body.yaw = angles[YAW];
		body.time = cg.time;
	}
	angles[PITCH] += body.pitch.at;
	angles[ROLL] += body.roll.at;
}

void HullSway::kick( const entityState_t& state, int vehicle, float turret, float gun )
{
	if( !counts( state.number ) || vehicle < 0 || vehicle >= bg_numberOfVehicles )
		return;
	Body& body = bodies[state.number];
	body.shot = cg.time;
	body.sliding = true;
	if( !onGround( state, vehicle ) )
		return;
	const float swing = std::min( rocks * powf( rocksWeight / weightOf( vehicle ), lighterMore ), rocksMost );
	const float moving = driving( state, vehicle );
	const float push = swing * ( 1.0f - drivingLess * moving ) * spring / firstSwing( dampingAt( moving ) );
	const float level = cosf( gun / degrees ), raised = -sinf( gun / degrees );
	body.pitch.speed -= push * level * cosf( turret / degrees );
	body.roll.speed += push * level * sinf( turret / degrees );
	body.sunk.speed += push * pushDownPerDegree * std::max( raised, 0.0f );
}

void HullSway::aimBarrel( const entityState_t& state, const vec3_t levelAxis[3], DrawInfo_GV_t& drawn )
{
	if( !counts( state.number ) || drawn.turretGone )
		return;
	Body& body = bodies[state.number];
	const float yaw = drawn.turretAngle / degrees, down = drawn.gunAngle / degrees;
	const Vec3 barrel = ( Vec3( levelAxis[0] ) * cosf( yaw ) + Vec3( levelAxis[1] ) * sinf( yaw ) ) * cosf( down ) - Vec3( levelAxis[2] ) * sinf( down );
	const Vec3 forward( drawn.basicInfo.axis[0] ), left( drawn.basicInfo.axis[1] ), up( drawn.basicInfo.axis[2] );
	drawn.turretAngle = atan2f( barrel.dot( left ), barrel.dot( forward ) ) * degrees;
	drawn.gunAngle = -asinf( std::clamp( barrel.dot( up ), -1.0f, 1.0f ) ) * degrees;
	drawn.basicInfo.origin -= up * body.sunk.at;

	const float since = ( cg.time - body.shot ) * 0.001f;
	if( !body.sliding || since < 0.0f || since > slideBack + slideForward )
	{
		body.sliding = false;
		return;
	}
	Vec3 mins, maxs;
	refExport.ModelBounds( availableVehicles[drawn.basicInfo.vehicleIndex].handle[BP_GV_GUNBARREL], mins, maxs );
	const float returned = std::clamp( ( since - slideBack ) / slideForward, 0.0f, 1.0f );
	const float back = since < slideBack ? since / slideBack : 0.5f + 0.5f * cosf( std::numbers::pi_v<float> * returned );
	drawn.gunBack = std::min( slides, slidesPerLength * maxs[0] ) * back;
}
