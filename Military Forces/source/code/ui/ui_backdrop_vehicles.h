#ifndef UI_BACKDROP_VEHICLES_H
#define UI_BACKDROP_VEHICLES_H

#include "ui_backdrop.h"

namespace Backdrop
{
	// wind for all smoke and dust, its strength and direction change over time
	struct breeze_t
	{
		explicit breeze_t( const Json &k ) : wind( k["wind"].numbers<2>() ), gusts( k["gusts"].numbers<2>( { 0, 1 } ) ) {}
		two_t carries( double from, double to ) const
		{
			const double much = gusts[0], often = gusts[1];
			const auto gone = [&]( double u ) { return u + much / often * ( 1 - std::cos( u * often ) ) + .4 * much / ( often * 2.3 ) * std::sin( u * often * 2.3 ); };
			const auto veer = [&]( double u ) { return much / ( often * .6 ) * std::sin( u * often * .6 + 1 ); };
			const double d = gone( to ) - gone( from ), v = veer( to ) - veer( from );
			return { wind[0] * d - wind[1] * v * .6, wind[1] * d + wind[0] * v * .6 };
		}
		two_t wind, gusts;
	};

	// how smoke or dust behaves after it is made: it slows down, spreads, fades and drifts with the wind
	struct lingers_t
	{
		explicit lingers_t( const Json &k ) : each( k["each"].number() ), life( k["life"].number( 1 ) ), alpha( k["alpha"].number() ), gathers( k["gathers"].number( 1 ) ), slows( k["slows"].number( 1 ) ),
			reach( k["reach"].number() ), spread( k["spread"].number() ), lifts( k["lifts"].number() ), climbs( k["climbs"].number() ), curls( k["curls"].number() ), turns( k["turns"].number() ),
			rolls( k["rolls"].number() ), pales( k["pales"].number() ), shears( k["shears"].number() ), drawnOut( k["drawnOut"].number() ), gaps( k["gaps"].number() ), size( k["size"].numbers<2>() ) {}
		double	each, life, alpha, gathers, slows, reach, spread, lifts, climbs, curls, turns, rolls, pales, shears, drawnOut, gaps;
		two_t	size;
	};

	struct gun_t
	{
		explicit gun_t( const Json &k );
		double tipped( double t ) const;		// degrees the hull rocks after a shot
		double pressed( double t ) const;		// metres the hull is pressed down
		double shoved( double t ) const;		// metres the vehicle is pushed back
		double slid( double t ) const;			// metres the barrel slides back

		std::vector<double>	fires;				// times of the shots in seconds
		double				rocks, sinks, shoves;
	};

	struct muzzle_t { three_t at, way; double heading; };

	class Tank
	{
	public:
		virtual ~Tank() = default;
		virtual const gun_t *gun() const = 0;
		virtual muzzle_t muzzle( double t ) const = 0;		// position of the end of the barrel, and its direction
		virtual const Path &way() const = 0;
		virtual const std::string &name() const = 0;
	};

	std::unique_ptr<Layer> newBlast( const Json &data );
	std::unique_ptr<Layer> newLeaves( const Json &data );

	std::unique_ptr<Layer> newVehicles( const Json &data, const scene_t &scene );
	std::unique_ptr<Layer> newStream( const Json &data );
}

#endif
