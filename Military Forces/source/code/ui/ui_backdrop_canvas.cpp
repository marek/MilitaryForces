#include "ui_backdrop.h"

namespace
{
	using namespace Backdrop;

	constexpr double FULL = 255;		// full value of a colour channel

	template<size_t n> void copy( const std::array<double, n> &from, float *to, double scale = 1 )
	{
		for( size_t i = 0; i < n; i++ )
			to[i] = static_cast<float>( from[i] * scale );
	}
}

namespace Backdrop
{
	void stroke_t::line( const two_t &a, const two_t &b, double width )
	{
		const double dx = b[0] - a[0], dy = b[1] - a[1], way = std::hypot( dx, dy ), k = way > 0 ? .5 * width / way : 0;
		const two_t half = { -dy * k, dx * k };
		sections.push_back( { a, half } );
		sections.push_back( { b, half } );
	}

	void Canvas::begin( double x, double y, double w, double h )
	{
		x_ = x;
		y_ = y;
		w_ = w;
		h_ = h;
		steps_.clear();
		sections_.clear();
		vehicles_.clear();
		pieces_.clear();
	}

	void Canvas::painting( const std::string &key ) { band( key, 0, 1, 0 ); }

	void Canvas::band( const std::string &key, double from, double to, double aside )
	{
		if( to <= from )
			return;
		backdropStep_t step = {};
		step.kind = backdropStepKind_t::PICTURE;
		step.picture = {};
		step.picture.picture = pictureNumber( key );
		step.picture.x = static_cast<float>( x_ + w_ / 2 + W( aside ) );
		step.picture.y = static_cast<float>( Y( ( from + to ) / 2 ) );
		step.picture.from = static_cast<float>( from );
		step.picture.to = static_cast<float>( to );
		step.picture.w = static_cast<float>( w_ );
		step.picture.h = static_cast<float>( h_ * ( to - from ) );
		Vector4Set( step.picture.colour, 1, 1, 1, 1 );
		steps_.push_back( step );
	}

	void Canvas::soft( const char *name, const three_t &colour, double x, double y, double w, double h, double alpha, bool add, double turn )
	{
		backdropStep_t step = {};
		step.kind = backdropStepKind_t::PICTURE;
		step.picture = {};
		step.picture.picture = pictureNumber( name );
		step.picture.to = 1;
		step.picture.x = static_cast<float>( X( x ) );
		step.picture.y = static_cast<float>( Y( y ) );
		step.picture.w = static_cast<float>( W( w ) );
		step.picture.h = static_cast<float>( W( h ) );
		step.picture.turn = static_cast<float>( turn );
		step.picture.shape = true;
		step.picture.add = add;
		copy( colour, step.picture.colour, 1 / FULL );
		step.picture.colour[3] = static_cast<float>( clamp( alpha, 0, 1 ) );
		steps_.push_back( step );
	}

	void Canvas::stroke( const stroke_t &from )
	{
		if( from.sections.empty() )
			return;
		backdropStep_t step = {};
		step.kind = backdropStepKind_t::STROKE;
		step.stroke = {};
		backdropStrokeStep_t &s = step.stroke;
		s.firstSection = static_cast<int>( sections_.size() );
		s.sectionsEach = from.each;
		s.numStrokes = static_cast<int>( from.sections.size() ) / from.each;
		s.roundEnds = from.roundEnds;
		copy( from.colour, s.colour, 1 / FULL );
		copy( from.alpha, s.alpha );
		s.middle = static_cast<float>( from.middle );
		copy( from.from, s.from );
		copy( from.to, s.to );
		s.blur = static_cast<float>( from.blur );
		s.add = from.add;
		for( const section_t &section : from.sections )
		{
			backdropSection_t &out = sections_.emplace_back();
			copy( section.middle, out.middle );
			copy( section.half, out.half );
		}
		steps_.push_back( step );
	}

	void Canvas::vehicles( const camera_t &camera, const std::vector<pose_t> &all, const vehicleLook_t &look )
	{
		backdropStep_t step = {};
		step.kind = backdropStepKind_t::VEHICLES;
		step.vehicles = {};
		backdropVehiclesStep_t &v = step.vehicles;
		v.first = static_cast<int>( vehicles_.size() );
		VectorSet( v.camera, static_cast<float>( camera.horizon ), static_cast<float>( camera.lens ), static_cast<float>( camera.height ) );
		copy( look.light, v.light );
		copy( look.material, v.material );
		copy( look.haze, v.haze );
		copy( look.mud, v.mud );
		v.shadow = static_cast<float>( look.shadow );
		v.reflect = static_cast<float>( look.reflect );
		v.water = look.water;
		for( const pose_t &pose : all )
		{
			const shape_t *shape = shapeOf( pose.model );
			if( !shape )
				continue;
			backdropVehicle_t &out = vehicles_.emplace_back();
			out.model = shape->number;
			out.ground = static_cast<float>( pose.base );
			const matrix_t m = matrixOf( pose );
			std::copy( m.begin(), m.end(), out.place );
			v.count++;
		}
		steps_.push_back( step );
	}

	void Canvas::fuel( const std::vector<piece_t> &all, const four_t &haze, const four_t &tone, double dim )
	{
		if( all.empty() )
			return;
		backdropStep_t step = {};
		step.kind = backdropStepKind_t::FUEL;
		step.fuel = {};
		backdropFuelStep_t &f = step.fuel;
		f.first = static_cast<int>( pieces_.size() );
		f.count = static_cast<int>( all.size() );
		f.smoke = pictureNumber( FUEL_PICTURES[0] );
		f.ball = pictureNumber( FUEL_PICTURES[1] );
		f.flames = pictureNumber( FUEL_PICTURES[2] );
		copy( haze, f.haze );
		copy( tone, f.tone );
		f.dim = static_cast<float>( dim );
		for( const piece_t &p : all )
		{
			backdropPiece_t &out = pieces_.emplace_back();
			const double whole = std::floor( p.moment );
			out.x = static_cast<float>( p.x );
			out.y = static_cast<float>( p.y );
			out.w = static_cast<float>( p.w );
			out.h = static_cast<float>( p.h );
			out.turn = static_cast<float>( p.turn );
			out.as = p.as;
			out.still = p.still;
			out.mirrored = p.mirrored;
			out.burnt = static_cast<float>( p.burnt );
			out.kind = static_cast<float>( p.kind );
			out.moment = static_cast<float>( whole );
			out.frameBlend = static_cast<float>( p.moment - whole );
			copy( p.colour, out.colour );
			out.colour[3] = static_cast<float>( p.alpha );
		}
		steps_.push_back( step );
	}

	void Canvas::light( const three_t &colour, double alpha )
	{
		backdropStep_t step = {};
		step.kind = backdropStepKind_t::FILL;
		copy( colour, step.fill, 1 / FULL );
		step.fill[3] = static_cast<float>( alpha );
		steps_.push_back( step );
	}

	backdropScene_t Canvas::scene() const
	{
		return { static_cast<float>( x_ ), static_cast<float>( y_ ), static_cast<float>( w_ ), static_cast<float>( h_ ),
			steps_.data(), static_cast<int>( steps_.size() ), sections_.data(), vehicles_.data(), pieces_.data() };
	}
}
