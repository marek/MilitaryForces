#include "cg_local.h"
#include "cg_spells.h"

Spells Spells::of( const char *info, const char *name )
{
	constexpr float secondsPerMinute = 60.0f;
	const auto number = [info, name]( const char *key, float without ) {
		const char *given = Info::valueForKey( info, va( "%s_%s", name, key ) );
		return given[0] ? static_cast<float>( atof( given ) ) : without;
	};
	const Spells usual;
	Spells spells;
	spells.every = std::max( number( "every", 0.0f ), 0.0f ) * secondsPerMinute;
	spells.lasts = std::max( number( "lasts", usual.lasts / secondsPerMinute ), 0.0f ) * secondsPerMinute;
	spells.peak = std::clamp( number( "peak", usual.peak ), 0.0f, 1.0f );
	spells.varies = std::clamp( number( "varies", usual.varies ), 0.0f, 1.0f );
	spells.seed = static_cast<uint32_t>( atoi( Info::valueForKey( info, "weather_seed" ) ) );
	return spells;
}
