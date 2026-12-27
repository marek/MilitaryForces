#ifndef __CG_VEHICLEFX_H__
#define __CG_VEHICLEFX_H__

#include "../game/q_shared.h"
#include "../game/bg_public.h"

// state of a drawn vehicle, input for its dust, smoke and water effects
struct VehicleMotion
{
	int		entity;
	int		client;
	int		vehicle;
	Vec3	origin;
	Vec3	axis[3];
	Vec3	velocity;
	float	throttle;		// fraction of full throttle, negative in reverse
	float	nozzles;		// degrees a plane's nozzles are turned down, 0 for vehicles without such nozzles
	bool	landed;
	bool	dead;
};

// state of a vehicle at the moment it is destroyed
struct WreckLeft
{
	int		vehicle;			// vehicle table index, -1 = none
	int		team;				// team whose paint the wreck has
	Vec3	origin, angles, velocity;
	float	turretAngle, gunAngle;
};

// dust, snow, spray or grass that a rotor close to the ground blows outwards
class RotorDust
{
public:
	static void		blow( const VehicleMotion& motion );
	static void		clear();
};

// exhaust smoke of a ground vehicle, thicker when the engine works harder
class Exhaust
{
public:
	static void		smoke( const VehicleMotion& motion );
	static void		clear();
};

// wakes and spray on water, vapour lines at the wingtips. swing: angle of swing wings in degrees
class VehicleFx
{
public:
	static void		waterAndAir( const VehicleMotion& motion, float swing = 0.0f );
};

// Smoke and flames of a damaged vehicle: thin grey smoke at first, then thick black smoke, then also flames.
// An aircraft that is shot down trails both until it hits the ground
class DamageSmoke
{
public:
	// damage: the value from GameShared::damageShown
	static void		follow( const VehicleMotion& motion, int damage );
	static void		hit( const Vec3& place, int damage );
	static void		clear();
};

// Destroyed vehicles. A wreck falls to the ground if it was in the air, burns with a tall column of black smoke,
// then only smoulders, and is removed after cg_debrisTime
class Wrecks
{
public:
	static void		leave( const WreckLeft& left );
	static void		addToScene();
	static void		clear();
};

#endif
