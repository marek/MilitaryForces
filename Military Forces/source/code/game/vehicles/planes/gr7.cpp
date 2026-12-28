#include "../vehicle_table.h"

static constexpr AircraftLamps lamps =
{
	.wing = { -7.7f, 20.0f, -0.1f },
	.tail = { -30.4f, 0, 3.3f },
	.numBeacons = 2,
	.beacons = { { -5, 0, 4.7f }, { -5, 0, -2.4f } },
};

// Harrier GR7
static const VehicleEntry entries[] =
{
	{ 68,
	{
		.descriptiveName = "Harrier GR7",
		.tinyName = "GR7",
		.modelName = "gr7",
		.shadowShader = SHADOW_DEFAULT,
		.gameset = MF_GAMESET_MODERN,
		.team = MF_TEAM_ANY,
		.cat = CAT_PLANE,
		.cls = CLASS_PLANE_FIGHTER,
		.caps = HC_GEAR|HC_TAILDRAGGER|HC_VAPOR|HC_VECTORED_THRUST,	// HC_TAILDRAGGER because its long nose gear makes it stand nose up
		.turnspeed = {100, 70, 240},
		.cam_dist = {0, 100, 70},
		.cam_height = {0, 100, 20},
		.stallspeed = 200,
		.maxspeed = 720,
		.maxthrottle = 10,
		.engines = 1,
		.engineKind = EngineKind::JetAttack,
		.accel = 250,
		.maxhealth = 100,
		.gunoffset = {10.03f, 1.14f, -2.95f},
		.maxfuel = 60,
		.gearheight = 3.75f,
		.tailangle = -5.6f,
		.weapons = { WI_MG_20MM, WI_SIDEWINDER, WI_MAVERICK, WI_FFAR, WI_MK82, 0, 0, WI_FLARE },
		.ammo = { 450, 2, 2, 2, 6, 0, 0, 28 },
		.cockpitview = {16.3f, 0, 5.1f},
		.effectModel = AB_BALL,
		.radarRange = 10000,
		.radarRange2 = 8000,
		.trackCone2 = -1,
		.gearTime = 1400,
		.bayTime = 1000,
		.shadowCoords = {1,0,33,21},
		// only the rear nozzles, the front ones blow cold air
		.numExhausts = 2,
		.exhausts = { { { 0.2f, 4.7f, 0.5f }, { -1.0f, 0, 0 }, 0 }, { { 0.2f, -4.7f, 0.5f }, { -1.0f, 0, 0 }, 0 } },
		.rotorDiameter = 55.0f,
		.hover = {
			.forwardSpeed = 120,
			.backSpeed = 60,
			.sideSpeed = 60,
			.climbStep = 12,
			.sinkStep = 14,
			.pull = 60,
			.turnRate = 40,
			.tiltRate = 25,
			.maxTilt = 15,
			.fuelInterval = 4000,	// msec
		},
		.lamps = lamps,
		.cockpitWarnings = CockpitWarnings::English,
	} },
};

VehicleFamily VehicleFamilies::gr7()
{
	return entries;
}
