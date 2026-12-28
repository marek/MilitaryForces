#include "../vehicle_table.h"

static constexpr AircraftLamps lamps =
{
	.wing = { -0.7f, 67.7f, 2.8f },
	.tail = { -62.5f, 0, 3.7f },
};

// B-17g
static const VehicleEntry entries[] =
{
	{ 40,
	{
		.descriptiveName = "B-17g",
		.tinyName = "B-17",
		.modelName = "b17g",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_WW2,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_BOMBER,
		.flags = VF_GUNSTATIONS,
		.caps = HC_GEAR|HC_PROP| HC_TAILDRAGGER| HC_WEAPONBAY,
		.turnspeed = {40, 30, 100},
		.cam_dist = {0, 170, 145},
		.cam_height = {0, 100, 30},
		.stallspeed = 100,
		.maxspeed = 320,
		.maxthrottle = 10,
		.engines = 4,
		.engineKind = EngineKind::RadialFour,
		.accel = 220,
		.maxhealth = 1500,
		.gunoffset = {3.1, -9, -0.2},
		.maxfuel = 60,
		.tailangle = -8,
		.weapons = { WI_MG_8XCAL50, WI_MK82, 0, 0, 0, 0, 0, 0 },
		.ammo = { 450, 32, 0, 0, 0, 0, 0, 0 },
		.cockpitview = {-4.9, 0, 7.3},
		.trackCone2 = -1,
		.gearTime = 1400,
		.bayTime = 500,
		.shadowCoords = {-14.6, 0, 73.2, 73.2},
		.lamps = lamps,
	} },
};

VehicleFamily VehicleFamilies::b17g()
{
	return entries;
}
