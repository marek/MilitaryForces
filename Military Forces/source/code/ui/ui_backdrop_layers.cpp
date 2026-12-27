#include "ui_backdrop.h"
#include "ui_backdrop_vehicles.h"

namespace
{
	using namespace Backdrop;

	// returns otherwise if the value is missing or 0
	double usual( const Json &data, double otherwise )
	{
		const double v = data.number();
		return v ? v : otherwise;
	}

	class Painting : public Layer
	{
	public:
		explicit Painting( const Json &l ) : picture_{ std::string( l["picture"].text() ) + ".png" } {}
		void draw( Canvas &c, double, const scene_t & ) const override { c.painting( picture_.key() ); }
		void wants( std::vector<pictureWanted_t> &all ) const override { all.push_back( picture_ ); }

	private:
		pictureWanted_t picture_;
	};

	// parts of the painting in front of the vehicles: a separate picture, or the dark shapes inside an outline
	class Front : public Layer
	{
	public:
		explicit Front( const Json &l )
		{
			if( const Json w = l["whipped"] )
			{
				for( const Json &at : w["at"].list() )
					blows_.push_back( at.number() + w["late"].number() );
				held_ = w["held"].number();
				loose_ = w["loose"].number( 1 );
				far_ = w["far"].number();
				spring_ = { w["swings"].number( 1 ), w["damped"].number() };
			}
			if( l["cut"] )
			{
				picture_.name = std::string( l["cut"].text() ) + ".png";
				return;
			}
			picture_.name = std::string( l["picture"].text() ) + ".png";
			for( const Json &point : l["outline"].list() )
				picture_.outline.push_back( point.numbers<2>() );
			const two_t dark = l["dark"].numbers<2>();
			picture_.solid = dark[0];
			picture_.clear = dark[1];
		}
		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			const double push = far_ * sprung( blows_, t, spring_ );
			if( !push )
			{
				c.painting( picture_.key() );
				return;
			}
			const double top = std::min( held_, loose_ ), low = std::max( held_, loose_ );
			const auto free = [&]( double y ) { return push * std::pow( clamp( ( y - held_ ) / ( loose_ - held_ ), 0, 1 ), 1.6 ); };
			const auto row = [&]( int i ) { return std::round( ( top + ( low - top ) * i / STRIPS ) * ROWS ) / ROWS; };
			c.band( picture_.key(), 0, row( 0 ), free( 0 ) );
			for( int i = 0; i < STRIPS; i++ )
				c.band( picture_.key(), row( i ), row( i + 1 ), free( ( row( i ) + row( i + 1 ) ) / 2 ) );
			c.band( picture_.key(), row( STRIPS ), 1, free( 1 ) );
		}
		void wants( std::vector<pictureWanted_t> &all ) const override { all.push_back( picture_ ); }

	private:
		static constexpr int STRIPS = 90, ROWS = 1080;

		pictureWanted_t		picture_;
		std::vector<double>	blows_;
		double				held_ = 0, loose_ = 1, far_ = 0;
		spring_t			spring_ = { 1, 0 };
	};

	// mist that drifts across a band of the painting
	class Mist : public Layer
	{
	public:
		explicit Mist( const Json &l ) : puffs_( static_cast<int>( usual( l["puffs"], 4 ) ) ), start_( l["start"].number( .1 ) ), apart_( usual( l["apart"], .27 ) ),
			drift_( usual( l["drift"], .006 ) ), quickens_( l["quickens"].number( .25 ) ), alpha_( usual( l["alpha"], .17 ) ),
			across_( l["across"].numbers<2>( { -.25, 1.25 } ) ), size_( l["size"].numbers<2>( { .42, .13 } ) ), band_( l["band"].numbers<2>() ), even_( l["spread"].text() == "even" ) {}
		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			for( int i = 0; i < puffs_; i++ )
				c.soft( "puff.png", DUST, frac( start_ + i * apart_ + t * drift_ * ( 1 + i * quickens_ ) ) * ( across_[1] - across_[0] ) + across_[0],
					mix( band_[0], band_[1], even_ ? static_cast<double>( i ) / ( puffs_ - 1 ) : rnd( i + 3 ) ), size_[0], size_[1], alpha_ );
		}

	private:
		int		puffs_;
		double	start_, apart_, drift_, quickens_, alpha_;
		two_t	across_, size_, band_;
		bool	even_;
	};

	class Rain : public Layer
	{
	public:
		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			stroke_t s;
			s.colour = LIGHT;
			s.evenly( .13 );
			for( int i = 0; i < DROPS; i++ )
			{
				const double x = rnd( i ) * 1.2 - .1, y = frac( rnd( i + 500 ) + t * ( 1.5 + rnd( i + 900 ) ) ) * 1.2 - .1, length = .028 + .02 * rnd( i + 70 );
				s.line( c.place( x, y ), c.place( x - .004, y + length ), std::max( 1.0, c.W( .0006 ) ) );
			}
			c.stroke( s );
		}

	private:
		static constexpr int DROPS = 150;
	};

	// anti-aircraft tracer: one short burst at a time with pauses between
	class Tracer : public Layer
	{
	public:
		explicit Tracer( const Json &l ) : ground_( l["ground"].number() ), metre_( l["metre"].number() ), alpha_( l["alpha"].number() )
		{
			for( const Json &gun : l["guns"].list() )
				guns_.push_back( gun.number() );
		}
		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			const int now = static_cast<int>( std::floor( t / EVERY ) );
			for( int n = std::max( now - 1, 0 ); n <= now && !guns_.empty(); n++ )
			{
				const double gun = guns_[static_cast<size_t>( std::floor( rnd( n + 50 ) * guns_.size() ) )], side = rnd( n + 70 ) < .5 ? -1 : 1;
				for( int k = 0; k < ROUNDS; k++ )
				{
					const double age = t - n * EVERY - k * APART;
					if( age <= 0 || age >= LIFE )
						continue;
					const double up = ( 55 + 22 * rnd( n + 60 ) + 1.2 * k ) * DEG;
					const auto where = [&]( double a ) {
						return c.place( gun + side * flown( MUZZLE * std::cos( up ), a ) * metre_,
							ground_ - ( flown( MUZZLE * std::sin( up ) + GRAVITY / DRAG, a ) - GRAVITY * a / DRAG ) * metre_ / ASPECT );
					};
					stroke_t s;
					s.roundEnds = true;
					s.colour = LIGHT;
					s.evenly( alpha_ * smooth( age / APPEARS ) * std::pow( 1 - age / LIFE, .7 ) );
					s.line( where( std::max( 0.0, age - STREAK ) ), where( age ), std::max( 1.0, c.W( .0008 ) ) );
					c.stroke( s );
				}
			}
		}

	private:
		static constexpr double EVERY = 2.7, APART = .11, MUZZLE = 260, LIFE = 2.0, DRAG = .35, GRAVITY = 9.8, STREAK = .045, APPEARS = .25;
		static constexpr int ROUNDS = 6;
		static double flown( double v, double age ) { return v * ( 1 - std::exp( -DRAG * age ) ) / DRAG; }		// distance in metres after age seconds

		std::vector<double>	guns_;
		double				ground_, metre_, alpha_;
	};

	// searchlight beams: brightest and narrowest at the lower end, fading out upwards
	class Searchlights : public Layer
	{
	public:
		explicit Searchlights( const Json &l ) : swing_( l["swing"].number() )
		{
			for( const Json &cone : l["cones"].list() )
				cones_.push_back( cone.numbers<3>() );
			for( const Json &beam : l["beams"].list() )
				beams_.push_back( beam.numbers<4>() );
		}
		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			for( size_t i = 0; i < beams_.size(); i++ )
			{
				const four_t &b = beams_[i];
				const two_t foot = c.place( b[0], b[1] ), end = c.place( b[2], b[3] );
				const double dx = end[0] - foot[0], dy = end[1] - foot[1], length = std::hypot( dx, dy ) * ( 1 + .06 * std::sin( t * .4 + i ) );
				const double turn = std::atan2( dx, -dy ) + swing_ * std::sin( t * .22 * ( 1 + .3 * rnd( i + 5.0 ) ) + i * 1.7 );
				const two_t up = { std::sin( turn ), -std::cos( turn ) }, right = { std::cos( turn ), std::sin( turn ) };
				const two_t top = { foot[0] + up[0] * length, foot[1] + up[1] * length };
				for( const three_t &cone : cones_ )		// width at the lower end, width at the far end, brightness
				{
					stroke_t s;
					s.colour = LIGHT;
					s.alpha = { cone[2], cone[2] * .6, 0 };
					s.from = foot;
					s.to = top;
					s.blur = std::round( c.W( .0009 ) * 100 ) / 100;
					s.add = true;
					s.sections = { { foot, { right[0] * c.W( cone[0] ), right[1] * c.W( cone[0] ) } }, { top, { right[0] * c.W( cone[1] ), right[1] * c.W( cone[1] ) } } };
					c.stroke( s );
				}
				c.soft( "glow.png", LIGHT, b[0], b[1], .006, .004, .7, true );
				c.soft( "puff.png", LIGHT, b[0], b[1] + .004, .05, .02, .10, true );
			}
		}

	private:
		double					swing_;
		std::vector<three_t>	cones_;
		std::vector<four_t>		beams_;
	};

	// exploding shell: a flash, then a dark puff that spreads and fades
	class Flak : public Layer
	{
	public:
		explicit Flak( const Json &l ) : bursts_( static_cast<int>( l["bursts"].number() ) ), period_( l["period"].number( 1 ) ), area_( l["area"].numbers<4>() ) {}
		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			for( int i = 0; i < bursts_; i++ )
			{
				const double turn = ( t + i * period_ / bursts_ ) / period_, k = frac( turn ), n = std::floor( turn ) * bursts_ + i, age = k * period_;
				const double x = mix( area_[0], area_[2], rnd( n ) ), y = mix( area_[1], area_[3], rnd( n + .5 ) );
				if( age < .22 )
					c.soft( "glow.png", LIGHT, x, y, .06, .06, 1 - age / .22, true );
				c.soft( "puff.png", SMOKE, x + age * .002, y, .012 + .006 * age, .012 + .006 * age, .75 * ( 1 - k ) );
			}
		}

	private:
		int		bursts_;
		double	period_;
		four_t	area_;
	};

	// a distant airstrip hit by a row of bombs from aircraft that are not shown
	class Bombing : public Layer
	{
	public:
		explicit Bombing( const Json &l ) : from_( l["strip"]["from"].number() ), to_( l["strip"]["to"].number() ), height_( l["strip"]["height"].number() ),
			metre_( l["metre"].number( 1 ) ), tilt_( l["tilt"].number() ), first_( l["first"].number() ), every_( l["every"].number() ), wind_( l["wind"].number() ), dim_( l["dim"].number( 1 ) ),
			flashEach_( l["skyFlash"]["each"].number() ), flashMost_( l["skyFlash"]["most"].number() ), flashDies_( l["skyFlash"]["dies"].number( 1 ) ),
			hits_( static_cast<int>( l["hits"].number() ) ), light_( l["light"].numbers<3>() ), ember_( l["ember"].numbers<3>() ), haze_( l["haze"].numbers<4>() ), tone_( l["tone"].numbers<4>() ) {}

		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			stroke_t strip;
			strip.colour = LIGHT;
			strip.evenly( .09 );
			strip.line( c.place( from_ - .02, height_ ), c.place( to_ + .02, height_ ), std::max( 1.0, c.W( .0007 ) ) );
			c.stroke( strip );

			struct hit_t { double x, since; three_t place; bombFire_t fire; };
			std::vector<hit_t> fires;
			const double length = ( to_ - from_ ) / metre_;
			double lit = 0, burning = 0;
			for( int i = 0; i < hits_; i++ )
			{
				const double since = t - first_ - i * every_;
				if( since <= 0 )
					continue;
				const double x = ( i + .5 + .5 * ( rnd( i + 3 ) - .5 ) ) * length / hits_;
				const Site site( *this, x, 30 * ( rnd( i + 9 ) - .5 ), i * every_ );
				hit_t hit = { x, since, site.put( 0, 0, 8 ), bombFire( i + 1, LARGEST_BURST * ( .7 + .3 * rnd( i + 21 ) ), fires.empty() ? 0 : fires.back().x - x, since, site, light_ ) };
				lit += std::exp( -since / flashDies_ );
				burning += hit.fire.strength;
				fires.push_back( std::move( hit ) );
			}
			burning /= hits_;

			for( const hit_t &hit : fires )
			{
				for( const glow_t &g : hit.fire.glows )
					c.soft( "glow.png", ember_, g.x, g.y, g.w, g.w * .22, g.alpha * .6, true );
			}
			if( burning > 0 )
				c.soft( "glow.png", ember_, ( from_ + to_ ) / 2, height_ - .02, .60, .16, .14 * burning * ( .88 + .12 * std::sin( t * 5 ) ), true );

			std::vector<piece_t> pieces;
			for( const auto layer : { &bombFire_t::column, &bombFire_t::foot, &bombFire_t::ball, &bombFire_t::flames } )
			{
				for( const hit_t &hit : fires )
					pieces.insert( pieces.end(), ( hit.fire.*layer ).begin(), ( hit.fire.*layer ).end() );
			}
			c.fuel( pieces, haze_, tone_, dim_ );

			for( const hit_t &hit : fires )
			{
				const double flash = std::exp( -hit.since / flashDies_ ), grown = smooth( hit.since / .15 );
				if( flash > .01 )
					c.soft( "glow.png", LIGHT, hit.place[0], hit.place[1], .03 + .07 * grown, .02 + .05 * grown, flash, true );
			}
			if( lit > 0 )
				c.light( LIGHT, std::min( flashMost_, flashEach_ * lit ) );
		}

	private:
		class Site : public BombSite
		{
		public:
			Site( const Bombing &l, double x, double depth, double after ) : l_( l ), x_( x ), depth_( depth ), after_( after ) {}
			three_t put( double dx, double dd, double z ) const override
			{
				return { l_.from_ + ( x_ + dx ) * l_.metre_, l_.height_ - ( z + ( depth_ + dd ) * l_.tilt_ ) * l_.metre_ / ASPECT, l_.metre_ };
			}
			double wind( double since ) const override
			{
				const double s = since + after_;
				return l_.wind_ * ( 1 + .25 * std::sin( s * .5 ) + .12 * std::sin( s * 1.3 + 2 ) );
			}

		private:
			const Bombing	&l_;
			double			x_, depth_, after_;
		};

		double	from_, to_, height_, metre_, tilt_, first_, every_, wind_, dim_, flashEach_, flashMost_, flashDies_;
		int		hits_;
		three_t	light_, ember_;
		four_t	haze_, tone_;
	};

	// A missile on a curve through the points of its path. Its smoke puffs stay where the missile left them,
	// grow, drift to the side and fade with age. Distant puffs are drawn smaller
	class Missile : public Layer
	{
	public:
		explicit Missile( const Json &l ) : launch_( l["launch"].number() ), flight_( l["flight"].number( 1 ) ), far_( l["far"].number() ), burntOut_( l["burntOut"].number() ),
			young_( l["young"].number() ), grown_( l["grown"].number() ), swells_( l["swells"].number( 1 ) ), spreads_( l["spreads"].number() ), wanders_( l["wanders"].number() ),
			thins_( l["thins"].number( 1 ) ), puffs_( static_cast<int>( l["puffs"].number() ) ), body_( l["body"].numbers<3>() ), haze_( l["haze"].numbers<4>() ), tone_( l["tone"].numbers<4>() )
		{
			for( const Json &point : l["path"].list() )
				path_.push_back( point.numbers<2>() );
		}
		void draw( Canvas &c, double t, const scene_t & ) const override
		{
			if( t <= launch_ || path_.size() < 2 )
				return;
			std::vector<piece_t> pieces;
			for( int j = 0; j < puffs_; j++ )
			{
				const double u = static_cast<double>( j ) / puffs_, age = t - launch_ - flight_ * u;
				if( age <= 0 )
					break;
				const two_t p = on( u ), q = on( u + .004 );
				const double dx = q[0] - p[0], dy = ( q[1] - p[1] ) * ASPECT, way = std::hypot( dx, dy ), length = way ? way : 1, near = mix( far_, 1, u );
				const double aside = wanders_ * near * smooth( age / 6 ) * ( std::sin( u * 37 + rnd( j ) * 2 ) + .6 * std::sin( u * 91 + j ) + .8 * ( rnd( j + 500 ) - .5 ) );
				piece_t piece;
				piece.x = p[0] - dy / length * aside;
				piece.y = p[1] + dx / length * aside / ASPECT;
				piece.w = piece.h = near * ( young_ + ( grown_ - young_ ) * smooth( age / swells_ ) ) * ( 1 + spreads_ * std::sqrt( age ) ) * ( .75 + .5 * rnd( j + 900 ) ) *
					mix( 1, .4, smooth( ( u - burntOut_ ) / ( 1 - burntOut_ ) ) );
				piece.still = static_cast<int>( std::floor( rnd( j + 100 ) * SMOKE_STILLS ) );
				piece.mirrored = rnd( j + 200 ) < .5;
				piece.turn = ( SMOKE_ROLL * either( j + 300 ) + SMOKE_SPIN * either( j + 400 ) * age ) * DEG;
				for( int i = 0; i < 3; i++ )
					piece.colour[i] = body_[i] * ( .8 + .4 * rnd( j + 600 ) );
				piece.alpha = .85 * smooth( u / .16 ) * smooth( age / .25 ) / ( 1 + age / thins_ );
				pieces.push_back( piece );
			}
			c.fuel( pieces, haze_, tone_, 1 );
			const double head = clamp( ( t - launch_ ) / flight_, 0, 1 );
			if( head < 1 )
			{
				const two_t tip = on( head );
				c.soft( "glow.png", LIGHT, tip[0], tip[1], .012, .012, .9, true );
			}
		}

	private:
		two_t on( double u ) const { return through( path_, clamp( u, 0, 1 ) * static_cast<double>( path_.size() - 1 ) ); }

		double				launch_, flight_, far_, burntOut_, young_, grown_, swells_, spreads_, wanders_, thins_;
		int					puffs_;
		three_t				body_;
		four_t				haze_, tone_;
		std::vector<two_t>	path_;
	};

	std::unique_ptr<Layer> newLayer( const Json &l, const scene_t &scene )
	{
		const std::string_view kind = l["kind"].text();
		if( kind == "painting" ) return std::make_unique<Painting>( l );
		if( kind == "front" ) return std::make_unique<Front>( l );
		if( kind == "mist" ) return std::make_unique<Mist>( l );
		if( kind == "rain" ) return std::make_unique<Rain>();
		if( kind == "tracer" ) return std::make_unique<Tracer>( l );
		if( kind == "searchlights" ) return std::make_unique<Searchlights>( l );
		if( kind == "flak" ) return std::make_unique<Flak>( l );
		if( kind == "bombing" ) return std::make_unique<Bombing>( l );
		if( kind == "missile" ) return std::make_unique<Missile>( l );
		if( kind == "vehicles" ) return newVehicles( l, scene );
		if( kind == "stream" ) return newStream( l );
		if( kind == "blast" ) return newBlast( l );
		if( kind == "leaves" ) return newLeaves( l );
		return nullptr;
	}
}

namespace Backdrop
{
	std::vector<pictureWanted_t> scene_t::wants() const
	{
		std::vector<pictureWanted_t> all;
		for( const auto &layer : layers )
			layer->wants( all );
		return all;
	}

	std::unique_ptr<scene_t> newScene( const Json &data )
	{
		auto scene = std::make_unique<scene_t>();
		scene->id = data["id"].text();
		scene->era = static_cast<int>( data["era"].number() );
		scene->core = data["core"].truth();
		scene->hold = data["hold"].number();
		scene->from = data["drift"]["from"].numbers<2>();
		scene->to = data["drift"]["to"].numbers<2>();
		scene->zoom = data["zoom"].numbers<2>( { 1, 1 } );
		scene->camera = { data["camera"]["horizon"].number(), data["camera"]["lens"].number(), data["camera"]["height"].number() };
		for( const Json &at : data["shake"]["at"].list() )
			scene->shake.at.push_back( at.number() );
		scene->shake.far = data["shake"]["far"].number();
		scene->shake.dies = data["shake"]["dies"].number( 1 );
		for( const Json &l : data["layers"].list() )
		{
			if( l["kind"].text() == "painting" && scene->painting.empty() )
				scene->painting = std::string( l["picture"].text() ) + ".png";
			std::unique_ptr<Layer> layer = newLayer( l, *scene );
			if( !layer )
				return nullptr;
			scene->layers.push_back( std::move( layer ) );
		}
		return scene->layers.empty() ? nullptr : std::move( scene );
	}
}
