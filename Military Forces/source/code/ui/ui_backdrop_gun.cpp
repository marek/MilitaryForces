#include "ui_backdrop_vehicles.h"

namespace
{
	using namespace Backdrop;

	// recoil of a 60 ton tank on soft springs: slow, with more than one swing. In metres and seconds
	constexpr spring_t ROCK = { .72, .20 }, PRESS = { 1.15, .34 };
	constexpr double SHOVE_STRIKES = .07, SHOVE_ROLLS = 1.1, SLIDES = .33, SLIDE_BACK = .05, SLIDE_RESTS = .10, SLIDE_FORWARD = .95;

	// must match cgame/cg_gunblast.cpp
	constexpr int RING = 27, PUFFS = 7;
	constexpr double RING_START = 1.15, RING_REACH = 6.2, RING_AHEAD = .85, RING_BEHIND = .16, RING_RISE = .8, RING_LIFE = 2.1, RING_ALPHA = .68, STRETCH = 1.7, DRAG = 3.4;
	constexpr double REACH = 5.06, LIFE = 1.5, ALPHA = .42, SPREAD = .16, VARY = .25;
	constexpr two_t RING_SIZE = { .6, 1.84 }, SIZE = { .30, 1.38 };
	constexpr three_t GUN_SMOKE = { .74, .71, .66 };

	double vary( double n ) { return 1 + VARY * either( n ); }

	class Blast : public Layer
	{
	public:
		explicit Blast( const Json &l ) : of_( static_cast<int>( l["of"].number() ) ), hops_( static_cast<int>( l["hops"].number() ) ), breeze_( l ), dust_( l["dust"].number() ), dustPales_( l["dustPales"].number() ),
			thick_( l["thick"].number() ), stays_( l["stays"].number() ), lit_( l["lit"].number() ), haze_( l["haze"].number() ), tone_( l["tone"].numbers<4>() ),
			cloudPuffs_( static_cast<int>( l["lingers"]["puffs"].number() ) ), cloud_( l["lingers"] ), cloudAhead_( l["lingers"]["ahead"].number() ),
			flashColour_( l["flash"]["colour"].numbers<3>() ), burns_( l["flash"]["burns"].number( 1 ) ), glows_( l["flash"]["glows"].number( 1 ) ), flashAlpha_( l["flash"]["alpha"].number() ),
			flashLong_( l["flash"]["long"].number() ), lights_( l["flash"]["lights"].numbers<2>() ) {}

		void draw( Canvas &c, double t, const scene_t &scene ) const override
		{
			const Tank *tank = nullptr;
			for( const auto &layer : scene.layers )
			{
				if( !tank )
					tank = layer->tank( of_ );
			}
			if( !tank )
				return;
			const std::vector<double> &fires = tank->gun()->fires;
			std::vector<piece_t> pieces;
			for( size_t shot = 0; shot < fires.size(); shot++ )
			{
				if( t >= fires[shot] )
					thrownUp( pieces, *tank, scene, fires[shot], t - fires[shot], shot * 4000.0 + 50 );
			}
			if( !pieces.empty() )
			{
				const three_t here = inPainting( scene.camera, tank->muzzle( t ).at ), air = sampled( scene.painting, here[0], here[1], 3 );
				std::ranges::stable_sort( pieces, []( const piece_t &a, const piece_t &b ) { return a.far > b.far; } );
				c.fuel( pieces, { air[0], air[1], air[2], haze_ }, tone_, 1 );
			}
			for( const double at : fires )
				flash( c, *tank, scene.camera, at, t - at );
		}

	private:
		static void put( std::vector<piece_t> &pieces, const camera_t &camera, const three_t &p, double w, double h, piece_t piece, double n )
		{
			const three_t q = inPainting( camera, p );
			piece.far = p[1];
			piece.x = q[0];
			piece.y = q[1];
			piece.w = w * q[2];
			piece.h = h * q[2];
			piece.still = static_cast<int>( std::floor( rnd( n + 5 ) * SMOKE_STILLS ) );
			piece.mirrored = rnd( n + 6 ) < .5;
			pieces.push_back( piece );
		}

		void thrownUp( std::vector<piece_t> &pieces, const Tank &tank, const scene_t &scene, double fired, double age, double first ) const
		{
			const camera_t &camera = scene.camera;
			const muzzle_t m = tank.muzzle( fired - .01 );
			const three_t foot = inPainting( camera, { m.at[0], m.at[1], 0 } ), ground = sampled( scene.painting, foot[0], foot[1] + .02, 2 );
			const two_t w = breeze_.carries( fired, fired + age );
			const double slow = 1 - std::exp( -age * DRAG );

			for( int i = 0; i < RING; i++ )
			{
				const double n = first + i * 13, share = age / ( RING_LIFE * stays_ * vary( n ) );
				if( share >= 1 )
					continue;
				const double a = TURN * ( i + rnd( n + 1 ) ) / RING, f = std::cos( a ) * ( std::cos( a ) > 0 ? RING_AHEAD : RING_BEHIND ), s = std::sin( a );
				const double reach = RING_START * rnd( n + 2 ) + RING_REACH * ( 1 - .55 * rnd( n + 3 ) * rnd( n + 4 ) ) * slow;
				const three_t p = along( along( { m.at[0], m.at[1], 0 }, m.heading, f * reach ), m.heading + 90, s * reach );
				const double r = mix( RING_SIZE[0], RING_SIZE[1], std::sqrt( share ) ) * vary( n + 7 );
				piece_t piece;
				piece.turn = .35 * either( n + 9 );
				for( int k = 0; k < 3; k++ )
					piece.colour[k] = ground[k] * dustPales_ * ( 1 + .16 * ( rnd( n + 10 ) - .5 ) );
				piece.alpha = dust_ * RING_ALPHA * smooth( share / .05 ) * std::pow( 1 - share, 1.3 );
				put( pieces, camera, { p[0] + w[0] * .6, p[1] + w[1] * .6, r * .6 + RING_RISE * smooth( share ) * vary( n + 8 ) }, r * ( 1 + ( STRETCH - 1 ) * std::fabs( s ) ), r, piece, n );
			}

			const shape_t *tracks = shapeOf( tank.name() + "_tracks" );
			for( int i = 0; tracks && i < hops_; i++ )
			{
				const double n = first + 300 + i * 11, share = age / ( RING_LIFE * ( .5 + .4 * rnd( n ) ) );
				if( share >= 1 )
					continue;
				const double h = tank.way().heading;
				const three_t p = along( along( tank.way().at( fired ), h, tracks->pivot[0] + ( rnd( n + 1 ) - .5 ) * tracks->size[0] * 1.1 ), h + 90,
					( rnd( n + 2 ) < .5 ? -1 : 1 ) * tracks->size[1] * ( .5 + .25 * ( 1 - std::exp( -age * 4 ) ) ) );
				const double r = mix( .35, 1.15, std::sqrt( share ) ) * vary( n + 3 );
				piece_t piece;
				piece.turn = .3 * either( n + 5 );
				for( int k = 0; k < 3; k++ )
					piece.colour[k] = ground[k] * dustPales_ * .7;
				piece.alpha = dust_ * .38 * smooth( share / .06 ) * std::pow( 1 - share, 1.5 );
				put( pieces, camera, { p[0] + w[0] * .4, p[1] + w[1] * .4, r * .4 + .35 * smooth( share * 2 ) * rnd( n + 4 ) }, r * 2.2, r * .8, piece, n );
			}

			for( int i = 0; i < PUFFS * thick_; i++ )
			{
				const double n = first + 600 + i * 13, share = age / ( LIFE * stays_ * vary( n ) );
				if( share >= 1 )
					continue;
				const double run = ( i + rnd( n + 1 ) ) / ( PUFFS * thick_ ), r = mix( SIZE[0], SIZE[1] * ( .6 + .4 * run ), std::sqrt( share ) ) * vary( n + 7 );
				three_t p;
				for( int k = 0; k < 3; k++ )
					p[k] = m.at[k] + ( m.way[k] + SPREAD * either( n + 2 + k ) ) * ( REACH * run * slow + r * .5 ) + ( k < 2 ? w[k] : RING_RISE * smooth( share ) );
				piece_t piece;
				piece.turn = .35 * either( n + 9 );
				for( int k = 0; k < 3; k++ )
					piece.colour[k] = GUN_SMOKE[k] * lit_;
				piece.alpha = ALPHA * smooth( share / .04 ) * std::pow( 1 - share, 1.6 );
				put( pieces, camera, p, r * 1.2, r, piece, n );
			}

			const lingers_t &g = cloud_;
			for( int i = 0; i < cloudPuffs_; i++ )
			{
				const double n = first + 2000 + i * 17, share = age / ( g.life * ( .6 + .4 * rnd( n ) ) );
				if( share >= 1 )
					continue;
				const double calm = 1 - std::exp( -age / g.slows ), a = TURN * rnd( n + 1 ), reach = g.reach * std::sqrt( rnd( n + 2 ) ) * calm, high = rnd( n + 3 ), carried = 1 - g.shears + 2 * g.shears * high;
				const three_t p = along( m.at, m.heading, cloudAhead_ * rnd( n + 4 ) * calm );
				const double r = mix( g.size[0], g.size[1], std::sqrt( share ) ) * ( .75 + .5 * rnd( n + 8 ) );
				piece_t piece;
				piece.turn = .5 * either( n + 9 );
				for( int k = 0; k < 3; k++ )
					piece.colour[k] = mix( GUN_SMOKE[k] * lit_, ground[k] * dustPales_, .35 + .4 * ( 1 - high ) );
				piece.alpha = g.alpha * ( .6 + .4 * rnd( n + 10 ) ) * smooth( age / g.gathers ) * std::pow( 1 - share, 1.3 );
				put( pieces, camera, { p[0] + std::cos( a ) * reach + w[0] * carried, p[1] + std::sin( a ) * reach * .6 + w[1] * carried,
					std::max( r * .5, m.at[2] * ( 1 - high ) * ( 1 - calm * .5 ) + g.lifts * high * calm + g.climbs * age * high ) }, r * ( 1 + share ), r * ( 1 - .3 * share ), piece, n );
			}
		}

		void flash( Canvas &c, const Tank &tank, const camera_t &camera, double fired, double age ) const
		{
			if( age < 0 || age > glows_ * 5 )
				return;
			const muzzle_t m = tank.muzzle( fired - .01 );
			const double ball = std::max( 0.0, 1 - age / burns_ ), lit = std::exp( -age / glows_ );
			const three_t o = inPainting( camera, m.at ), foot = inPainting( camera, { m.at[0], m.at[1], 0 } );
			c.soft( "glow.png", flashColour_, o[0], o[1], lights_[0] * o[2] * 2, lights_[1] * o[2] * 2, flashAlpha_ * lit, true );
			c.soft( "glow.png", flashColour_, foot[0], foot[1] + .004, lights_[0] * o[2] * 1.4, lights_[1] * o[2] * .35, flashAlpha_ * lit, true );
			if( ball <= 0 )
				return;
			const three_t end = inPainting( camera, { m.at[0] + m.way[0] * flashLong_, m.at[1] + m.way[1] * flashLong_, m.at[2] + m.way[2] * flashLong_ } );
			const double turn = std::atan2( ( end[1] - o[1] ) * ASPECT, end[0] - o[0] ), length = std::hypot( end[0] - o[0], ( end[1] - o[1] ) * ASPECT ) * ( .6 + .4 * smooth( age / .04 ) );
			struct part_t { const char *picture; const three_t &colour; double from, w, h, alpha, lean; };
			for( const part_t &p : { part_t{ "puff.png", flashColour_, .42, 1.35, .85, .8, 0 }, { "puff.png", flashColour_, .30, 1.0, .60, .8, .15 }, { "puff.png", LIGHT, .28, .8, .36, .75, 0 },
				{ "glow.png", flashColour_, .32, 1.3, .80, .7, 0 }, { "glow.png", LIGHT, .16, .8, .42, .7, 0 }, { "glow.png", flashColour_, .03, .35, .9, .7, 0 } } )
				c.soft( p.picture, p.colour, o[0] + std::cos( turn ) * length * p.from, o[1] + std::sin( turn ) * length * p.from / ASPECT, p.w * length, p.h * length, p.alpha * std::sqrt( ball ), true, turn + p.lean );
		}

		int			of_, hops_;
		breeze_t	breeze_;
		double		dust_, dustPales_, thick_, stays_, lit_, haze_;
		four_t		tone_;
		int			cloudPuffs_;
		lingers_t	cloud_;
		double		cloudAhead_;
		three_t		flashColour_;
		double		burns_, glows_, flashAlpha_, flashLong_;
		two_t		lights_;
	};

	// leaves shaken loose by an explosion: each starts at a random time, flutters down and stays on the ground
	class Leaves : public Layer
	{
	public:
		explicit Leaves( const Json &l ) : count_( static_cast<int>( l["count"].number() ) ), loosened_( l["loosened"].number() ), sways_( l["sways"].number() ), over_( l["over"].numbers<2>() ), deep_( l["deep"].numbers<2>() ),
			from_( l["from"].numbers<2>() ), falls_( l["falls"].numbers<2>( { 1, 1 } ) ), size_( l["size"].numbers<2>() ), wind_( l["wind"].numbers<2>() )
		{
			for( const Json &at : l["at"].list() )
				at_.push_back( at.number() );
			for( const Json &colour : l["colours"].list() )
				colours_.push_back( colour.numbers<3>() );
			if( colours_.empty() )
				count_ = 0;
		}
		void draw( Canvas &c, double t, const scene_t &scene ) const override
		{
			for( size_t shot = 0; shot < at_.size(); shot++ )
			{
				for( int i = 0; i < count_; i++ )
				{
					const double n = shot * 900.0 + i * 19 + 7, age = t - at_[shot] - .15 - loosened_ * rnd( n ) * rnd( n + 1 );
					if( age < 0 )
						continue;
					const double falls = mix( falls_[0], falls_[1], rnd( n + 2 ) ), from = mix( from_[0], from_[1], rnd( n + 3 ) ), lands = from / falls, u = std::min( age, lands ), lies = age - lands;
					const double w = TURN * ( .45 + .4 * rnd( n + 4 ) ), start = rnd( n + 5 ) * TURN, alpha = smooth( age / .25 ) * ( 1 - smooth( ( lies - 1 ) / 2 ) );
					if( alpha <= 0 )
						continue;
					const three_t q = inPainting( scene.camera, { mix( over_[0], over_[1], rnd( n + 6 ) ) + wind_[0] * u + sways_ * std::sin( w * u + start ), mix( deep_[0], deep_[1], rnd( n + 7 ) ) + wind_[1] * u,
						std::max( .03, from - falls * u + .10 * std::cos( 2 * ( w * u + start ) ) ) } );
					const double size = c.W( mix( size_[0], size_[1], rnd( n + 8 ) ) * q[2] ), open = lies > 0 ? .3 : .25 + .75 * std::fabs( std::sin( w * u * 1.3 + start ) );
					leaf( c, c.place( q[0], q[1] ), size, open, start + ( rnd( n + 10 ) - .5 ) * 5 * u + .8 * std::sin( w * u ), colours_[static_cast<size_t>( rnd( n + 9 ) * colours_.size() )], alpha );
				}
			}
		}

	private:
		static void leaf( Canvas &c, const two_t &middle, double size, double open, double turn, const three_t &colour, double alpha )
		{
			constexpr int PARTS = 8;
			constexpr double TIP = .001;
			const double cs = std::cos( turn ), sn = std::sin( turn );
			stroke_t s;
			s.colour = colour;
			s.evenly( alpha );
			s.each = PARTS + 1;
			for( int i = 0; i <= PARTS; i++ )
			{
				const double u = static_cast<double>( i ) / PARTS, x = size * ( u - .5 ), half = std::max( 2 * u * ( 1 - u ) * .55 * size * open, TIP );
				s.sections.push_back( { { middle[0] + x * cs, middle[1] + x * sn }, { -sn * half, cs * half } } );
			}
			c.stroke( s );
		}

		int						count_;
		double					loosened_, sways_;
		two_t					over_, deep_, from_, falls_, size_, wind_;
		std::vector<double>		at_;
		std::vector<three_t>	colours_;
	};
}

namespace Backdrop
{
	double sprung( const std::vector<double> &struck, double t, const spring_t &spring )
	{
		const double d = spring.damped, w = TURN * spring.swings, wd = w * std::sqrt( 1 - d * d ), first = std::exp( -d / std::sqrt( 1 - d * d ) * std::acos( d ) ) * std::sqrt( 1 - d * d );
		double sum = 0;
		for( const double at : struck )
		{
			if( t > at )
				sum += std::exp( -d * w * ( t - at ) ) * std::sin( wd * ( t - at ) ) / first;
		}
		return sum;
	}

	gun_t::gun_t( const Json &k ) : rocks( k["rocks"].number() ), sinks( k["sinks"].number() ), shoves( k["shoves"].number() )
	{
		for( const Json &at : k["fires"].list() )
			fires.push_back( at.number() );
	}

	double gun_t::tipped( double t ) const { return rocks * sprung( fires, t, ROCK ); }
	double gun_t::pressed( double t ) const { return sinks * sprung( fires, t, PRESS ); }

	double gun_t::shoved( double t ) const
	{
		const auto way = []( double s ) { return std::exp( -s / SHOVE_ROLLS ) - std::exp( -s / SHOVE_STRIKES ); };
		const double top = std::log( SHOVE_ROLLS / SHOVE_STRIKES ) * SHOVE_STRIKES * SHOVE_ROLLS / ( SHOVE_ROLLS - SHOVE_STRIKES );
		double sum = 0;
		for( const double at : fires )
		{
			if( t > at )
				sum += shoves * way( t - at ) / way( top );
		}
		return sum;
	}

	double gun_t::slid( double t ) const
	{
		double last = -99;
		for( const double at : fires )
		{
			if( at <= t )
				last = std::max( last, at );
		}
		const double s = t - last, out = s - SLIDE_BACK - SLIDE_RESTS;
		return s < SLIDE_BACK ? SLIDES * s / SLIDE_BACK : out < 0 ? SLIDES : out < SLIDE_FORWARD ? SLIDES * ( .5 + .5 * std::cos( PI * out / SLIDE_FORWARD ) ) : 0;
	}

	std::unique_ptr<Layer> newBlast( const Json &data ) { return std::make_unique<Blast>( data ); }
	std::unique_ptr<Layer> newLeaves( const Json &data ) { return std::make_unique<Leaves>( data ); }
}
