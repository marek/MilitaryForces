#include "../vehicle_table.h"

static constexpr AircraftLamps lamps =
{
	.wing = { -4.7f, 14.9f, -3.6f },
	.tail = { -47.6f, 0, 9.6f },
	.numBeacons = 2,
	.beacons = { { -20, 0, 3.7f }, { -5, 0, -6.9f } },
};

// Mi-24V Hind, Mi-24V Hind (CAS)
static const VehicleEntry entries[] =
{
	{ 58,
	{
		.descriptiveName = "Mi-24V Hind",
		.tinyName = "Mi-24",
		.modelName = "mi-24",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_HELO,
		.cls = CLASS_HELO_ATTACK,
		.caps = HC_GEAR,
		.turnspeed = {50, 125, 70},
		.cam_dist = {0, 100, 80},
		.cam_height = {0, 100, 25},
		.maxspeed = 170,
		.minthrottle = -5,
		.maxthrottle = 10,
		.engines = 1,
		.engineKind = EngineKind::RotorFiveBlade,
		.accel = 33,
		.maxhealth = 300,
		.gunoffset = {23, 0, -6},
		.maxfuel = 160,
		.weapons = { WI_MGT_YAKB, WI_AT6, WI_S8, 0, 0, 0, 0, WI_FLARE },
		.ammo = { 1470, 2, 4, 0, 0, 0, 0, 30 },
		.turret = { 1, 0, 0, 0, 0, 0, 0, 0 },
		.cockpitview = {0, 0, 10},
		.radarRange = 8000,
		.radarRange2 = 5000,
		.trackCone = -1,
		.gearTime = 1200,
		.liftRate = 0.8f,
		.rotorDiameter = 74.1f,
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::Russian,
	} },

	{ 59,
	{
		.descriptiveName = "Mi-24V Hind (CAS)",
		.tinyName = "Mi-24",
		.modelName = "mi-24",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_HELO,
		.cls = CLASS_HELO_ATTACK,
		.caps = HC_GEAR,
		.turnspeed = {50, 125, 70},
		.cam_dist = {0, 100, 80},
		.cam_height = {0, 100, 25},
		.maxspeed = 170,
		.minthrottle = -5,
		.maxthrottle = 10,
		.engines = 1,
		.engineKind = EngineKind::RotorFiveBlade,
		.accel = 33,
		.maxhealth = 300,
		.gunoffset = {23, 0, -6},
		.maxfuel = 160,
		.weapons = { WI_MGT_YAKB, WI_S5, WI_S8, 0, 0, 0, 0, WI_FLARE },
		.ammo = { 1470, 2, 2, 0, 0, 0, 0, 30 },
		.turret = { 1, 0, 0, 0, 0, 0, 0, 0 },
		.cockpitview = {0, 0, 10},
		.radarRange = 8000,
		.radarRange2 = 5000,
		.trackCone = -1,
		.gearTime = 1200,
		.liftRate = 0.8f,
		.rotorDiameter = 74.1f,
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::Russian,
	} },
};

VehicleFamily VehicleFamilies::mi_24()
{
	return entries;
}
