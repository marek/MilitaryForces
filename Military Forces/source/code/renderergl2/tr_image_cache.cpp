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

inline constexpr uint32_t CACHE_MAGIC = 0x4354464d;		// the characters "MFTC"
inline constexpr uint32_t CACHE_VERSION = 3;			// raise when picture preparation changes

struct cacheHeader_t
{
	uint32_t	magic;
	uint32_t	version;
	uint32_t	settings;			// key from R_ImageSettingsKey, the file is made again when the image settings change
	uint32_t	sourceLength;
	uint32_t	sourceKey;			// from FS_FileKey
	uint32_t	format;				// GLenum of the stored pixel data
	int32_t		width, height;		// size of the original picture file
	int32_t		uploadWidth, uploadHeight;
	int32_t		numLevels;
	uint32_t	dataLength;			// of all levels, before packing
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


// the file can be damaged, so do not trust its values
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
	char fileName[MAX_QPATH];

	return R_FindPictureFile( name, fileName, sizeof( fileName ) ) && ri.FS_FileKey( fileName, &header->sourceLength, &header->sourceKey );
}


// number of largest levels to skip, negative = the file has too few levels
static int R_LevelsToSkip( const cacheHeader_t &header, imgFlags_t flags )
{
	const int width = NextPowerOfTwo( header.width ), height = NextPowerOfTwo( header.height );
	const int side = std::max( width, height );
	int wanted = ( flags & IMGFLAG_PICMIP ) ? R_LevelsLeftOut( width, height ) : 0, made = 0;

	while ( ( side >> wanted ) > glConfig.maxTextureSize )
		wanted++;
	while ( ( side >> made ) > std::max( header.uploadWidth, header.uploadHeight ) )
		made++;
	return std::min( wanted - made, header.numLevels - 1 );
}


static bool skipCache;		// true while a picture with a damaged cache file is made again


// nullptr = no cache file, or the source picture has changed. The pixels are read in the background.
image_t *R_LoadCachedImage( const char *name, imgType_t type, imgFlags_t flags, image_t *made )
{
	const char *fileName = R_CacheFileName( name );
	cacheHeader_t header, now;

	if ( skipCache || !R_CacheMayHold( flags ) || !ri.FS_ReadSavedHead( fileName, &header, sizeof( header ) ) )
		return nullptr;
	if ( !R_HeaderIsSound( header ) || strncmp( header.name, name, sizeof( header.name ) ) || header.settings != R_ImageSettingsKey( type, flags ) )
		return nullptr;
	if ( !R_ReadPictureKey( name, &now ) || now.sourceLength != header.sourceLength || now.sourceKey != header.sourceKey )
		return nullptr;

	const int skipped = R_LevelsToSkip( header, flags );
	if ( skipped < 0 )
		return nullptr;

	BackgroundReads::Handle file = ri.FS_ReadSavedLater( R_CacheFileName( name ), sizeof( header ), header.dataLength );
	if ( !file )
		return nullptr;

	const ddsInfo_t levels = { .width = header.uploadWidth, .height = header.uploadHeight, .levels = header.numLevels, .format = header.format, .start = 0, .saved = true, .skipped = skipped };
	image_t *image = R_CreateImage2( name, nullptr, std::max( header.uploadWidth >> skipped, 1 ), std::max( header.uploadHeight >> skipped, 1 ), header.format,
		header.numLevels - skipped, type, flags & ~IMGFLAG_PICMIP, 0, made );
	image->flags = flags;
	image->width = header.width;
	image->height = header.height;
	R_SendLater( image, std::move( file ), levels );
	return image;
}


void R_LoadAgain( image_t *image )
{
	skipCache = true;
	R_LoadWholeImage( image );
	skipCache = false;
}


bool R_IsSavedImage( const image_t *image )
{
	return R_CacheMayHold( image->flags ) && R_CacheHoldsFormat( image->internalFormat ) && R_DriverMayCompress( image->width, image->height );
}


void R_SaveCachedImage( const image_t *image )
{
	if ( !R_IsSavedImage( image ) )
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

	auto levels = std::make_unique_for_overwrite<byte[]>( header.dataLength );
	byte *at = levels.get();

	for ( int i = 0; i < header.numLevels; i++ )
	{
		GL_ReadCompressedLevel( image->texnum, i, at );
		at += R_MipSize( std::max( header.uploadWidth >> i, 1 ), std::max( header.uploadHeight >> i, 1 ), header.format );
	}
	ri.FS_SaveFile( R_CacheFileName( image->imgName ), &header, sizeof( header ), std::move( levels ), header.dataLength );
}
