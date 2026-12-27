#include "ui_backdrop.h"

namespace Backdrop
{
	matrix_t matrixOf( const pose_t &v )
	{
		const double h = v.heading * DEG, pt = v.pitch * DEG, r = v.roll * DEG;
		const three_t f = { std::sin( h ) * std::cos( pt ), std::cos( h ) * std::cos( pt ), std::sin( pt ) }, l0 = { -std::cos( h ), std::sin( h ), 0 };
		const three_t u0 = { f[1] * l0[2] - f[2] * l0[1], f[2] * l0[0] - f[0] * l0[2], f[0] * l0[1] - f[1] * l0[0] };
		matrix_t m = {};
		for( int i = 0; i < 3; i++ )
		{
			m[i] = static_cast<float>( f[i] );
			m[4 + i] = static_cast<float>( l0[i] * std::cos( r ) + u0[i] * std::sin( r ) );
			m[8 + i] = static_cast<float>( -l0[i] * std::sin( r ) + u0[i] * std::cos( r ) );
			m[12 + i] = static_cast<float>( v.at[i] );
		}
		m[15] = 1;
		return m;
	}

	pose_t seated( pose_t pose )
	{
		const shape_t *shape = shapeOf( pose.model );
		if( !shape || shape->points.empty() )
			return pose;
		const matrix_t m = matrixOf( pose );
		const std::vector<float> &p = shape->points;
		double low = 1e9;
		for( size_t i = 0; i + 6 <= p.size(); i += 6 )
			low = std::min( low, static_cast<double>( m[2] ) * p[i] + static_cast<double>( m[6] ) * p[i + 1] + static_cast<double>( m[10] ) * p[i + 2] );
		pose.at[2] -= low;
		return pose;
	}

	three_t along( const three_t &from, double heading, double distance, double up )
	{
		return { from[0] + std::sin( heading * DEG ) * distance, from[1] + std::cos( heading * DEG ) * distance, from[2] + up };
	}

	three_t inPainting( const camera_t &camera, const three_t &w )
	{
		const double y = std::max( w[1], .01 ), k = camera.lens * ASPECT / y;
		return { .5 + w[0] * k, camera.horizon - camera.lens * ( w[2] - camera.height ) / y, k };
	}
}

namespace
{
	using namespace Backdrop;

	class Straight : public Path
	{
	public:
		explicit Straight( const Json &p ) : from_( p["from"].numbers<3>() ), bob_( p["bob"].numbers<3>() ), climb_( p["climb"].number() ) {}
		three_t at( double t ) const override
		{
			return along( { from_[0], from_[1], from_[2] + bob_[0] * std::sin( t * bob_[1] + bob_[2] ) }, heading, speed * t, climb_ * t );
		}

	private:
		three_t	from_, bob_;
		double	climb_;
	};

	// moves in a straight line from one place to another while the scene is shown
	class Line : public Path
	{
	public:
		Line( const Json &p, double hold ) : from_( p["from"].numbers<3>() ), to_( p["to"].numbers<3>() ), hold_( hold ) {}
		three_t at( double t ) const override
		{
			three_t out;
			for( int i = 0; i < 3; i++ )
				out[i] = from_[i] + ( to_[i] - from_[i] ) * t / hold_;
			return out;
		}

	private:
		three_t	from_, to_;
		double	hold_;
	};

	// path through points of the painting: x, y, size of one metre there (0 = the point is on the ground)
	class Route : public Path
	{
	public:
		Route( const Json &p, const camera_t &c ) : start_( p["start"].number() ), speedWave_( p["labours"].numbers<2>( { 0, 1 } ) ), pitches_( p["pitches"].numbers<2>() )
		{
			onLand = true;
			std::vector<three_t> places;
			for( const Json &one : p["through"].list() )
			{
				const three_t v = one.numbers<3>();
				const double d = v[2] ? c.lens * ASPECT / v[2] : c.lens * c.height / ( v[1] - c.horizon );
				places.push_back( { ( v[0] - .5 ) * d / ( c.lens * ASPECT ), d, c.height - ( v[1] - c.horizon ) * d / c.lens } );
			}
			if( places.size() < 2 )
				places.assign( 2, three_t{ 0, 1, 0 } );
			const int steps = STEPS * ( static_cast<int>( places.size() ) - 1 );
			for( int i = 0; i <= steps; i++ )
			{
				const three_t b = through( places, static_cast<double>( i ) / STEPS );
				const double gone = i ? marks_.back().gone + std::hypot( b[0] - marks_.back().place[0], b[1] - marks_.back().place[1] ) : 0;
				marks_.push_back( { gone, b } );
			}
		}
		three_t at( double t ) const override { return place( gone( t ) ); }
		double pitch( double t ) const override { return lies( gone( t ) )[1] + pitches_[0] * std::sin( t * pitches_[1] ); }
		double headingAt( double t ) const override { return lies( gone( t ) )[0]; }

	private:
		static constexpr int STEPS = 24;
		static constexpr double HALF = 2;		// half the length of the vehicle, in metres
		struct mark_t { double gone; three_t place; };

		three_t place( double m ) const
		{
			m = clamp( m, 0, marks_.back().gone - .01 );
			size_t i = 1;
			while( i + 1 < marks_.size() && marks_[i].gone < m )
				i++;
			const mark_t &a = marks_[i - 1], &b = marks_[i];
			const double way = b.gone - a.gone, q = ( m - a.gone ) / ( way ? way : 1 );
			return { mix( a.place[0], b.place[0], q ), mix( a.place[1], b.place[1], q ), mix( a.place[2], b.place[2], q ) };
		}
		two_t lies( double m ) const
		{
			const three_t a = place( m - HALF ), b = place( m + HALF );
			const double way = std::hypot( b[0] - a[0], b[1] - a[1] ), flat = way ? way : 1;
			return { std::atan2( b[0] - a[0], b[1] - a[1] ) / DEG, std::atan2( b[2] - a[2], flat ) / DEG };
		}
		// labours: strength / rate at which the speed goes up and down
		double gone( double t ) const { return start_ + speed * ( t + speedWave_[0] / speedWave_[1] * ( 1 - std::cos( t * speedWave_[1] ) ) ); }

		std::vector<mark_t>	marks_;
		double				start_;
		two_t				speedWave_, pitches_;
	};

	// run up to lift-off, then a climb that gets steeper, the nose follows the direction of flight
	class TakeOff : public Path
	{
	public:
		explicit TakeOff( const Json &p ) : from_( p["from"].numbers<3>() ), starts_( p["climb"]["starts"].number() ), builds_( p["climb"]["builds"].number( 1 ) ),
			most_( p["climb"]["most"].number() ), tail_( p["tailDown"].numbers<2>( { 0, 1 } ) ), turns_( p["rotates"].numbers<2>( { 0, 1 } ) ), noseUp_( p["noseUp"].number() )
		{
			liftOff = p["liftOff"].number();
		}
		three_t at( double t ) const override
		{
			const double rolled = t < liftOff ? .5 * speed / liftOff * t * t : .5 * speed * liftOff + speed * ( t - liftOff );
			return along( from_, heading, rolled, up( t ) );
		}
		double up( double t ) const override
		{
			const double a = std::max( 0.0, t - liftOff ), built = ( most_ - starts_ ) / builds_;
			return a < built ? starts_ * a + .5 * builds_ * a * a : starts_ * built + .5 * builds_ * built * built + most_ * ( a - built );
		}
		double pitch( double t ) const override
		{
			const double rate = t > liftOff ? std::min( starts_ + builds_ * std::max( 0.0, t - liftOff ), most_ ) : 0;
			return tail_[0] * ( 1 - smooth( t / tail_[1] ) ) + noseUp_ * smooth( ( t - liftOff + turns_[0] ) / turns_[1] ) + std::atan2( rate, speed ) / DEG;
		}

	private:
		three_t	from_;
		double	starts_, builds_, most_;
		two_t	tail_, turns_;
		double	noseUp_;
	};
}

namespace Backdrop
{
	std::unique_ptr<Path> newPath( const Json &data, const camera_t &camera, double hold )
	{
		const std::string_view kind = data["kind"].text();
		std::unique_ptr<Path> path;
		if( kind == "straight" )
			path = std::make_unique<Straight>( data );
		else if( kind == "line" )
			path = std::make_unique<Line>( data, hold );
		else if( kind == "route" )
			path = std::make_unique<Route>( data, camera );
		else if( kind == "takeoff" )
			path = std::make_unique<TakeOff>( data );
		else
			return nullptr;
		path->heading = data["heading"].number();
		path->speed = data["speed"].number();
		return path;
	}
}
