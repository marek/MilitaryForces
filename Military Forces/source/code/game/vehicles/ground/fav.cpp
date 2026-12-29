#include "../vehicle_table.h"

// Fast Attack Vehicle
static const VehicleEntry entries[] =
{
	{ 45,
	{
		.descriptiveName = "Fast Attack Vehicle",
		.tinyName = "FAV",
		.modelName = "fav",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_GROUND,
		.cls = CLASS_GROUND_RECON,
		.flags = VF_SMALLTARGET,
		.caps = HC_WHEELS,
		.turnspeed = {50, 100, 100},
		.cam_dist = {0, 100, 38.4},
		.cam_height = {0, 100, 12.8},
		.mass = 1.0f,
		.maxspeed = 140,
		.minthrottle = -5,
		.maxthrottle = 10,
		.engines = 1,
		.engineKind = EngineKind::FlatFour,
		.wheels = 4,
		.wheelCF = 10.2,
		.accel = 50,
		.maxhealth = 130,
		.gunoffset = {10.2, 0, 2.6},
		.maxfuel = 160,
		.gearheight = 300,
		.tailangle = 6,
		.weapons = { WI_MG_12_7MM, WI_HELLFIRE, 0, 0, 0, 0, 0, WI_CFLARE },
		.ammo = { 800, 2, 0, 0, 0, 0, 0, 20 },
		.cockpitview = {0, 0, 12.8},
		.radarRange = 8000,
		.radarRange2 = 4000,
		.trackCone = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		// flat-four petrol engine in the rear
		.numExhausts = 1,
		.exhausts = { { { -6.9f, 1.2f, -1.5f }, { -1.0f, 0, 0 }, 0 } },
	} },
};

VehicleFamily VehicleFamilies::fav()
{
	return entries;
}
