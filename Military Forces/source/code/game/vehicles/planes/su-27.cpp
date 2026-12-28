#include "../vehicle_table.h"

static constexpr AircraftLamps lamps =
{
	.wing = { -5.2f, 29.5f, -1.0f },
	.tail = { -38.8f, 0, -0.4f },
	.numBeacons = 2,
	.beacons = { { -5, 0, 1.4f }, { -5, 0, -2.2f } },
};

// Su-27 Flanker
static const VehicleEntry entries[] =
{
	{ 69,
	{
		.descriptiveName = "Su-27 Flanker",
		.tinyName = "Su-27",
		.modelName = "su-27",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_FIGHTER,
		.caps = HC_GEAR|HC_SPEEDBRAKE| HC_VAPOR,
		.turnspeed = {70, 50, 260},
		.cam_dist = {0, 110, 90},
		.cam_height = {0, 100, 24},
		.stallspeed = 220,
		.maxspeed = 880,
		.maxthrottle = 15,
		.engines = 2,
		.engineKind = EngineKind::JetFighter,
		.accel = 260,
		.maxhealth = 150,
		.gunoffset = {21.1f, 3.72f, 0.59f},
		.maxfuel = 80,
		.gearheight = 4.2f,
		.weapons = { WI_MG_30MM, WI_ARCHER, WI_ALAMO, 0, 0, 0, 0, WI_FLARE },
		.ammo = { 450, 4, 6, 0, 0, 0, 0, 35 },
		.cockpitview = {28.6f, 0, 5.4f},
		.effectModel = AB_RED,
		.radarRange = 11000,
		.radarRange2 = 6000,
		.trackCone2 = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		.shadowCoords = {10,0,50,31},
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::Russian,
	} },
};

VehicleFamily VehicleFamilies::su_27()
{
	return entries;
}
