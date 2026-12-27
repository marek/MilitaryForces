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
#ifndef TR_COMMON_H
#define TR_COMMON_H

#include "../game/q_shared.h"
#include "../renderercommon/tr_public.h"
#include "qgl.h"

enum imgType_t
{
	IMGTYPE_COLORALPHA, // for color, lightmap, diffuse, and specular
	IMGTYPE_NORMAL,
	IMGTYPE_NORMALHEIGHT,
	IMGTYPE_DELUXE, // normals are swizzled, deluxe are not
};

enum imgFlags_t : int
{
	IMGFLAG_NONE           = 0x0000,
	IMGFLAG_MIPMAP         = 0x0001,
	IMGFLAG_PICMIP         = 0x0002,
	IMGFLAG_CUBEMAP        = 0x0004,
	IMGFLAG_NO_COMPRESSION = 0x0010,
	IMGFLAG_NOLIGHTSCALE   = 0x0020,
	IMGFLAG_CLAMPTOEDGE    = 0x0040,
	IMGFLAG_GENNORMALMAP   = 0x0080,
};

inline imgFlags_t operator|( imgFlags_t a, imgFlags_t b ) { return (imgFlags_t)( (int)a | (int)b ); }
inline imgFlags_t operator&( imgFlags_t a, imgFlags_t b ) { return (imgFlags_t)( (int)a & (int)b ); }
inline imgFlags_t operator~( imgFlags_t a ) { return (imgFlags_t)( ~(int)a ); }
inline imgFlags_t &operator|=( imgFlags_t &a, imgFlags_t b ) { a = a | b; return a; }
inline imgFlags_t &operator&=( imgFlags_t &a, imgFlags_t b ) { a = a & b; return a; }

inline constexpr float UNITS_PER_METRE = 4.35f;
inline constexpr int NUM_DETAIL_LAYERS = 2;	// grey layers laid over a world texture: fine and wide

struct image_s {
	char		imgName[MAX_QPATH];		// game path, including extension
	int			width, height;				// source image
	int			uploadWidth, uploadHeight;	// after power of two and picmip but not including clamp to MAX_TEXTURE_SIZE
	GLuint		texnum;					// gl texture binding

	int			frameUsed;			// for texture usage in frame statistics

	bool		pending;			// the file is not loaded yet, see tr_image_pending.cpp
	bool		shrunk;				// smaller than the file
	bool		lightScaled;		// the picture about to be uploaded is through R_LightScaleTexture

	int			internalFormat;

	imgType_t   type;
	imgFlags_t  flags;

	struct lateImage_t*	late;			// set while the file is still being read, see tr_image_late.cpp

	struct image_s*	detail[NUM_DETAIL_LAYERS];			// nullptr = none
	vec2_t		detailRepeats[NUM_DETAIL_LAYERS];	// repeats along x and y per texture tile, 0 = off
	float		detailGain[NUM_DETAIL_LAYERS];	// brightness factor of a white pixel in the layer
	struct image_s*	broad;					// large image laid over the whole ground by map position, not per tile
	float		broadPerUnit;			// repeats per unit of the map
	float		broadGain;
	float		blendEdge;		// how much light spots of the texture hold on at the edge of a blend, 0 = not at all
	int			nearLod;				// mip level shown near the camera, 0 = the full texture

	int			evenLod;			// mip level the broad image replaces far away, 0 = broad image at every distance

	struct image_s*	next;
};
using image_t = image_s;

// any change in the LIGHTMAP_* defines here MUST be reflected in
// R_FindShader() in tr_bsp.c
inline constexpr int LIGHTMAP_2D = -4; // shader is for 2D rendering
inline constexpr int LIGHTMAP_BY_VERTEX = -3; // pre-lit triangle models
inline constexpr int LIGHTMAP_WHITEIMAGE = -2;
inline constexpr int LIGHTMAP_NONE = -1;

extern	refimport_t		ri;
extern glconfig_t	glConfig;		// outside of TR since it shouldn't be cleared during ref re-init

// These variables should live inside glConfig but can't because of
// compatibility issues to the original ID vms.  If you release a stand-alone
// game and your mod uses tr_types.h from this build you can safely move them
// to the glconfig_t struct.
extern bool  textureFilterAnisotropic;
extern int       maxAnisotropy;
extern float     displayAspect;
extern bool  haveClampToEdge;
extern bool  haveBptc;		// the graphics card can read BPTC compressed textures

//
// cvars
//
extern cvar_t *r_ext_multisample;
										// 0 = use framebuffer depth
										// 16 = use 16-bit textures
										// 32 = use 32-bit textures
										// all else = error

extern cvar_t *r_mode;				// video mode
extern cvar_t *r_noborder;
extern cvar_t *r_fullscreen;
extern cvar_t *r_ignorehwgamma;		// overrides hardware gamma capabilities
extern cvar_t *r_drawBuffer;
extern cvar_t *r_swapInterval;

// values of r_ext_compressed_textures
inline constexpr int TEXCOMP_OFF = 0;
inline constexpr int TEXCOMP_S3TC = 1;		// 8 bytes per 4x4 block, shows bands on smooth paint
inline constexpr int TEXCOMP_BPTC = 2;		// 16 bytes per 4x4 block, S3TC is used if the card cannot read it
inline constexpr const char *TEXCOMP_DEFAULT = "2";
// the driver's compression shows bands, so it is used only for large pictures without a dds
inline constexpr int TEXCOMP_WHOLE_UP_TO = 1024;	// pixels, longest side
inline bool R_DriverMayCompress( int width, int height )
{
	return width > TEXCOMP_WHOLE_UP_TO || height > TEXCOMP_WHOLE_UP_TO;
}

extern cvar_t *r_ext_compressed_textures;		// these control use of specific extensions

extern cvar_t *r_detailTextures;

extern cvar_t *r_ext_texture_filter_anisotropic;
extern cvar_t *r_ext_max_anisotropy;

extern cvar_t *r_stereoEnabled;


bool	R_GetModeInfo( int *width, int *height, float *windowAspect, int mode );

float R_NoiseGet4f( float x, float y, float z, double t );
void  R_NoiseInit( );

image_t     *R_FindImageFile( const char *name, imgType_t type, imgFlags_t flags );
image_t *R_CreateImage( const char *name, byte *pic, int width, int height, imgType_t type, imgFlags_t flags, int internalFormat );

void R_InitDetailLayers( );
void R_SetImageDetail( image_t *image );

void R_IssuePendingRenderCommands( );
qhandle_t		 RE_RegisterShaderLightMap( const char *name, int lightmapIndex );
qhandle_t		 RE_RegisterShader( const char *name );
qhandle_t		 RE_RegisterShaderNoMip( const char *name );
qhandle_t RE_RegisterShaderFromImage(const char *name, int lightmapIndex, image_t *image, bool mipRawImage);

// font stuff
void R_InitFreeType( );
void R_DoneFreeType( );
void RE_RegisterFont(const char *fontName, int pointSize, fontInfo_t *font);

/*
=============================================================

IMAGE LOADERS

=============================================================
*/

void R_LoadBMP( const char *name, byte **pic, int *width, int *height );
void R_LoadJPG( const char *name, byte **pic, int *width, int *height );
void R_LoadPCX( const char *name, byte **pic, int *width, int *height );
// the picture decoders read their files through these functions, see tr_image_file.cpp
struct pictureFile_t {
	void	*data;
	long	length;
};
void R_GivePicture( const pictureFile_t *file );
long R_ReadPicture( const char *name, void **data );
void R_FreePicture( void *data );

void R_LoadPNG( const char *name, byte **pic, int *width, int *height );
void R_LoadPVR( const char *name, byte **pic, int *width, int *height );
void R_LoadTGA( const char *name, byte **pic, int *width, int *height );
void R_LoadDDS( const char *filename, byte **pic, int *width, int *height, GLenum *picFormat, int *numMips );
void R_SaveDDS( const char *filename, byte *pic, int width, int height, int depth );
int R_MipSize( int width, int height, GLenum picFormat );

// what the header of a dds file says
struct ddsInfo_t {
	int		width, height, levels;
	GLenum	format;
	int		start;		// file offset of the largest level
	bool	saved = false;	// from the texture cache
	int		skipped = 0;	// largest levels left out
};
inline constexpr int DDS_HEAD = 148;	// bytes at the start of the file that R_ReadDDSInfo needs
bool R_ReadDDSInfo( const char *filename, const byte *file, long len, ddsInfo_t *dds );

// slow GPU readback, no render command may be pending
bool R_ImageColour( image_t *image, vec3_t colour );

// an image read in the background has no pixels at first, call R_NeedImage before binding it

// returns nullptr if there is no dds
BackgroundReads::Handle R_ReadDDSLater( const char *name, ddsInfo_t *dds );
void R_SendLater( image_t *image, BackgroundReads::Handle file, const ddsInfo_t &dds );
void R_LoadAgain( image_t *image );			// its file in the texture cache was damaged
void R_SendLateImage( image_t *image );		// waits until the file is read
void R_SendAllLateImages( );
void R_ForgetLateImages( );
inline void R_NeedImage( image_t *image ) { if ( image->late ) R_SendLateImage( image ); }

// levels: the pixels of all mip levels, largest first
void R_SendLevels( image_t *image, const ddsInfo_t &dds, const byte *levels );

/*
====================================================================

IMPLEMENTATION SPECIFIC FUNCTIONS

====================================================================
*/

void		GLimp_Init( bool fixedFunction );	// fixedFunction is always false
void		GLimp_Shutdown( );
void		GLimp_EndFrame( );

void		GLimp_LogComment( char *comment );
void		GLimp_Minimize();

void		GLimp_SetGamma( unsigned char red[256],
		unsigned char green[256],
		unsigned char blue[256] );


#endif
