#include "../vehicle_table.h"

// F-22 Raptor
static const VehicleEntry entries[] =
{
	{ 66,
	{
		.descriptiveName = "F-22 Raptor",
		.tinyName = "F-22",
		.modelName = "f-22",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_FIGHTER,
		.flags = VF_STEALTH,
		.caps = HC_GEAR|HC_SPEEDBRAKE| HC_VAPOR|HC_WEAPONBAY,
		.turnspeed = {80, 50, 280},
		.cam_dist = {0, 110, 76},
		.cam_height = {0, 100, 20},
		.stallspeed = 200,
		.maxspeed = 720,
		.maxthrottle = 15,
		.engines = 2,
		.engineKind = EngineKind::JetFighter,
		.accel = 260,
		.maxhealth = 130,
		.gunoffset = {20.92f, 6.43f, 1.04f},
		.maxfuel = 60,
		.gearheight = 5.4f,
		.weapons = { WI_MG_20MM, WI_SIDEWINDER, WI_AMRAAM, 0, 0, 0, 0, WI_FLARE },
		.ammo = { 450, 2, 6, 0, 0, 0, 0, 30 },
		.cockpitview = {33, 0, 5.4f},
		.effectModel = AB_BALL,
		.radarRange = 7500,
		.radarRange2 = 6500,
		.trackCone2 = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		.shadowCoords = {14,0,43,28},
	} },
};

VehicleFamily VehicleFamilies::f_22()
{
	return entries;
}
