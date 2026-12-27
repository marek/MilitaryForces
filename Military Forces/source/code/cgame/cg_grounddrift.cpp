#include "cg_local.h"
#include "cg_grounddrift.h"
#include "cg_skycolumns.h"
#include "cg_spells.h"
#include "cg_wind.h"
#include <cmath>

using namespace Airborne;

namespace
{
	struct Matter
	{
		const char	*name;
		Vec3		colour;
		float		glint;
		float		alpha;			// opacity of one patch, several patches overlap
		float		least, most;	// smallest / largest radius of a grain, in units
		float SkyColumns::Loose::*lies;
	};
	const Matter matters[] = {
		{ "snow", snowColour, 1.0f, 0.85f, 0.5f * mm, 2.5f * mm, &SkyColumns::Loose::snow },
		{ "dust", dustColour, 0.15f, 0.80f, 0.3f * mm, 1.5f * mm, &SkyColumns::Loose::dust },
	};

	struct Patches
	{
		int		count;
		float	radius;
		float	length, width;			// half the length / half the width of an average patch, in units
		float	top;					// max height above the ground in units, most patches are lower
		float	alpha;
		float	life;					// seconds
		float	nearFrom, nearTo;		// units from the eye: invisible at nearFrom, fully visible from nearTo
		float	grazeFrom, grazeTo;		// sine of the view angle to the ground: invisible at grazeFrom, full from grazeTo
		int		pieces;
		Picture	picture;
	};
	// small patches near the viewer / large patches farther away / haze
	constexpr Patches layers[] = {
		{ 320, 400.0f, 54.0f, 12.0f, 5.0f, 0.95f, 11.0f, 35.0f, 150.0f, 0.02f, 0.08f, 3, wispPicture },
		{ 320, 1200.0f, 118.0f, 29.0f, 8.0f, 0.95f, 13.0f, 140.0f, 420.0f, 0.015f, 0.06f, 2, wispPicture },
		{ 60, 1200.0f, 200.0f, 65.0f, 9.0f, 0.60f, 15.0f, 110.0f, 420.0f, 0.015f, 0.05f, 2, streakPicture },
	};
	constexpr int mostPieces = 3;
	constexpr int mostQuads = 2400;

	constexpr int grains = 180;
	constexpr float grainRadius = 110.0f, grainTop = 14.0f;	// units from the eye / units above the ground, the space grains fly in
	constexpr int paces = 8;
	constexpr float paceVary = 0.25f;
	constexpr float grainAlpha = 7.0f;			// above 1 because each drawn grain stands for several
	constexpr float grainShutter = 1.0f / 90.0f;	// seconds of movement that a grain's streak covers
	constexpr float leastPixels = 0.7f;
	constexpr float clearOfGrain = 6.0f;

	constexpr float freshFall = 0.8f;			// extra drift in the heaviest snowfall or dust storm, 0.8 = 80 % more
	constexpr float fadingInShare = 0.25f;				// streams appear one after another as a gust grows, this fraction fades in at a time
	constexpr float faintest = 0.7f;			// opacity of a stream in the lightest gust, as a fraction of its full opacity
	constexpr float calm = 1.3f, hard = 2.4f;	// speed of the weakest / strongest gust, as a multiple of the map's wind speed

	// Snow or sand from upwind also drifts over rock and runway: units upwind / fraction that still arrives
	struct Carried { float from, share; };
	constexpr Carried carried[] = { { 70.0f, 0.80f }, { 150.0f, 0.55f } };

	struct Bend { float length, apart, reach, follows; };	// units along / across the wind, max sideways shift, speed as a fraction of the gust's
	constexpr Bend bends[] = { { 230.0f, 170.0f, 40.0f, 0.35f }, { 70.0f, 38.0f, 9.0f, 0.55f } };
	constexpr float frontLength = 520.0f, frontWidth = 210.0f;	// size of the thick and thin areas along / across the wind, in units
	constexpr float thinFrom = 0.24f, thickFrom = 0.54f, thinnest = 0.30f;
	constexpr float widened = 0.22f;			// subtracted from thinFrom and thickFrom in the strongest gust, so that thick areas merge

	constexpr float gapLength = 130.0f, gapWidth = 15.0f, gapFollows = 0.8f;	// gaps in the streams: length / width in units, speed as a fraction of the gust's
	constexpr float gapFrom = 0.30f, gapTo = 0.72f;
	constexpr float lowest = 1.5f;				// lowest height of a patch above the ground, in units
	constexpr float steepFrom = 0.5f, steepTo = 0.75f;	// rise / distance: streams start to fade / are gone, so that they stop at walls
	constexpr float rimFrom = 0.6f;
	constexpr float ahead = 0.55f;				// the drawn area is centred this far in front of the eye, as a fraction of its radius
	constexpr float fadeShare = 0.4f;				// fraction of its life in which a patch fades in, and the same to fade out
	constexpr float faintestSeen = 0.025f;
	constexpr int latticeSide = 128;			// latticeSide * latticeSide must equal chances

	const Matter *matter;
	float strength;
	Spells spells;
	using Way = std::array<double, 2>;			// x and y in units
	double gone;								// distance the wind has moved the drift so far, in units
	Way blown;									// the same as x and y
	std::array<Way, paces> grainBlown;
	std::array<Lives, std::size( layers )> lives = { Lives( layers[0].count ), Lives( layers[1].count ), Lives( layers[2].count ) };
	// opacity that the ground allows, changed slowly so that patches fade and do not pop
	struct Allowed
	{
		std::array<float, mostPieces + 1> corners = {};
		double drawn = -1.0;					// value of playedFor when the patch was last drawn
	};
	std::array<std::vector<Allowed>, std::size( layers )> allowed = { std::vector<Allowed>( layers[0].count ), std::vector<Allowed>( layers[1].count ), std::vector<Allowed>( layers[2].count ) };
	constexpr float eases = 1.0f;				// seconds in which that opacity can go from 1 to 0 or back
	double playedFor, lastBlown;				// sum of all frame times in seconds / its value at the last gust
	Steady nowSteady, levelSteady;
	Batch batch( mostQuads );
	qhandle_t shader;

	int wholeBelow( float at )
	{
		const int whole = static_cast<int>( at );
		return whole - ( at < static_cast<float>( whole ) );
	}

	// precomputed noise, repeats every latticeSide cells
	struct Cell { float level, across, up, both; };
	std::array<Cell, latticeSide * latticeSide> lattice;

	void layLattice()
	{
		const auto at = []( int column, int row ) { return chance[( row % latticeSide ) * latticeSide + column % latticeSide].x; };
		for( int row = 0; row < latticeSide; ++row )
			for( int column = 0; column < latticeSide; ++column )
			{
				const float a = at( column, row ), b = at( column + 1, row ), c = at( column, row + 1 ), d = at( column + 1, row + 1 );
				lattice[row * latticeSide + column] = { a, b - a, c - a, a - b - c + d };
			}
	}

	float hills( float x, float y )
	{
		const int left = wholeBelow( x ), low = wholeBelow( y );
		const Cell& cell = lattice[( low & ( latticeSide - 1 ) ) * latticeSide + ( left & ( latticeSide - 1 ) )];
		x -= left;
		y -= low;
		const float u = x * x * ( 3.0f - 2.0f * x ), v = y * y * ( 3.0f - 2.0f * y );
		return cell.level + u * cell.across + v * ( cell.up + u * cell.both );
	}

	struct Gust
	{
		Vec3 with, across;			// wind direction / direction to the left of it
		float speed;				// units per second
		float level;				// 0 to 1, square root of the amount of drift, so that light gusts stay visible
		float bendGone[std::size( bends )], frontGone, gapGone;	// how far each noise pattern has moved, in its own cells

		float aside( size_t bend, float ahead, float left ) const
		{
			return bends[bend].reach * ( 2.0f * hills( ahead / bends[bend].length - bendGone[bend], left / bends[bend].apart ) - 1.0f );
		}

		float gap( float ahead, float left ) const
		{
			return smooth( gapFrom, gapTo, hills( ahead / gapLength - gapGone, left / gapWidth ) );
		}

		float thick( float x, float y, float level ) const
		{
			const float ahead = x * with[0] + y * with[1], left = x * across[0] + y * across[1];
			return std::lerp( thinnest, 1.0f, smooth( thinFrom - widened * level, thickFrom - widened * level, hills( ahead / frontLength - frontGone, left / frontWidth ) ) );
		}

		static float joined( int which, int count, float level )
		{
			return std::clamp( ( level * ( 1.0f + fadingInShare ) - static_cast<float>( which ) / count ) / fadingInShare, 0.0f, 1.0f ) * std::lerp( faintest, 1.0f, level );
		}

		float looseCoverAt( float x, float y, float height, const SkyColumns::Loose& ground, float& here ) const
		{
			here = ground.*matter->lies;
			float most = here;
			for( const Carried& c : carried )
			{
				if( most >= c.share )
					break;
				const float fromX = x - with[0] * c.from, fromY = y - with[1] * c.from;
				SkyColumns::Loose upwind;
				const float rise = fabsf( height - SkyColumns::ground( fromX, fromY, upwind ).height ) / c.from;
				most = std::max( most, c.share * ( upwind.*matter->lies ) * ( 1.0f - smooth( steepFrom, steepTo, rise ) ) );
			}
			return most * ground.crossed;
		}
	};

	float quality()
	{
		constexpr float byQuality[] = { 0.35f, 0.65f, 1.0f };
		return byQuality[std::clamp( cg_fxQuality.integer, 0, 2 )];
	}

	void addPatch( const View& view, const Gust& gust, const Patches& layer, float x, float y, float middle, const Chance& c, uint32_t pick, float strongest, Allowed& allowed, float mostChange )
	{
		struct Station { Vec3 left, right; float leftAlpha, rightAlpha, lift; };
		std::array<Station, mostPieces + 1> stations;
		const int pieces = layer.pieces;
		const float length = layer.length * ( 0.5f + c.x ), width = layer.width * ( 0.5f + c.y ), over = lowest + layer.top * c.w * c.w;
		const float step = 2.0f * length / pieces;
		const Vec3 aside = gust.across * width;
		const float leftHeight = SkyColumns::ground( x + aside[0], y + aside[1] ).height, rightHeight = SkyColumns::ground( x - aside[0], y - aside[1] ).height;
		const float lies = SkyColumns::evenness( leftHeight, middle, rightHeight ) * ( 1.0f - smooth( steepFrom, steepTo, fabsf( leftHeight - rightHeight ) / ( 2.0f * width ) ) );
		const float slope = ( leftHeight - rightHeight ) * lies;
		const float bulgeAcross = std::max( middle - 0.5f * ( leftHeight + rightHeight ), 0.0f ) * lies;
		const float middleAhead = x * gust.with[0] + y * gust.with[1], left = x * gust.across[0] + y * gust.across[1];
		float before = 0.0f, level = 0.0f, reached = 1.0f;
		std::array<float, mostPieces + 1> target;
		for( int k = 0; k <= pieces; ++k )
		{
			const float on = k * step - length, ahead = middleAhead + on;
			const float px = x + gust.with[0] * on, py = y + gust.with[1] * on;
			SkyColumns::Loose loose;
			const SkyColumns::Ground ground = SkyColumns::ground( px, py, loose );
			stations[k].lift = 0.0f;
			if( k > 0 )
			{
				const float between = SkyColumns::ground( px - gust.with[0] * 0.5f * step, py - gust.with[1] * 0.5f * step ).height;
				const float bulge = between - 0.5f * ( before + ground.height );
				const float rise = fabsf( ground.height - before );
				const float passes = ( 1.0f - smooth( steepFrom, steepTo, rise / step ) ) * SkyColumns::evenness( before, between, ground.height );
				reached *= passes;
				target[k - 1] *= passes;
				stations[k].lift = std::max( bulge, 0.0f ) * passes;
				stations[k - 1].lift = std::max( stations[k - 1].lift, stations[k].lift );
				level = std::lerp( level, ground.height, passes );
			}
			else
				level = ground.height;
			before = ground.height;
			const Vec3 from( px - view.eye[0], py - view.eye[1], level + over - view.eye[2] );
			const float distance = std::max( from.length(), 1.0f );
			float here;
			target[k] = lies * reached * ground.sure * gust.looseCoverAt( px, py, ground.height, loose, here );
			const float alpha = strongest * smooth( layer.nearFrom, layer.nearTo, distance ) * smooth( layer.grazeFrom, layer.grazeTo, fabsf( from[2] ) / distance );
			const float together = gust.aside( 0, ahead, left );
			const auto side = [&]( float to, Vec3& place, float& seen ) {
				const float at = left + to * width;
				const float bent = to * width + together + gust.aside( 1, ahead, at );
				place = Vec3( px + gust.across[0] * bent, py + gust.across[1] * bent, level + 0.5f * to * slope + over );
				seen = alpha > 0.0f ? alpha * gust.gap( ahead, at ) : 0.0f;
			};
			Station& s = stations[k];
			side( 1.0f, s.left, s.leftAlpha );
			side( -1.0f, s.right, s.rightAlpha );
		}
		for( int k = 0; k <= pieces; ++k )
		{
			stations[k].left[2] += stations[k].lift + bulgeAcross;
			stations[k].right[2] += stations[k].lift + bulgeAcross;
			float& allows = allowed.corners[k];
			allows = std::clamp( target[k], allows - mostChange, allows + mostChange );
			stations[k].leftAlpha *= allows;
			stations[k].rightAlpha *= allows;
		}
		allowed.drawn = playedFor;
		const Corners at = cornersOf( layer.picture, pick, false );
		for( int k = 0; k < pieces && !batch.full(); ++k )
		{
			const Station &a = stations[k], &b = stations[k + 1];
			if( std::max( { a.leftAlpha, a.rightAlpha, b.leftAlpha, b.rightAlpha } ) < faintestSeen )
				continue;
			const float s0 = std::lerp( at.s0, at.s1, static_cast<float>( k ) / pieces ), s1 = std::lerp( at.s0, at.s1, ( k + 1.0f ) / pieces );
			batch.addCorner( a.right, s0, at.t1, a.rightAlpha );
			batch.addCorner( b.right, s1, at.t1, b.rightAlpha );
			batch.addCorner( b.left, s1, at.t0, b.leftAlpha );
			batch.addCorner( a.left, s0, at.t0, a.leftAlpha );
		}
	}

	void addPatches( const View& view, const Gust& gust, const Patches& layer, uint32_t which, float seconds )
	{
		const int count = static_cast<int>( layer.count * quality() );
		const float box = 2.0f * layer.radius;
		const float blownX = static_cast<float>( fmod( blown[0], box ) ), blownY = static_cast<float>( fmod( blown[1], box ) );
		const float middleX = view.eye[0] + view.forward[0] * ahead * layer.radius, middleY = view.eye[1] + view.forward[1] * ahead * layer.radius;
		const float slack = 1.5f * layer.length + bends[0].reach;
		for( int i = 0; i < count; ++i )
		{
			const uint32_t number = i + which * 4096u;
			const Chance& c = chance[number & ( chances - 1 )];
			const auto [round, phase, level, fresh] = lives[which].of( i, playedFor, layer.life * ( 0.7f + 0.6f * c.w ), c.z, gust.level );
			const float joined = gust.joined( i, count, level );
			if( joined <= 0.0f )
				continue;
			const uint32_t pick = scramble( number + round * 977u );
			const Chance& spot = chance[pick & ( chances - 1 )];
			const float offX = wrapped( spot.x * box + blownX - middleX, box ), offY = wrapped( spot.y * box + blownY - middleY, box );
			const float out = offX * offX + offY * offY;
			if( out >= layer.radius * layer.radius )
				continue;
			const float x = middleX + offX - view.eye[0], y = middleY + offY - view.eye[1];
			const float worldX = view.eye[0] + x, worldY = view.eye[1] + y;
			const SkyColumns::Ground middle = SkyColumns::ground( worldX, worldY );
			const Vec3 seen( x, y, middle.height - view.eye[2] );
			const float distance = seen.length();
			if( middle.sure <= 0.0f || distance + slack < layer.nearFrom || fabsf( seen[2] ) + slack * steepFrom < layer.grazeFrom * distance || !view.sees( seen, slack ) )
				continue;
			const float alpha = layer.alpha * matter->alpha * joined * gust.thick( worldX, worldY, level ) * ( 1.0f - smooth( rimFrom, 1.0f, sqrtf( out ) / layer.radius ) )
				* smooth( 0.0f, fadeShare, phase ) * ( 1.0f - smooth( 1.0f - fadeShare, 1.0f, phase ) );
			Allowed& itsGround = allowed[which][i];
			if( alpha > faintestSeen )
				addPatch( view, gust, layer, worldX, worldY, middle.height, c, pick >> 8, alpha, itsGround, !fresh && itsGround.drawn >= playedFor - seconds ? seconds / eases : 1.0f );
		}
	}

	void addGrains( const View& view, const Gust& gust )
	{
		const int count = static_cast<int>( grains * quality() );
		const float box = 2.0f * grainRadius;
		std::array<Vec3, paces> start;
		for( int i = 0; i < paces; ++i )
			for( int axis = 0; axis < 2; ++axis )
				start[i][axis] = static_cast<float>( fmod( grainBlown[i][axis], box ) ) - view.eye[axis];
		const Vec3 streak = gust.with * ( gust.speed * grainShutter * 0.5f );
		for( int i = 0; i < count; ++i )
		{
			const float joined = gust.joined( i, count, gust.level );
			if( joined <= 0.0f )
				break;
			const Chance& c = chance[i];
			const Vec3& from = start[i % paces];
			const float x = wrapped( c.x * box + from[0], box ), y = wrapped( c.y * box + from[1], box );
			const float out = x * x + y * y;
			if( out >= grainRadius * grainRadius )
				continue;
			const float over = grainTop * c.z * c.z * c.z;
			const float worldX = view.eye[0] + x, worldY = view.eye[1] + y;
			const float thick = joined * gust.thick( worldX, worldY, gust.level );
			if( thick < faintestSeen )
				continue;
			SkyColumns::Loose loose;
			const SkyColumns::Ground ground = SkyColumns::ground( worldX, worldY, loose );
			const Vec3 seen( x, y, ground.height + over - view.eye[2] );
			const float distance = seen.length();
			if( ground.sure <= 0.0f || distance >= grainRadius || !view.sees( seen, clearOfGrain ) )
				continue;
			const float clear = std::max( view.nearLimit, clearOfGrain );
			const float natural = matter->least + ( matter->most - matter->least ) * c.w * c.w;
			const float size = std::max( natural, leastPixels * view.pixelSize * distance );
			float here;
			const float alpha = std::min( grainAlpha * natural / size, 1.0f ) * thick * ground.sure * gust.looseCoverAt( worldX, worldY, ground.height, loose, here )
				* smooth( clear, 2.0f * clear, distance ) * ( 1.0f - smooth( rimFrom, 1.0f, distance / grainRadius ) );
			if( alpha < faintestSeen )
				continue;
			Vec3 side = seen.cross( streak );
			const float across = side.length();
			side = across > 0.001f ? side / across : view.left;
			const Vec3 half = streak + gust.with * size;
			batch.addQuad( view, seen - half, seen + half, side * size, streakPicture, i, alpha, false );
		}
	}
}

void GroundDrift::load()
{
	shader = refExport.RegisterShader( "weather/particles" );
	layLattice();
	gone = playedFor = 0.0;
	lastBlown = -1.0e9;
	blown = {};
	grainBlown = {};
	for( Lives& layer : lives )
		layer.forget();
	nowSteady.forget();
	levelSteady.forget();
}

void GroundDrift::configure( const char *info )
{
	matter = nullptr;
	const char *name = Info::valueForKey( info, "drift" );
	if( !name[0] )
		return;
	for( const Matter& known : matters )
		if( !Q_stricmp( name, known.name ) )
			matter = &known;
	if( !matter )
	{
		CGame::printf( "Unknown drift in the map: %s\n", name );
		return;
	}
	constexpr float usualStrength = 0.5f;
	const char *text = Info::valueForKey( info, "drift_strength" );
	strength = text[0] ? std::clamp( static_cast<float>( atof( text ) ), 0.0f, 1.0f ) : usualStrength;
	spells = Spells::of( info, "drift" );
	// use another seed, or gusts always come at the same time as the atmospherics
	constexpr uint32_t otherSpells = 0x5bd1e995u;
	spells.seed = scramble( spells.seed ^ otherSpells );
}

bool GroundDrift::any() { return matter != nullptr; }

bool GroundDrift::isOf( const char *weather ) { return matter && !Q_stricmp( weather, matter->name ); }

void GroundDrift::addToScene( const View& view, float seconds, float shown, bool heaviest, float falling )
{
	const float now = nowSteady.follow( heaviest ? 1.0f : spells.at( ( cg.time - cgs.levelStartTime ) * 0.001 ), seconds );
	const float amount = strength * now * ( 1.0f + freshFall * falling );
	Gust gust;
	gust.level = levelSteady.follow( sqrtf( std::min( amount / ( 1.0f + freshFall ), 1.0f ) ), seconds );
	playedFor += seconds;
	if( gust.level > 0.0f )
		lastBlown = playedFor;
	constexpr double settles = 20.0;	// seconds to keep drawing after a gust, longer than any patch lives
	const Vec3 wind = Wind::mean();
	const float mean = wind.length();
	if( playedFor - lastBlown > settles || mean <= 0.0f )
		return;
	gust.with = wind / mean;
	gust.across = Vec3( -gust.with[1], gust.with[0], 0.0f );
	gust.speed = mean * std::lerp( calm, hard, now );
	gone += gust.speed * seconds;
	for( int axis = 0; axis < 2; ++axis )
	{
		const double way = gust.with[axis] * gust.speed * seconds;
		blown[axis] += way;
		for( int i = 0; i < paces; ++i )
			grainBlown[i][axis] += way * ( 1.0f + paceVary * ( 2.0f * i / ( paces - 1 ) - 1.0f ) );
	}
	for( size_t i = 0; i < std::size( bends ); ++i )
		gust.bendGone[i] = static_cast<float>( fmod( gone * bends[i].follows / bends[i].length, latticeSide ) );
	gust.gapGone = static_cast<float>( fmod( gone * gapFollows / gapLength, latticeSide ) );
	gust.frontGone = static_cast<float>( fmod( gone / frontLength, latticeSide ) );

	batch.begin( matter->colour, matter->glint, view.light, shown );
	for( uint32_t which = 0; which < std::size( layers ); ++which )
		addPatches( view, gust, layers[which], which, seconds );
	addGrains( view, gust );
	batch.addToScene( shader );
}
