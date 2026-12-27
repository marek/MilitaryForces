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

#include <vector>

// pictures without mip levels load at once, menus need them

inline constexpr size_t PENDING_MOST = 64;		// waiting pictures are loaded when there are this many, so the loading screen keeps moving
inline constexpr size_t DECODED_MOST = 16;		// pictures decoded at once, each takes 64 MB at 4096x4096

struct decodedPicture_t
{
	image_t			*image;
	char			fileName[MAX_QPATH];
	pictureFile_t	file;
	byte			*pic;
	int				width, height;
};

static std::vector<image_t *> pendingImages;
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
	if ( pendingImages.size() >= PENDING_MOST )
		R_LoadPendingImages();
	return image;
}


static void R_LoadOne( image_t *image )
{
	image->pending = false;
	if ( R_LoadWholeImage( image ) )
		return;

	byte grey[4 * 4 * 4];
	Com_Memset( grey, 128, sizeof( grey ) );
	ri.Printf( PRINT_WARNING, "WARNING: %s cannot be read as a picture\n", image->imgName );
	R_CreateImage2( image->imgName, grey, 4, 4, GL_RGBA8, 0, image->type, image->flags, GL_RGBA8, image );
}


static void R_DecodeItem( int item, void *data )
{
	decodedPicture_t &one = static_cast<decodedPicture_t *>( data )[item];

	struct given_t
	{
		explicit given_t( const pictureFile_t *file ) { R_GivePicture( file ); }
		~given_t() { R_GivePicture( nullptr ); }
	} given( &one.file );

	R_DecodePicture( one.fileName, &one.pic, &one.width, &one.height );
}


static void R_LoadDecoded( std::vector<decodedPicture_t> &pictures )
{
	ri.ForEach( static_cast<int>( pictures.size() ), R_DecodeItem, pictures.data() );

	for ( decodedPicture_t &one : pictures )
	{
		ri.Free( one.file.data );
		if ( !one.pic )
		{
			R_LoadOne( one.image );
			continue;
		}
		one.image->pending = false;
		R_ImageFromPicture( one.image->imgName, one.pic, one.width, one.height, GL_RGBA8, 0, one.image->type, one.image->flags, one.image );
	}
	pictures.clear();
}


void R_LoadPendingImages()
{
	std::vector<image_t *> images;
	std::vector<decodedPicture_t> pictures;

	images.swap( pendingImages );
	for ( image_t *image : images )
	{
		decodedPicture_t one = {};
		void *file;

		if ( !image->pending )
			continue;

		if ( R_LoadsAsDDS( image->imgName ) || !R_FindPictureFile( image->imgName, one.fileName, sizeof( one.fileName ) ) )
		{
			R_LoadOne( image );
			continue;
		}
		if ( image_t *cached = R_LoadCachedImage( image->imgName, image->type, image->flags, image ) )
		{
			cached->pending = false;
			R_SetImageDetail( cached );
			continue;
		}

		// hunk memory must be freed in order
		one.image = image;
		one.file.length = ri.FS_ReadFile( one.fileName, &file );
		one.file.data = ri.Malloc( static_cast<int>( one.file.length ) );
		Com_Memcpy( one.file.data, file, one.file.length );
		ri.FS_FreeFile( file );
		pictures.push_back( one );
		if ( pictures.size() == DECODED_MOST )
			R_LoadDecoded( pictures );
	}
	if ( !pictures.empty() )
		R_LoadDecoded( pictures );
}


void R_LoadShaderImages( const shader_t *shader )
{
	if ( pendingImages.empty() )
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
