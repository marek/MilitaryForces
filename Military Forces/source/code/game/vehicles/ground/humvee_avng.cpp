#include "../vehicle_table.h"

// HMMWV (AA)
static const VehicleEntry entries[] =
{
	{ 47,
	{
		.descriptiveName = "HMMWV (AA)",
		.tinyName = "HMMWV",
		.modelName = "humvee_avng",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_GROUND,
		.cls = CLASS_GROUND_SAM,
		.caps = HC_WHEELS,
		.turnspeed = {50, 100, 100},
		.cam_dist = {0, 100, 38},
		.cam_height = {0, 100, 19},
		.mass = 3.0f,
		.maxspeed = 85,
		.minthrottle = -5,
		.maxthrottle = 10,
		.engines = 1,
		.engineKind = EngineKind::LightDiesel,
		.wheels = 4,
		.wheelCF = 8,
		.accel = 35,
		.maxhealth = 130,
		.gunoffset = {8, 0, 2},
		.maxfuel = 160,
		.gearheight = 300,
		.tailangle = 6,
		.weapons = { WI_MG_12_7MM, WI_STINGER, 0, 0, 0, 0, 0, WI_CFLARE },
		.ammo = { 300, 8, 0, 0, 0, 0, 0, 20 },
		.cockpitview = {0, 0, 10},
		.radarRange = 8000,
		.radarRange2 = 4000,
		.trackCone = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		// 6.2 litre diesel, its exhaust pipe ends in front of the left rear wheel
		.engineInFront = true,
		.numExhausts = 1,
		.exhausts = { { { -4.4f, 4.2f, -1.0f }, { -0.2f, 0.95f, -0.1f }, 0 } },
	} },
};

VehicleFamily VehicleFamilies::humvee_avng()
{
	return entries;
}
