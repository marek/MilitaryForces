#ifndef UI_BACKDROP_H
#define UI_BACKDROP_H

// must match docs/ui-concepts/menu-backdrop.html
// x, y and sizes are fractions of the painting (0 to 1), places in a scene are in metres with z up

#include "../game/q_shared.h"
#include "../renderercommon/tr_backdrop.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Backdrop
{
	using two_t = std::array<double, 2>;
	using three_t = std::array<double, 3>;
	using four_t = std::array<double, 4>;
	using matrix_t = std::array<float, 16>;

	inline constexpr double PI = 3.141592653589793;
	inline constexpr double DEG = PI / 180;
	inline constexpr double TURN = 2 * PI;
	inline constexpr double ASPECT = 9.0 / 16.0;		// height divided by width of the paintings

	inline constexpr three_t DUST = { 205, 176, 128 };
	inline constexpr three_t SMOKE = { 22, 18, 14 };
	inline constexpr three_t LIGHT = { 255, 236, 196 };
	inline constexpr three_t MUD = { 58, 44, 27 };
	inline constexpr three_t RUT = { 24, 18, 10 };

	inline double frac( double v ) { return v - std::floor( v ); }
	inline double mix( double a, double b, double k ) { return a + ( b - a ) * k; }
	inline double clamp( double v, double a, double b ) { return std::min( b, std::max( a, v ) ); }
	inline double smooth( double k ) { k = clamp( k, 0, 1 ); return k * k * ( 3 - 2 * k ); }
	// random number 0 to 1, the same n always gives the same number
	inline double rnd( double n ) { return frac( std::sin( n * 127.1 + 311.7 ) * 43758.5453 ); }
	// random number -1 to 1, the same n always gives the same number
	inline double either( double n ) { return 2 * rnd( n ) - 1; }
	inline double brightness( const three_t &c ) { return .30 * c[0] + .59 * c[1] + .11 * c[2]; }

	// a JSON value, it points into the file's text and is parsed when it is read
	class Json
	{
	public:
		Json() = default;
		Json( const char *at, const char *end ) : at_( at ), end_( end ) {}
		explicit operator bool() const { return at_ != nullptr; }
		Json operator[]( const char *name ) const;
		std::vector<Json> list() const;
		std::vector<std::pair<std::string, Json>> members() const;
		double number( double otherwise = 0 ) const;
		bool truth( bool otherwise = false ) const;
		bool isObject() const;
		bool isString() const;
		std::string_view text() const;
		template<size_t n> std::array<double, n> numbers( const std::array<double, n> &otherwise = {} ) const
		{
			std::array<double, n> out = otherwise;
			const std::vector<Json> all = list();
			for( size_t i = 0; i < std::min( n, all.size() ); i++ )
				out[i] = all[i].number();
			return out;
		}

	private:
		const char *at_ = nullptr, *end_ = nullptr;
	};

	struct shape_t
	{
		int					number = 0;			// shape number in the renderer
		std::vector<float>	points;				// position and normal, 6 floats per point
		three_t				pivot = {};			// point the shape rotates around
		three_t				size = {};
		three_t				muzzle = {};		// end of the gun barrel
	};

	bool loadShapes();
	void forgetShapes();
	const shape_t *shapeOf( const std::string &name );

	struct camera_t { double horizon = 0, lens = 0, height = 0; };

	struct pictureWanted_t
	{
		std::string			name;				// file name
		bool				plain = false;		// use the file unchanged, for shapes and fire pictures
		std::vector<two_t>	outline;			// polygon, the foreground inside it is cut out
		double				solid = 0, clear = 1;

		std::string key() const { return outline.empty() ? name : name + " in front"; }
	};

	// 0 = not loaded
	int pictureNumber( const std::string &key );
	// average colour around a point
	three_t sampled( const std::string &picture, double x, double y, int reach );

	struct pose_t
	{
		std::string	model;
		three_t		at = {};
		double		heading = 0, pitch = 0, roll = 0;		// degrees, heading 0 = away from the viewer
		double		base = 0;								// height of the ground under the model, in metres
	};

	class Path
	{
	public:
		virtual ~Path() = default;
		virtual three_t at( double t ) const = 0;
		virtual double up( double ) const { return 0; }		// metres above the start
		virtual double pitch( double ) const { return 0; }
		virtual double headingAt( double ) const { return heading; }

		double	heading = 0, speed = 0, liftOff = 0;
		bool	onLand = false;
	};

	std::unique_ptr<Path> newPath( const Json &data, const camera_t &camera, double hold );
	matrix_t matrixOf( const pose_t &pose );
	pose_t seated( pose_t pose );
	three_t along( const three_t &from, double heading, double distance, double up = 0 );
	// returns x, y and the size of one metre at that place
	three_t inPainting( const camera_t &camera, const three_t &place );
	template<size_t n> std::array<double, n> through( const std::vector<std::array<double, n>> &p, double f )
	{
		const int last = static_cast<int>( p.size() ) - 1, i = std::min( last - 1, static_cast<int>( std::floor( f ) ) );
		const double q = f - i;
		const auto &p0 = p[std::max( 0, i - 1 )], &p1 = p[i], &p2 = p[i + 1], &p3 = p[std::min( last, i + 2 )];
		std::array<double, n> out;
		for( size_t k = 0; k < n; k++ )
			out[k] = .5 * ( 2 * p1[k] + ( p2[k] - p0[k] ) * q + ( 2 * p0[k] - 5 * p1[k] + 4 * p2[k] - p3[k] ) * q * q + ( 3 * p1[k] - p0[k] - 3 * p2[k] + p3[k] ) * q * q * q );
		return out;
	}

	struct piece_t
	{
		double			x = 0, y = 0, w = 0, h = 0, turn = 0;
		backdropFuel_t	as = backdropFuel_t::SMOKE;
		int				still = 0;
		bool			mirrored = false;
		double			burnt = 0, kind = 0, moment = 0;
		three_t			colour = { 1, 1, 1 };
		double			alpha = 0;
		double			far = 0;
	};

	inline constexpr int SMOKE_STILLS = 8;
	inline constexpr double SMOKE_ROLL = 40, SMOKE_SPIN = 3;		// degrees a puff may be tilted / degrees per second it turns

	struct glow_t { double x, y, w, alpha; };

	class BombSite												// converts places on the bombed ground to places in the painting
	{
	public:
		virtual ~BombSite() = default;
		virtual three_t put( double x, double depth, double z ) const = 0;
		virtual double wind( double since ) const = 0;			// metres per second, to the right
	};

	struct bombFire_t
	{
		std::vector<piece_t>	column, foot, ball, flames;		// sorted, farthest first
		std::vector<glow_t>		glows;							// light of the flames on the ground
		double					strength = 0;					// 0 to 1, how much of the ground burns
	};

	// height: burst height in metres, beside: metres to a fire next to it that it joins, 0 = none
	inline constexpr double LARGEST_BURST = 48;
	bombFire_t bombFire( double seed, double height, double beside, double seconds, const BombSite &site, const three_t &light );

	struct section_t { two_t middle, half; };					// display pixels

	struct stroke_t
	{
		std::vector<section_t>	sections;
		int						each = 2;						// number of sections in each stroke
		bool					roundEnds = false;
		three_t					colour = {};
		three_t					alpha = {};						// alpha at `from`, at `middle` (0 to 1 of the way) and at `to`
		double					middle = .5;
		two_t					from = {}, to = {};
		double					blur = 0;
		bool					add = false;

		void line( const two_t &a, const two_t &b, double width );
		void evenly( double alphaOfAll ) { alpha = { alphaOfAll, alphaOfAll, alphaOfAll }; }
	};

	struct vehicleLook_t
	{
		three_t	light = {};
		four_t	material = {};
		three_t	haze = { .42, .34, .24 };
		four_t	mud = {};
		double	shadow = 0, reflect = 0;
		bool	water = false;
	};

	class Canvas
	{
	public:
		void begin( double x, double y, double w, double h );
		double X( double x ) const { return x_ + x * w_; }
		double Y( double y ) const { return y_ + y * h_; }
		double W( double w ) const { return w * w_; }
		two_t place( double x, double y ) const { return { X( x ), Y( y ) }; }

		void painting( const std::string &key );
		void band( const std::string &key, double from, double to, double aside );
		void soft( const char *name, const three_t &colour, double x, double y, double w, double h, double alpha, bool add = false, double turn = 0 );
		void stroke( const stroke_t &stroke );
		void vehicles( const camera_t &camera, const std::vector<pose_t> &all, const vehicleLook_t &look );
		void fuel( const std::vector<piece_t> &all, const four_t &haze, const four_t &tone, double dim );
		void light( const three_t &colour, double alpha );
		backdropScene_t scene() const;

	private:
		double x_ = 0, y_ = 0, w_ = 0, h_ = 0;
		std::vector<backdropStep_t>		steps_;
		std::vector<backdropSection_t>	sections_;
		std::vector<backdropVehicle_t>	vehicles_;
		std::vector<backdropPiece_t>	pieces_;
	};

	struct scene_t;
	class Tank;

	class Layer
	{
	public:
		virtual ~Layer() = default;
		virtual void draw( Canvas &c, double t, const scene_t &scene ) const = 0;
		virtual void wants( std::vector<pictureWanted_t> & ) const {}
		virtual const Tank *tank( int ) const { return nullptr; }
	};

	// swings: per second, damped: damping ratio. sprung() adds up all hits so far, one hit peaks at 1
	struct spring_t { double swings, damped; };
	double sprung( const std::vector<double> &struck, double t, const spring_t &spring );

	// shakes the whole picture at every explosion
	struct shake_t
	{
		std::vector<double>	at;
		double				far = 0, dies = 1;
	};

	struct scene_t
	{
		std::string							id;
		int									era = 0;
		bool								core = false;
		double								hold = 0;
		two_t								from = {}, to = {}, zoom = { 1, 1 };
		camera_t							camera;
		shake_t								shake;
		std::string							painting;
		std::vector<std::unique_ptr<Layer>>	layers;

		std::vector<pictureWanted_t> wants() const;
	};

	inline constexpr const char *SOFT_PICTURES[] = { "puff.png", "glow.png" };
	inline constexpr const char *FUEL_PICTURES[] = { "fuel_smoke.png", "fuel_ball.png", "fuel_flames.png" };

	// nullptr = unknown type
	std::unique_ptr<scene_t> newScene( const Json &data );

	// words: width of the menu text in pixels, the scene is darkened behind it
	bool draw( double words );
	void forget();
	// shows the scene `id` stopped at `second`, without an id the scenes play on
	void hold( const char *id, double second, const char *next );
}

#endif
