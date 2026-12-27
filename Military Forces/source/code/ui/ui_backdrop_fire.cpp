// must match cgame/cg_bombfire.cpp
// don't change the order of random calls

#include "ui_backdrop.h"

namespace
{
	using namespace Backdrop;

	constexpr double COLUMN_HEIGHT = 4.4, COLUMN_DRAG = .09, FOOT_HEIGHT = .10;		// smoke rises to 4.4 burst heights, slowed by drag, and starts at 0.1
	// the fireball: smoke puffs in a ring that rolls like a smoke ring
	constexpr int BALL_PUFFS = 20;
	constexpr four_t RING = { .24, 4.5, .3, .12 };
	constexpr double RING_THICK = .55, RING_INNER = .30, TURNING = 3.2, TURNING_ENDS = 3;
	constexpr two_t BALL = { .12, .62 }, BURN = { 4.2, 9 };
	constexpr double BALL_LIFE = 36;
	// fire on a burning puff of the fireball
	constexpr double BOILS = 9, BOILS_VARY = .3, FIRE_SIZE = 1.05, FIRE_ALPHA = .98, FIRE_ASIDE = .6, LEAST_FIRE = .5;
	constexpr int FIRES_ON_PUFF = 3;
	constexpr double FIRST_DARK = .10, BURNS_LATE = 1.1, DARK_ON_TOP = .22, DARK_VARY = .12, SUNK_SIZE = .45, UNDER_FIRE = .45, MOST_TURN = 3;
	constexpr two_t SINKS = { .50, .88 };
	constexpr int COLUMN_PUFFS = 44;
	constexpr double FED_FOR = 28, COLUMN_LIFE = 37, COLUMN_STRAY = .25, NARROWS = .35, OVER_FLAMES = .12, COLUMN_BURNS = 3.4;
	constexpr two_t COLUMN = { .22, .72 };
	constexpr double SMOKE_ALPHA = .97, SMOKE_FADE = .65, SMOKE_FADE_IN = .004, SOFT_END = .1, VARY = .18, SHADE_VARY = .18, PALER = 1.4, BALL_FADE_IN = .003;
	constexpr three_t SOOT = { .15, .142, .135 };
	constexpr int FOOT_PUFFS = 11;
	constexpr double FOOT_LIFE = 4.6, FOOT_RISE = 1, FOOT_ALPHA = .92, FOOT_FADE_IN = .14, FOOT_FADE = .5, FOOT_GLOW = .1, FOOT_GLOW_FOR = 1.3;
	constexpr two_t FOOT = { .28, .5 };
	// burning fuel on the ground
	constexpr int SPOTS = 52, SPLASHES = 6, LINK_SPOTS = 9;
	constexpr double PATCH = .33, UNEVEN = .20, UNEVEN_FINE = .13, LINK_WIDE = .75, LINK_MIDDLE = .7;
	constexpr two_t SPLASH = { 1.12, 1.75 };
	constexpr double PATCH_BURNS = 36, EDGE_BURNS = .55, BURNS_VARY = .18, GOES_OUT = 5, CATCHES = .5, SPREADS = 1.3;
	constexpr double FLAME_HIGH = .32, EDGE_FLAME = .6, SPLASH_FLAME = .4, LEAST_FLAME = .45, FLAME_WEAK = .35, FLARE = 1.4, FLAME_LIFE = 1.8, FLAME_LIFE_VARY = 1;
	constexpr double FLAME_WIDE = 2.8, STREAKS = .09, STREAK_HIGH = 2.6, STREAK_TALL = 3.2, FLAME_GROWS = .65, FLAME_STANDS = .93, FLAME_ALPHA = .97;
	constexpr double FLICKER = 28, FLICKER_VARY = .2, FLAME_COMES = .12, FLAME_GOES = .30, FLAME_STRAYS = .16, MOMENTS = 64;
	constexpr int FLAME_PARTS = 4;
	constexpr double LIGHT_RADIUS = 2.6, LIGHT_ALPHA = .3, LIGHT_FLICKER = .12, FLICKER_SLOW = 11, FLICKER_FAST = 17.3;

	constexpr double GOLDEN = .381966;		// golden angle as a fraction of a full turn, spreads points evenly in a circle

	class Dice
	{
	public:
		Dice( double seed, double n ) : from_( seed * 17.13 + n * 3.71 ) {}
		double share() { return rnd( from_ + count_++ * .917 ); }
		double either() { return 2 * share() - 1; }
		int below( int m ) { return static_cast<int>( std::floor( share() * m ) ); }
		double vary( double by ) { return 1 + by * either(); }

	private:
		double	from_;
		int		count_ = 0;
	};

	three_t fuelGlow( double heat, const three_t &dark )
	{
		struct step_t { double heat; three_t colour; };
		static constexpr step_t STEPS[] = { { 1, { 1, .80, .42 } }, { .80, { 1, .50, .12 } }, { .52, { .80, .26, .04 } }, { .26, { .36, .09, .02 } } };
		const auto between = []( const three_t &a, const three_t &b, double k ) { return three_t{ mix( a[0], b[0], k ), mix( a[1], b[1], k ), mix( a[2], b[2], k ) }; };
		const step_t *above = &STEPS[0];
		if( heat >= above->heat )
			return above->colour;
		for( const step_t &step : STEPS )
		{
			if( heat >= step.heat )
				return between( step.colour, above->colour, ( heat - step.heat ) / ( above->heat - step.heat ) );
			above = &step;
		}
		return between( dark, above->colour, heat / above->heat );
	}

	double fade( double share, double fadeIn, double power )
	{
		return smooth( share / fadeIn ) * std::pow( 1 - share, power ) * smooth( ( 1 - share ) / SOFT_END );
	}

	struct spot_t { double x, depth, middle; };		// middle: 1 = centre of the burning patch, 0 = its edge, -1 = a splash outside it

	class Fire
	{
	public:
		Fire( double seed, double height, double beside, double seconds, const BombSite &site, const three_t &light )
			: seed_( seed ), beside_( beside ), seconds_( seconds ), site_( site ), light_( light ), H( height ),
			  slower( std::sqrt( height / LARGEST_BURST ) ), rises( height * COLUMN_HEIGHT ), patch( height * PATCH )
		{
			layGround();
			ball();
			column();
			foot();
			flames();
		}

		bombFire_t out;

	private:
		Dice dice( double n ) const { return Dice( seed_, n ); }

		void put( std::vector<piece_t> &layer, piece_t piece, double x, double depth, double z, double radius ) const
		{
			const three_t a = site_.put( x, depth, z );
			piece.x = a[0];
			piece.y = a[1];
			piece.w = piece.h = radius * a[2];
			piece.far = depth;
			layer.push_back( piece );
		}

		piece_t smokeOf( Dice &d, double age, double life ) const
		{
			piece_t p;
			p.as = backdropFuel_t::SMOKE;
			p.still = d.below( SMOKE_STILLS );
			p.mirrored = d.share() < .5;
			const double roll = d.either(), spin = d.either();
			p.turn = ( SMOKE_ROLL * roll + SMOKE_SPIN * spin * age ) * DEG;
			for( int i = 0; i < 3; i++ )
				p.colour[i] = SOOT[i] * light_[i] * d.vary( SHADE_VARY ) * ( 1 + PALER * age / life );
			return p;
		}

		void layGround()
		{
			Dice lay = dice( 1000 );
			const double turn = TURN * lay.share(), turnFine = TURN * lay.share();
			for( int i = 0; i < SPOTS; i++ )
			{
				const double angle = TURN * GOLDEN * i, share = std::sqrt( ( i + .5 ) / SPOTS );
				const double edge = 1 + UNEVEN * std::sin( 2 * angle + turn ) + UNEVEN_FINE * std::sin( 5 * angle + turnFine );
				spots_.push_back( { std::cos( angle ) * patch * share * edge, std::sin( angle ) * patch * share * edge, 1 - share } );
			}
			for( int i = 0; i < SPLASHES; i++ )
			{
				const double angle = TURN * lay.share(), far = patch * mix( SPLASH[0], SPLASH[1], lay.share() );
				spots_.push_back( { std::cos( angle ) * far, std::sin( angle ) * far, -1 } );
			}
			for( int i = 0; beside_ && i < LINK_SPOTS; i++ )
			{
				const double aside = lay.either(), way = lay.share();
				spots_.push_back( { beside_ * ( i + way ) / LINK_SPOTS, aside * patch * LINK_WIDE, LINK_MIDDLE * ( 1 - std::fabs( aside ) ) } );
			}
		}

		double burning( int which, double s ) const
		{
			const double middle = std::max( spots_[which].middle, 0.0 ), until = PATCH_BURNS * mix( EDGE_BURNS, 1, middle ) * dice( 2000 + which ).vary( BURNS_VARY );
			return smooth( s / ( slower * mix( SPREADS, CATCHES, middle ) ) ) * clamp( ( until - s / slower ) / GOES_OUT, 0, 1 );
		}

		void ball()
		{
			struct group_t { double depth; std::vector<piece_t> pieces; };
			std::vector<group_t> groups;
			const double ring = H * ( RING[0] * ( 1 - std::exp( -RING[1] * seconds_ / slower ) ) + RING[2] * ( 1 - std::exp( -RING[3] * seconds_ / slower ) ) );
			const double middleZ = H * FOOT_HEIGHT + rises * ( 1 - std::exp( -COLUMN_DRAG * seconds_ / slower ) );

			for( int i = 0; i < BALL_PUFFS; i++ )
			{
				Dice d = dice( i );
				const double round = TURN * ( GOLDEN * i + .1 * d.either() ), over0 = TURN * d.share(), out = mix( RING_INNER, 1, std::sqrt( d.share() ) );
				const double burns = mix( BURN[0], BURN[1], d.share() ) * slower;
				const double life = BALL_LIFE * slower * d.vary( VARY ), r0 = BALL[0] * H * d.vary( VARY ), r1 = BALL[1] * H * d.vary( VARY );
				if( seconds_ >= life )
					continue;
				const double over = over0 - TURNING * TURNING_ENDS * ( 1 - std::exp( -seconds_ / ( TURNING_ENDS * slower ) ) ), away = ring * ( out + RING_THICK * std::cos( over ) );
				const double x = std::cos( round ) * away + site_.wind( 0 ) * seconds_, depth = std::sin( round ) * away, z = middleZ + ring * RING_THICK * std::sin( over );
				const double radius = r0 + ( r1 - r0 ) * std::sqrt( seconds_ / life );
				piece_t look = smokeOf( d, seconds_, life );
				look.alpha = SMOKE_ALPHA * fade( seconds_ / life, BALL_FADE_IN, SMOKE_FADE );
				const double heat = 1 - seconds_ / burns;
				std::vector<piece_t> hot, pieces;
				if( heat > 0 )
				{
					look.colour = fuelGlow( heat * UNDER_FIRE, look.colour );
					for( int k = 0; k < FIRES_ON_PUFF; k++ )
						fireOn( i * FIRES_ON_PUFF + k, heat, radius, x, depth, z, clamp( ( z - middleZ ) / std::max( ring * RING_THICK, .2 ), -1, 1 ), look.alpha, pieces, hot );
				}
				put( pieces, look, x, depth, z, radius );
				pieces.insert( pieces.end(), hot.begin(), hot.end() );
				groups.push_back( { depth, std::move( pieces ) } );
			}
			std::ranges::stable_sort( groups, []( const group_t &a, const group_t &b ) { return a.depth > b.depth; } );
			for( const group_t &group : groups )
				out.ball.insert( out.ball.end(), group.pieces.begin(), group.pieces.end() );
		}

		void fireOn( int which, double heat, double radius, double x, double depth, double z, double top, double alpha, std::vector<piece_t> &sunken, std::vector<piece_t> &hot ) const
		{
			Dice f = dice( 3000 + which );
			double size = radius * FIRE_SIZE * mix( LEAST_FIRE, 1, f.share() );
			piece_t p;
			p.as = backdropFuel_t::BALL;
			p.mirrored = f.share() < .5;
			const double moment = MOMENTS * f.share();
			p.moment = moment + seconds_ * BOILS * f.vary( BOILS_VARY ) / slower;
			p.burnt = clamp( mix( FIRST_DARK, 1, std::pow( 1 - heat, BURNS_LATE ) ) + ( DARK_ON_TOP * top + DARK_VARY * f.either() ) * heat, 0, 1 );
			const double sunk = smooth( ( p.burnt - SINKS[0] ) / ( SINKS[1] - SINKS[0] ) );
			size *= mix( 1, SUNK_SIZE, sunk );
			const double px = x + f.either() * radius * FIRE_ASIDE * ( 1 - sunk ), pz = z + f.either() * radius * FIRE_ASIDE * ( 1 - sunk );
			const double turned = f.either(), turns = f.either();
			p.turn = ( 180 * turned + MOST_TURN * turns * seconds_ ) * DEG;
			p.kind = std::max( { light_[0], light_[1], light_[2] } );
			p.colour = light_;
			p.alpha = alpha * FIRE_ALPHA;
			put( sunk > .5 ? sunken : hot, p, px, depth, pz, size );
		}

		void column()
		{
			for( int i = 0; i < COLUMN_PUFFS; i++ )
			{
				Dice d = dice( 200 + i );
				const double born = FED_FOR * slower * i / COLUMN_PUFFS, age = seconds_ - born;
				const double life = COLUMN_LIFE * slower * d.vary( VARY ), drag = COLUMN_DRAG / slower;
				const double r0 = COLUMN[0] * H * d.vary( VARY ), r1 = COLUMN[1] * H * d.vary( VARY );
				const spot_t &from = spots_[d.below( static_cast<int>( spots_.size() ) )];
				const double strayX = d.either() * COLUMN_STRAY * H, strayDepth = d.either() * COLUMN_STRAY * H;
				if( age < 0 || age >= life )
					continue;
				const double way = 1 - std::exp( -age * drag ), burns = std::max( COLUMN_BURNS * slower - born, 0.0 );
				piece_t look = smokeOf( d, age, life );
				if( age < burns )
					look.colour = fuelGlow( ( 1 - age / burns ) * UNDER_FIRE, look.colour );
				look.alpha = SMOKE_ALPHA * fade( age / life, SMOKE_FADE_IN, SMOKE_FADE );
				put( out.column, look, from.x + ( strayX - from.x * NARROWS ) * way + site_.wind( born ) * age, from.depth + ( strayDepth - from.depth * NARROWS ) * way,
					H * OVER_FLAMES + rises * way, r0 + ( r1 - r0 ) * std::sqrt( age / life ) );
			}
		}

		void foot()
		{
			const double life = FOOT_LIFE * slower;
			for( int i = 0; i < FOOT_PUFFS; i++ )
			{
				const double time = seconds_ - life * i / FOOT_PUFFS;
				if( time < 0 )
					continue;
				Dice d = dice( 5000 + i * 97 + std::floor( time / life ) );
				const double age = std::fmod( time, life );
				const int which = d.below( static_cast<int>( spots_.size() ) );
				const spot_t &from = spots_[which];
				if( burning( which, seconds_ - age ) <= 0 || seconds_ - age > FED_FOR * slower )
					continue;
				piece_t look = smokeOf( d, age, life );
				const double r0 = FOOT[0] * H * d.vary( VARY ), r1 = FOOT[1] * H * d.vary( VARY );
				const double way = ( 1 - std::exp( -age * COLUMN_DRAG / slower ) ) / ( 1 - std::exp( -life * COLUMN_DRAG / slower ) );
				if( age < FOOT_GLOW_FOR )
					look.colour = fuelGlow( FOOT_GLOW * ( 1 - age / FOOT_GLOW_FOR ), look.colour );
				look.alpha = FOOT_ALPHA * fade( age / life, FOOT_FADE_IN, FOOT_FADE );
				put( out.foot, look, from.x * ( 1 - NARROWS * way ) + site_.wind( seconds_ - age ) * age, from.depth * ( 1 - NARROWS * way ),
					H * OVER_FLAMES + std::min( FOOT_RISE * H, rises ) * way, r0 + ( r1 - r0 ) * std::sqrt( age / life ) );
			}
		}

		void flames()
		{
			double all = 0;
			for( int i = 0; i < static_cast<int>( spots_.size() ); i++ )
			{
				const spot_t &spot = spots_[i];
				const double strength = burning( i, seconds_ );
				all += strength;
				if( strength <= 0 )
					continue;
				Dice kind = dice( 7000 + i );
				const double life = FLAME_LIFE + FLAME_LIFE_VARY * kind.share(), time = seconds_ + life * kind.share();
				Dice d = dice( 9000 + i * 131 + std::floor( time / life ) );
				if( d.share() > strength )
					continue;
				const double share = std::fmod( time, life ) / life, middle = std::max( spot.middle, 0.0 );
				const bool streak = spot.middle > 0 && d.share() < STREAKS;
				const double high = FLAME_HIGH * H * ( spot.middle < 0 ? SPLASH_FLAME : mix( EDGE_FLAME, 1, middle ) ) * mix( LEAST_FLAME, 1, d.share() ) * ( streak ? STREAK_HIGH : 1 ) *
					mix( FLAME_WEAK, 1, strength ) * ( 1 + FLARE * std::exp( -seconds_ / slower ) ) * mix( FLAME_GROWS, 1, std::sqrt( share ) );
				const int part = 1 + d.below( FLAME_PARTS );
				piece_t p;
				p.as = backdropFuel_t::FLAMES;
				p.kind = streak ? part : 0;
				p.mirrored = d.share() < .5;
				const double moment = MOMENTS * d.share();
				p.moment = moment + share * life * FLICKER * d.vary( FLICKER_VARY );
				p.burnt = std::max( { 1 - share / FLAME_COMES, ( share - 1 ) / FLAME_GOES + 1, 0.0 } );
				const double x = spot.x + d.either() * patch * FLAME_STRAYS, depth = spot.depth + d.either() * patch * FLAME_STRAYS;
				p.alpha = FLAME_ALPHA;
				put( out.flames, p, x, depth, high * .5 * FLAME_STANDS, high * .5 );
				out.flames.back().w *= streak ? 1 / STREAK_TALL : FLAME_WIDE;
			}
			std::ranges::stable_sort( out.flames, []( const piece_t &a, const piece_t &b ) { return a.far > b.far; } );

			out.strength = all / spots_.size();
			if( all > 0 )
			{
				const three_t a = site_.put( 0, 0, 0 );
				out.glows.push_back( { a[0], a[1], patch * LIGHT_RADIUS * 2 * a[2],
					LIGHT_ALPHA * out.strength * ( 1 + LIGHT_FLICKER * ( std::sin( seconds_ * FLICKER_SLOW ) + std::sin( seconds_ * FLICKER_FAST ) ) ) } );
			}
		}

		double				seed_, beside_, seconds_;
		const BombSite		&site_;
		three_t				light_;
		double				H, slower, rises, patch;
		std::vector<spot_t>	spots_;
	};
}

namespace Backdrop
{
	bombFire_t bombFire( double seed, double height, double beside, double seconds, const BombSite &site, const three_t &light )
	{
		return std::move( Fire( seed, height, beside, seconds, site, light ).out );
	}
}
