/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// tr_font.cpp -- draws font files with FreeType at display size

#include "tr_common.h"
#include "../qcommon/qcommon.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ERRORS_H
#include FT_SYSTEM_H
#include FT_IMAGE_H
#include FT_OUTLINE_H

#define _FLOOR(x)  ((x) & -64)
#define _CEIL(x)   (((x)+63) & -64)
#define _TRUNC(x)  ((x) >> 6)

FT_Library ftLibrary = nullptr;

constexpr int MAX_FONTS = 32;
constexpr int LAYOUT_HEIGHT = 480;		// height of the 640x480 space that menus and HUD are laid out in
constexpr int MAX_RENDER_SIZE = 288;		// largest font size that is rendered, in pixels
constexpr int MIN_PAGE_SIZE = 256;
constexpr int MAX_PAGE_SIZE = 2048;
constexpr int GLYPHS_ACROSS_PAGE = 12;	// width of a texture page, in letters
constexpr char FONT_BOLD_SUFFIX[] = "#bold";	// added to the font's file name to ask for the bold version
constexpr int BOLD_EM_SHARE = 34;			// bold letters get thicker by the letter size divided by this
static int registeredFontCount = 0;
static fontInfo_t registeredFont[MAX_FONTS];

void R_GetGlyphInfo(FT_GlyphSlot glyph, int *left, int *right, int *width, int *top, int *bottom, int *height, int *pitch) {
	*left  = _FLOOR( glyph->metrics.horiBearingX );
	*right = _CEIL( glyph->metrics.horiBearingX + glyph->metrics.width );
	*width = _TRUNC(*right - *left);

	*top    = _CEIL( glyph->metrics.horiBearingY );
	*bottom = _FLOOR( glyph->metrics.horiBearingY - glyph->metrics.height );
	*height = _TRUNC( *top - *bottom );
	*pitch  = ( true ? (*width+3) & -4 : (*width+7) >> 3 );
}


FT_Bitmap *R_RenderGlyph(FT_GlyphSlot glyph, glyphInfo_t* glyphOut) {
	FT_Bitmap  *bit2;
	int left, right, width, top, bottom, height, pitch, size;

	R_GetGlyphInfo(glyph, &left, &right, &width, &top, &bottom, &height, &pitch);

	if ( glyph->format == ft_glyph_format_outline ) {
		size   = pitch*height; 

		bit2 = static_cast<FT_Bitmap *>(ri.Malloc(sizeof(FT_Bitmap)));

		bit2->width      = width;
		bit2->rows       = height;
		bit2->pitch      = pitch;
		bit2->pixel_mode = ft_pixel_mode_grays;
		//bit2->pixel_mode = ft_pixel_mode_mono;
		bit2->buffer     = static_cast<unsigned char *>(ri.Malloc(pitch*height));
		bit2->num_grays = 256;

		Com_Memset( bit2->buffer, 0, size );

		FT_Outline_Translate( &glyph->outline, -left, -bottom );

		FT_Outline_Get_Bitmap( ftLibrary, &glyph->outline, bit2 );

		glyphOut->height = height;
		glyphOut->pitch = pitch;
		glyphOut->top = (glyph->metrics.horiBearingY >> 6) + 1;
		glyphOut->bottom = bottom;

		return bit2;
	} else {
		ri.Printf(PRINT_ALL, "Non-outline fonts are not supported\n");
	}
	return nullptr;
}

static void R_EmboldenGlyph( FT_GlyphSlot slot, FT_Pos strength ) {
	if ( strength <= 0 || slot->format != ft_glyph_format_outline || slot->outline.n_points == 0 )
		return;
	FT_Outline_Embolden( &slot->outline, strength );
	slot->metrics.width += strength;
	slot->metrics.height += strength;
	slot->metrics.horiBearingY += strength;
	slot->metrics.horiAdvance += strength;
}

static glyphInfo_t *RE_ConstructGlyphInfo(unsigned char *imageOut, int pageSize, int *xOut, int *yOut, int *maxHeight, FT_Face face, const unsigned char c, bool calcHeight, FT_Pos boldStrength) {
	int i;
	static glyphInfo_t glyph;
	unsigned char *src, *dst;
	float scaled_width, scaled_height;
	FT_Bitmap *bitmap = nullptr;

	Com_Memset(&glyph, 0, sizeof(glyphInfo_t));

	// line breaks take no room
	if (c < ' ') {
		return &glyph;
	}

	// make sure everything is here
	if (face != nullptr) {
		FT_Load_Glyph(face, FT_Get_Char_Index( face, c), FT_LOAD_DEFAULT );
		R_EmboldenGlyph(face->glyph, boldStrength);
		bitmap = R_RenderGlyph(face->glyph, &glyph);
		if (bitmap) {
			glyph.xSkip = (face->glyph->metrics.horiAdvance + 32) >> 6;
		} else {
			return &glyph;
		}

		if (glyph.height > *maxHeight) {
			*maxHeight = glyph.height;
		}

		if (calcHeight) {
			ri.Free(bitmap->buffer);
			ri.Free(bitmap);
			return &glyph;
		}

/*
		// need to convert to power of 2 sizes so we do not get 
		// any scaling from the gl upload
		for (scaled_width = 1 ; scaled_width < glyph.pitch ; scaled_width<<=1)
			;
		for (scaled_height = 1 ; scaled_height < glyph.height ; scaled_height<<=1)
			;
*/

		scaled_width = glyph.pitch;
		scaled_height = glyph.height;

		// we need to make sure we fit
		if (*xOut + scaled_width + 1 >= pageSize - 1) {
			*xOut = 0;
			*yOut += *maxHeight + 1;
		}

		if (*yOut + *maxHeight + 1 >= pageSize - 1) {
			*yOut = -1;
			*xOut = -1;
			ri.Free(bitmap->buffer);
			ri.Free(bitmap);
			return &glyph;
		}


		src = bitmap->buffer;
		dst = imageOut + (*yOut * pageSize) + *xOut;

		if (bitmap->pixel_mode == ft_pixel_mode_mono) {
			for (i = 0; i < glyph.height; i++) {
				int j;
				unsigned char *_src = src;
				unsigned char *_dst = dst;
				unsigned char mask = 0x80;
				unsigned char val = *_src;
				for (j = 0; j < glyph.pitch; j++) {
					if (mask == 0x80) {
						val = *_src++;
					}
					if (val & mask) {
						*_dst = 0xff;
					}
					mask >>= 1;

					if ( mask == 0 ) {
						mask = 0x80;
					}
					_dst++;
				}

				src += glyph.pitch;
				dst += pageSize;
			}
		} else {
			for (i = 0; i < glyph.height; i++) {
				Com_Memcpy(dst, src, glyph.pitch);
				src += glyph.pitch;
				dst += pageSize;
			}
		}

		// we now have an 8 bit per pixel grey scale bitmap 
		// that is width wide and pf->ftSize->metrics.y_ppem tall

		glyph.imageHeight = scaled_height;
		glyph.imageWidth = scaled_width;
		glyph.s = static_cast<float>(*xOut) / pageSize;
		glyph.t = static_cast<float>(*yOut) / pageSize;
		glyph.s2 = glyph.s + scaled_width / pageSize;
		glyph.t2 = glyph.t + scaled_height / pageSize;

		*xOut += scaled_width + 1;

		ri.Free(bitmap->buffer);
		ri.Free(bitmap);
	}

	return &glyph;
}

void RE_RegisterFont(const char *fullName, int pointSize, fontInfo_t *font) {
	FT_Face face;
	int j, k, xOut, yOut, lastStart, imageNumber;
	int scaledSize, newSize, maxHeight, left;
	unsigned char *out, *imageBuff;
	glyphInfo_t *glyph;
	image_t *image;
	qhandle_t h;
	float max;
	float dpi = 72;
	float glyphScale;
	void *faceData;
	int i, len;
	char name[1024];

	if (!fullName) {
		ri.Printf(PRINT_ALL, "RE_RegisterFont: called with empty name\n");
		return;
	}

	char fontName[MAX_QPATH];
	Q_strncpyz( fontName, fullName, sizeof(fontName) );
	char *suffix = strstr( fontName, FONT_BOLD_SUFFIX );
	const bool bold = suffix != nullptr;
	if ( bold )
		*suffix = '\0';

	if (pointSize <= 0) {
		pointSize = 12;
	}

	R_IssuePendingRenderCommands();

	// pointSize is in 480-line layout units
	int renderSize = pointSize;
	if ( glConfig.vidHeight > LAYOUT_HEIGHT )
		renderSize = static_cast<int>( pointSize * glConfig.vidHeight / static_cast<float>( LAYOUT_HEIGHT ) + 0.5f );
	if ( renderSize > MAX_RENDER_SIZE )
		renderSize = MAX_RENDER_SIZE;

	char cacheName[MAX_QPATH];
	Com_sprintf( cacheName, sizeof(cacheName), "%s_%i", fullName, renderSize );
	for (i = 0; i < registeredFontCount; i++) {
		if (Q_stricmp(cacheName, registeredFont[i].name) == 0) {
			Com_Memcpy(font, &registeredFont[i], sizeof(fontInfo_t));
			return;
		}
	}

	// a font already registered is found above even when the table is full
	if (registeredFontCount >= MAX_FONTS) {
		ri.Printf(PRINT_WARNING, "RE_RegisterFont: Too many fonts registered already.\n");
		return;
	}

	if (ftLibrary == nullptr) {
		ri.Printf(PRINT_WARNING, "RE_RegisterFont: FreeType not initialized.\n");
		return;
	}

	len = ri.FS_ReadFile(fontName, &faceData);
	if (len <= 0) {
		ri.Printf(PRINT_WARNING, "RE_RegisterFont: Unable to read font file '%s'\n", fontName);
		return;
	}

	// allocate on the stack first in case we fail
	if (FT_New_Memory_Face( ftLibrary, static_cast<const FT_Byte *>(faceData), len, 0, &face )) {
		ri.Printf(PRINT_WARNING, "RE_RegisterFont: FreeType, unable to allocate new face.\n");
		return;
	}


	if (FT_Set_Char_Size( face, renderSize << 6, renderSize << 6, dpi, dpi)) {
		ri.Printf(PRINT_WARNING, "RE_RegisterFont: FreeType, unable to set face char size.\n");
		return;
	}

	// make an image buffer, once it is full, register it, clean it and keep going 
	// until all glyphs are rendered. The page grows with the letters so a font stays on a few pages

	const FT_Pos boldStrength = bold ? ( renderSize << 6 ) / BOLD_EM_SHARE : 0;

	int pageSize = MIN_PAGE_SIZE;
	while ( pageSize < MAX_PAGE_SIZE && pageSize < renderSize * GLYPHS_ACROSS_PAGE )
		pageSize *= 2;
	const int pageBytes = pageSize * pageSize;

	out = static_cast<unsigned char *>(ri.Malloc(pageBytes));
	if (out == nullptr) {
		ri.Printf(PRINT_WARNING, "RE_RegisterFont: ri.Malloc failure during output image creation.\n");
		return;
	}
	Com_Memset(out, 0, pageBytes);

	maxHeight = 0;

	for (i = GLYPH_START; i <= GLYPH_END; i++) {
		RE_ConstructGlyphInfo(out, pageSize, &xOut, &yOut, &maxHeight, face, static_cast<unsigned char>(i), true, boldStrength);
	}

	xOut = 0;
	yOut = 0;
	i = GLYPH_START;
	lastStart = i;
	imageNumber = 0;

	while ( i <= GLYPH_END + 1 ) {

		if ( i == GLYPH_END + 1 ) {
			// upload/save current image buffer
			xOut = yOut = -1;
		} else {
			glyph = RE_ConstructGlyphInfo(out, pageSize, &xOut, &yOut, &maxHeight, face, static_cast<unsigned char>(i), false, boldStrength);
		}

		if (xOut == -1 || yOut == -1)  {
			// ran out of room
			// we need to create an image from the bitmap, set all the handles in the glyphs to this point
			// 

			scaledSize = pageBytes;
			newSize = scaledSize * 4;
			imageBuff = static_cast<unsigned char *>(ri.Malloc(newSize));
			left = 0;
			max = 0;
			for ( k = 0; k < (scaledSize) ; k++ ) {
				if (max < out[k]) {
					max = out[k];
				}
			}

			if (max > 0) {
				max = 255/max;
			}

			for ( k = 0; k < (scaledSize) ; k++ ) {
				imageBuff[left++] = 255;
				imageBuff[left++] = 255;
				imageBuff[left++] = 255;

				imageBuff[left++] = (static_cast<float>(out[k]) * max);
			}

			// fonts of one size must not share a name
			char fontBase[MAX_QPATH];
			COM_StripExtension( COM_SkipPath( fontName ), fontBase, sizeof(fontBase) );
			Com_sprintf (name, sizeof(name), "fonts/%s%s_%i_%i.tga", fontBase, bold ? "_bold" : "", imageNumber++, renderSize);
			image = R_CreateImage(name, imageBuff, pageSize, pageSize, IMGTYPE_COLORALPHA, IMGFLAG_CLAMPTOEDGE, 0 );
			h = RE_RegisterShaderFromImage(name, LIGHTMAP_2D, image, false);
			for (j = lastStart; j < i; j++) {
				font->glyphs[j].glyph = h;
				Q_strncpyz(font->glyphs[j].shaderName, name, sizeof(font->glyphs[j].shaderName));
			}
			lastStart = i;
			Com_Memset(out, 0, pageBytes);
			xOut = 0;
			yOut = 0;
			ri.Free(imageBuff);
			if ( i == GLYPH_END + 1 )
				i++;
		} else {
			Com_Memcpy(&font->glyphs[i], glyph, sizeof(glyphInfo_t));
			i++;
		}
	}

	// change the scale to be relative to 1 based on 72 dpi ( so dpi of 144 means a scale of .5 )
	glyphScale = 72.0f / dpi;

	// we also need to adjust the scale based on the drawn size relative to 48 points as the ui scaling is based on a 48 point font
	glyphScale *= 48.0f / renderSize;

	registeredFont[registeredFontCount].glyphScale = glyphScale;
	font->glyphScale = glyphScale;
	Q_strncpyz(font->name, cacheName, sizeof(font->name));
	Com_Memcpy(&registeredFont[registeredFontCount++], font, sizeof(fontInfo_t));

	ri.Free(out);

	ri.FS_FreeFile(faceData);
}



void R_InitFreeType() {
	if (FT_Init_FreeType( &ftLibrary )) {
		ri.Printf(PRINT_WARNING, "R_InitFreeType: Unable to initialize FreeType.\n");
	}
	registeredFontCount = 0;
}


void R_DoneFreeType() {
	if (ftLibrary) {
		FT_Done_FreeType( ftLibrary );
		ftLibrary = nullptr;
	}
	registeredFontCount = 0;
}

