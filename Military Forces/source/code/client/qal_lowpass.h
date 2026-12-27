// does nothing if OpenAL has no filters
#ifndef QAL_LOWPASS_H
#define QAL_LOWPASS_H

#include "qal.h"

class LowPassFilter
{
public:
	void init( ALCdevice* device );
	void shutdown();
	bool available() const { return filter_ != 0; }
	void set( ALuint source, float cutoff );
	void clear( ALuint source );

private:
	ALuint filter_ = 0;
};

#endif
