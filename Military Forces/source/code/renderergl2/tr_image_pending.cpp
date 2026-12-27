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
// tr_image_pending.cpp -- decodes a map's pictures on worker threads

#include "tr_local.h"

#include <deque>
#include <vector>

// pictures without mip levels load at once, menus need them

inline constexpr size_t DECODED_MOST = 16;		// pictures decoded at once, each takes 64 MB at 4096x4096

struct decodedPicture_t
{
	image_t			*image;
	char			fileName[MAX_QPATH];
	pictureFile_t	file;
	byte			*pic;
	int				width, height;
	int				wholeWidth, wholeHeight;	// size in the file
};

static std::deque<image_t *> pendingImages;
static std::deque<image_t *> toConvert;			// pending, and without a saved copy
static std::deque<decodedPicture_t> decoded;
static bool converting;		// true from the first picture that gets saved
static bool delaying;


void R_DelayImages( bool delay )
{
	delaying = delay;
	if ( !delay )
		R_LoadPendingImages();
}


void R_ForgetPendingImages()
{
	pendingImages.clear();
	toConvert.clear();
	for ( const decodedPicture_t &one : decoded )
	{
		if ( one.pic )
			ri.Free( one.pic );
	}
	decoded.clear();
	converting = false;
	delaying = false;
}


static bool R_LoadsAsDDS( const char *name )
{
	char base[MAX_QPATH];

	COM_StripExtension( name, base, sizeof( base ) );
	return r_ext_compressed_textures->asInt() && ri.FS_ReadFile( va( "%s.dds", base ), nullptr ) > 0;
}


image_t *R_DelayImage( const char *name, imgType_t type, imgFlags_t flags )
{
	char fileName[MAX_QPATH];

	if ( !delaying || !( flags & IMGFLAG_MIPMAP ) || ( flags & ( IMGFLAG_CUBEMAP | IMGFLAG_GENNORMALMAP ) ) )
		return nullptr;
	if ( !R_LoadsAsDDS( name ) && !R_FindPictureFile( name, fileName, sizeof( fileName ) ) )
		return nullptr;

	image_t *image = R_NewImage( name, type, flags );
	image->pending = true;
	pendingImages.push_back( image );
	return image;
}


static void R_LoadOne( image_t *image )
{
	image->pending = false;
	image->lightScaled = false;
	if ( R_LoadWholeImage( image ) )
		return;

	byte grey[4 * 4 * 4];
	Com_Memset( grey, 128, sizeof( grey ) );
	ri.Printf( PRINT_WARNING, "WARNING: %s cannot be read as a picture\n", image->imgName );
	R_CreateImage2( image->imgName, grey, 4, 4, GL_RGBA8, 0, image->type, image->flags, GL_RGBA8, image );
}


static void R_DecodeItem( int item, void *data )
{
	decodedPicture_t &one = *static_cast<decodedPicture_t **>( data )[item];

	struct given_t
	{
		explicit given_t( const pictureFile_t *file ) { R_GivePicture( file ); }
		~given_t() { R_GivePicture( nullptr ); }
	} given( &one.file );

	if ( !R_DecodePicture( one.fileName, &one.pic, &one.width, &one.height ) )
		return;
	one.wholeWidth = one.width;
	one.wholeHeight = one.height;
	R_ShrinkPicture( one.pic, &one.width, &one.height, one.image->type, one.image->flags );
	R_LightScalePicture( one.pic, one.width, one.height, one.image );
}


static void R_DecodeNext()
{
	while ( !toConvert.empty() && decoded.size() < DECODED_MOST )
	{
		image_t *image = toConvert.front();
		decodedPicture_t one = {};
		void *file;

		toConvert.pop_front();
		if ( !image->pending || !R_FindPictureFile( image->imgName, one.fileName, sizeof( one.fileName ) ) )
			continue;

		// hunk memory must be freed in order
		one.image = image;
		one.file.length = ri.FS_ReadFile( one.fileName, &file );
		one.file.data = ri.Malloc( static_cast<int>( one.file.length ) );
		Com_Memcpy( one.file.data, file, one.file.length );
		ri.FS_FreeFile( file );
		decoded.push_back( one );
	}

	std::vector<decodedPicture_t *> pictures;
	for ( decodedPicture_t &one : decoded )
		pictures.push_back( &one );
	ri.ForEach( static_cast<int>( pictures.size() ), R_DecodeItem, pictures.data() );

	for ( decodedPicture_t &one : decoded )
	{
		ri.Free( one.file.data );
		one.file.data = nullptr;
	}
}


static void R_FinishDecoded()
{
	const decodedPicture_t one = decoded.front();

	decoded.pop_front();
	if ( !one.image->pending )
	{
		if ( one.pic )
			ri.Free( one.pic );
		return;
	}
	if ( !one.pic )
	{
		R_LoadOne( one.image );
		return;
	}
	one.image->pending = false;
	R_ImageFromPicture( one.image->imgName, one.pic, one.width, one.height, GL_RGBA8, 0, one.image->type, one.image->flags, one.image,
		one.wholeWidth, one.wholeHeight );
	converting = converting || R_IsSavedImage( one.image );
}


// one step at a time, so the caller can draw in between
bool R_LoadNextPending( bool *converts )
{
	if ( !pendingImages.empty() )
	{
		image_t *image = pendingImages.front();
		char fileName[MAX_QPATH];

		pendingImages.pop_front();
		if ( !image->pending )
			;
		else if ( R_LoadsAsDDS( image->imgName ) || !R_FindPictureFile( image->imgName, fileName, sizeof( fileName ) ) )
			R_LoadOne( image );
		else if ( image_t *cached = R_LoadCachedImage( image->imgName, image->type, image->flags, image ) )
		{
			cached->pending = false;
			R_SetImageDetail( cached );
		}
		else
			toConvert.push_back( image );
	}
	else if ( !decoded.empty() )
		R_FinishDecoded();
	else if ( !toConvert.empty() )
		R_DecodeNext();

	*converts = converting && pendingImages.empty();
	return !pendingImages.empty() || !decoded.empty() || !toConvert.empty();
}


void R_LoadPendingImages()
{
	bool converts;

	while ( R_LoadNextPending( &converts ) )
		;
}


void R_LoadShaderImages( const shader_t *shader )
{
	if ( pendingImages.empty() && toConvert.empty() && decoded.empty() )
		return;

	for ( const shaderStage_t *stage : shader->stages )
	{
		if ( !stage )
			continue;
		for ( const textureBundle_t &bundle : stage->bundle )
		{
			for ( image_t *image : bundle.image )
			{
				if ( image && image->pending )
					R_LoadOne( image );
			}
		}
	}
}
