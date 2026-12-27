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
// tr_image_cache.cpp -- cache of compressed large pictures

#include "tr_local.h"
#include "tr_dsa.h"

#include <zlib.h>

// the files end in .dat because a pure server lets clients read .dat files from outside the paks

inline constexpr uint32_t CACHE_MAGIC = 0x4354464d;		// the characters "MFTC"
inline constexpr uint32_t CACHE_VERSION = 1;			// raise when picture preparation changes
inline constexpr uint32_t CACHE_END = 0x444e4521;

struct cacheHeader_t
{
	uint32_t	magic;
	uint32_t	version;
	uint32_t	settings;			// key from R_ImageSettingsKey, the file is made again when the image settings change
	uint32_t	sourceLength;
	uint32_t	sourceCrc;
	uint32_t	format;				// GLenum of the stored pixel data
	int32_t		width, height;		// size of the original picture file
	int32_t		uploadWidth, uploadHeight;
	int32_t		numLevels;
	uint32_t	dataLength;
	char		name[MAX_QPATH];
};


static bool R_CacheMayHold( imgFlags_t flags )
{
	return qglGetCompressedTexImage && r_ext_compressed_textures->asInt() && ( flags & IMGFLAG_MIPMAP )
		&& !( flags & ( IMGFLAG_CUBEMAP | IMGFLAG_NO_COMPRESSION | IMGFLAG_GENNORMALMAP ) );
}


static const char *R_CacheFileName( const char *name )
{
	return va( "texcache/%08x.dat", static_cast<unsigned>( crc32( 0, reinterpret_cast<const Bytef *>( name ), strlen( name ) ) ) );
}


static int R_LevelsDownToOne( int width, int height )
{
	int levels = 1;

	for ( int side = std::max( width, height ); side > 1; side >>= 1 )
		levels++;

	return levels;
}


static bool R_CacheHoldsFormat( GLenum format )
{
	switch ( format )
	{
		case GL_COMPRESSED_RGBA_BPTC_UNORM_ARB:
		case GL_COMPRESSED_RG_RGTC2:
		case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
		case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
			return true;
		default:
			return false;
	}
}


static uint32_t R_LevelsLength( const cacheHeader_t &header )
{
	uint32_t length = 0;

	for ( int i = 0; i < header.numLevels; i++ )
		length += R_MipSize( std::max( header.uploadWidth >> i, 1 ), std::max( header.uploadHeight >> i, 1 ), header.format );

	return length;
}


// the file can come from a downloaded pak, so do not trust its values
static bool R_HeaderIsSound( const cacheHeader_t &header )
{
	const int most = glConfig.maxTextureSize;

	return header.magic == CACHE_MAGIC && header.version == CACHE_VERSION && R_CacheHoldsFormat( header.format )
		&& header.width > 0 && header.height > 0
		&& header.uploadWidth > 0 && header.uploadWidth <= most && header.uploadHeight > 0 && header.uploadHeight <= most
		&& header.numLevels == R_LevelsDownToOne( header.uploadWidth, header.uploadHeight )
		&& header.dataLength == R_LevelsLength( header );
}


static bool R_ReadPictureKey( const char *name, cacheHeader_t *header )
{
	char	fileName[MAX_QPATH];
	void	*file;

	if ( !R_FindPictureFile( name, fileName, sizeof( fileName ) ) )
		return false;

	const long length = ri.FS_ReadFile( fileName, &file );
	if ( !file )
		return false;

	header->sourceLength = static_cast<uint32_t>( length );
	header->sourceCrc = crc32( 0, static_cast<const Bytef *>( file ), header->sourceLength );
	ri.FS_FreeFile( file );
	return true;
}


// nullptr = no cache file, or the source picture has changed
image_t *R_LoadCachedImage( const char *name, imgType_t type, imgFlags_t flags, image_t *made )
{
	if ( !R_CacheMayHold( flags ) )
		return nullptr;

	void *file;
	const long length = ri.FS_ReadFile( R_CacheFileName( name ), &file );
	if ( !file )
		return nullptr;

	cacheHeader_t header, now;
	image_t *image = nullptr;

	if ( length > static_cast<long>( sizeof( header ) ) )
	{
		Com_Memcpy( &header, file, sizeof( header ) );

		byte *levels = static_cast<byte *>( file ) + sizeof( header );
		uint32_t end = 0;
		bool good = R_HeaderIsSound( header ) && !strncmp( header.name, name, sizeof( header.name ) )
			&& header.settings == R_ImageSettingsKey( type, flags )
			&& static_cast<size_t>( length ) == sizeof( header ) + static_cast<size_t>( header.dataLength ) + sizeof( end );

		if ( good )
		{
			Com_Memcpy( &end, levels + header.dataLength, sizeof( end ) );
			good = end == CACHE_END && R_ReadPictureKey( name, &now )
				&& now.sourceLength == header.sourceLength && now.sourceCrc == header.sourceCrc;
		}

		if ( good )
		{
			// r_picmip is already applied to the stored levels, so do not apply it again
			image = R_CreateImage2( name, levels, header.uploadWidth, header.uploadHeight, header.format, header.numLevels, type, flags & ~IMGFLAG_PICMIP, 0, made );
			image->flags = flags;
			image->width = header.width;
			image->height = header.height;
		}
	}

	ri.FS_FreeFile( file );
	return image;
}


void R_SaveCachedImage( const image_t *image )
{
	if ( !R_CacheMayHold( image->flags ) || !R_CacheHoldsFormat( image->internalFormat ) || !R_DriverMayCompress( image->width, image->height ) )
		return;

	cacheHeader_t header = {};

	if ( !R_ReadPictureKey( image->imgName, &header ) )
		return;

	header.magic = CACHE_MAGIC;
	header.version = CACHE_VERSION;
	header.settings = R_ImageSettingsKey( image->type, image->flags );
	header.format = image->internalFormat;
	header.width = image->width;
	header.height = image->height;
	header.uploadWidth = image->uploadWidth;
	header.uploadHeight = image->uploadHeight;
	header.numLevels = R_LevelsDownToOne( image->uploadWidth, image->uploadHeight );
	header.dataLength = R_LevelsLength( header );
	Q_strncpyz( header.name, image->imgName, sizeof( header.name ) );

	const int length = sizeof( header ) + header.dataLength + sizeof( CACHE_END );
	byte *file = static_cast<byte *>( ri.Malloc( length ) );
	byte *at = file + sizeof( header );

	Com_Memcpy( file, &header, sizeof( header ) );
	for ( int i = 0; i < header.numLevels; i++ )
	{
		GL_ReadCompressedLevel( image->texnum, i, at );
		at += R_MipSize( std::max( header.uploadWidth >> i, 1 ), std::max( header.uploadHeight >> i, 1 ), header.format );
	}
	Com_Memcpy( at, &CACHE_END, sizeof( CACHE_END ) );

	ri.FS_ReplaceFile( R_CacheFileName( image->imgName ), file, length );
	ri.Free( file );
}
