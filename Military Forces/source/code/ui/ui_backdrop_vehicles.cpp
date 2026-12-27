#include "ui_backdrop_vehicles.h"

namespace
{
	using namespace Backdrop;

	constexpr double SHADOW_GONE = 40, REFLECT_GONE = 15;		// height in metres at which a vehicle's shadow / its reflection is gone

	// lengths in metres, must match the values in cgame/cg_exhaust.cpp
	struct fumes_t { three_t idle, working; double idleAlpha, workingAlpha, life, radius, radiusEnd, speed, rise; };
	constexpr fumes_t DIESEL = { { .42, .41, .39 }, { .29, .26, .23 }, .07, .72, 2.8, .25, 1.95, 11, 7.8 };
	constexpr fumes_t PETROL = { { .62, .65, .70 }, { .57, .59, .62 }, .05, .55, 2.4, .21, 1.6, 8.7, 5.1 };
	constexpr double DAYLIGHT = .75, PUFFS_IDLE = 5, PUFFS_WORKING = 42, PUFFS_MOST = 60, IDLE_SPEED = .3, IDLE_SIZE = .6, DRAG = 2.6, LOADED_SIZE_MORE = .35, VARY = .4, SPREAD = .24;
	constexpr double ROLL = 20, ROLL_SPEED = 14, LIFTED_AT_ONCE = .25, THINNING = 2.2, SHOWS_BY = .03, UNEVEN = .55, SHADE_VARY = .12;

	struct trail_t
	{
		explicit trail_t( const Json &k ) : puffs( static_cast<int>( k["puffs"].number() ) ), life( k["life"].number( 1 ) ), alpha( k["alpha"].number() ), size( k["size"].number() ),
			grow( k["grow"].number() ), rise( k["rise"].number() ), flat( k["flat"].number() ), behind( k["behind"].number() ), up( k["up"].number() ), fades( k["fades"].number() ),
			lingers( k["lingers"].number() ), always( k["always"].truth() )
		{
			const std::string_view name = k["colour"].text();
			colour = name == "smoke" ? SMOKE : name == "light" ? LIGHT : name == "mud" ? MUD : DUST;
			if( !flat )
				flat = .8;
		}
		int		puffs;
		double	life, alpha, size, grow, rise, flat, behind, up, fades, lingers;
		bool	always;
		three_t	colour;
	};

	struct contrail_t
	{
		explicit contrail_t( const Json &k ) : steps( static_cast<int>( k["steps"].number() ) ), before( k["before"].number() ), alpha( k["alpha"].number() ), thins( k["thins"].number() ), width( k["width"].numbers<2>() ) {}
		int		steps;
		double	before, alpha, thins;
		two_t	width;
	};

	struct ruts_t
	{
		explicit ruts_t( const Json &k ) : apart( k["apart"].number() ), wide( k["wide"].number() ), alpha( k["alpha"].number() ), lasts( k["lasts"].number() ), behind( k["behind"].number() ),
			steps( static_cast<int>( k["steps"].number( 1 ) ) ) {}
		double	apart, wide, alpha, lasts, behind;
		int		steps;
	};

	struct exhaust_t
	{
		explicit exhaust_t( const Json &k ) : look( k["engine"].text() == "diesel" ? DIESEL : PETROL ), pipe( k["pipe"].numbers<3>() ), blows( k["blows"].numbers<3>() ), load( k["load"].numbers<3>() ),
			breeze( k )
		{
			if( k["lingers"] )
				lingers = std::make_unique<lingers_t>( k["lingers"] );
		}
		double loadAt( double t ) const { return clamp( load[0] + load[1] * std::sin( t * load[2] ) * std::sin( t * load[2] * .37 + 1 ), 0, 1 ); }

		fumes_t						look;
		three_t						pipe, blows, load;
		breeze_t					breeze;
		std::unique_ptr<lingers_t>	lingers;
	};

	// A turret turns around its ring. It keeps a fixed aim or an angle relative to the hull while the hull turns
	struct turret_t
	{
		explicit turret_t( const Json &k ) : aims( static_cast<bool>( k["aim"] ) ), aim( k["aim"].number() ), ahead( k["ahead"].number() ), sweeps( k["sweeps"].numbers<2>() ) {}
		bool	aims;
		double	aim, ahead;
		two_t	sweeps;
	};

	struct rotor_t
	{
		explicit rotor_t( const Json &k ) : above( k["above"].number() ), wide( k["wide"].number() ), thick( k["thick"].number() ), alpha( k["alpha"].number() ), flicker( k["flicker"].number() ) {}
		double above, wide, thick, alpha, flicker;
	};

	struct flame_t
	{
		explicit flame_t( const Json &k ) : nozzle( k["nozzle"].numbers<2>() ), size( k["size"].numbers<2>() ), alpha( k["alpha"].number() ) {}
		two_t	nozzle, size;
		double	alpha;
	};

	template<typename T> std::unique_ptr<T> maybe( const Json &data ) { return data ? std::make_unique<T>( data ) : nullptr; }

	struct vehicle_t : public Tank
	{
		vehicle_t( const Json &v, const scene_t &scene ) : model( v["model"].text() ), path( newPath( v["path"], scene.camera, scene.hold ) ), pitch( v["pitch"].number() ), onGround( v["onGround"].truth() ),
			trail( maybe<trail_t>( v["trail"] ) ), contrail( maybe<contrail_t>( v["contrail"] ) ), ruts( maybe<ruts_t>( v["ruts"] ) ), exhaust( maybe<exhaust_t>( v["exhaust"] ) ),
			turret( maybe<turret_t>( v["turret"] ) ), rotor( maybe<rotor_t>( v["rotor"] ) ), flame( maybe<flame_t>( v["flame"] ) ), fires( turret ? maybe<gun_t>( v["gun"] ) : nullptr )
		{
			if( v["roll"].isObject() )
			{
				swing = v["roll"]["swing"].numbers<3>();
				onceUp = v["roll"]["onceUp"].number();
			}
			else
				roll = v["roll"].number();
		}

		pose_t posed( double t ) const
		{
			pose_t pose;
			pose.model = model;
			pose.at = path->at( t );
			pose.heading = path->headingAt( t );
			pose.pitch = pitch + path->pitch( t );
			pose.roll = roll + swing[0] * std::sin( t * swing[1] + swing[2] ) * ( onceUp ? smooth( std::max( 0.0, t - path->liftOff ) / onceUp ) : 1 );
			if( path->onLand )
				pose.base = pose.at[2];
			if( fires )
				return kicked( pose, t );
			return onGround ? seated( pose ) : pose;
		}

		three_t stands( const pose_t &pose, double t ) const { return along( pose.at, turret->aim, -fires->shoved( t ) ); }

		pose_t kicked( const pose_t &pose, double t ) const
		{
			const double side = ( pose.heading - turret->aim ) * DEG, tip = fires->tipped( t );
			pose_t hull = pose;
			hull.pitch += tip * std::cos( side );
			hull.roll += tip * std::sin( side );
			const shape_t *tracks = shapeOf( model + "_tracks" );
			hull.at = turnedAbout( tracks ? tracks->pivot : three_t{}, pose, hull, stands( pose, t ) );
			hull.at[2] -= fires->pressed( t );
			return hull;
		}

		pose_t tracksAt( double t ) const
		{
			pose_t pose;
			pose.model = model + "_tracks";
			pose.at = path->at( t );
			pose.heading = path->headingAt( t );
			pose.pitch = pitch;
			if( path->onLand )
				pose.base = pose.at[2];
			pose.at = stands( pose, t );
			return pose;
		}

		static three_t turnedAbout( const three_t &p, const pose_t &before, const pose_t &after, const three_t &from )
		{
			const matrix_t a = matrixOf( before ), b = matrixOf( after );
			three_t out;
			for( int n = 0; n < 3; n++ )
				out[n] = from[n] + ( static_cast<double>( a[n] ) - b[n] ) * p[0] + ( static_cast<double>( a[4 + n] ) - b[4 + n] ) * p[1] + ( static_cast<double>( a[8 + n] ) - b[8 + n] ) * p[2];
			return out;
		}

		pose_t turretOn( const pose_t &hull, double t, const char *part = "_turret" ) const
		{
			pose_t top;
			top.model = model + part;
			top.base = hull.base;
			top.heading = ( turret->aims ? turret->aim : hull.heading + turret->ahead ) + turret->sweeps[0] * std::sin( t * turret->sweeps[1] );
			top.pitch = hull.pitch;
			top.roll = hull.roll;
			const shape_t *shape = shapeOf( top.model );
			if( !shape )
				return top;
			top.at = turnedAbout( shape->pivot, hull, top, hull.at );
			return top;
		}

		pose_t gunOn( const pose_t &hull, double t ) const
		{
			pose_t barrel = turretOn( hull, t, "_gun" );
			const matrix_t m = matrixOf( barrel );
			const double back = fires->slid( t );
			for( int n = 0; n < 3; n++ )
				barrel.at[n] -= back * m[n];
			return barrel;
		}

		muzzle_t muzzle( double t ) const override
		{
			const pose_t barrel = gunOn( posed( t ), t );
			const matrix_t m = matrixOf( barrel );
			const shape_t *shape = shapeOf( barrel.model );
			const three_t end = shape ? shape->muzzle : three_t{};
			muzzle_t out;
			for( int n = 0; n < 3; n++ )
			{
				out.at[n] = m[12 + n] + m[n] * end[0] + m[4 + n] * end[1] + m[8 + n] * end[2];
				out.way[n] = m[n];
			}
			out.heading = std::atan2( m[0], m[1] ) / DEG;
			return out;
		}
		const gun_t *gun() const override { return fires.get(); }
		const Path &way() const override { return *path; }
		const std::string &name() const override { return model; }

		std::string					model;
		std::unique_ptr<Path>		path;
		double						pitch = 0, roll = 0, onceUp = 0;
		three_t						swing = {};			// rolling motion: degrees, speed, start phase
		bool						onGround;
		std::unique_ptr<trail_t>	trail;
		std::unique_ptr<contrail_t>	contrail;
		std::unique_ptr<ruts_t>		ruts;
		std::unique_ptr<exhaust_t>	exhaust;
		std::unique_ptr<turret_t>	turret;
		std::unique_ptr<rotor_t>	rotor;
		std::unique_ptr<flame_t>	flame;
		std::unique_ptr<gun_t>		fires;
	};

	class Vehicles : public Layer
	{
	public:
		Vehicles( const Json &l, const scene_t &scene ) : fromPainting_( l["air"].text() == "painting" ), air_( l["air"].numbers<3>( vehicleLook_t().haze ) ), veil_( l["haze"].numbers<4>() ), tone_( l["tone"].numbers<4>() ),
			mudHeight_( l["mud"]["height"].number() ), mudAhead_( l["mud"]["ahead"].number() ), mudDark_( l["mud"]["dark"].number() ), hasMud_( static_cast<bool>( l["mud"] ) ), hasAir_( static_cast<bool>( l["air"] ) )
		{
			look_.light = l["light"].numbers<3>();
			look_.material = l["material"].numbers<4>();
			look_.shadow = l["shadow"].number();
			look_.reflect = l["reflect"].number();
			look_.water = l["water"].truth();
			for( const Json &v : l["each"].list() )
				each_.emplace_back( v, scene );
		}
		bool sound() const { return !each_.empty() && std::ranges::all_of( each_, []( const vehicle_t &v ) { return v.path != nullptr; } ); }

		const Tank *tank( int number ) const override
		{
			return number >= 0 && number < static_cast<int>( each_.size() ) && each_[number].fires ? &each_[number] : nullptr;
		}

		void draw( Canvas &c, double t, const scene_t &scene ) const override
		{
			const camera_t &camera = scene.camera;
			std::vector<piece_t> smoke;
			std::vector<pose_t> poses;
			double high = 0;
			for( const vehicle_t &v : each_ )
			{
				if( v.contrail )
					drawContrail( c, t, camera, v );
				if( v.ruts )
					drawRuts( c, t, camera, v );
				if( v.trail )
					drawTrail( c, t, camera, v );
			}
			for( const vehicle_t &v : each_ )
			{
				if( v.exhaust )
				{
					blownOut( smoke, t, camera, v );
					if( v.exhaust->lingers )
						hanging( smoke, t, camera, v );
				}
				poses.push_back( v.posed( t ) );
				high = std::max( high, v.path->up( t ) );
			}
			std::ranges::stable_sort( smoke, []( const piece_t &a, const piece_t &b ) { return a.far > b.far; } );

			const three_t here = inPainting( camera, poses[0].at );
			vehicleLook_t look = look_;
			look.haze = fromPainting_ ? sampled( scene.painting, here[0], here[1], 3 ) : air_;
			if( hasMud_ )
			{
				const three_t road = sampled( scene.painting, here[0], here[1] + mudAhead_, 1 );
				look.mud = { road[0] * mudDark_, road[1] * mudDark_, road[2] * mudDark_, mudHeight_ };
			}
			look.shadow *= smooth( 1 - high / SHADOW_GONE );
			look.reflect *= smooth( 1 - high / REFLECT_GONE );

			const double lit = hasAir_ ? brightness( look.haze ) / DAYLIGHT : 1;
			for( piece_t &piece : smoke )
			{
				for( double &v : piece.colour )
					v *= lit;
			}
			const four_t veil = hasAir_ ? four_t{ look.haze[0], look.haze[1], look.haze[2], veil_[3] } : veil_;
			const auto nearer = std::ranges::find_if( smoke, [near = poses[0].at[1]]( const piece_t &p ) { return p.far < near; } );
			std::vector<pose_t> all = poses;
			for( size_t i = 0; i < each_.size(); i++ )
			{
				if( each_[i].turret )
					all.push_back( each_[i].turretOn( poses[i], t ) );
				if( each_[i].fires )
				{
					all.push_back( each_[i].gunOn( poses[i], t ) );
					all.push_back( each_[i].tracksAt( t ) );
				}
			}
			c.fuel( { smoke.begin(), nearer }, veil, tone_, 1 );		// smoke behind the vehicle is drawn first
			c.vehicles( camera, all, look );
			c.fuel( { nearer, smoke.end() }, veil, tone_, 1 );

			for( size_t i = 0; i < each_.size(); i++ )
			{
				const pose_t &pose = poses[i];
				if( const rotor_t *k = each_[i].rotor.get() )
				{
					const three_t hub = inPainting( camera, { pose.at[0], pose.at[1], pose.at[2] + k->above } );
					c.soft( "puff.png", SMOKE, hub[0], hub[1], k->wide * hub[2], k->thick * hub[2], k->alpha * ( .7 + .3 * std::sin( t * k->flicker ) ) );
				}
				if( const flame_t *k = each_[i].flame.get() )
				{
					const double p = pose.pitch * DEG;
					const two_t &n = k->nozzle;
					const three_t tail = inPainting( camera, along( pose.at, pose.heading, n[0] * std::cos( p ) - n[1] * std::sin( p ), n[0] * std::sin( p ) + n[1] * std::cos( p ) ) );
					const double f = .75 + .25 * std::sin( t * 31 ) * std::sin( t * 17.3 );
					c.soft( "glow.png", LIGHT, tail[0], tail[1], k->size[0] * tail[2] * f, k->size[1] * tail[2] * f, k->alpha, true );
				}
			}
		}

	private:
		static void drawContrail( Canvas &c, double t, const camera_t &camera, const vehicle_t &v )
		{
			const contrail_t &k = *v.contrail;
			const double back = t + k.before;
			for( int i = 0; i < k.steps; i++ )
			{
				const three_t a = inPainting( camera, v.path->at( t - back * i / k.steps ) ), b = inPainting( camera, v.path->at( t - back * ( i + 1 ) / k.steps ) );
				const double far = static_cast<double>( i ) / k.steps;
				stroke_t s;
				s.colour = DUST;
				s.evenly( k.alpha * ( 1 - k.thins * far ) );
				s.line( c.place( a[0], a[1] ), c.place( b[0], b[1] ), std::max( .6, c.W( mix( k.width[0], k.width[1], far ) ) ) );
				c.stroke( s );
			}
		}

		static void drawRuts( Canvas &c, double t, const camera_t &camera, const vehicle_t &v )
		{
			const ruts_t &k = *v.ruts;
			const double from = t - k.lasts, until = t - k.behind / v.path->speed;
			const three_t first = inPainting( camera, v.path->at( from ) ), last = inPainting( camera, v.path->at( until ) );
			for( const double side : { -.5, .5 } )
			{
				for( const double part : { 1., .55 } )
				{
					stroke_t s;
					s.colour = RUT;
					s.alpha = { 0, k.alpha, k.alpha };
					s.middle = .6;
					s.from = c.place( first[0], first[1] );
					s.to = c.place( last[0], last[1] );
					s.each = k.steps + 1;
					for( int i = 0; i <= k.steps; i++ )
					{
						const double u = mix( from, until, static_cast<double>( i ) / k.steps );
						const auto edge = [&]( double which ) {
							const three_t p = inPainting( camera, along( v.path->at( u ), v.path->headingAt( u ) + 90, side * k.apart + which * k.wide * part / 2 ) );
							return c.place( p[0], p[1] );
						};
						const two_t a = edge( -1 ), b = edge( 1 );
						s.sections.push_back( { { ( a[0] + b[0] ) / 2, ( a[1] + b[1] ) / 2 }, { ( b[0] - a[0] ) / 2, ( b[1] - a[1] ) / 2 } } );
					}
					c.stroke( s );
				}
			}
		}

		static void drawTrail( Canvas &c, double t, const camera_t &camera, const vehicle_t &v )
		{
			const trail_t &k = *v.trail;
			const double most = k.alpha * ( k.fades ? smooth( 1.5 - ( t - v.path->liftOff ) / k.fades ) : 1 );
			for( int i = 0; i < k.puffs; i++ )
			{
				const double age = frac( t / k.life + static_cast<double>( i ) / k.puffs ) * k.life, then = t - age;
				if( then < 0 || ( !k.always && then >= v.path->liftOff + k.lingers ) )
					continue;
				const three_t w = along( v.path->at( then ), v.path->headingAt( then ), -k.behind, k.up ), q = inPainting( camera, { w[0], w[1], w[2] + k.rise * age } );
				const double size = k.size * q[2] * ( 1 + age * k.grow );
				c.soft( "puff.png", k.colour, q[0], q[1], size, size * k.flat, most * std::min( 1.0, age * 2 ) * ( 1 - age / k.life ) );
			}
		}

		static piece_t smokePiece( const three_t &q, double far, double n, double m )
		{
			piece_t p;
			p.far = far;
			p.x = q[0];
			p.y = q[1];
			p.still = static_cast<int>( std::floor( rnd( n ) * SMOKE_STILLS ) );
			p.mirrored = rnd( m ) < .5;
			return p;
		}

		// fills in smoke from before the start of the scene, as if the engine had been running
		static void blownOut( std::vector<piece_t> &smoke, double t, const camera_t &camera, const vehicle_t &v )
		{
			const exhaust_t &k = *v.exhaust;
			const fumes_t &look = k.look;
			const int slots = static_cast<int>( std::ceil( PUFFS_MOST * look.life ) );
			for( int j = 0; j < slots; j++ )
			{
				const double turn = t / look.life + static_cast<double>( j ) / slots, age = frac( turn ) * look.life, born = t - age, n = std::floor( turn ) * slots + j;
				const double hard = k.loadAt( born );
				if( rnd( n + 50 ) * PUFFS_MOST > PUFFS_IDLE + ( PUFFS_WORKING - PUFFS_IDLE ) * hard )
					continue;
				const double h = v.path->headingAt( born );
				const three_t pipe = along( along( v.path->at( born ), h, k.pipe[0], k.pipe[2] ), h + 90, -k.pipe[1] );
				const double speed = look.speed * ( IDLE_SPEED + ( 1 - IDLE_SPEED ) * hard ) * ( 1 + VARY * either( n + 1 ) ), size = ( IDLE_SIZE + ( 1 - IDLE_SIZE ) * hard ) * ( 1 + VARY * either( n + 2 ) );
				const three_t out = along( along( { 0, 0, 0 }, h, k.blows[0] + SPREAD * either( n + 3 ), k.blows[2] + SPREAD * either( n + 4 ) ), h + 90, -k.blows[1] - SPREAD * either( n + 5 ) );
				const double share = age / look.life, way = ( 1 - std::exp( -age * DRAG ) ) / DRAG, rise = look.rise * ( 1 + VARY * either( n + 6 ) );
				const two_t air = k.breeze.carries( born, t );
				const double far = pipe[1] + out[1] * speed * way + air[1];
				const three_t q = inPainting( camera, { pipe[0] + out[0] * speed * way + air[0], far,
					pipe[2] + ( out[2] * speed + rise * LIFTED_AT_ONCE * DRAG ) * way + rise * ( 1 - LIFTED_AT_ONCE ) * smooth( share ) } );
				piece_t p = smokePiece( q, far, n + 100, n + 200 );
				p.w = p.h = ( look.radius + ( look.radiusEnd * ( 1 + LOADED_SIZE_MORE * hard ) - look.radius ) * std::sqrt( share ) ) * size * q[2];
				p.turn = ( ROLL * either( n + 300 ) + ROLL_SPEED * either( n + 400 ) * age ) * DEG;
				for( int i = 0; i < 3; i++ )
					p.colour[i] = mix( look.idle[i], look.working[i], hard ) * ( 1 + SHADE_VARY * either( n + 600 ) );
				p.alpha = ( 1 - UNEVEN * rnd( n + 700 ) ) * mix( look.idleAlpha, look.workingAlpha, std::sqrt( hard ) ) * smooth( share / SHOWS_BY ) * std::pow( 1 - share, THINNING );
				smoke.push_back( p );
			}
		}

		static void hanging( std::vector<piece_t> &smoke, double t, const camera_t &camera, const vehicle_t &v )
		{
			const exhaust_t &k = *v.exhaust;
			const fumes_t &look = k.look;
			const lingers_t &g = *k.lingers;
			const int count = static_cast<int>( std::ceil( g.each * g.life ) );
			for( int j = 0; j < count; j++ )
			{
				const double turn = t / g.life + static_cast<double>( j ) / count, age = frac( turn ) * g.life, born = t - age, n = ( std::floor( turn ) * count + j ) * 7 + 1000;
				const double share = age / g.life, hard = k.loadAt( born ), h = v.path->headingAt( born );
				const two_t air = k.breeze.carries( born, t );
				const double slow = 1 - std::exp( -age / g.slows ), reach = g.reach * ( .5 + rnd( n + 1 ) ), side = ( rnd( n + 2 ) - .5 ) * g.spread, curl = g.curls * slow, high = rnd( n + 3 );
				const double carried = ( 1 - g.shears + 2 * g.shears * high ) * ( .8 + .4 * rnd( n + 11 ) ), thin = rnd( n + 12 ) < g.gaps ? .25 : 1;
				const three_t p = along( along( along( v.path->at( born ), h, k.pipe[0], k.pipe[2] ), h + 90, -k.pipe[1] - k.blows[1] * reach * slow + side * std::sqrt( share ) ), h, k.blows[0] * reach * slow );
				const double far = p[1] + air[1] * carried + curl * std::cos( age * g.turns + n * .7 );
				const three_t q = inPainting( camera, { p[0] + air[0] * carried + curl * std::sin( age * g.turns * .8 + n ), far,
					p[2] + g.lifts * ( .15 + 1.7 * high ) * slow + g.climbs * age * ( .4 + 1.2 * high ) } );
				const double r = mix( g.size[0], g.size[1], std::sqrt( share ) ) * ( .75 + .5 * rnd( n + 4 ) ) * q[2];
				piece_t out = smokePiece( q, far, n + 5, n + 6 );
				out.w = r * ( 1 + g.drawnOut * share );
				out.h = r * ( 1 - .35 * share );
				out.turn = ( ROLL * either( n + 7 ) * .5 + g.rolls * either( n + 8 ) * std::sin( age * .3 ) ) * DEG;
				for( int i = 0; i < 3; i++ )
					out.colour[i] = mix( look.idle[i], look.working[i], .6 ) * ( 1 + SHADE_VARY * either( n + 9 ) ) + g.pales * share;
				out.alpha = g.alpha * thin * ( .35 + .65 * hard ) * ( .6 + .4 * rnd( n + 10 ) ) * smooth( age / g.gathers ) * std::pow( 1 - share, 1.3 );
				smoke.push_back( out );
			}
		}

		std::vector<vehicle_t>	each_;
		vehicleLook_t			look_;
		bool					fromPainting_;
		three_t					air_;
		four_t					veil_, tone_;
		double					mudHeight_, mudAhead_, mudDark_;
		bool					hasMud_, hasAir_;
	};

	// a stream of distant aircraft, higher and wider apart with distance, some of them escorts
	class Stream : public Layer
	{
	public:
		explicit Stream( const Json &l ) : count_( static_cast<int>( l["count"].number() ) ), model_( l["model"].text() ), escort_( l["escort"]["model"].text() ),
			every_( static_cast<int>( l["escort"]["every"].number() ) ), first_( static_cast<int>( l["escort"]["first"].number() ) ), above_( l["escort"]["above"].number() ),
			from_( l["from"].numbers<3>() ), heading_( l["heading"].number() ), speed_( l["speed"].number() ), length_( l["length"].number( 1 ) ), layers_( l["layers"].number() ),
			rises_( l["rises"].number() ), wide_( l["wide"].number() ), widens_( l["widens"].number() ), roll_( l["roll"].numbers<2>() )
		{
			look_.light = l["light"].numbers<3>();
			look_.material = l["material"].numbers<4>();
		}
		void draw( Canvas &c, double t, const scene_t &scene ) const override
		{
			std::vector<pose_t> ships;
			for( int i = 0; i < count_; i++ )
			{
				const bool escort = every_ > 0 && i % every_ == first_;
				const double d = std::fmod( rnd( i + 40 ) * length_ + speed_ * t, length_ ), side = ( rnd( i + 80 ) - .5 ) * ( wide_ + widens_ * d );
				pose_t ship;
				ship.model = escort ? escort_ : model_;
				ship.heading = heading_;
				ship.roll = roll_[0] * std::sin( t * roll_[1] + i );
				ship.at = along( along( { from_[0], from_[1], from_[2] + layers_ * rnd( i + 120 ) + rises_ * d + ( escort ? above_ : 0 ) }, heading_, d ), heading_ + 90, side );
				ships.push_back( ship );
			}
			c.vehicles( scene.camera, ships, look_ );
		}

	private:
		int				count_;
		std::string		model_, escort_;
		int				every_, first_;
		double			above_;
		three_t			from_;
		double			heading_, speed_, length_, layers_, rises_, wide_, widens_;
		two_t			roll_;
		vehicleLook_t	look_;
	};
}

namespace Backdrop
{
	std::unique_ptr<Layer> newVehicles( const Json &data, const scene_t &scene )
	{
		auto layer = std::make_unique<Vehicles>( data, scene );
		return layer->sound() ? std::move( layer ) : nullptr;
	}

	std::unique_ptr<Layer> newStream( const Json &data ) { return std::make_unique<Stream>( data ); }
}
