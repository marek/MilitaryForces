/*
 * $Id: cg_drawtools.c,v 1.5 2006-01-29 14:03:40 thebjoern Exp $
*/

// Copyright (C) 1999-2000 Id Software, Inc.
//
// cg_drawtools.c -- helper functions called by cg_draw, cg_scoreboard, cg_info, etc
#include "cg_local.h"
#include "../ui/ui_displaycontext.h"
#include "ui_utils_cg.h"

extern UI_UtilsCG cgUtils;


void CGame::drawProgressBar( rectDef_t *rect, vec4_t color, vec4_t textcolor, float scale, int textStyle, float progress )
{
	float   rimWidth = rect->h / 20.0f;
	float   doneWidth, leftWidth;
	float   tx, ty, twa;
	char    textBuffer[ 8 ];

	if( progress < 0.0f )
		progress = 0.0f;
	else if( progress > 1.0f )
		progress = 1.0f;
  
	doneWidth = ( rect->w - 2 * rimWidth ) * progress;
	leftWidth = ( rect->w - 2 * rimWidth ) - doneWidth;
  
	refExport.SetColor( color );
	CGame::drawPic( rect->x, rect->y, rimWidth + doneWidth, rect->h, cgs.media.whiteShader );
	CGame::drawPic( rimWidth + rect->x + doneWidth, rect->y, leftWidth, rimWidth, cgs.media.whiteShader );
	CGame::drawPic( rimWidth + rect->x + doneWidth, rect->y + rect->h - rimWidth, leftWidth, rimWidth, cgs.media.whiteShader );
	CGame::drawPic( rect->x + rect->w - rimWidth, rect->y, rimWidth, rect->h, cgs.media.whiteShader );
	refExport.SetColor( nullptr );
  
	//draw text
	if( scale > 0.0 )
	{
		Com_sprintf( textBuffer, sizeof( textBuffer ), "%d%%", static_cast<int>( progress * 100 ) );
		twa = scale * strlen(textBuffer);
		tx = rect->x + ( rect->w / 2.0f ) - ( twa / 2.0f );
		ty = rect->y + ( rect->h / 2.0f ) - ( scale / 2.0f );
		CGame::drawStringExt(tx, ty, textBuffer, textcolor, true, false, scale,scale, strlen(textBuffer));
	}
}

/*
================
CGame::adjustFrom640

Adjusted for resolution and screen aspect ratio
================
*/
screenPlacement_e CGame::cg_screenPlacement = PLACE_CENTER;

void CGame::setScreenPlacement( screenPlacement_e placement ) {
	cg_screenPlacement = placement;
}

screenPlacement_e CGame::getScreenPlacement( ) {
	return cg_screenPlacement;
}

void CGame::adjustFrom640( float *x, float *y, float *w, float *h ) {
	if ( cg_screenPlacement == PLACE_STRETCH || ( *x <= 0 && *x + *w >= 640 ) ) {
		*x *= cgs.screenXScale;
		*w *= cgs.screenXScale;
	} else {
		if ( cg_screenPlacement == PLACE_LEFT ) {
			*x *= cgs.screenScale;
		} else if ( cg_screenPlacement == PLACE_RIGHT ) {
			*x = cgs.glconfig.vidWidth - ( 640 - *x ) * cgs.screenScale;
		} else {
			*x = *x * cgs.screenScale + cgs.screenXOffset;
		}
		*w *= cgs.screenScale;
	}

	if ( cg_screenPlacement == PLACE_STRETCH || ( *y <= 0 && *y + *h >= 480 ) ) {
		*y *= cgs.screenYScale;
		*h *= cgs.screenYScale;
	} else {
		*y = *y * cgs.screenScale + cgs.screenYOffset;
		*h *= cgs.screenScale;
	}
}

void CGame::virtualFromScreen( float *x, float *y ) {
	*x = ( *x - cgs.screenXOffset ) / cgs.screenScale;
	*y = ( *y - cgs.screenYOffset ) / cgs.screenScale;
}

/*
================
CGame::fillRect

Coordinates are 640*480 virtual values
=================
*/
void CGame::fillRect( float x, float y, float width, float height, const float *color ) {
	refExport.SetColor( color );

	CGame::adjustFrom640( &x, &y, &width, &height );
	refExport.DrawStretchPic( x, y, width, height, 0, 0, 0, 0, cgs.media.whiteShader );

	refExport.SetColor( nullptr );
}

/*
================
CGame::drawSides

Coords are virtual 640x480
================
*/
void CGame::drawSides(float x, float y, float w, float h, float size) {
	CGame::adjustFrom640( &x, &y, &w, &h );
	size *= cgs.screenScale;
	refExport.DrawStretchPic( x, y, size, h, 0, 0, 0, 0, cgs.media.whiteShader );
	refExport.DrawStretchPic( x + w - size, y, size, h, 0, 0, 0, 0, cgs.media.whiteShader );
}

void CGame::drawTopBottom(float x, float y, float w, float h, float size) {
	CGame::adjustFrom640( &x, &y, &w, &h );
	size *= cgs.screenScale;
	refExport.DrawStretchPic( x, y, w, size, 0, 0, 0, 0, cgs.media.whiteShader );
	refExport.DrawStretchPic( x, y + h - size, w, size, 0, 0, 0, 0, cgs.media.whiteShader );
}
/*
================
Menus::drawRect

Coordinates are 640*480 virtual values
=================
*/
void CGame::drawRect( float x, float y, float width, float height, float size, const float *color ) {
	refExport.SetColor( color );

  CGame::drawTopBottom(x, y, width, height, size);
  CGame::drawSides(x, y + size, width, height - size * 2, size);

	refExport.SetColor( nullptr );
}



/*
================
CGame::drawPic

Coordinates are 640*480 virtual values
=================
*/
void CGame::drawPic( float x, float y, float width, float height, qhandle_t hShader ) {
	CGame::adjustFrom640( &x, &y, &width, &height );
	refExport.DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
}



/*
===============
CG_DrawChar

Coordinates and size in 640*480 virtual screen size
===============
*/
void CG_DrawChar( int x, int y, int width, int height, int ch ) {
	int row, col;
	float frow, fcol;
	float size;
	float	ax, ay, aw, ah;

	ch &= 255;

	if ( ch == ' ' ) {
		return;
	}

	ax = x;
	ay = y;
	aw = width;
	ah = height;
	CGame::adjustFrom640( &ax, &ay, &aw, &ah );

	row = ch>>4;
	col = ch&15;

	frow = row*0.0625;
	fcol = col*0.0625;
	size = 0.0625;

	refExport.DrawStretchPic( ax, ay, aw, ah,
					   fcol, frow, 
					   fcol + size, frow + size, 
					   cgs.media.charsetShader );
}


/*
==================
CGame::drawStringExt

Draws a multi-colored string with a drop shadow, optionally forcing
to a fixed color.

Coordinates are at 640 by 480 virtual resolution
==================
*/
void CGame::drawStringExt( int x, int y, const char *string, const float *setColor, 
		bool forceColor, bool shadow, int charWidth, int charHeight, int maxChars ) {
	vec4_t		color;
	const char	*s;
	int			xx;
	int			cnt;

	if (maxChars <= 0)
		maxChars = 32767; // do them all!

	// draw the drop shadow
	if (shadow) {
		color[0] = color[1] = color[2] = 0;
		color[3] = setColor[3];
		refExport.SetColor( color );
		s = string;
		xx = x;
		cnt = 0;
		while ( *s && cnt < maxChars) {
			if ( Q_IsColorString( s ) ) {
				s += 2;
				continue;
			}
			CG_DrawChar( xx + 2, y + 2, charWidth, charHeight, *s );
			cnt++;
			xx += charWidth;
			s++;
		}
	}

	// draw the colored text
	s = string;
	xx = x;
	cnt = 0;
	refExport.SetColor( setColor );
	while ( *s && cnt < maxChars) {
		if ( Q_IsColorString( s ) ) {
			if ( !forceColor ) {
				memcpy( color, g_color_table[ColorIndex(*(s+1))], sizeof( color ) );
				color[3] = setColor[3];
				refExport.SetColor( color );
			}
			s += 2;
			continue;
		}
		CG_DrawChar( xx, y, charWidth, charHeight, *s );
		xx += charWidth;
		cnt++;
		s++;
	}
	refExport.SetColor( nullptr );
}

void CGame::drawBigString( int x, int y, const char *s, float alpha ) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CGame::drawStringExt( x, y, s, color, false, true, BIGCHAR_WIDTH, BIGCHAR_HEIGHT, 0 );
}

void CGame::drawBigStringColor( int x, int y, const char *s, vec4_t color ) {
	CGame::drawStringExt( x, y, s, color, true, true, BIGCHAR_WIDTH, BIGCHAR_HEIGHT, 0 );
}

void CGame::drawSmallString( int x, int y, const char *s, float alpha ) {
	float	color[4];

	color[0] = color[1] = color[2] = 1.0;
	color[3] = alpha;
	CGame::drawStringExt( x, y, s, color, false, false, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
}

void CGame::drawSmallStringColor( int x, int y, const char *s, vec4_t color ) {
	CGame::drawStringExt( x, y, s, color, true, false, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
}

/*
=================
CGame::drawStrlen

Returns character count, skiping color escape codes
=================
*/
int CGame::drawStrlen( const char *str ) {
	const char *s = str;
	int count = 0;

	while ( *s ) {
		if ( Q_IsColorString( s ) ) {
			s += 2;
		} else {
			count++;
			s++;
		}
	}

	return count;
}

/*
=============
CGame::tileClearBox

This repeats a 64*64 tile graphic to fill the screen around a sized down
refresh window.
=============
*/
void CGame::tileClearBox( int x, int y, int w, int h, qhandle_t hShader ) {
	float	s1, t1, s2, t2;

	s1 = x/64.0;
	t1 = y/64.0;
	s2 = (x+w)/64.0;
	t2 = (y+h)/64.0;
	refExport.DrawStretchPic( x, y, w, h, s1, t1, s2, t2, hShader );
}



/*
==============
CGame::tileClear

Clear around a sized down screen
==============
*/
void CGame::tileClear( ) {
	int		top, bottom, left, right;
	int		w, h;

	w = cgs.glconfig.vidWidth;
	h = cgs.glconfig.vidHeight;

	if ( cg.refdef.x == 0 && cg.refdef.y == 0 && 
		cg.refdef.width == w && cg.refdef.height == h ) {
		return;		// full screen rendering
	}

	top = cg.refdef.y;
	bottom = top + cg.refdef.height-1;
	left = cg.refdef.x;
	right = left + cg.refdef.width-1;

	// clear above view screen
	CGame::tileClearBox( 0, 0, w, top, cgs.media.backTileShader );

	// clear below view screen
	CGame::tileClearBox( 0, bottom, w, h - bottom, cgs.media.backTileShader );

	// clear left of view screen
	CGame::tileClearBox( 0, top, left, bottom - top + 1, cgs.media.backTileShader );

	// clear right of view screen
	CGame::tileClearBox( right, top, w - right, bottom - top + 1, cgs.media.backTileShader );
}



/*
================
CGame::fadeColor
================
*/
float *CGame::fadeColor( int startMsec, int totalMsec ) {
	static vec4_t		color;
	int			t;

	if ( startMsec == 0 ) {
		return nullptr;
	}

	t = cg.time - startMsec;

	if ( t >= totalMsec ) {
		return nullptr;
	}

	// fade out
	if ( totalMsec - t < FADE_TIME ) {
		color[3] = ( totalMsec - t ) * 1.0/FADE_TIME;
	} else {
		color[3] = 1.0;
	}
	color[0] = color[1] = color[2] = 1;

	return color;
}


/*
================
CGame::teamColor
================
*/
float *CGame::teamColor( int team ) {
	static vec4_t	red = {1, 0.2f, 0.2f, 1};
	static vec4_t	blue = {0.2f, 0.2f, 1, 1};
	static vec4_t	other = {1, 1, 1, 1};
	static vec4_t	spectator = {0.7f, 0.7f, 0.7f, 1};

	switch ( team ) {
	case ClientBase::TEAM_RED:
		return red;
	case ClientBase::TEAM_BLUE:
		return blue;
	case ClientBase::TEAM_SPECTATOR:
		return spectator;
	default:
		return other;
	}
}

/*
=================
CGame::uI_DrawProportionalString2
=================
*/
static int	propMap[128][3] = {
{0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1},
{0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1},

{0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1},
{0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1},

{0, 0, PROP_SPACE_WIDTH},		// SPACE
{11, 122, 7},	// !
{154, 181, 14},	// "
{55, 122, 17},	// #
{79, 122, 18},	// $
{101, 122, 23},	// %
{153, 122, 18},	// &
{9, 93, 7},		// '
{207, 122, 8},	// (
{230, 122, 9},	// )
{177, 122, 18},	// *
{30, 152, 18},	// +
{85, 181, 7},	// ,
{34, 93, 11},	// -
{110, 181, 6},	// .
{130, 152, 14},	// /

{22, 64, 17},	// 0
{41, 64, 12},	// 1
{58, 64, 17},	// 2
{78, 64, 18},	// 3
{98, 64, 19},	// 4
{120, 64, 18},	// 5
{141, 64, 18},	// 6
{204, 64, 16},	// 7
{162, 64, 17},	// 8
{182, 64, 18},	// 9
{59, 181, 7},	// :
{35,181, 7},	// ;
{203, 152, 14},	// <
{56, 93, 14},	// =
{228, 152, 14},	// >
{177, 181, 18},	// ?

{28, 122, 22},	// @
{5, 4, 18},		// A
{27, 4, 18},	// B
{48, 4, 18},	// C
{69, 4, 17},	// D
{90, 4, 13},	// E
{106, 4, 13},	// F
{121, 4, 18},	// G
{143, 4, 17},	// H
{164, 4, 8},	// I
{175, 4, 16},	// J
{195, 4, 18},	// K
{216, 4, 12},	// L
{230, 4, 23},	// M
{6, 34, 18},	// N
{27, 34, 18},	// O

{48, 34, 18},	// P
{68, 34, 18},	// Q
{90, 34, 17},	// R
{110, 34, 18},	// S
{130, 34, 14},	// T
{146, 34, 18},	// U
{166, 34, 19},	// V
{185, 34, 29},	// W
{215, 34, 18},	// X
{234, 34, 18},	// Y
{5, 64, 14},	// Z
{60, 152, 7},	// [
{106, 151, 13},	// '\'
{83, 152, 7},	// ]
{128, 122, 17},	// ^
{4, 152, 21},	// _

{134, 181, 5},	// '
{5, 4, 18},		// A
{27, 4, 18},	// B
{48, 4, 18},	// C
{69, 4, 17},	// D
{90, 4, 13},	// E
{106, 4, 13},	// F
{121, 4, 18},	// G
{143, 4, 17},	// H
{164, 4, 8},	// I
{175, 4, 16},	// J
{195, 4, 18},	// K
{216, 4, 12},	// L
{230, 4, 23},	// M
{6, 34, 18},	// N
{27, 34, 18},	// O

{48, 34, 18},	// P
{68, 34, 18},	// Q
{90, 34, 17},	// R
{110, 34, 18},	// S
{130, 34, 14},	// T
{146, 34, 18},	// U
{166, 34, 19},	// V
{185, 34, 29},	// W
{215, 34, 18},	// X
{234, 34, 18},	// Y
{5, 64, 14},	// Z
{153, 152, 13},	// {
{11, 181, 5},	// |
{180, 152, 13},	// }
{79, 93, 17},	// ~
{0, 0, -1}		// DEL
};

static int propMapB[26][3] = {
{11, 12, 33},
{49, 12, 31},
{85, 12, 31},
{120, 12, 30},
{156, 12, 21},
{183, 12, 21},
{207, 12, 32},

{13, 55, 30},
{49, 55, 13},
{66, 55, 29},
{101, 55, 31},
{135, 55, 21},
{158, 55, 40},
{204, 55, 32},

{12, 97, 31},
{48, 97, 31},
{82, 97, 30},
{118, 97, 30},
{153, 97, 30},
{185, 97, 25},
{213, 97, 30},

{11, 139, 32},
{42, 139, 51},
{93, 139, 32},
{126, 139, 31},
{158, 139, 25},
};

constexpr int PROPB_GAP_WIDTH = 4;
constexpr int PROPB_SPACE_WIDTH = 12;
constexpr int PROPB_HEIGHT = 36;

/*
=================
ProportionalFont::drawBanner
=================
*/
void CGame::uI_DrawBannerString2( int x, int y, const char* str, vec4_t color )
{
	const char* s;
	char	ch;
	float	ax;
	float	ay;
	float	aw;
	float	ah;
	float	frow;
	float	fcol;
	float	fwidth;
	float	fheight;

	// draw the colored text
	refExport.SetColor( color );
	
	ax = x;
	ay = y;
	aw = ah = 0;
	CGame::adjustFrom640( &ax, &ay, &aw, &ah );

	s = str;
	while ( *s )
	{
		ch = *s & 127;
		if ( ch == ' ' ) {
			ax += (static_cast<float>(PROPB_SPACE_WIDTH) + static_cast<float>(PROPB_GAP_WIDTH))* cgs.screenScale;
		}
		else if ( ch >= 'A' && ch <= 'Z' ) {
			ch -= 'A';
			fcol = static_cast<float>(propMapB[ch][0]) / 256.0f;
			frow = static_cast<float>(propMapB[ch][1]) / 256.0f;
			fwidth = static_cast<float>(propMapB[ch][2]) / 256.0f;
			fheight = static_cast<float>(PROPB_HEIGHT) / 256.0f;
			aw = static_cast<float>(propMapB[ch][2]) * cgs.screenScale;
			ah = static_cast<float>(PROPB_HEIGHT) * cgs.screenScale;
			refExport.DrawStretchPic( ax, ay, aw, ah, fcol, frow, fcol+fwidth, frow+fheight, cgs.media.charsetPropB );
			ax += (aw + static_cast<float>(PROPB_GAP_WIDTH) * cgs.screenScale);
		}
		s++;
	}

	refExport.SetColor( nullptr );
}

void ProportionalFont::drawBanner( int x, int y, const char* str, int style, vec4_t color ) {
	const char *	s;
	int				ch;
	int				width;
	vec4_t			drawcolor;

	// find the width of the drawn text
	s = str;
	width = 0;
	while ( *s ) {
		ch = *s;
		if ( ch == ' ' ) {
			width += PROPB_SPACE_WIDTH;
		}
		else if ( ch >= 'A' && ch <= 'Z' ) {
			width += propMapB[ch - 'A'][2] + PROPB_GAP_WIDTH;
		}
		s++;
	}
	width -= PROPB_GAP_WIDTH;

	switch( style & UI_FORMATMASK ) {
		case UI_CENTER:
			x -= width / 2;
			break;

		case UI_RIGHT:
			x -= width;
			break;

		case UI_LEFT:
		default:
			break;
	}

	if ( style & UI_DROPSHADOW ) {
		drawcolor[0] = drawcolor[1] = drawcolor[2] = 0;
		drawcolor[3] = color[3];
		CGame::uI_DrawBannerString2( x+2, y+2, str, drawcolor );
	}

	CGame::uI_DrawBannerString2( x, y, str, color );
}


int ProportionalFont::stringWidth( const char* str ) {
	const char *	s;
	int				ch;
	int				charWidth;
	int				width;

	s = str;
	width = 0;
	while ( *s ) {
		ch = *s & 127;
		charWidth = propMap[ch][2];
		if ( charWidth != -1 ) {
			width += charWidth;
			width += PROP_GAP_WIDTH;
		}
		s++;
	}

	width -= PROP_GAP_WIDTH;
	return width;
}

void CGame::uI_DrawProportionalString2( int x, int y, const char* str, vec4_t color, float sizeScale, qhandle_t charset )
{
	const char* s;
	char	ch;
	float	ax;
	float	ay;
	float	aw;
	float	ah;
	float	frow;
	float	fcol;
	float	fwidth;
	float	fheight;

	// draw the colored text
	refExport.SetColor( color );
	
	ax = x;
	ay = y;
	aw = ah = 0;
	CGame::adjustFrom640( &ax, &ay, &aw, &ah );

	s = str;
	while ( *s )
	{
		ch = *s & 127;
		if ( ch == ' ' ) {
			aw = static_cast<float>(PROP_SPACE_WIDTH) * cgs.screenScale * sizeScale;
		} else if ( propMap[ch][2] != -1 ) {
			fcol = static_cast<float>(propMap[ch][0]) / 256.0f;
			frow = static_cast<float>(propMap[ch][1]) / 256.0f;
			fwidth = static_cast<float>(propMap[ch][2]) / 256.0f;
			fheight = static_cast<float>(PROP_HEIGHT) / 256.0f;
			aw = static_cast<float>(propMap[ch][2]) * cgs.screenScale * sizeScale;
			ah = static_cast<float>(PROP_HEIGHT) * cgs.screenScale * sizeScale;
			refExport.DrawStretchPic( ax, ay, aw, ah, fcol, frow, fcol+fwidth, frow+fheight, charset );
		} else {
			aw = 0;
		}

		ax += (aw + static_cast<float>(PROP_GAP_WIDTH) * cgs.screenScale * sizeScale);
		s++;
	}

	refExport.SetColor( nullptr );
}

/*
=================
ProportionalFont::sizeScale
=================
*/
float ProportionalFont::sizeScale( int style ) {
	if(  style & UI_SMALLFONT ) {
		return 0.75;
	}

	return 1.00;
}


/*
=================
ProportionalFont::drawString
=================
*/
void ProportionalFont::drawString( int x, int y, const char* str, int style, vec4_t color ) {
	vec4_t	drawcolor;
	int		width;
	float	sizeScale;

	sizeScale = ProportionalFont::sizeScale( style );

	switch( style & UI_FORMATMASK ) {
		case UI_CENTER:
			width = ProportionalFont::stringWidth( str ) * sizeScale;
			x -= width / 2;
			break;

		case UI_RIGHT:
			width = ProportionalFont::stringWidth( str ) * sizeScale;
			x -= width;
			break;

		case UI_LEFT:
		default:
			break;
	}

	if ( style & UI_DROPSHADOW ) {
		drawcolor[0] = drawcolor[1] = drawcolor[2] = 0;
		drawcolor[3] = color[3];
		CGame::uI_DrawProportionalString2( x+2, y+2, str, drawcolor, sizeScale, cgs.media.charsetProp );
	}

	if ( style & UI_INVERSE ) {
		drawcolor[0] = color[0] * 0.8;
		drawcolor[1] = color[1] * 0.8;
		drawcolor[2] = color[2] * 0.8;
		drawcolor[3] = color[3];
		CGame::uI_DrawProportionalString2( x, y, str, drawcolor, sizeScale, cgs.media.charsetProp );
		return;
	}

	if ( style & UI_PULSE ) {
		drawcolor[0] = color[0] * 0.8;
		drawcolor[1] = color[1] * 0.8;
		drawcolor[2] = color[2] * 0.8;
		drawcolor[3] = color[3];
		CGame::uI_DrawProportionalString2( x, y, str, color, sizeScale, cgs.media.charsetProp );

		drawcolor[0] = color[0];
		drawcolor[1] = color[1];
		drawcolor[2] = color[2];
		drawcolor[3] = 0.5f + 0.5f * sinf( cg.time / PULSE_DIVISOR );
		CGame::uI_DrawProportionalString2( x, y, str, drawcolor, sizeScale, cgs.media.charsetPropGlow );
		return;
	}

	CGame::uI_DrawProportionalString2( x, y, str, color, sizeScale, cgs.media.charsetProp );
}

/*
===============
CGame::genericShadow

Uses polygons to alpha blend a shadow texture onto the terrain
===============
*/

static int CG_GetVehicleShadowShader( int vehicle )
{
	int			shaderIndex = -1;
	qhandle_t	shaderHandle = 0;

	// no shadow shader specfied?
	if( availableVehicles[ vehicle ].shadowShader == SHADOW_NONE )
	{
		return true;
	}
	
	// custom shader specfied?
	if( availableVehicles[ vehicle ].shadowShader != SHADOW_DEFAULT )
	{
		// use the handle of the custom shader
		shaderHandle = availableVehicles[ vehicle ].shadowShader;
	}
	else
	{
		// use the generic shadow for the vehicle catagory
		shaderIndex = VehicleData::extractEnumFromId( vehicle, CAT_ANY ) - 1;
		if( shaderIndex >= 0 && shaderIndex < MF_MAX_CATEGORIES )
		{
			shaderHandle = cgs.media.shadowMarkShader[ shaderIndex ];
		}
	}

	return shaderHandle;
}

// Shadow of a vehicle: a grid of cells laid on the ground below. A cell over uneven ground is split into four,
// several times if needed, so the shadow follows edges and ledges instead of stretching down them
constexpr int	SHADOW_CELLS = 4;			// cells along each side of the grid
constexpr int	SHADOW_SPLITS = 3;			// how many times a cell can be split
constexpr float	SHADOW_UNEVEN = 4.0f;		// a cell that bends more than this is split, in units
constexpr float	SHADOW_DROP = 1024.0f;		// how far below the vehicle ground is searched, in units
constexpr float	SHADOW_LIFT = 32.0f;		// if a point starts inside a wall, it is tried again this many units higher
constexpr float	SHADOW_STEEP = 4.0f;		// a smallest cell steeper than this (height / width) hangs over a drop and is cut at the edge
constexpr float	SHADOW_FLOOR = 0.5f;		// a surface with a normal z above this counts as ground, others as walls
constexpr int	SHADOW_HALVINGS = 5;		// halving steps to find the edge of a drop along the side of a cell
constexpr float	SHADOW_FACE = 1.0f;			// points this close to a surface count as lying on it, in units

struct shadowPoint_t
{
	vec3_t		over;		// point at the height of the vehicle, the shadow falls straight down from here
	vec3_t		normal;		// normal of the ground below
	polyVert_t	vert;
	bool		buried;		// the point is inside a wall
};

static void CG_DropShadowPoint( shadowPoint_t *p, int traceMask )
{
	const vec3_t mins = {-1, -1, 0}, maxs = {1, 1, 0};
	trace_t trace;
	vec3_t start, end;

	VectorCopy( p->over, start );
	VectorCopy( p->over, end );
	end[2] -= SHADOW_DROP;
	// only the map is traced, tracing against vehicles is too slow
	CollisionModel::boxTrace( &trace, start, end, mins, maxs, 0, traceMask, false );
	if( trace.startsolid )
	{
		start[2] += SHADOW_LIFT;
		CollisionModel::boxTrace( &trace, start, end, mins, maxs, 0, traceMask, false );
	}
	p->buried = trace.startsolid;
	VectorCopy( trace.plane.normal, p->normal );
	VectorCopy( p->over, p->vert.xyz );
	if( !p->buried )
	{
		p->vert.xyz[2] = trace.endpos[2];
	}

	float dark = 1.0f - trace.fraction;
	VehicleData::limitFloat( &dark, 0.0f, 1.0f );
	if( CGame::pointContents( p->vert.xyz, -1 ) & CONTENTS_WATER )
	{
		dark *= 0.5f;
	}
	memset( p->vert.modulate, static_cast<int>( dark * 255 ), sizeof( p->vert.modulate ) );
}

static shadowPoint_t CG_ShadowPointBetween( const shadowPoint_t &a, const shadowPoint_t &b, int traceMask )
{
	shadowPoint_t p;

	for( int i = 0; i < 3; i++ )
	{
		p.over[i] = ( a.over[i] + b.over[i] ) * 0.5f;
	}
	for( int i = 0; i < 2; i++ )
	{
		p.vert.st[i] = ( a.vert.st[i] + b.vert.st[i] ) * 0.5f;
	}
	CG_DropShadowPoint( &p, traceMask );
	return p;
}

static float CG_ShadowCellBend( const shadowPoint_t *const corner[4] )
{
	float bend = 0;

	for( int i = 0; i < 4; i++ )
	{
		for( int j = 0; j < 4; j++ )
		{
			vec3_t apart;
			VectorSubtract( corner[j]->vert.xyz, corner[i]->vert.xyz, apart );
			bend = std::max( bend, static_cast<float>( fabs( DotProduct( apart, corner[i]->normal ) ) ) );
		}
	}
	return bend;
}

static float CG_ShadowFaceHeight( const shadowPoint_t &face, const vec3_t at )
{
	return face.vert.xyz[2] - ( face.normal[0] * ( at[0] - face.vert.xyz[0] ) + face.normal[1] * ( at[1] - face.vert.xyz[1] ) ) / face.normal[2];
}

static void CG_AddShadowFace( qhandle_t shader, const shadowPoint_t *const corner[4], const shadowPoint_t &a, const shadowPoint_t &b, float side )
{
	polyVert_t out[8];
	int count = 0;

	for( int i = 0; i < 4; i++ )
	{
		const polyVert_t &from = corner[i]->vert, &to = corner[( i + 1 ) % 4]->vert;
		const float here = side * ( CG_ShadowFaceHeight( b, from.xyz ) - CG_ShadowFaceHeight( a, from.xyz ) );
		const float there = side * ( CG_ShadowFaceHeight( b, to.xyz ) - CG_ShadowFaceHeight( a, to.xyz ) );
		if( here >= 0 )
		{
			out[count++] = from;
		}
		if( ( here > 0 && there < 0 ) || ( here < 0 && there > 0 ) )
		{
			const float t = here / ( here - there );
			polyVert_t &cut = out[count++];
			for( int k = 0; k < 3; k++ )
			{
				cut.xyz[k] = from.xyz[k] + ( to.xyz[k] - from.xyz[k] ) * t;
			}
			for( int k = 0; k < 2; k++ )
			{
				cut.st[k] = from.st[k] + ( to.st[k] - from.st[k] ) * t;
			}
			for( int k = 0; k < 4; k++ )
			{
				cut.modulate[k] = static_cast<byte>( from.modulate[k] + ( to.modulate[k] - from.modulate[k] ) * t );
			}
		}
	}
	for( int i = 0; i < count; i++ )
	{
		out[i].xyz[2] = CG_ShadowFaceHeight( a, out[i].xyz );
	}
	if( count >= 3 )
	{
		refExport.AddPolyToScene( shader, count, out, 1 );
	}
}

static bool CG_AddShadowOverEdge( qhandle_t shader, const shadowPoint_t *const corner[4] )
{
	const shadowPoint_t &a = *corner[0];
	const shadowPoint_t *b = nullptr;

	for( int i = 0; i < 4; i++ )
	{
		if( corner[i]->normal[2] <= 0 )
		{
			return false;
		}
		if( !b && fabs( corner[i]->vert.xyz[2] - CG_ShadowFaceHeight( a, corner[i]->vert.xyz ) ) > SHADOW_FACE )
		{
			b = corner[i];
		}
	}
	if( !b )
	{
		return false;
	}
	for( const float side : { 1.0f, -1.0f } )
	{
		bool fits = true;
		for( int i = 0; i < 4; i++ )
		{
			const float onA = side * CG_ShadowFaceHeight( a, corner[i]->vert.xyz ), onB = side * CG_ShadowFaceHeight( *b, corner[i]->vert.xyz );
			fits = fits && fabs( side * corner[i]->vert.xyz[2] - std::min( onA, onB ) ) <= SHADOW_FACE;
		}
		if( fits )
		{
			CG_AddShadowFace( shader, corner, a, *b, side );
			CG_AddShadowFace( shader, corner, *b, a, side );
			return true;
		}
	}
	return false;
}

static void CG_AddShadowAboveDrop( qhandle_t shader, const shadowPoint_t *const corner[4], float middle, int traceMask )
{
	polyVert_t out[8];
	int count = 0;

	for( int i = 0; i < 4; i++ )
	{
		const shadowPoint_t &from = *corner[i], &to = *corner[( i + 1 ) % 4];
		const bool fromAbove = from.vert.xyz[2] > middle;
		if( fromAbove )
		{
			out[count++] = from.vert;
		}
		if( fromAbove != ( to.vert.xyz[2] > middle ) )
		{
			shadowPoint_t above = fromAbove ? from : to, below = fromAbove ? to : from;
			for( int k = 0; k < SHADOW_HALVINGS; k++ )
			{
				const shadowPoint_t between = CG_ShadowPointBetween( above, below, traceMask );
				( !between.buried && between.vert.xyz[2] > middle ? above : below ) = between;
			}
			out[count++] = above.vert;
		}
	}
	if( count >= 3 )
	{
		refExport.AddPolyToScene( shader, count, out, 1 );
	}
}

// corners in order around the cell
static void CG_AddShadowCell( qhandle_t shader, const shadowPoint_t &a, const shadowPoint_t &b, const shadowPoint_t &c,
							  const shadowPoint_t &d, int splits, int traceMask )
{
	const shadowPoint_t *const corner[4] = { &a, &b, &c, &d };
	const bool buried = a.buried || b.buried || c.buried || d.buried;

	if( buried || CG_ShadowCellBend( corner ) > SHADOW_UNEVEN / ( 1 << ( SHADOW_SPLITS - splits ) ) )
	{
		if( !buried && CG_AddShadowOverEdge( shader, corner ) )
		{
			return;
		}
		if( splits > 0 )
		{
			const shadowPoint_t ab = CG_ShadowPointBetween( a, b, traceMask );
			const shadowPoint_t bc = CG_ShadowPointBetween( b, c, traceMask );
			const shadowPoint_t cd = CG_ShadowPointBetween( c, d, traceMask );
			const shadowPoint_t da = CG_ShadowPointBetween( d, a, traceMask );
			const shadowPoint_t mid = CG_ShadowPointBetween( ab, cd, traceMask );
			CG_AddShadowCell( shader, a, ab, mid, da, splits - 1, traceMask );
			CG_AddShadowCell( shader, ab, b, bc, mid, splits - 1, traceMask );
			CG_AddShadowCell( shader, mid, bc, c, cd, splits - 1, traceMask );
			CG_AddShadowCell( shader, da, mid, cd, d, splits - 1, traceMask );
			return;
		}
		if( buried )
		{
			return;
		}

		const shadowPoint_t *low = corner[0], *high = corner[0];
		for( const shadowPoint_t *p : corner )
		{
			low = p->vert.xyz[2] < low->vert.xyz[2] ? p : low;
			high = p->vert.xyz[2] > high->vert.xyz[2] ? p : high;
		}
		if( high->vert.xyz[2] - low->vert.xyz[2] > SHADOW_STEEP * Distance( a.over, b.over ) )
		{
			CG_AddShadowAboveDrop( shader, corner, ( high->vert.xyz[2] + low->vert.xyz[2] ) * 0.5f, traceMask );
			if( low->normal[2] > SHADOW_FLOOR )
			{
				polyVert_t foot[4];
				for( int i = 0; i < 4; i++ )
				{
					foot[i] = corner[i]->vert;
					foot[i].xyz[2] = CG_ShadowFaceHeight( *low, foot[i].xyz );
					memcpy( foot[i].modulate, low->vert.modulate, sizeof( foot[i].modulate ) );
				}
				refExport.AddPolyToScene( shader, 4, foot, 1 );
			}
			return;
		}
	}

	polyVert_t verts[4];
	for( int i = 0; i < 4; i++ )
	{
		verts[i] = corner[i]->vert;
	}
	refExport.AddPolyToScene( shader, 4, verts, 1 );
}

/*
===============
CGame::polyMeshGeneratedShadow

Lays a vehicle's shadow on the ground below it
===============
*/

bool CGame::polyMeshGeneratedShadow( BasicDrawInfo_t *drawInfo, float *shadowPlane )
{
	int x = 0, y = 0;
	float xRad = 0, yRad = 0;
	float xOffset = 0, yOffset = 0;
	float xAlter = 0, yAlter = 0;
	float pitchMax = 0, rollMax = 0;
	float pitchMod = 0, rollMod = 0;
	float u = 0, v = 0;
	int traceMask = 0;
	shadowPoint_t points[SHADOW_CELLS + 1][SHADOW_CELLS + 1];
	qhandle_t shaderHandle = -1;
	bool drawMesh = false;
	bool dontRotatePR = false;

	// apply vehicle shadow size/offset adjusters
	xRad = availableVehicles[ drawInfo->vehicleIndex ].shadowCoords[ SHC_XADJUST ];
	yRad = availableVehicles[ drawInfo->vehicleIndex ].shadowCoords[ SHC_YADJUST ];
	xOffset = availableVehicles[ drawInfo->vehicleIndex ].shadowCoords[ SHC_XOFFSET ];
	yOffset = availableVehicles[ drawInfo->vehicleIndex ].shadowCoords[ SHC_YOFFSET ];

	// PLANES+HELICOPTERS?
	if( (availableVehicles[ drawInfo->vehicleIndex ].cat & CAT_PLANE) || 
		(availableVehicles[ drawInfo->vehicleIndex ].cat & CAT_HELO) )
	{
		// (alter the radius values based upon the vehicles pitch & roll)

		// get pitch/roll adjusters
		pitchMax = availableVehicles[ drawInfo->vehicleIndex ].shadowAdjusts[ SHO_PITCHMAX ];
		rollMax = availableVehicles[ drawInfo->vehicleIndex ].shadowAdjusts[ SHO_ROLLMAX ];
		pitchMod = availableVehicles[ drawInfo->vehicleIndex ].shadowAdjusts[ SHO_PITCHMOD ];
		rollMod = availableVehicles[ drawInfo->vehicleIndex ].shadowAdjusts[ SHO_ROLLMOD ];

		// adjust
		xAlter = fabs( drawInfo->angles[PITCH] / pitchMax );
		yAlter = fabs( drawInfo->angles[ROLL] / rollMax );
		VehicleData::limitFloat( &xAlter, 0.0f, 1.0f );
		VehicleData::limitFloat( &yAlter, 0.0f, 1.0f );

		// only apply any adjustment when airborne
		if( !(drawInfo->ONOFF & OO_LANDED) )
		{
			xRad *= 1.0f - ( pitchMod * xAlter );
			yRad *= 1.0f - ( rollMod * yAlter );
		}

		// don't allow the shadow plane to be rotated in pitch & roll, the 'alter' fudges worked out
		// above will do the same (but with more control)
		dontRotatePR = true;
	}
	else
	{
		// GROUND-VEHICLES+BOATS
	}

	// shadow testing active?
	if( cg_shadowDebug.value )
	{
		// use a square outline texture (targetting reticle)
		shaderHandle = cgs.media.HUDreticles[ HR_TARGET_ENEMY ];
	}
	else
	{
		// get the shader handle
		shaderHandle = CG_GetVehicleShadowShader( drawInfo->vehicleIndex );
		if( !shaderHandle )
		{
			return true;
		}
	}

	// A shadow costs 25 traces. Beyond this distance, in units, it is only a few dark pixels, and on a full server
	// most vehicles are that far away
	constexpr float shadowDrawnWithin = 3500.0f;
	if( Distance( drawInfo->origin, cg.refdef.vieworg ) > shadowDrawnWithin )
		return true;

	traceMask = (MASK_WATER | MASK_SOLID);

	for( y = 0; y <= SHADOW_CELLS; y++ )
	{
		for( x = 0; x <= SHADOW_CELLS; x++ )
		{
			shadowPoint_t &p = points[y][x];
			u = static_cast<float>(x) / SHADOW_CELLS;
			v = static_cast<float>(y) / SHADOW_CELLS;

			p.over[ 0 ] = ((xRad * 2.0f * u) - xRad) - xOffset;
			p.over[ 1 ] = ((yRad * 2.0f * v) - yRad) - yOffset;
			p.over[ 2 ] = 0;

			// rotate point using entity angles
			if( dontRotatePR )
			{
				// only rotate in yaw (for planes, helicopters, ...)
				RotatePointAroundAngles( p.over, p.over, drawInfo->angles[YAW]-180, 0, 0 );
			}
			else
			{
				// rotate in all
				RotatePointAroundAngles( p.over, p.over, drawInfo->angles[YAW]-180,
											drawInfo->angles[PITCH],
											drawInfo->angles[ROLL] );
			}
			VectorAdd( p.over, drawInfo->origin, p.over );

			// texture (NOTE: u & v flipped, because that's how it works fine with)
			p.vert.st[ 0 ] = v;
			p.vert.st[ 1 ] = u;

			// is the start point in the water?
			if( CGame::pointContents( p.over, -1 ) & CONTENTS_WATER )
			{ 
				// don't collide rays with water (cause we have at least one vert already in the water)
				traceMask = MASK_SOLID;
			}
		}
	}

	for( auto &row : points )
	{
		for( shadowPoint_t &p : row )
		{
			CG_DropShadowPoint( &p, traceMask );
			drawMesh = drawMesh || p.vert.modulate[0];
		}
	}

	// don't bother to continue?
	if( !drawMesh )
	{
		return false;
	}

	for( y = 0; y < SHADOW_CELLS; y++ )
	{
		for( x = 0; x < SHADOW_CELLS; x++ )
		{
			CG_AddShadowCell( shaderHandle, points[y+1][x], points[y+1][x+1], points[y][x+1], points[y][x], SHADOW_SPLITS, traceMask );
		}
	}

	return true;
}


/*
===============
CGame::genericShadow

Uses polygons to alpha blend a shadow texture onto the terrain
===============
*/

#define _POLYMESH_SHADOW

bool CGame::genericShadow( BasicDrawInfo_t *drawInfo, float *shadowPlane )
{
	if( CvarSystem::variableIntegerValue( "r_sunShadowsDrawn" ) )
		return false;
//#ifndef _POLYMESH_SHADOW
//	return CG_MarkGeneratedShadow( drawInfo, shadowPlane );
//#else
	return CGame::polyMeshGeneratedShadow( drawInfo, shadowPlane );
//#endif
}

/*
===============
CGame::resetReticles

Calls to reset reticle handling
===============
*/

void CGame::resetReticles( )
{
	// reset when starting main scene
	if( !cg.drawingMFD )
	{
		cg.reticleIdx = 0;
	}
}

/*
===============
CGame::addReticleEntityToScene

Adds a reticle, either as a 2D sprite or as pending HUD gfx
===============
*/

#define _DRAW_AS_HUD

void CGame::addReticleEntityToScene( refEntity_t * pReticle, ClientEntity * pTarget )
{
	float offsetx, offsety, scaling = 1.0f;

	// don't draw if at max already
	if( cg.reticleIdx >= MAX_RETICLES )
	{
		return;
	}

	// setup the reticle so it gets displayed as a sprite

	// most reticles are 32x32
	cg.HUDReticle[cg.reticleIdx].w = 32;
	cg.HUDReticle[cg.reticleIdx].h = 32;
	offsetx = 16;
	offsety = 16;

	// convert the CH_x define in rectile.customShader into the required shader
	switch( pReticle->customShader )
	{
	case CH_GUNMODE:
	case CH_ROCKETMODE:
			pReticle->customShader = cgs.media.HUDreticles[ HR_UNGUIDED_AND_GUN ];
			break;
	case CH_BOMBMODE:
			pReticle->customShader = cgs.media.HUDreticles[ HR_BOMB ];
			
			// bomb mode is 32x128
			cg.HUDReticle[cg.reticleIdx].h = 128;
			break;
	case CH_MISSILEMODE:
			pReticle->customShader = cgs.media.HUDreticles[ HR_GUIDED ];
			break;
	case CH_MISSILEMODETRACK:
			pReticle->customShader = cgs.media.HUDreticles[ HR_TRACKING_ENEMY ];
			break;
	case CH_MISSILEMODELOCK:
			pReticle->customShader = cgs.media.HUDreticles[ HR_LOCKED_ENEMY ];
			break;
	}

	// override if target reticle
	if( pTarget )
	{
		pReticle->customShader = cgs.media.HUDreticles[ HR_TARGET_ENEMY ];
		
		// force size
		cg.HUDReticle[cg.reticleIdx].w = 32;
		cg.HUDReticle[cg.reticleIdx].h = 32;
	}

	// scale is based on cg_crosshairSize
	switch( cg_crosshairSize.integer )
	{
	// tiny
	case 0:
		// half normal size
		scaling = 0.5f;
		break;

	// small
	default:
	case 1:
		// 0.75x normal size
		scaling = 0.75f;
		break;

	// medium
	case 2:
		// 1:1 normal size
		break;

	// large
	case 3:
		// 1.5x normal size
		scaling = 1.5f;
		break;

	// huge
	case 4:
		// twice normal size
		scaling = 2.0f;
		break;
	}

	// apply scaling
	cg.HUDReticle[cg.reticleIdx].w *= scaling;
	cg.HUDReticle[cg.reticleIdx].h *= scaling;
	offsetx *= scaling;
	offsety *= scaling;

	// scene object attributes
	pReticle->reType = RT_SPRITE;
	pReticle->radius = 6;
	pReticle->renderfx |= RF_FIRST_PERSON;

	// colour as TGA specified
	cgUtils.createColourChar( 255, 255, 255, 255, &pReticle->shaderRGBA[0] );

	// don't add reticles when not drawing main view
	if( !cg.drawingMFD )
	{
		// if added to the scene and drawn as a RT_SPRITE
#ifndef _DRAW_AS_HUD
		refExport.AddRefEntityToScene( pRecticle );
#else
		// if HUD image
		if( const auto point = CGame::worldToScreenCoords( pReticle->origin, true ) )
		{
			// set origin
			cg.HUDReticle[cg.reticleIdx].ox = cg.HUDReticle[cg.reticleIdx].x = point->x;
			cg.HUDReticle[cg.reticleIdx].oy = cg.HUDReticle[cg.reticleIdx].y = point->y;

			// apply centering offset
			cg.HUDReticle[cg.reticleIdx].x -= offsetx;
			cg.HUDReticle[cg.reticleIdx].y -= offsety;

			// gfx
			cg.HUDReticle[cg.reticleIdx].shader = pReticle->customShader;
			
			// set any target
			cg.HUDReticle[cg.reticleIdx].pTarget = pTarget;

			// this was valid, move to next
			cg.reticleIdx++;
		}
		else
		{
			// no draw
			memset( &cg.HUDReticle[cg.reticleIdx], 0, sizeof( reticle_t ) );
		}
#endif
	}
}

/*
================
CG_Parse_Reticle_Target

Parses and draws (if appropriate) reticle labels
================
*/

constexpr int HUD_LABEL_OFFSET = 12;

static void CG_Parse_Reticle_Target( reticle_t * pR )
{
	char * pText = nullptr;
	int client = 0;

	// if no target pointer do nothing
	if( pR->pTarget == nullptr )
	{
		return;
	}

	// interpret the pointer

	// just a building?
	if( pR->pTarget->currentState.eType == ET_EXPLOSIVE )
	{
		pText = "^7Building";
	} 
	else if( pR->pTarget->currentState.eType == ET_MISC_VEHICLE )
	{
		if( pR->pTarget->currentState.modelindex == 255 )
			pText = va( "^7%s", availableGroundInstallations[pR->pTarget->currentState.modelindex2].tinyName );
		else
			pText = va( "^2Drone ^3%s", availableVehicles[pR->pTarget->currentState.modelindex].tinyName );//"^7Drone";
		// a mission objective says how much of it is left
		const int told = pR->pTarget->currentState.otherEntityNum2;
		if( told != OBJECTIVE_HEALTH_UNTOLD )
			pText = va( "%s ^7%d%%", pText, told - 1 );
	}
	else
	{
		// assume everthing else is a player for now
		client = pR->pTarget->currentState.number;

		// create the text
		pText = va( "^2%s ^3%s", cgs.clientinfo[ client ].name, 
					availableVehicles[cgs.clientinfo[client].vehicle].tinyName );
	}

	// draw label?
	if( pText )
	{
		cgUtils.draw_HUD_Label( pR[0].ox, pR[0].y - HUD_LABEL_OFFSET, pText, 0.80f );
	}
}

/*
================
CGame::draw_Reticles

Draws all pending 2D reticles
================
*/
void CGame::draw_Reticles( )
{
	int i = 0;

	// get pointer to the reticles
	reticle_t * pR = &cg.HUDReticle[0];

	// for all valid
	for( i = 0; i< cg.reticleIdx; i++ )
	{
		// draw?
		if( pR[i].shader )
		{
			// draw gfx
			CGame::drawPic( pR[i].x, pR[i].y, pR[i].w, pR[i].h, pR[i].shader );

			// draw associated label (if any)
			CG_Parse_Reticle_Target( &pR[i] );
		}
	}
}



/*
================
CG_Generic_Smoke

Draws generic smoke puffs (vehicles on fire)
================
*/
LocalEntity * ClientEntity::generic_Smoke( vec3_t smokePosition, int density )
{
	LocalEntity * smoke = nullptr;

	// valid state to add a smoke puff local entity?
	if( cg_smoke.integer && this->miscTime < cg.time )
	{
		Vec3			up = {0, 0, 20};					// direction of smoke
		float			lifeTime = RandomInt( 50, 150 );	// general life-frames of smoke

		// create puff entity
		smoke = CGame::smokePuff( smokePosition, up, 
							  this->currentState.generic1,				// radius 
							  0.5, 0.5, 0.5, 0.33f,						// colour & alpha
							  lifeTime * this->currentState.generic1,	// actual duration
							  cg.time, 0,
							  LEF_NO_RADIUS_KILL, 
							  cgs.media.smokePuffShader );	

		// lock-out x frames
		this->miscTime = cg.time + density;
	}

	return smoke;
}

