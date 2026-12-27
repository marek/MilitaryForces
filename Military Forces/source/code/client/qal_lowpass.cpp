#ifdef USE_OPENAL

#include "qal_lowpass.h"

#include <algorithm>

namespace
{
	// values from efx.h, which some OpenAL SDKs do not have
	constexpr ALenum directFilter = 0x20005, filterType = 0x8001, filterLowPass = 0x0001, lowPassGain = 0x0001, lowPassGainHf = 0x0002;
	constexpr ALint noFilter = 0;
	constexpr float referenceTone = 5000.0f;	// Hz, the frequency that lowPassGainHf applies to
	constexpr float leastGain = 0.001f;

	using GenFilters = void ( AL_APIENTRY * )( ALsizei count, ALuint* filters );
	using DeleteFilters = void ( AL_APIENTRY * )( ALsizei count, const ALuint* filters );
	using FilterI = void ( AL_APIENTRY * )( ALuint filter, ALenum parameter, ALint value );
	using FilterF = void ( AL_APIENTRY * )( ALuint filter, ALenum parameter, ALfloat value );
	GenFilters genFilters;
	DeleteFilters deleteFilters;
	FilterI filterI;
	FilterF filterF;

	template<class Function>
	bool find( Function& function, const char* name )
	{
		function = reinterpret_cast<Function>( qalGetProcAddress( name ) );
		return function != nullptr;
	}
}

void LowPassFilter::init( ALCdevice* device )
{
	filter_ = 0;
	if( !qalcIsExtensionPresent( device, "ALC_EXT_EFX" ) || !find( genFilters, "alGenFilters" ) || !find( deleteFilters, "alDeleteFilters" ) ||
		!find( filterI, "alFilteri" ) || !find( filterF, "alFilterf" ) )
	{
		Common::printf( "No filters in this OpenAL library: far sounds lose level, not tone\n" );
		return;
	}
	qalGetError();
	genFilters( 1, &filter_ );
	filterI( filter_, filterType, filterLowPass );
	if( qalGetError() != AL_NO_ERROR )
	{
		filter_ = 0;
		return;
	}
	filterF( filter_, lowPassGain, 1.0f );
}

void LowPassFilter::shutdown()
{
	if( filter_ )
		deleteFilters( 1, &filter_ );
	filter_ = 0;
}

void LowPassFilter::set( ALuint source, float cutoff )
{
	if( !filter_ )
		return;
	// squared because OpenAL's filter has only half the effect at this frequency
	const float ratio = referenceTone / cutoff;
	const float level = 1.0f / ( 1.0f + ratio * ratio );
	filterF( filter_, lowPassGainHf, std::max( leastGain, level * level ) );
	qalSourcei( source, directFilter, static_cast<ALint>( filter_ ) );	// OpenAL copies the filter settings here
}

void LowPassFilter::clear( ALuint source )
{
	if( filter_ )
		qalSourcei( source, directFilter, noFilter );
}

#endif
