#include "tr_common.h"

#include <list>

// most bytes of files waiting to be sent, above this the oldest file is waited for
constexpr size_t LATE_BYTES = 512u << 20;

struct lateImage_t {
	image_t						*image;
	BackgroundReads::Handle		file;
	ddsInfo_t					dds;
	size_t						bytes;
};

static std::list<lateImage_t>	late;		// in the order they were requested
static size_t					lateBytes;

BackgroundReads::Handle R_ReadDDSLater( const char *name, ddsInfo_t *dds ) {
	char	ddsName[MAX_QPATH];
	alignas( uint32_t ) byte	head[DDS_HEAD];
	long	len;

	COM_StripExtension( name, ddsName, sizeof( ddsName ) );
	Q_strcat( ddsName, sizeof( ddsName ), ".dds" );
	BackgroundReads::Handle file = ri.FS_ReadLater( ddsName, head, sizeof( head ), &len );
	return file && R_ReadDDSInfo( ddsName, head, len, dds ) ? file : nullptr;
}

static void R_Send( std::list<lateImage_t>::iterator it, const byte *file ) {
	const lateImage_t	one = std::move( *it );

	late.erase( it );
	lateBytes -= one.bytes;
	one.image->late = nullptr;
	if ( one.dds.saved && ri.FS_ReadFailed( one.file ) ) {
		R_LoadAgain( one.image );
		return;
	}
	if ( ri.FS_ReadFailed( one.file ) ) {
		ri.Printf( PRINT_WARNING, "WARNING: the dds of %s could not be read\n", one.image->imgName );
	}
	R_SendLevels( one.image, one.dds, file + one.dds.start );
}

void R_SendLater( image_t *image, BackgroundReads::Handle file, const ddsInfo_t &dds ) {
	size_t	bytes = 0;

	for ( int i = 0; i < dds.levels; i++ ) {
		bytes += R_MipSize( std::max( dds.width >> i, 1 ), std::max( dds.height >> i, 1 ), dds.format );
	}
	late.push_back( { image, std::move( file ), dds, bytes } );
	image->late = &late.back();
	lateBytes += bytes;

	while ( !late.empty() ) {
		const byte *front = ri.FS_ReadResult( late.front().file, lateBytes > LATE_BYTES );
		if ( !front ) {
			break;
		}
		R_Send( late.begin(), front );
	}
}

void R_SendLateImage( image_t *image ) {
	for ( auto it = late.begin(); it != late.end(); ++it ) {
		if ( it->image == image ) {
			R_Send( it, ri.FS_ReadResult( it->file, true ) );
			return;
		}
	}
}

void R_SendAllLateImages( ) {
	while ( !late.empty() ) {
		R_Send( late.begin(), ri.FS_ReadResult( late.front().file, true ) );
	}
}

void R_ForgetLateImages( ) {
	late.clear();
	lateBytes = 0;
}
