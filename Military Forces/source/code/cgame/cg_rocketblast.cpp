#include "cg_local.h"
#include "cg_rocketblast.h"
#include "cg_gunblast.h"
#include "cg_puffs.h"
#include "cg_struck.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <iterator>
#include <numbers>

namespace
{
	constexpr float farAway = 12000.0f;		// units, launchers farther from the view make no blast
	constexpr float blastReach = 60.0f;		// units behind the launcher in which the blast still stirs up the ground
	constexpr float vary = 0.25f, shadeVary = 0.08f, rollMost = 20.0f;
	constexpr float thinForDriver = 0.45f;
	constexpr int variants = 4;

	// flame out of the back of the tube, lengths in units, times in seconds
	constexpr int flamePuffs = 6, flameVariants = 8;
	constexpr float flameLength = 20.0f, flameRadius = 3.2f, flameRadiusEnd = 6.5f, flameLife = 0.35f, flameStretch = 1.9f;
	// balls of fire that roll away over the ground
	constexpr int ballPuffs = 6;
	constexpr float ballReach = 48.0f, ballRadius = 4.0f, ballRadiusEnd = 11.0f, ballLife = 0.7f, ballBurnt = 0.25f;

	// the wave of dust, it goes back and to both sides
	constexpr int wavePuffs = 14;
	constexpr float waveFan = 1.45f;		// radians to each side
	constexpr float waveReach = 85.0f, waveRadius = 4.0f, waveRadiusEnd = 17.0f, waveLife = 3.6f, waveDrag = 1.9f, waveRise = 7.0f, waveStretch = 1.5f;

	// dirt thrown up
	constexpr int jets = 5, clods = 6;
	constexpr float thrownReach = 48.0f, thrownRadius = 3.0f, thrownRadiusEnd = 9.0f, thrownDrag = 2.0f, thrownFall = 38.0f, thrownLife = 1.5f;
	constexpr float thrownShade = 0.62f;	// fresh dirt is darker than the dust
	constexpr float thrownUpLeast = 0.5f, thrownUpMost = 1.4f;		// upwards for each unit backwards

	// smoke that stays around the vehicle
	constexpr int smokePuffs = 9;
	constexpr float smokeReach = 55.0f, smokeRadius = 6.0f, smokeRadiusEnd = 28.0f, smokeLife = 7.0f, smokeRise = 16.0f, smokeAlpha = 0.60f;
	const Vec3 smokeColour( 0.80f, 0.78f, 0.75f );

	struct Loose { float puffs, alpha, dirt; };	// dust puffs as a fraction of wavePuffs / their opacity / dirt as a fraction of jets and clods
	constexpr Loose offHard = { 0.80f, 0.60f, 0.60f };
	constexpr Loose loose[] = {
		/* UNSAID   */ offHard,
		/* SAND     */ { 1.00f, 0.85f, 1.00f },
		/* EARTH    */ { 0.95f, 0.72f, 1.00f },
		/* SNOW     */ { 1.00f, 0.88f, 1.00f },
		/* GRASS    */ { 0.80f, 0.50f, 0.80f },
		/* CONCRETE */ offHard,
		/* ROCK     */ offHard,
		/* METAL    */ { 0.30f, 0.15f, 0.00f },
	};
	static_assert( std::size( loose ) == static_cast<size_t>( GroundKind::COUNT ) );
	constexpr Loose offWater = { 1.00f, 0.45f, 0.60f };

	std::bitset<MAX_GENTITIES> waiting;

	bool counts( int entity ) { return entity >= 0 && entity < MAX_GENTITIES; }
	float varied() { return 1.0f + vary * static_cast<float>( crandom() ); }
	Vec3 anyWay() { return Vec3( crandom(), crandom(), crandom() ); }

	struct Blast
	{
		Vec3	from, back;		// the open back of the launcher / unit vector out of it
		Vec3	level, aside;	// the same direction along the ground / at right angles to it
		Struck	under;			// where the blast meets the ground
		float	near = 0.0f;	// 1 = the ground is right behind the launcher, 0 = out of reach
		int		client;

		Blast( const GunBlast::Barrel& launcher, int entity, int clientNum )
			: from( launcher.breech ), back( ( launcher.breech - launcher.muzzle ).normalized() ), client( clientNum )
		{
			level = Vec3( back[0], back[1], 0 ).normalized();
			aside = Vec3( -level[1], level[0], 0 );
			under = Struck::between( from, from + back * blastReach, entity );
			if( under.what == Struck::What::GROUND || under.what == Struck::What::WATER )
				near = 1.0f - ( under.place - from ).length() / blastReach;
		}

		bool water() const { return under.what == Struck::What::WATER; }

		Vec3 fanned( float angle ) const { return level * cosf( angle ) + aside * sinf( angle ); }

		void add( Puff& p, float seconds, PuffPicture picture, int pictures ) const
		{
			p.birth = cg.time;
			p.life = static_cast<int>( seconds * varied() * 1000.0f );
			p.picture = picture;
			p.variant = rand() % pictures;
			p.mirrored = rand() & 1;
			p.owner = client;
			p.thinForOwner = thinForDriver;
			Puffs::add( p );
		}

		static void light( Puff& p, const Vec3& colour )
		{
			const Vec3 light = Puffs::lightAt( p.start + Vec3( 0, 0, p.radiusEnd ) );
			const float shade = 1.0f + shadeVary * crandom();
			for( int i = 0; i < 3; ++i )
				p.colour[i] = colour[i] * light[i] * shade;
		}

		void overGround( Puff& p ) const
		{
			p.groundStart = under.heightAt( p.start );
			p.groundEnd = under.heightAt( p.start + p.travel );
		}

		void flame() const
		{
			for( int i = 0; i < flamePuffs; ++i )
			{
				const float share = ( i + random() ) / flamePuffs;
				Puff p;
				p.radius = flameRadius * varied();
				p.radiusEnd = flameRadiusEnd * varied();
				p.start = from + back * ( flameLength * share );
				p.travel = back * flameLength;
				p.drawnOut = back;
				p.stretch = flameStretch;
				p.groundStart = p.groundEnd = near > 0.0f ? under.place[2] : from[2] - blastReach;
				p.colour = Vec3( 1, 1, 1 );
				p.alpha = 1.0f;
				p.fadeIn = 0.02f;
				add( p, flameLife, PuffPicture::VEHICLE_FLAME, flameVariants );
			}
		}

		void balls() const
		{
			for( int i = 0; i < ballPuffs; ++i )
			{
				const Vec3 way = fanned( waveFan * 0.6f * crandom() );
				Puff p;
				p.radius = ballRadius * varied();
				p.radiusEnd = ballRadiusEnd * varied();
				p.start = under.place + way * p.radius + Vec3( 0, 0, p.radius * 0.6f );
				p.travel = way * ( ballReach * ( 0.4f + 0.6f * random() ) );
				p.drag = waveDrag;
				p.rise = ballRadiusEnd * 0.5f;
				p.roll = 180.0f * crandom();
				p.colour = Vec3( 1, 1, 1 );
				p.alpha = near;
				p.fadeIn = 0.05f;
				p.moment = random() * fireMoments;
				p.burnt = ballBurnt * random();
				overGround( p );
				add( p, ballLife, PuffPicture::FIREBALL, 1 );
			}
		}

		void wave( const Loose& ground ) const
		{
			const int count = static_cast<int>( ceilf( wavePuffs * ground.puffs ) );
			for( int i = 0; i < count; ++i )
			{
				const Vec3 way = fanned( waveFan * ( 2.0f * ( i + random() ) / count - 1.0f ) );
				Puff p;
				p.radius = waveRadius * varied();
				p.radiusEnd = waveRadiusEnd * varied();
				p.start = under.place + way * p.radius;
				p.travel = way * ( waveReach * ( 0.45f + 0.55f * random() ) );
				p.drift = airDrift( under.place );
				overGround( p );
				p.start[2] = p.groundStart + p.radius * 0.6f;
				p.travel[2] = p.groundEnd - p.groundStart;
				p.drag = waveDrag;
				p.rise = waveRise * varied();
				p.drawnOut = way;
				p.stretch = waveStretch * varied();
				p.roll = rollMost * crandom();
				p.rollSpeed = rollMost * 0.3f * crandom();
				p.alpha = ground.alpha * sqrtf( near );
				p.fadeIn = 0.04f;
				p.fadePower = 1.3f;
				light( p, under.dust );
				add( p, waveLife, water() ? PuffPicture::SPRAY : PuffPicture::DUST, variants );
			}
		}

		void dirt( const Loose& ground ) const
		{
			const int count = static_cast<int>( ( jets + clods ) * ground.dirt );
			for( int i = 0; i < count; ++i )
			{
				const bool clod = !water() && ( i & 1 );
				const Vec3 way = ( fanned( waveFan * 0.7f * crandom() ) + Vec3( 0, 0, thrownUpLeast + ( thrownUpMost - thrownUpLeast ) * random() ) ).normalized();
				Puff p;
				p.radius = thrownRadius * varied();
				p.radiusEnd = thrownRadiusEnd * varied();
				p.start = under.place + way * p.radius;
				p.travel = way * ( thrownReach * sqrtf( near ) * varied() );
				p.drag = thrownDrag;
				p.gravity = thrownFall;
				if( !clod )
				{
					p.drawnOut = way;
					p.stretch = waveStretch;
				}
				p.roll = clod ? 180.0f * crandom() : 0.0f;
				p.rollSpeed = clod ? 40.0f * crandom() : 0.0f;
				p.alpha = 1.0f;
				p.fadeIn = 0.04f;
				p.fadePower = 0.5f;
				overGround( p );
				light( p, under.dust * ( water() ? 1.0f : thrownShade ) );
				add( p, thrownLife, water() ? PuffPicture::SPLASH : clod ? PuffPicture::CLODS : PuffPicture::JET, variants );
			}
		}

		void smoke() const
		{
			for( int i = 0; i < smokePuffs; ++i )
			{
				const Vec3 way = ( ( i & 1 ) ? back + anyWay() * 0.8f : anyWay() ).normalized();	// half of it goes back, the rest all round
				Puff p;
				p.radius = smokeRadius * varied();
				p.radiusEnd = smokeRadiusEnd * varied();
				p.start = from + back * ( p.radius * random() );
				p.travel = Vec3( way[0], way[1], fabsf( way[2] ) * 0.4f ) * ( smokeReach * ( 0.3f + 0.7f * random() ) );
				p.drift = airDrift( from );
				p.drag = waveDrag;
				p.rise = smokeRise * varied();
				p.groundStart = p.groundEnd = near > 0.0f ? under.place[2] : from[2] - blastReach;
				p.roll = rollMost * crandom();
				p.rollSpeed = 3.0f * crandom();
				p.alpha = smokeAlpha;
				p.fadeIn = 0.05f;
				p.fadePower = 1.4f;
				light( p, smokeColour );
				add( p, smokeLife, PuffPicture::SMOKE, variants );
			}
		}
	};
}

void RocketBlast::clear()
{
	waiting.reset();
}

void RocketBlast::fired( int entity )
{
	if( counts( entity ) )
		waiting.set( entity );
}

void RocketBlast::blow( int entity, int client, const DrawInfo_GV_t& drawn )
{
	if( !counts( entity ) || !waiting.test( entity ) )
		return;
	waiting.reset( entity );
	const completeVehicleData_t& veh = availableVehicles[drawn.basicInfo.vehicleIndex];
	if( !cg_gunBlast.integer || !veh.handle[BP_GV_TURRET] || !veh.handle[BP_GV_GUNBARREL] || Puffs::distanceToView( drawn.basicInfo.origin ) > farAway )
		return;
	const Blast blast( GunBlast::barrelOf( drawn ), entity, client );
	blast.smoke();
	if( blast.near > 0.0f )
	{
		const size_t known = static_cast<size_t>( blast.under.ground );
		const Loose& ground = blast.water() ? offWater : known < std::size( loose ) ? loose[known] : offHard;
		blast.wave( ground );
		blast.dirt( ground );
		if( !blast.water() )
			blast.balls();
	}
	blast.flame();
}
