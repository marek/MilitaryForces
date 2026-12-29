#include "../vehicle_table.h"

static constexpr AircraftLamps lamps =
{
	.wing = { 0, 27.5f, 0 },
	.tail = { -37.2f, 0, -0.3f },
	.numBeacons = 2,
	.beacons = { { -5, 0, 1.2f }, { -5, 0, -2.1f } },
};

// YF-23
static const VehicleEntry entries[] =
{
	{ 67,
	{
		.descriptiveName = "YF-23",
		.tinyName = "YF-23",
		.modelName = "yf-23",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_FIGHTER,
		.flags = VF_STEALTH|VF_DEEPSTEALTH,
		.caps = HC_GEAR|HC_SPEEDBRAKE| HC_VAPOR|HC_WEAPONBAY,
		.turnspeed = {65, 40, 220},
		.cam_dist = {0, 120, 88},
		.cam_height = {0, 100, 20},
		.stallspeed = 220,
		.maxspeed = 900,
		.maxthrottle = 15,
		.engines = 2,
		.engineKind = EngineKind::JetFighter,
		.accel = 260,
		.maxhealth = 130,
		.gunoffset = {23.89f, 3.7f, 0.98f},
		.maxfuel = 80,
		.gearheight = 4.55f,
		.weapons = { WI_MG_20MM, WI_AMRAAM, WI_SIDEWINDER, 0, 0, 0, 0, WI_FLARE },
		.ammo = { 450, 4, 4, 0, 0, 0, 0, 35 },
		.cockpitview = {35, 0, 5.6f},
		.effectModel = AB_RED,
		.radarRange = 14000,
		.radarRange2 = 7000,
		.trackCone2 = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		.shadowCoords = {6,0,45,29},
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::English,
	} },
};

VehicleFamily VehicleFamilies::yf_23()
{
	return entries;
}
