#include "../vehicle_table.h"

static constexpr AircraftLamps lamps =
{
	.wing = { -4.5f, 39.4f, 1.7f },	// painted on the texture
	.tail = { -32.7f, 0, 0.5f },
	.numBeacons = 2,
	.beacons = { { -5, 0, 3.9f }, { -5, 0, -1.1f } },
};

// F-14 Tomcat, F-14 Tomcat (ER)
static const VehicleEntry entries[] =
{
	{ 23,
	{
		.descriptiveName = "F-14 Tomcat",
		.tinyName = "F-14",
		.modelName = "f-14",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_FIGHTER,
		.caps = HC_GEAR|HC_SPEEDBRAKE| HC_VAPOR|HC_SWINGWING,
		.turnspeed = {50, 55, 220},
		.cam_dist = {0, 120, 95},
		.cam_height = {0, 100, 22},
		.stallspeed = 220,
		.maxspeed = 840,
		.maxthrottle = 15,
		.engines = 2,
		.engineKind = EngineKind::JetClassic,
		.accel = 260,
		.maxhealth = 150,
		.gunoffset = {37.8f,-2.4f,-1.3f},
		.maxfuel = 70,
		.gearheight = 1.5,
		.weapons = { WI_MG_20MM, WI_SIDEWINDER, WI_SPARROW, WI_PHOENIX, WI_CM, 0, 0, WI_FLARE },
		.ammo = { 450, 2, 2, 4, 1, 0, 0, 35 },
		.cockpitview = {28, 0, 6},
		.effectModel = AB_RED,
		.radarRange = 20000,
		.radarRange2 = 5500,
		.trackCone2 = -1,
		.swingangle = 50,
		.gearTime = 1400,
		.bayTime = 1000,
		.renderFlags = MFR_DUALPILOT|MFR_BIGVAPOR,
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::Tones,
	} },

	{ 24,
	{
		.descriptiveName = "F-14 Tomcat (ER)",
		.tinyName = "F-14",
		.modelName = "f-14",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_FIGHTER,
		.caps = HC_GEAR|HC_SPEEDBRAKE| HC_VAPOR|HC_SWINGWING,
		.turnspeed = {50, 55, 220},
		.cam_dist = {0, 120, 95},
		.cam_height = {0, 100, 22},
		.stallspeed = 220,
		.maxspeed = 840,
		.maxthrottle = 15,
		.engines = 2,
		.engineKind = EngineKind::JetClassic,
		.accel = 260,
		.maxhealth = 150,
		.gunoffset = {37.8f,-2.4f,-1.3f},
		.maxfuel = 70,
		.weapons = { WI_MG_20MM, WI_PHOENIX, WI_SIDEWINDER, WI_DROPTANK_SMALL_PAIR, 0, 0, 0, WI_FLARE },
		.ammo = { 450, 6, 2, 2, 0, 0, 0, 35 },
		.cockpitview = {28, 0, 6},
		.effectModel = AB_RED,
		.radarRange = 20000,
		.radarRange2 = 5500,
		.trackCone2 = -1,
		.swingangle = 50,
		.gearTime = 1400,
		.bayTime = 1000,
		.renderFlags = MFR_DUALPILOT|MFR_BIGVAPOR,
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::Tones,
	} },
};

VehicleFamily VehicleFamilies::f_14()
{
	return entries;
}
