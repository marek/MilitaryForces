#include "q_shared.h"
#include "bg_public.h"
#include <iterator>

namespace
{
	constexpr EngineType types[] =
	{
		{ "",				ExhaustLook::None },
		{ "turbine",		ExhaustLook::Turbine },
		{ "tankdiesel",		ExhaustLook::Diesel },
		{ "heavydiesel",	ExhaustLook::Diesel },
		{ "lightdiesel",	ExhaustLook::Diesel },
		{ "petrolv8",		ExhaustLook::Petrol },
		{ "flatfour",		ExhaustLook::Petrol },
		{ "tankpetrol",		ExhaustLook::Petrol },
		{ "boatdiesel",		ExhaustLook::Diesel },
		{ "rotary",			ExhaustLook::Petrol },
		{ "inlineaero",		ExhaustLook::Petrol },
		{ "radialaero",		ExhaustLook::Petrol },
		{ "radialfour",		ExhaustLook::Petrol },
		{ "jetfighter",		ExhaustLook::Turbine },
		{ "jetlight",		ExhaustLook::Turbine },
		{ "jetattack",		ExhaustLook::Turbine },
		{ "jetbomber",		ExhaustLook::Turbine },
		{ "jetclassic",		ExhaustLook::Turbine },
		{ "rotortwoblade",	ExhaustLook::Turbine },
		{ "rotorfiveblade",	ExhaustLook::Turbine },
		{ "rotorquiet",		ExhaustLook::Turbine },
	};
	static_assert( std::size( types ) == static_cast<size_t>( EngineKind::Count ) );

	EngineKind usualEngine( const completeVehicleData_t& vehicle )
	{
		if( vehicle.cat & CAT_GROUND )
			return vehicle.caps & HC_WHEELS ? EngineKind::LightDiesel : EngineKind::TankDiesel;
		if( vehicle.cat & CAT_BOAT )
			return EngineKind::BoatDiesel;
		if( vehicle.cat & CAT_HELO )
			return EngineKind::RotorFiveBlade;
		if( !( vehicle.cat & CAT_PLANE ) )
			return EngineKind::None;
		if( vehicle.caps & HC_PROP )
			return vehicle.engines > 1 ? EngineKind::RadialFour : EngineKind::InlineAero;
		return vehicle.maxthrottle > MF_THROTTLE_MILITARY ? EngineKind::JetFighter : EngineKind::JetAttack;
	}
}

const EngineType& engineType( EngineKind kind )
{
	return types[static_cast<size_t>( kind )];
}

void VehicleData::completeEngineKinds()
{
	for( int i = 0; i < bg_numberOfVehicles; i++ )
	{
		completeVehicleData_t& vehicle = availableVehicles[i];
		if( vehicle.engineKind != EngineKind::None )
			continue;
		vehicle.engineKind = usualEngine( vehicle );
		if( vehicle.engineKind != EngineKind::None )
			Common::dPrintf( "Vehicle table: %s names no engine kind, taken as %s\n", vehicle.descriptiveName, engineType( vehicle.engineKind ).name );
	}
}
