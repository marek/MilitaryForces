#include "tr_common.h"

#define GLE( ret, name, ... ) extern name##proc * qgl##name;
QGL_1_1_PROCS;
QGL_DESKTOP_1_1_PROCS;
#undef GLE

bool R_ImageColour( image_t *image, vec3_t colour ) {
	constexpr float	FULL = 255.0f;
	constexpr int	CHANNELS = 4;

	if ( !qglGetTexImage || !( image->flags & IMGFLAG_MIPMAP ) || ( image->flags & IMGFLAG_CUBEMAP ) ) {
		return false;
	}
	R_NeedImage( image );

	int	smallest = 0;
	while ( std::max( image->uploadWidth, image->uploadHeight ) >> ( smallest + 1 ) ) {
		smallest++;
	}

	// bypasses the binding cache, restore it
	GLint	bound;
	byte	pixel[CHANNELS] = {};
	qglGetIntegerv( GL_TEXTURE_BINDING_2D, &bound );
	qglBindTexture( GL_TEXTURE_2D, image->texnum );
	qglGetTexImage( GL_TEXTURE_2D, smallest, GL_RGBA, GL_UNSIGNED_BYTE, pixel );
	qglBindTexture( GL_TEXTURE_2D, bound );

	for ( int i = 0; i < 3; i++ ) {
		colour[i] = pixel[i] / FULL;
	}
	return true;
}
