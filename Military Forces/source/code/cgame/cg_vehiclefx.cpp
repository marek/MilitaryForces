#include "cg_local.h"
#include "cg_bombfire.h"
#include "cg_gunblast.h"
#include "cg_rocketblast.h"
#include "cg_hullsway.h"
#include "cg_impacts.h"
#include "cg_puffs.h"
#include "cg_ricochets.h"
#include "cg_casings.h"
#include "cg_vehiclefx.h"
#include "cg_wakes.h"
#include "cg_waterspray.h"
#include "cg_wingtips.h"
#include "cg_heatshimmer.h"
#include "cg_winglights.h"

void CGame::initVehicleFx()
{
	Puffs::clear();
	RotorDust::clear();
	Exhaust::clear();
	Impacts::clear();
	BombFire::clear();
	GunBlast::clear();
	RocketBlast::clear();
	HullSway::clear();
	Ricochets::clear();
	Casings::clear();
	DamageSmoke::clear();
	Wrecks::clear();
	Wakes::clear();
	WaterSpray::clear();
	WingtipLines::clear();
	HeatShimmer::registerMedia();
	HeatShimmer::clear();
	WingLights::registerMedia();
}

void VehicleFx::waterAndAir( const VehicleMotion& motion, float swing )
{
	const completeVehicleData_t& veh = availableVehicles[motion.vehicle];
	if( veh.cat & CAT_BOAT )
	{
		Wakes::follow( motion );
		WaterSpray::bow( motion );
		return;
	}
	if( veh.caps & HC_AMPHIBIOUS )
		Wakes::follow( motion );
	WaterSpray::watch( motion );
	if( motion.dead || !( veh.cat & ( CAT_PLANE | CAT_HELO ) ) )
		return;
	WaterSpray::skim( motion );
	if( veh.cat & CAT_PLANE )
		WingtipLines::follow( motion, swing );
}

VehicleMotion ClientEntity::motionForFx( int vehicle, const BasicDrawInfo_t& drawn ) const
{
	const completeVehicleData_t& veh = availableVehicles[vehicle];
	VehicleMotion motion;
	motion.entity = this->currentState.number;
	motion.client = this->currentState.eType == ET_MISC_VEHICLE ? -1 : this->currentState.clientNum;
	motion.vehicle = vehicle;
	motion.origin = Vec3( drawn.origin );
	for( int i = 0; i < 3; ++i )
		motion.axis[i] = Vec3( drawn.axis[i] );
	motion.velocity = Vec3( this->currentState.pos.trDelta );
	// more than max is reverse
	const int throttle = ( veh.cat & CAT_GROUND ) && this->currentState.frame > veh.maxthrottle ? veh.maxthrottle - this->currentState.frame : this->currentState.frame;
	motion.throttle = veh.maxthrottle > 0 ? static_cast<float>( throttle ) / veh.maxthrottle : 0.0f;
	motion.nozzles = ( veh.caps & HC_VECTORED_THRUST ) ? this->lerpAngles2[PITCH] : 0.0f;
	motion.landed = ( this->currentState.ONOFF & OO_LANDED ) != 0;
	motion.dead = ( this->currentState.eFlags & EF_DEAD ) != 0;
	return motion;
}

// -1 = none
int ClientEntity::vehicleShown() const
{
	const entityState_t& state = this->currentState;
	const int vehicle = state.number < MAX_CLIENTS ? cgs.clientinfo[state.clientNum].vehicle : state.modelindex;
	return vehicle < bg_numberOfVehicles ? vehicle : -1;
}

WreckLeft ClientEntity::wreckLeft() const
{
	// our own entity is out of date
	const bool own = this->currentState.number == cg.predictedPlayerState.clientNum;
	const entityState_t& state = own ? cg.predictedPlayerEntity.currentState : this->currentState;
	const bool player = state.number < MAX_CLIENTS;
	const clientInfo_t& client = cgs.clientinfo[player ? state.clientNum : 0];
	WreckLeft left;
	left.vehicle = this->vehicleShown();
	left.team = cgs.gametype < GT_TEAM ? 0 : !player ? state.generic1 : client.paintTeam ? client.paintTeam : client.team;
	left.origin = Vec3( own ? cg.predictedPlayerEntity.lerpOrigin : this->lerpOrigin );
	left.angles = Vec3( state.angles );
	left.velocity = Vec3( state.pos.trDelta );
	left.gunAngle = state.angles2[PITCH];
	left.turretAngle = state.angles2[ROLL];
	return left;
}
