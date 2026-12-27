/*
===========================================================================
This file is part of Military Forces.

Military Forces is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Military Forces is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Military Forces; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// tr_detail.cpp -- grain over world textures, from scripts/detail_layers.cfg

#include "tr_common.h"

//   kind <name> <fine image> <fine metres> <wide image> <wide metres> [<broad image> <broad metres> [<edge>]]
//   <texture without extension> <kind> <metres one tile spans> [<near metres> [<even metres>]]
// metres: one number, or 30x240 = across and along the tile. Image "-" = none
// 19*4: white is 4 times the tile's light, otherwise 2 times
// edge: blend sharpness, default 6, use 1 for grounds with broad light and dark beds
// near metres: near the camera the layers replace detail below this size
// even metres: far away the broad image replaces patches above this size

static const char *DETAIL_FILE = "scripts/detail_layers.cfg";
static const char *DETAIL_KIND_WORD = "kind";
static const char *DETAIL_NO_IMAGE = "-";
inline constexpr float DETAIL_GAIN = 2.0f;
inline constexpr float DETAIL_GAIN_HIGH = 4.0f;
inline constexpr float BLEND_EDGE = 6.0f;

inline constexpr int MAX_DETAIL_KINDS = 256;	// large, because each ground texture may have its own kind
inline constexpr int MAX_DETAIL_TEXTURES = 1024;

struct detailKind_t
{
	char		name[MAX_QPATH];
	char		imageName[NUM_DETAIL_LAYERS][MAX_QPATH];
	vec2_t		metres[NUM_DETAIL_LAYERS];
	image_t		*image[NUM_DETAIL_LAYERS];
	float		gain[NUM_DETAIL_LAYERS];
	char		broadName[MAX_QPATH];
	vec2_t		broadMetres;
	float		broadGain;
	float		blendEdge;
	image_t		*broad;
	bool		loaded;
};

struct detailTexture_t
{
	char		name[MAX_QPATH];
	int			kind;
	float		metres;
	float		nearMetres;
	float		evenMetres;
};

static detailKind_t		s_kinds[MAX_DETAIL_KINDS];
static int				s_numKinds;
static detailTexture_t	s_textures[MAX_DETAIL_TEXTURES];
static int				s_numTextures;


static int R_FindDetailKind( const char *name )
{
	for ( int i = 0; i < s_numKinds; i++ )
	{
		if ( !Q_stricmp( s_kinds[i].name, name ) )
			return i;
	}

	return -1;
}


static bool R_ParseDetailMetres( const char *word, vec2_t metres, float *gain )
{
	const char *along = strchr( word, 'x' );
	const char *high = strchr( word, '*' );

	metres[0] = atof( word );
	metres[1] = along ? atof( along + 1 ) : metres[0];

	*gain = high ? atof( high + 1 ) : DETAIL_GAIN;

	return metres[0] > 0.0f && metres[1] > 0.0f && ( *gain == DETAIL_GAIN || *gain == DETAIL_GAIN_HIGH );
}


static image_t *R_LoadDetailImage( const char *name )
{
	if ( !name[0] || !Q_stricmp( name, DETAIL_NO_IMAGE ) )
		return nullptr;

	image_t *image = R_FindImageFile( name, IMGTYPE_COLORALPHA, IMGFLAG_MIPMAP | IMGFLAG_NOLIGHTSCALE );
	if ( !image )
		ri.Printf( PRINT_WARNING, "WARNING: detail layer '%s' not found\n", name );

	return image;
}


static bool R_ParseDetailKind( char **text )
{
	detailKind_t kind = {};

	Q_strncpyz( kind.name, COM_ParseExt( text, false ), sizeof( kind.name ) );

	for ( int i = 0; i < NUM_DETAIL_LAYERS; i++ )
	{
		Q_strncpyz( kind.imageName[i], COM_ParseExt( text, false ), sizeof( kind.imageName[i] ) );
		if ( !kind.imageName[i][0] || !R_ParseDetailMetres( COM_ParseExt( text, false ), kind.metres[i], &kind.gain[i] ) )
			return false;
	}

	Q_strncpyz( kind.broadName, COM_ParseExt( text, false ), sizeof( kind.broadName ) );
	if ( kind.broadName[0] )	// an empty word means the end of the line, reading on would take words from the next line
	{
		if ( !R_ParseDetailMetres( COM_ParseExt( text, false ), kind.broadMetres, &kind.broadGain ) )
			return false;

		const char *edge = COM_ParseExt( text, false );
		kind.blendEdge = edge[0] ? atof( edge ) : BLEND_EDGE;
	}

	if ( s_numKinds == MAX_DETAIL_KINDS )
		return false;

	s_kinds[s_numKinds++] = kind;
	return true;
}


static bool R_ParseDetailTexture( const char *name, char **text )
{
	detailTexture_t texture = {};

	Q_strncpyz( texture.name, name, sizeof( texture.name ) );
	texture.kind = R_FindDetailKind( COM_ParseExt( text, false ) );
	texture.metres = atof( COM_ParseExt( text, false ) );

	const char *nearMetres = COM_ParseExt( text, false );
	if ( nearMetres[0] )	// as above, an empty word means the end of the line
	{
		texture.nearMetres = atof( nearMetres );
		texture.evenMetres = atof( COM_ParseExt( text, false ) );
	}

	if ( texture.kind < 0 || texture.metres <= 0.0f || s_numTextures == MAX_DETAIL_TEXTURES )
		return false;

	s_textures[s_numTextures++] = texture;
	return true;
}


void R_InitDetailLayers( )
{
	void	*buffer;
	char	*text;

	s_numKinds = 0;
	s_numTextures = 0;

	if ( !r_detailTextures->asInt() )
		return;

	ri.FS_ReadFile( DETAIL_FILE, &buffer );
	if ( !buffer )
		return;

	text = static_cast<char *>( buffer );
	while ( true )
	{
		char	word[MAX_QPATH];
		bool	good;

		Q_strncpyz( word, COM_ParseExt( &text, true ), sizeof( word ) );
		if ( !word[0] )
			break;

		good = Q_stricmp( word, DETAIL_KIND_WORD ) ? R_ParseDetailTexture( word, &text ) : R_ParseDetailKind( &text );
		if ( !good )
		{
			ri.Printf( PRINT_WARNING, "WARNING: %s: bad line at '%s'\n", DETAIL_FILE, word );
			SkipRestOfLine( &text );
		}
	}

	ri.FS_FreeFile( buffer );
	ri.Printf( PRINT_ALL, "%d detail kinds for %d textures\n", s_numKinds, s_numTextures );
}


static int R_LodOfMetres( const image_t *image, float texelMetres, float tileMetres )
{
	const int lod = lroundf( log2f( image->width * texelMetres / tileMetres ) );

	return lod > 0 ? lod : 0;
}


void R_SetImageDetail( image_t *image )
{
	char	name[MAX_QPATH];

	COM_StripExtension( image->imgName, name, sizeof( name ) );

	for ( int t = 0; t < s_numTextures; t++ )
	{
		if ( Q_stricmp( s_textures[t].name, name ) )
			continue;

		detailKind_t *kind = &s_kinds[s_textures[t].kind];

		if ( !kind->loaded )
		{
			kind->loaded = true;
			for ( int i = 0; i < NUM_DETAIL_LAYERS; i++ )
				kind->image[i] = R_LoadDetailImage( kind->imageName[i] );
			kind->broad = R_LoadDetailImage( kind->broadName );
		}

		for ( int i = 0; i < NUM_DETAIL_LAYERS; i++ )
		{
			image->detail[i] = kind->image[i];
			image->detailGain[i] = kind->gain[i];
			image->detailRepeats[i][0] = s_textures[t].metres / kind->metres[i][0];
			image->detailRepeats[i][1] = s_textures[t].metres / kind->metres[i][1];
		}

		if ( s_textures[t].nearMetres > 0.0f )
			image->nearLod = R_LodOfMetres( image, s_textures[t].nearMetres, s_textures[t].metres );

		image->broad = kind->broad;
		if ( kind->broad )
		{
			image->broadPerUnit = 1.0f / ( kind->broadMetres[0] * UNITS_PER_METRE );
			image->broadGain = kind->broadGain;
			image->blendEdge = kind->blendEdge;
			if ( s_textures[t].evenMetres > 0.0f )
				image->evenLod = R_LodOfMetres( image, s_textures[t].evenMetres, s_textures[t].metres );
		}
		return;
	}
}
