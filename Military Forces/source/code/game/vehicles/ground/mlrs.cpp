#include "../vehicle_table.h"

// MLRS
static const VehicleEntry entries[] =
{
	{ 52,
	{
		.descriptiveName = "MLRS",
		.tinyName = "MLRS",
		.modelName = "mlrs",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_GROUND,
		.cls = CLASS_GROUND_ARTY,
		.turnspeed = {50, 100, 100},
		.cam_dist = {0, 100, 62},
		.cam_height = {0, 100, 42},
		.mass = 25.0f,
		.maxspeed = 60,
		.minthrottle = -5,
		.maxthrottle = 10,
		.engines = 1,
		.engineKind = EngineKind::HeavyDiesel,
		.trackLink = 0.152f,
		.accel = 20,
		.maxhealth = 400,
		.gunoffset = {5, 0, 8},
		.maxfuel = 150,
		.gearheight = 335,
		.tailangle = 3,
		.weapons = { 0, WI_M26, WI_STINGER, 0, 0, 0, 0, WI_CFLARE },
		.ammo = { 0, 2, 4, 0, 0, 0, 0, 20 },
		.cockpitview = {0, 0, 14},
		.radarRange = 8000,
		.radarRange2 = 4000,
		// diesel engine behind the cab, exhaust grille on the right side
		.engineInFront = true,
		.numExhausts = 1,
		.exhausts = { { { 5.5f, -6.9f, 6.0f }, { -0.2f, -0.95f, 0.25f }, 0 } },
	} },
};

VehicleFamily VehicleFamilies::mlrs()
{
	return entries;
}
