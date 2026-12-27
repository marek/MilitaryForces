#ifndef PROPORTIONAL_FONT_H
#define PROPORTIONAL_FONT_H

#include "../game/q_shared.h"

class ProportionalFont
{
public:
	static float sizeScale( int style );
	static void drawString( int x, int y, const char* str, int style, vec4_t color );
	static int stringWidth( const char* str );
};

#endif
