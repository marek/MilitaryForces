#include "../vehicle_table.h"

// BMP-3
static const VehicleEntry entries[] =
{
	{ 70,
	{
		.descriptiveName = "BMP-3",
		.tinyName = "BMP-3",
		.modelName = "bmp-3",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_GROUND,
		.cls = CLASS_GROUND_APC,
		.caps = HC_AMPHIBIOUS,
		.turnspeed = {50, 100, 100},
		.cam_dist = {0, 100, 34},
		.cam_height = {0, 100, 18},
		.mass = 18.7f,
		.maxspeed = 75,
		.minthrottle = -5,
		.maxthrottle = 10,
		.engines = 1,
		.engineKind = EngineKind::TankDiesel,
		.accel = 30,
		.maxhealth = 200,
		.gunoffset = {11.2f, 1.4f, 2.8f},
		.maxfuel = 160,
		.gearheight = 300,
		.tailangle = 6,
		.weapons = { WI_MG_30MM, WI_100MM_GUN, WI_HELLFIRE, 0, 0, 0, 0, WI_CFLARE },
		.ammo = { 500, 40, 4, 0, 0, 0, 0, 20 },
		.cockpitview = {0, 0, 14},
		.radarRange = 8000,
		.radarRange2 = 5000,
		.trackCone = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		// UTD-29 diesel, air grilles high on both sides of the rear
		.numExhausts = 2,
		.exhausts = { { { -8.0f, 6.7f, 2.9f }, { -0.3f, 0.95f, 0.1f }, 0 }, { { -8.0f, -6.7f, 2.9f }, { -0.3f, -0.95f, 0.1f }, 0 } },
	} },
};

VehicleFamily VehicleFamilies::bmp_3()
{
	return entries;
}
