#include "../vehicle_table.h"

static constexpr AircraftLamps lamps =
{
	.wing = { -11.0f, 24.0f, -0.3f },
	.tail = { -34.0f, 0, 17.7f },
	.numBeacons = 2,
	.beacons = { { -5, 0, 4.7f }, { -5, 0, -4.5f } },
};

// F-105 Thunderchief (AG - MK83), F-105 Thunderchief (AG - Weasel)
static const VehicleEntry entries[] =
{
	{ 71,
	{
		.descriptiveName = "F-105 Thunderchief (AG - MK83)",
		.tinyName = "F-105",
		.modelName = "f-105",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_BOMBER,
		.caps = HC_GEAR|HC_SPEEDBRAKE| HC_VAPOR,
		.turnspeed = {55, 45, 180},
		.cam_dist = {0, 110, 90},
		.cam_height = {0, 100, 20},
		.stallspeed = 220,
		.maxspeed = 950,
		.maxthrottle = 15,
		.engines = 1,
		.engineKind = EngineKind::JetFighter,
		.accel = 260,
		.maxhealth = 200,
		.gunoffset = {43.58f, -2.32f, -1.94f},
		.maxfuel = 80,
		.gearheight = 4.3f,
		.weapons = { WI_MG_20MM, WI_SIDEWINDER, WI_MK83, 0, 0, 0, 0, WI_FLARE },
		.ammo = { 450, 2, 16, 0, 0, 0, 0, 35 },
		.cockpitview = {23.5f, 0, 4.6f},
		.effectModel = AB_BALL,
		.radarRange = 6000,
		.radarRange2 = 4000,
		.trackCone2 = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		.shadowCoords = {10,0,46,27},
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::Tones,
	} },

	{ 72,
	{
		.descriptiveName = "F-105 Thunderchief (AG - Weasel)",
		.tinyName = "F-105",
		.modelName = "f-105",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_BOMBER,
		.caps = HC_GEAR|HC_SPEEDBRAKE| HC_VAPOR,
		.turnspeed = {55, 45, 180},
		.cam_dist = {0, 110, 90},
		.cam_height = {0, 100, 20},
		.stallspeed = 220,
		.maxspeed = 950,
		.maxthrottle = 15,
		.engines = 1,
		.engineKind = EngineKind::JetFighter,
		.accel = 260,
		.maxhealth = 200,
		.gunoffset = {43.58f, -2.32f, -1.94f},
		.maxfuel = 80,
		.gearheight = 4.3f,
		.weapons = { WI_MG_20MM, WI_SIDEWINDER, WI_HARM, WI_ECM, 0, 0, 0, WI_FLARE },
		.ammo = { 450, 2, 6, 1, 0, 0, 0, 35 },
		.cockpitview = {23.5f, 0, 4.6f},
		.effectModel = AB_BALL,
		.radarRange = 6000,
		.radarRange2 = 4000,
		.trackCone2 = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		.shadowCoords = {10,0,46,27},
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::Tones,
	} },
};

VehicleFamily VehicleFamilies::f_105()
{
	return entries;
}
