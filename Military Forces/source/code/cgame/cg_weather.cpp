#include "cg_local.h"
#include "cg_weather.h"
#include "cg_airborne.h"
#include "cg_grounddrift.h"
#include "cg_skycolumns.h"
#include "cg_spells.h"
#include "cg_wind.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

// No particle is stored. Every frame computes all positions from the time and a table of random numbers

using namespace Airborne;

namespace
{
	constexpr float sightsPerDensity = 3.0f;	// haze density times the distance at which 5% of the contrast is left, the limit of visibility

	// flakes, grains or drops in a ball around a point ahead of the viewer
	struct Falling
	{
		Picture	picture;		// picture of a slow particle, a fast one is drawn as a streak
		int		count;
		float	radius;			// units, radius of the ball
		float	least, most;	// units, half the size of the smallest / largest particle
		float	fall;			// units per second it falls
		float	sway;			// units it swings to each side
		float	alpha;			// opacity, above 1 where one particle stands for several (the result is capped at 1)
		float	streaksFrom;	// units per second relative to the viewer, a faster particle is drawn as a streak
		float	shutter;		// exposure time in seconds, sets the length of a streak
		float	thins;			// how much a streak fades as it gets longer, 0 = not at all
	};

	// snow or dust blown along the ground
	struct Drifting
	{
		int		count;
		float	radius;			// units, radius of the area around the viewer
		float	length, height;	// units, half size
		float	alpha;
		float	life;			// seconds
	};

	// splashes of raindrops on the ground
	struct Splashing
	{
		int		count;
		float	radius, size, alpha, life;	// radius of the area and size in units, opacity, life in seconds
	};

	struct Kind
	{
		const char	*name;
		Vec3		colour;
		float		sight;		// metres of visibility, 0 = clear air
		float		glint;		// how much whiter the particles are than the haze
		std::array<Falling, 2>	falling;
		Drifting	drifting;
		Splashing	splashing;
	};

	constexpr float walking = 120.0f, blink = 1.0f / 90.0f;	// walking speed in units per second / exposure time in seconds

	const Kind kinds[] = {
		{ "snow", snowColour, 3000.0f, snowGlint,
			{ { { clumpPicture, 10000, 44.0f, 1.2f * mm, 12.0f * mm, 11.0f, 1.0f, 3.0f, walking, blink, 0.10f },
				{ dotPicture, 16000, 130.0f, 1.2f * mm, 10.0f * mm, 11.0f, 1.5f, 16.0f, walking, blink, 0.15f } } },
			{ 420, 560.0f, 80.0f, 9.0f, 0.60f, 9.0f }, {} },
		{ "dust", dustColour, 5000.0f, 0.0f,
			{ { { grainPicture, 4000, 60.0f, 0.5f * mm, 2.5f * mm, 0.5f, 1.0f, 5.0f, walking, blink, 0.05f }, {} } },
			{ 340, 540.0f, 95.0f, 13.0f, 0.55f, 10.0f }, {} },
		{ "rain", Vec3( 0.52f, 0.56f, 0.61f ), 2500.0f, 0.7f,
			{ { { streakPicture, 5000, 90.0f, 0.8f * mm, 1.6f * mm, 72.0f, 0.0f, 4.0f, 0.0f, 0.040f, 0.0f },
				{ streakPicture, 7000, 260.0f, 1.0f * mm, 1.6f * mm, 72.0f, 0.0f, 9.0f, 0.0f, 0.050f, 0.0f } } },
			{}, { 2400, 110.0f, 25.0f * mm, 0.9f, 0.18f } },
	};

	constexpr int paces = 8;				// number of speed groups, all particles of a group fall and drift alike
	constexpr float paceVary = 0.28f, windVary = 0.15f;	// variation between the groups, as a fraction: fall speed / wind speed
	constexpr float ahead = 0.55f;			// distance from the viewer to the middle of the ball, as a fraction of its radius
	constexpr float rimFrom = 0.55f;		// distance from the middle of the ball at which particles start to fade, as a fraction of its radius
	constexpr float clearOfEye = 6.0f, clearOfPilot = 14.0f;	// units around the viewer kept free of particles: third person / cockpit
	constexpr float crossing = 0.10f;		// seconds, particles that would pass the viewer in less time are left out, they would only flash
	constexpr float clearMost = 0.4f;		// largest free space around the viewer, as a fraction of the ball's radius
	constexpr float nearFade = 2.0f;		// particles reach full opacity at this many times the free distance
	constexpr float longestSmear = 6.0f;	// units, longest streak
	constexpr float leastPixels = 0.9f;		// pixels, smallest half size of a particle, less would flicker
	constexpr float roundTo = 0.7f, drawnFrom = 2.0f;	// length / width: drawn as a flake below the first value, as a streak above the second
	constexpr int fastestTurn = 12;			// most turns a flake makes in one loop of the sway (swayRound swings)
	constexpr float jump = 4000.0f;			// units per second, faster movement of the view is a teleport
	constexpr float steadyView = 0.08f;		// seconds to average the speed of the view over, frame times are whole msec and make it jitter
	constexpr float steadyLight = 0.5f;		// seconds to average changes of the light over
	constexpr float steadyAir = 0.7f;		// seconds to average changes of the wind over
	constexpr float steadyClear = 1.0f;		// seconds to average the speed over that sets the free space around the viewer
	constexpr float switching = 4.0f;		// seconds to fade in or out when cg_weather is changed
	constexpr float joins = 0.2f;			// fraction of all particles that are fading in at any moment while the weather builds up
	constexpr int alwaysHeaviest = 2;		// value of cg_weather that keeps the weather at full strength
	constexpr float swayRate = 1.1f, swayOther = 0.8f;		// speed of the swing along x in radians per second / speed along y as a factor of that
	constexpr int swayRound = 5;			// swings along x after which the swing along y repeats too, so that the loop has no jump
	constexpr float headOnFrom = 0.10f, headOnTo = 0.35f;	// sine of the angle between view and wisp: invisible below the first value, full above the second
	constexpr float brisk = 6.0f;			// metres per second, wind at which snow and dust drift at full strength
	constexpr float lowWind = 0.9f;			// wind near the ground, as a fraction of the map's wind (which is for a height of 10 metres)
	constexpr int mostDrifting = 512;
	constexpr float wispLift = 0.7f;		// height of a wisp's middle above the ground, as a fraction of its half height
	constexpr float steepFrom = 0.4f, steepTo = 0.8f;	// slope of the ground (rise / length) over which the drift fades out
	constexpr float driftBandFrequency = 0.0065f;		// radians per unit, sets the width of the thick and thin bands in the drift
	constexpr float darkest = 0.45f;		// light left in the deepest shade, as a fraction
	constexpr float litFromSide = 0.6f;		// how much of the directed light counts towards the brightness, as a fraction
	constexpr float longestStep = 0.25f;	// seconds, longest time step of a frame
	constexpr int mostQuads = 8192;

	constexpr float skyRadius = 512.0f;		// units, the haze is drawn behind everything, so any radius that is not clipped will do
	constexpr int skySides = 24;
	constexpr float hazeTop = 2200.0f;		// units, height of the haze layer when looking up through it
	// sine of the angle above the horizon for each ring of the sky haze
	constexpr float skySteps[] = { -1.0f, -0.12f, 0.0f, 0.03f, 0.06f, 0.10f, 0.15f, 0.22f, 0.32f, 0.46f, 0.64f, 0.84f, 1.0f };

	Batch batch( mostQuads );

	const Kind *kind;
	Vec3 colour;
	float strength, density;
	Vec3 blowing;							// smoothed wind, units per second
	Vec3 blowingLow;						// smoothed wind near the ground, units per second
	bool blowingKnown;
	Vec3 sheetAlong;						// fixed direction of the bands in the drift, far from the map's middle a small turn would move them a lot

	std::array<Vec3, paces> moved[2];		// distance each speed group has moved, wrapped to its box, for both layers of particles
	Vec3 blown;								// distance the drift along the ground has moved, wrapped to its box
	float sheetPhase;						// position of the bands in the drift, in radians
	Vec3 lastEye, eyeSpeed;					// last position of the viewer / smoothed velocity in units per second
	int lastTime;
	float brightest, light;					// brightest light found so far / smoothed light at the viewer
	float shown;							// 0 to 1, fades when cg_weather is switched on or off
	Spells spells;
	Steady heavy;
	float currentStrength;								// current strength of the weather, 0 to 1
	double playedFor;							// seconds of play, a single frame adds longestStep at most
	Lives drifters( mostDrifting );
	double lastFell;						// value of playedFor when the weather was last active
	float passingEvened;					// speed of the viewer in units per second, averaged over steadyClear

	qhandle_t particleShader, skyShader;

	float follows( float seconds, float steady ) { return 1.0f - expf( -seconds / steady ); }

	Vec3 airNow( const Vec3& eye, float seconds )
	{
		const Vec3 wind = Wind::windAt( eye, cg.time );
		const Vec3 low = Wind::openAt( eye, cg.time );
		blowing = blowingKnown ? blowing + ( wind - blowing ) * follows( seconds, steadyAir ) : wind;
		blowingLow = blowingKnown ? blowingLow + ( low - blowingLow ) * follows( seconds, steadyAir ) : low;
		if( !blowingKnown )
		{
			const Vec3 level( low[0], low[1], 0 );
			sheetAlong = level.length() > 0.0f ? level.normalized() : Vec3( 1, 0, 0 );
			blowingKnown = true;
		}
		return blowing;
	}

	View viewNow( float seconds )
	{
		View v;
		v.eye = Vec3( cg.refdef.vieworg );
		v.forward = Vec3( cg.refdef.viewaxis[0] );
		v.left = Vec3( cg.refdef.viewaxis[1] );
		v.up = Vec3( cg.refdef.viewaxis[2] );
		v.tanHalfFovX = tanf( DEG2RAD( cg.refdef.fov_x * 0.5f ) );
		v.tanHalfFovY = tanf( DEG2RAD( cg.refdef.fov_y * 0.5f ) );
		v.edgeStretch = sqrtf( 1.0f + v.tanHalfFovX * v.tanHalfFovX );
		v.pixelSize = 2.0f * v.tanHalfFovX / std::max( cg.refdef.width, 1 );
		v.nearLimit = cg.renderingThirdPerson ? clearOfEye : clearOfPilot;

		Vec3 at = v.eye, ambient, directed, from;
		float seen = 0.0f;
		if( refExport.LightForPoint( at, ambient, directed, from ) )
			for( int i = 0; i < 3; ++i )
				seen = std::max( seen, ambient[i] + litFromSide * directed[i] );
		brightest = std::max( brightest, seen );
		const float now = brightest > 0.0f ? darkest + ( 1.0f - darkest ) * seen / brightest : 1.0f;
		light = light > 0.0f ? light + ( now - light ) * follows( seconds, steadyLight ) : now;
		v.light = light;
		return v;
	}

	float share()
	{
		constexpr float byQuality[] = { 0.35f, 0.65f, 1.0f };
		return strength * byQuality[std::clamp( cg_fxQuality.integer, 0, 2 )];
	}

	float joined( int which, int count ) { return std::clamp( ( currentStrength * ( 1.0f + joins ) - static_cast<float>( which ) / count ) / joins, 0.0f, 1.0f ); }

	void addFalling( const View& view, const Falling& layer, const std::array<Vec3, paces>& gone, const Vec3& air )
	{
		const int count = std::min( static_cast<int>( layer.count * share() ), chances );
		const float radius = layer.radius, box = 2.0f * radius;
		const float clear = std::max( view.nearLimit, std::min( ( passingEvened + layer.fall ) * crossing, clearMost * layer.radius ) );
		const Vec3 middle = view.eye + view.forward * ( ahead * radius );
		const Vec3 toMiddle = middle - view.eye;
		std::array<Vec3, paces> start, smear;
		for( int i = 0; i < paces; ++i )
		{
			const float pace = 2.0f * i / ( paces - 1 ) - 1.0f;
			start[i] = gone[i] - middle;
			smear[i] = ( Vec3( air[0], air[1], air[2] - layer.fall * ( 1.0f + paceVary * pace ) ) - eyeSpeed );
			const float speed = smear[i].length();
			smear[i] *= std::clamp( ( speed - layer.streaksFrom ) * layer.shutter, 0.0f, longestSmear ) / std::max( speed, 1.0f );
		}
		constexpr float wholeSway = 2.0f * std::numbers::pi_v<float> * swayRound;
		const float seconds = static_cast<float>( fmod( cg.time * 0.001 * swayRate, wholeSway ) );

		for( int i = 0; i < count; ++i )
		{
			const Chance& c = chance[i];
			const int pace = i % paces;
			Vec3 at( c.x * box + start[pace][0], c.y * box + start[pace][1], c.z * box + start[pace][2] );
			for( int k = 0; k < 3; ++k )
				at[k] = wrapped( at[k], box );
			const float out = at.lengthSquared();
			if( out >= radius * radius )
				continue;
			Vec3 seen = at + toMiddle;
			if( !view.sees( seen, 2.0f * ( layer.most + layer.sway ) + longestSmear ) )
				continue;
			if( layer.sway > 0.0f )
			{
				seen[0] += layer.sway * sinf( seconds + c.w * 40.0f );
				seen[1] += layer.sway * sinf( seconds * swayOther + c.w * 70.0f );
			}
			const float distance = seen.length();
			if( distance <= clear )
				continue;
			const Vec3 place = view.eye + seen;
			float alpha = SkyColumns::openness( place[0], place[1], place[2] );
			if( alpha <= 0.0f )
				continue;
			alpha *= ( 1.0f - smooth( rimFrom, 1.0f, sqrtf( out ) / radius ) ) * smooth( clear, nearFade * clear, distance );

			const float natural = layer.least + ( layer.most - layer.least ) * c.w * c.w * c.w;
			const float size = std::max( natural, leastPixels * view.pixelSize * distance );
			alpha *= std::min( layer.alpha * natural / size, 1.0f ) * joined( i, count );
			if( alpha < 0.004f )
				continue;
			const Vec3& tail = smear[pace];
			Vec3 side = tail.cross( seen );
			const float across = side.length();
			side = across > 0.001f ? side / across : view.left;
			const Vec3 along = seen.cross( side ) / distance;
			const float drawn = across / ( distance * 2.0f * size );
			const float streak = layer.streaksFrom > 0.0f ? smooth( roundTo, drawnFrom, drawn ) : 1.0f;
			if( streak > 0.0f )
				batch.addQuad( view, seen - tail - along * size, seen + along * size, side * size, streakPicture, i, streak * alpha / ( 1.0f + layer.thins * drawn ), false );
			if( streak < 1.0f )
			{
				// whole turns only, or the flakes jump when the sway loops
				const float turn = c.z * 2.0f * std::numbers::pi_v<float> + static_cast<int>( ( 2.0f * c.x - 1.0f ) * fastestTurn ) * seconds / swayRound;
				const float cosine = cosf( turn ) * size, sine = sinf( turn ) * size;
				const Vec3 half = view.left * cosine + view.up * sine;
				batch.addQuad( view, seen - half, seen + half, view.up * cosine - view.left * sine, layer.picture, i, ( 1.0f - streak ) * alpha, false );
			}
		}
	}

	void addDrifting( const View& view, const Drifting& layer )
	{
		const Vec3 air( blowingLow[0], blowingLow[1], 0 );
		const float speed = air.length(), lifted = std::min( Wind::mean().length() * lowWind / ( brisk * unitsPerMetre ), 1.0f );
		const int count = std::min( static_cast<int>( layer.count * share() ), mostDrifting );
		if( speed <= 0.0f || lifted <= 0.0f )
			return;
		const Vec3 with = air / speed;
		const float radius = layer.radius, box = 2.0f * radius;
		const Vec3 middle = view.eye + Vec3( view.forward[0], view.forward[1], 0 ) * ( ahead * radius );

		for( int i = 0; i < count; ++i )
		{
			const Chance& c = chance[i];
			const auto [round, phase, begunWith, fresh] = drifters.of( i, playedFor, layer.life * ( 0.75f + 0.5f * c.w ), c.z, joined( i, count ) );
			if( begunWith <= 0.0f )
				continue;
			const Chance& spot = chance[scramble( i + round * 977u ) & ( chances - 1 )];
			const float x = wrapped( spot.x * box + blown[0] - middle[0], box ), y = wrapped( spot.y * box + blown[1] - middle[1], box );
			const float out = sqrtf( x * x + y * y );
			if( out >= radius )
				continue;
			const float worldX = middle[0] + x, worldY = middle[1] + y;
			const float length = layer.length * ( 0.6f + 0.8f * spot.z ), height = layer.height * ( 0.6f + 0.8f * c.w );
			const SkyColumns::Ground tail = SkyColumns::ground( worldX - with[0] * length, worldY - with[1] * length );
			const SkyColumns::Ground head = SkyColumns::ground( worldX + with[0] * length, worldY + with[1] * length );
			const float steep = fabsf( head.height - tail.height ) / ( 2.0f * length );
			SkyColumns::Loose middling;
			const SkyColumns::Ground middleGround = SkyColumns::ground( worldX, worldY, middling );
			const float lies = std::min( tail.sure, head.sure ) * ( 1.0f - smooth( steepFrom, steepTo, steep ) ) * ( 1.0f - middling.wall )
				* SkyColumns::evenness( tail.height, middleGround.height, head.height );
			if( lies <= 0.0f )
				continue;
			const Vec3 half( with[0] * length, with[1] * length, ( head.height - tail.height ) * 0.5f );
			const Vec3 seen = Vec3( worldX, worldY, ( head.height + tail.height ) * 0.5f + wispLift * height ) - view.eye;
			if( !view.sees( seen, 1.5f * length ) )
				continue;
			const float distance = seen.length();
			const float acrossWind = worldX * -sheetAlong[1] + worldY * sheetAlong[0];
			const float withWind = worldX * sheetAlong[0] + worldY * sheetAlong[1];
			const float thick = 0.5f + 0.5f * sinf( withWind * driftBandFrequency - sheetPhase + 2.0f * sinf( acrossWind * driftBandFrequency * 0.7f ) ) * cosf( acrossWind * driftBandFrequency * 1.6f );
			const float alpha = layer.alpha * lifted * begunWith * sinf( phase * std::numbers::pi_v<float> ) * ( 0.25f + 0.75f * thick )
				* ( 1.0f - smooth( rimFrom, 1.0f, out / radius ) ) * smooth( length + view.nearLimit, 2.2f * length + view.nearLimit, distance );
			const Vec3 side = seen.cross( half );
			const float across = side.length();
			const float faces = alpha * lies * smooth( headOnFrom, headOnTo, across / ( distance * half.length() ) );
			if( faces < 0.004f )
				continue;
			batch.addQuad( view, seen - half, seen + half, side * ( height / across ), wispPicture, i, faces, false );
		}
	}

	void addSplashing( const View& view, const Splashing& layer )
	{
		const int count = std::min( static_cast<int>( layer.count * share() ), chances );
		const float box = 2.0f * layer.radius;
		const Vec3 middle = view.eye + Vec3( view.forward[0], view.forward[1], 0 ) * ( ahead * layer.radius );
		for( int i = 0; i < count; ++i )
		{
			const float age = cg.time * 0.001f / layer.life + chance[i].z;
			const uint32_t round = static_cast<uint32_t>( age );
			const float phase = age - static_cast<float>( round );
			const Chance& spot = chance[scramble( i + round * 977u ) & ( chances - 1 )];
			const float x = wrapped( spot.x * box - middle[0], box ), y = wrapped( spot.y * box - middle[1], box );
			const float out = sqrtf( x * x + y * y );
			if( out >= layer.radius )
				continue;
			const SkyColumns::Ground ground = SkyColumns::ground( middle[0] + x, middle[1] + y );
			if( ground.sure <= 0.0f )
				continue;
			const float size = layer.size * ( 0.35f + 0.65f * phase );
			const Vec3 seen = Vec3( middle[0] + x, middle[1] + y, ground.height + size * 0.5f ) - view.eye;
			const float distance = seen.length();
			if( distance <= view.nearLimit || !view.sees( seen, size ) )
				continue;
			const Vec3 side = Vec3( 0, 0, 1 ) * ( size * 0.5f ), half = Vec3( seen[1], -seen[0], 0 ).normalized() * size;
			batch.addQuad( view, seen - half, seen + half, side, splashPicture, 0,
				layer.alpha * ground.sure * joined( i, count ) * smooth( 0.0f, 0.3f, phase ) * ( 1.0f - phase ) * smooth( view.nearLimit, nearFade * view.nearLimit, distance ) * ( 1.0f - smooth( rimFrom, 1.0f, out / layer.radius ) ), true );
		}
	}

	void addSkyHaze( const View& view )
	{
		constexpr int rings = static_cast<int>( std::size( skySteps ) );
		static std::array<polyVert_t, ( rings - 1 ) * skySides * 4> sky;
		polyVert_t *out = sky.data();
		const auto put = [&]( int ring, int side ) {
			const float rise = skySteps[ring], level = sqrtf( 1.0f - rise * rise );
			const float angle = 2.0f * std::numbers::pi_v<float> * side / skySides;
			( view.eye + Vec3( cosf( angle ) * level, sinf( angle ) * level, rise ) * skyRadius ).copyTo( out->xyz );
			out->st[0] = out->st[1] = 0.5f;
			for( int i = 0; i < 3; ++i )
				out->modulate[i] = static_cast<byte>( std::clamp( colour[i], 0.0f, 1.0f ) * 255.0f );
			const float lost = rise <= 0.0f ? smooth( 0.0f, 0.5f, shown * currentStrength ) : 1.0f - expf( -density * shown * currentStrength * hazeTop / rise );
			out->modulate[3] = static_cast<byte>( lost * 255.0f );
			++out;
		};
		for( int ring = 0; ring + 1 < rings; ++ring )
			for( int side = 0; side < skySides; ++side )
			{
				put( ring, side );
				put( ring, side + 1 );
				put( ring + 1, side + 1 );
				put( ring + 1, side );
			}
		refExport.AddPolyToScene( skyShader, 4, sky.data(), static_cast<int>( sky.size() / 4 ) );
	}

	void moveAir( const View& view, const Vec3& air, float seconds )
	{
		if( seconds > 0.0f )
		{
			const Vec3 speed = ( view.eye - lastEye ) / seconds;
			eyeSpeed = speed.length() < jump ? eyeSpeed + ( speed - eyeSpeed ) * follows( seconds, steadyView ) : Vec3();
			passingEvened += ( eyeSpeed.length() - passingEvened ) * follows( seconds, steadyClear );
			lastEye = view.eye;
		}
		if( kind->drifting.count > 0 )
		{
			blown += blowingLow * seconds;
			for( float& way : blown.v )
				way = fmodf( way, 2.0f * kind->drifting.radius );
			sheetPhase = fmodf( sheetPhase + blowingLow.length() * driftBandFrequency * seconds, 2.0f * std::numbers::pi_v<float> );
		}
		for( size_t layer = 0; layer < kind->falling.size(); ++layer )
		{
			const Falling& falling = kind->falling[layer];
			if( falling.count == 0 )
				continue;
			for( int i = 0; i < paces; ++i )
			{
				const float pace = 2.0f * i / ( paces - 1 ) - 1.0f;
				Vec3& way = moved[layer][i];
				way += ( air * ( 1.0f - windVary * pace ) - Vec3( 0, 0, falling.fall * ( 1.0f + paceVary * pace ) ) ) * seconds;
				for( float& w : way.v )
					w = fmodf( w, 2.0f * falling.radius );
			}
		}
	}
}

void Weather::load()
{
	particleShader = refExport.RegisterShader( "weather/particles" );
	skyShader = refExport.RegisterShader( "weather/skyHaze" );
	rollChances();
	SkyColumns::clear();
	brightest = light = 0.0f;
	shown = 0.0f;
	eyeSpeed = Vec3();
	passingEvened = 0.0f;
	heavy.forget();
	drifters.forget();
	playedFor = 0.0;
	lastFell = -1.0e9;
	blowingKnown = false;
	lastTime = 0;
	GroundDrift::load();
	configure();
}

void Weather::configure()
{
	const char *info = CGame::configString( CS_WEATHER );
	const auto value = [info]( const char *key ) { return Info::valueForKey( info, key ); };

	GroundDrift::configure( info );
	if( GroundDrift::any() )
		SkyColumns::survey();
	kind = nullptr;
	density = 0.0f;
	const char *name = value( "weather" );
	if( !name[0] )
		return;
	for( const Kind& known : kinds )
		if( !Q_stricmp( name, known.name ) )
			kind = &known;
	if( !kind )
	{
		CGame::printf( "Unknown weather in the map: %s\n", name );
		return;
	}
	const char *text = value( "weather_strength" );
	strength = text[0] ? std::clamp( static_cast<float>( atof( text ) ), 0.0f, 1.0f ) : 0.5f;
	colour = kind->colour;
	text = value( "weather_color" );
	if( text[0] )
		sscanf( text, "%f %f %f", &colour[0], &colour[1], &colour[2] );
	spells = Spells::of( info, "weather" );
	text = value( "weather_sight" );
	const float sight = text[0] ? static_cast<float>( atof( text ) ) : kind->sight;
	if( sight > 0.0f )
		density = sightsPerDensity / ( sight * unitsPerMetre );
	SkyColumns::survey();
}

static void addFall( const View& view, float seconds )
{
	const Vec3 air = airNow( view.eye, seconds );
	moveAir( view, air, seconds );
	if( density > 0.0f )
	{
		colour.copyTo( cg.refdef.hazeColour );
		cg.refdef.hazeDensity = density * shown * currentStrength;
		addSkyHaze( view );
	}
	// drift along the ground must come first, the last particles are lost if the renderer runs out of polygons
	batch.begin( colour, kind->glint, view.light, shown );
	if( kind->drifting.count > 0 )
		addDrifting( view, kind->drifting );
	for( size_t layer = 0; layer < kind->falling.size(); ++layer )
		if( kind->falling[layer].count > 0 )
			addFalling( view, kind->falling[layer], moved[layer], air );
	if( kind->splashing.count > 0 )
		addSplashing( view, kind->splashing );
	batch.addToScene( particleShader );
}

void Weather::addToScene()
{
	if( !kind && !GroundDrift::any() )
		return;
	const float seconds = std::clamp( ( cg.time - lastTime ) * 0.001f, 0.0f, longestStep );
	lastTime = cg.time;
	playedFor += seconds;
	shown = std::clamp( shown + ( cg_weather.integer ? seconds : -seconds ) / switching, 0.0f, 1.0f );
	const bool heaviest = cg_weather.integer == alwaysHeaviest;
	currentStrength = !kind ? 0.0f : heavy.follow( heaviest ? 1.0f : spells.at( ( cg.time - cgs.levelStartTime ) * 0.001 ), seconds );
	if( currentStrength > 0.0f )
		lastFell = playedFor;
	constexpr double settles = 13.0;	// seconds, longer than anything drifting along the ground lives
	const bool falls = kind && playedFor - lastFell < settles;
	if( shown <= 0.0f || ( !falls && !GroundDrift::any() ) )
		return;
	const View view = viewNow( seconds );
	SkyColumns::update( view.eye );
	if( GroundDrift::any() )
		GroundDrift::addToScene( view, seconds, shown, heaviest, currentStrength > 0.0f && GroundDrift::isOf( kind->name ) ? strength * currentStrength : 0.0f );
	if( falls )
		addFall( view, seconds );
}
