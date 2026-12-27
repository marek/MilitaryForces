#include "cg_local.h"
#include "cg_burning.h"
#include "cg_wind.h"
#include <algorithm>
#include <cmath>

namespace
{
	const Vec3 windSampleOffset( 0.0f, 0.0f, 45.0f );	// wind is sampled this far above the fire, in units

	constexpr float tankLength = 32.0f;			// in units, a vehicle this long gets smoke and flames of size 1
	constexpr float leastSize = 0.8f, mostSize = 1.7f;	// limits of that size for short and long vehicles

	constexpr int pictures = 8;					// number of different smoke and flame pictures
	constexpr float smokeSpin = 3.0f;			// most a smoke puff spins, degrees per second (faster looks fake)
	constexpr float smokeRoll = 40.0f;			// most a smoke picture is tilted, in degrees (its light comes from above, so never upside down)

	constexpr float flicker = 28.0f, flickerVary = 0.2f;	// flame animation, pictures per second / random variation, as a fraction
	constexpr float catches = 0.12f, eaten = 0.30f;	// fraction of a flame's life in which it flares up / in which it burns away at the end

	constexpr int mostFlames = 9;						// flames on a vehicle that burns at full strength
	constexpr int flameLife = 620, flameLifeVary = 380;	// msec / random extra msec
	constexpr float leastFlame = 0.55f;			// size of the smallest flame, as a fraction of the largest
	constexpr float weakFlame = 0.35f;			// size of all flames when the fire is weakest, as a fraction of full size
	constexpr float grows = 0.65f;				// size of a new flame, as a fraction of its full size
	constexpr float standsOn = 0.72f;			// distance from the picture's centre down to the flame's foot, as a fraction of its radius
	constexpr float climbs = 0.35f;				// how far a flame rises during its life, as a fraction of its height
	constexpr float hotAirSpeed = 60.0f;			// upward speed of the hot air in units per second, sets how far a flame leans in the airflow
	constexpr float sweptBack = 0.55f;			// how strongly the airflow of a moving vehicle bends the flames, 0 to 1
	constexpr float fastest = 500.0f;			// vehicle speed at which flames are stretched the most, in units per second
	constexpr float drawnOut = 0.9f;			// how much longer a flame gets at that speed, 0.9 = 90 percent
	constexpr float flameAlpha = 0.95f, flameFadeIn = 0.22f, flameFade = 0.7f;	// opacity / fraction of its life to fade in / how fast it fades out (higher is faster)
	constexpr float forwardOfHull = 0.35f;		// flames are drawn this far towards the viewer, in flame radii, or the hull cuts into them
	constexpr float almostNoDrag = 0.01f;				// almost no drag, so flames move at a steady speed

	constexpr uint32_t step = 0x9E3779B9u;
	uint32_t mixed( uint32_t x )
	{
		x = ( x ^ ( x >> 16 ) ) * 0x7FEB352Du;
		x = ( x ^ ( x >> 15 ) ) * 0x846CA68Bu;
		return x ^ ( x >> 16 );
	}
}

Burning::Dice::Dice( int seed, int which ) : state( mixed( static_cast<uint32_t>( seed ) * step + static_cast<uint32_t>( which ) ) ) {}

float Burning::Dice::share()
{
	constexpr float whole = 4294967296.0f;
	state += step;
	return mixed( state ) / whole;
}

int Burning::Dice::below( int count )
{
	return std::min( static_cast<int>( share() * count ), count - 1 );
}

// leaves out rotor downwash, which would push the smoke into the ground
Vec3 Burning::driftAt( const Vec3& place, int time )
{
	return Wind::windAt( place + windSampleOffset, time );
}

float Burning::sizeOf( int vehicle )
{
	const completeVehicleData_t& veh = availableVehicles[vehicle];
	return std::clamp( sqrtf( ( veh.maxs[0] - veh.mins[0] ) / tankLength ), leastSize, mostSize );
}

void Burning::standsOver( Puff& puff, const Ground& ground )
{
	puff.groundStart = puff.groundEnd = ground.height;
	puff.slopeStart = puff.slopeEnd = ground.slope;
}

void Burning::dress( Puff& puff, Dice& dice )
{
	puff.picture = PuffPicture::THICK_SMOKE;
	puff.variant = dice.below( pictures );
	puff.mirrored = dice.share() < 0.5f;
	puff.roll = smokeRoll * dice.either();
	puff.rollSpeed = smokeSpin * dice.either();
}

void Burning::kindle( Puff& puff, Dice& dice, float share )
{
	puff.picture = PuffPicture::FLAME;
	puff.mirrored = dice.share() < 0.5f;
	puff.moment = fireMoments * dice.share() + ( cg.time - puff.birth ) * 0.001f * flicker * ( 1.0f + flickerVary * dice.either() );
	puff.burnt = std::max( 1.0f - share / catches, ( share - 1.0f ) / eaten + 1.0f );
	puff.burnt = std::max( puff.burnt, 0.0f );
	puff.fadeIn = almostNoDrag;
}

void Burning::flames( const Fire& fire )
{
	if( fire.strength <= 0.0f )
		return;
	const float speed = fire.velocity.length();
	const Vec3 upward = ( Vec3( 0, 0, hotAirSpeed ) - fire.velocity * sweptBack ).normalized();
	const float stretch = 1.0f + drawnOut * std::min( speed / fastest, 1.0f );
	const float strength = std::min( fire.strength, 1.0f );
	const float wanted = 1.0f + ( mostFlames - 1 ) * strength;
	for( int i = 0; i < mostFlames && i < wanted; ++i )
	{
		Dice kind( fire.seed, i );
		const int life = flameLife + static_cast<int>( flameLifeVary * kind.share() );
		const int time = cg.time + static_cast<int>( life * kind.share() );
		Dice dice( fire.seed + i, time / life );
		const int age = time % life;
		const float share = static_cast<float>( age ) / life;
		const float height = fire.height * ( leastFlame + ( 1.0f - leastFlame ) * dice.share() ) * ( weakFlame + ( 1.0f - weakFlame ) * strength ) *
			std::min( wanted - i, 1.0f ) * ( grows + ( 1.0f - grows ) * sqrtf( share ) );
		Puff p;
		p.birth = cg.time - age;
		p.life = life;
		p.picture = PuffPicture::VEHICLE_FLAME;
		p.variant = dice.below( pictures );
		p.mirrored = dice.share() < 0.5f;
		p.radius = p.radiusEnd = height * 0.5f;
		p.stretch = stretch;
		p.drawnOut = upward;
		const float sideways = dice.either(), lengthways = dice.either();
		p.start = fire.centre + fire.along * lengthways + fire.across * sideways + upward * ( p.radius * stretch * standsOn + height * climbs * share );
		p.drag = almostNoDrag;
		p.colour = Vec3( 1, 1, 1 );
		p.alpha = flameAlpha;
		p.fadeIn = flameFadeIn;
		p.fadePower = flameFade;
		standsOver( p, fire.ground );
		p.towardsViewer = forwardOfHull;
		p.owner = fire.owner;
		p.thinForOwner = fire.thinForOwner;
		Puffs::show( p );
	}
}
